#include <ac_srv/core/runtime/live_monitor.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <map>
#include <mutex>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

namespace ac_srv::core
{
    namespace
    {
        constexpr std::size_t kMaxChatLines = 500;

        class WinsockHttpClient final : public HttpClient
        {
        public:
            WinsockHttpClient()
            {
                WSADATA data;
                WSAStartup(MAKEWORD(2, 2), &data);
            }
            ~WinsockHttpClient() override { WSACleanup(); }

            std::optional<std::string> get(const std::string& host, std::uint16_t port, const std::string& path) override
            {
                addrinfo hints{};
                hints.ai_family = AF_INET;
                hints.ai_socktype = SOCK_STREAM;
                addrinfo* found = nullptr;
                if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0 || !found)
                {
                    return std::nullopt;
                }
                SOCKET s = ::socket(found->ai_family, found->ai_socktype, found->ai_protocol);
                if (s == INVALID_SOCKET)
                {
                    freeaddrinfo(found);
                    return std::nullopt;
                }
                const DWORD timeout_ms = 2000;
                setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof timeout_ms);
                setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof timeout_ms);
                const bool connected = ::connect(s, found->ai_addr, static_cast<int>(found->ai_addrlen)) == 0;
                freeaddrinfo(found);
                if (!connected)
                {
                    closesocket(s);
                    return std::nullopt;
                }
                const std::string request = "GET " + path + " HTTP/1.0\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
                ::send(s, request.data(), static_cast<int>(request.size()), 0);
                std::string response;
                char buffer[4096];
                for (;;)
                {
                    const int count = ::recv(s, buffer, sizeof buffer, 0);
                    if (count <= 0)
                    {
                        break;
                    }
                    response.append(buffer, static_cast<std::size_t>(count));
                    if (response.size() > (1u << 20))
                    {
                        break;
                    }
                }
                closesocket(s);
                if (response.rfind("HTTP/", 0) != 0 || response.size() < 12 || response.compare(9, 3, "200") != 0)
                {
                    return std::nullopt;
                }
                const auto body = response.find("\r\n\r\n");
                if (body == std::string::npos)
                {
                    return std::nullopt;
                }
                return response.substr(body + 4);
            }
        };

        int int_of(const nlohmann::json& object, const char* key, int fallback)
        {
            const auto it = object.find(key);
            if (it == object.end())
            {
                return fallback;
            }
            if (it->is_number())
            {
                return it->get<int>();
            }
            if (it->is_string())
            {
                try { return std::stoi(it->get<std::string>()); } catch (...) {}
            }
            return fallback;
        }

        std::string string_of(const nlohmann::json& object, const char* key)
        {
            const auto it = object.find(key);
            return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
        }
    }

    std::unique_ptr<HttpClient> make_http_client() { return std::make_unique<WinsockHttpClient>(); }

    std::optional<HttpInfo> parse_http_info(std::string_view json)
    {
        const auto doc = nlohmann::json::parse(json, nullptr, false);
        if (doc.is_discarded() || !doc.is_object() || (!doc.contains("name") && !doc.contains("clients")))
        {
            return std::nullopt;
        }
        HttpInfo info;
        info.name = string_of(doc, "name");
        info.track = string_of(doc, "track");
        info.clients = int_of(doc, "clients", 0);
        info.max_clients = int_of(doc, "maxclients", 0);
        info.session = int_of(doc, "session", -1);
        info.time_left_s = int_of(doc, "timeleft", -1);
        info.time_of_day = int_of(doc, "timeofday", -1);
        info.password = int_of(doc, "pass", 0) != 0;
        if (const auto cars = doc.find("cars"); cars != doc.end() && cars->is_array())
        {
            for (const auto& car : *cars)
            {
                if (car.is_string())
                {
                    info.cars.push_back(car.get<std::string>());
                }
            }
        }
        return info;
    }

    struct LiveMonitor::Impl
    {
        using Clock = std::chrono::steady_clock;

        mutable std::mutex mutex;
        std::map<int, LiveDriver> drivers;
        LiveSession session;
        Clock::time_point session_stamp;
        std::vector<LiveChatLine> chat;
        ServerHealth health = ServerHealth::Unknown;
        std::optional<HttpInfo> info;
        bool udp_active = false;
        std::atomic<bool> udp_active_seen{false};
        std::uint64_t version = 0;
        std::function<void()> listener;

        std::unique_ptr<UdpPluginRelay> relay;
        std::shared_ptr<HttpClient> http;
        std::uint16_t http_port = 8081;
        std::chrono::milliseconds poll_interval{2000};
        std::mutex wake_mutex;
        std::condition_variable wake;
        bool stopping = false;
        std::thread poller;

        void changed_locked() { ++version; }

        void notify()
        {
            std::function<void()> callback;
            {
                std::scoped_lock lock{mutex};
                callback = listener;
            }
            if (callback)
            {
                callback();
            }
        }

        LiveDriver& driver_locked(int car_id)
        {
            auto& d = drivers[car_id];
            d.car_id = car_id;
            return d;
        }

        void add_chat_locked(std::optional<int> car, std::string author, std::string text)
        {
            chat.push_back({std::chrono::system_clock::now(), car, std::move(author), std::move(text)});
            if (chat.size() > kMaxChatLines)
            {
                chat.erase(chat.begin(), chat.begin() + static_cast<std::ptrdiff_t>(chat.size() - kMaxChatLines));
            }
        }

        void apply(const ServerPacket& packet)
        {
            std::scoped_lock lock{mutex};
            udp_active = true;
            changed_locked();
            std::visit([this](const auto& p) { apply_locked(p); }, packet);
        }

        void apply_locked(const SessionInfoPacket& p)
        {
            const bool restarted = p.is_new || !session.known || session.index != p.current_session_index;
            session.known = true;
            session.index = p.current_session_index;
            session.count = p.session_count;
            session.server_name = p.server_name;
            session.track = p.track;
            session.track_config = p.track_config;
            session.name = p.name;
            session.type = p.type;
            session.time_minutes = p.time_minutes;
            session.laps = p.laps;
            session.ambient_temp = p.ambient_temp;
            session.road_temp = p.road_temp;
            session.weather = p.weather_graphics;
            session.elapsed_ms = p.elapsed_ms;
            session_stamp = Clock::now();
            if (restarted && p.is_new)
            {
                for (auto& [id, d] : drivers)
                {
                    d.laps = 0;
                    d.cuts = 0;
                    d.last_lap_ms.reset();
                    d.best_lap_ms.reset();
                    d.incidents = 0;
                }
            }
        }
        void apply_locked(const ConnectionPacket& p)
        {
            if (p.closed)
            {
                drivers.erase(p.car_id);
                return;
            }
            auto& d = driver_locked(p.car_id);
            d = LiveDriver{};
            d.car_id = p.car_id;
            d.name = p.driver_name;
            d.guid = p.driver_guid;
            d.car_model = p.car_model;
            d.skin = p.car_skin;
        }
        void apply_locked(const CarInfoPacket& p)
        {
            if (!p.connected)
            {
                drivers.erase(p.car_id);
                return;
            }
            auto& d = driver_locked(p.car_id);
            d.name = p.driver_name;
            d.guid = p.driver_guid;
            d.team = p.driver_team;
            d.car_model = p.car_model;
            d.skin = p.car_skin;
        }
        void apply_locked(const ClientLoadedPacket& p) { driver_locked(p.car_id).loaded = true; }
        void apply_locked(const LapCompletedPacket& p)
        {
            auto& d = driver_locked(p.car_id);
            ++d.laps;
            d.cuts = p.cuts;
            d.last_lap_ms = p.lap_time_ms;
            if (p.cuts == 0 && (!d.best_lap_ms || p.lap_time_ms < *d.best_lap_ms))
            {
                d.best_lap_ms = p.lap_time_ms;
            }
        }
        void apply_locked(const ChatPacket& p)
        {
            const auto it = drivers.find(p.car_id);
            add_chat_locked(p.car_id, it != drivers.end() ? it->second.name : "Car " + std::to_string(p.car_id), p.message);
        }
        void apply_locked(const ClientEventPacket& p)
        {
            ++driver_locked(p.car_id).incidents;
        }
        void apply_locked(const CarUpdatePacket&) {}
        void apply_locked(const EndSessionPacket&) {}
        void apply_locked(const VersionPacket&) {}
        void apply_locked(const ErrorPacket&) {}

        void poll_loop()
        {
            std::unique_lock wake_lock{wake_mutex};
            while (!stopping)
            {
                wake_lock.unlock();
                const auto body = http->get("127.0.0.1", http_port, "/INFO");
                const auto parsed = body ? parse_http_info(*body) : std::nullopt;
                {
                    std::scoped_lock lock{mutex};
                    const auto health_now = parsed ? ServerHealth::Healthy : ServerHealth::Unreachable;
                    if (health != health_now || parsed)
                    {
                        health = health_now;
                        if (parsed)
                        {
                            info = parsed;
                        }
                        changed_locked();
                    }
                }
                notify();
                wake_lock.lock();
                wake.wait_for(wake_lock, poll_interval, [this] { return stopping; });
            }
        }
    };

    LiveMonitor::LiveMonitor(const LiveMonitorOptions& options) : m_impl{std::make_unique<Impl>()}
    {
        auto& impl = *m_impl;
        impl.http = options.http;
        impl.http_port = options.http_port;
        impl.poll_interval = options.poll_interval;
        impl.relay = UdpPluginRelay::open(options.relay, [this](const Datagram& datagram) {
            if (const auto packet = decode_server_packet(datagram))
            {
                const bool first = !m_impl->udp_active_seen.exchange(true);
                m_impl->apply(*packet);
                if (first && m_impl->relay)
                {
                    // acServer announces its session only when it changes: ask for the current one.
                    m_impl->relay->send_to_server(encode_get_session_info());
                }
                m_impl->notify();
            }
        });
        if (impl.http)
        {
            impl.poller = std::thread{[this] { m_impl->poll_loop(); }};
        }
    }

    LiveMonitor::~LiveMonitor()
    {
        {
            std::scoped_lock lock{m_impl->wake_mutex};
            m_impl->stopping = true;
        }
        m_impl->wake.notify_all();
        if (m_impl->poller.joinable())
        {
            m_impl->poller.join();
        }
        m_impl->relay.reset(); // joins the relay threads; no handler runs afterwards
    }

    std::uint16_t LiveMonitor::server_plugin_port() const noexcept { return m_impl->relay->server_plugin_port(); }
    std::uint16_t LiveMonitor::relay_port() const noexcept { return m_impl->relay->relay_port(); }
    std::uint16_t LiveMonitor::plugin_port() const noexcept { return m_impl->relay->plugin_port(); }

    LiveSnapshot LiveMonitor::snapshot() const
    {
        std::scoped_lock lock{m_impl->mutex};
        LiveSnapshot s;
        s.session = m_impl->session;
        if (s.session.known)
        {
            s.session.elapsed_ms += std::chrono::duration_cast<std::chrono::milliseconds>(
                                        Impl::Clock::now() - m_impl->session_stamp).count();
        }
        for (const auto& [id, d] : m_impl->drivers)
        {
            s.drivers.push_back(d);
        }
        s.chat = m_impl->chat;
        s.health = m_impl->health;
        s.info = m_impl->info;
        s.udp_active = m_impl->udp_active;
        s.version = m_impl->version;
        return s;
    }

    void LiveMonitor::on_change(std::function<void()> listener)
    {
        std::scoped_lock lock{m_impl->mutex};
        m_impl->listener = std::move(listener);
    }

    void LiveMonitor::broadcast_chat(std::string_view text)
    {
        m_impl->relay->send_to_server(encode_broadcast_chat(text));
        {
            std::scoped_lock lock{m_impl->mutex};
            m_impl->add_chat_locked(std::nullopt, "Server", std::string{text});
            m_impl->changed_locked();
        }
        m_impl->notify();
    }

    void LiveMonitor::send_chat(int car_id, std::string_view text)
    {
        m_impl->relay->send_to_server(encode_send_chat(static_cast<std::uint8_t>(car_id), text));
        {
            std::scoped_lock lock{m_impl->mutex};
            const auto it = m_impl->drivers.find(car_id);
            m_impl->add_chat_locked(std::nullopt, "Server to " + (it != m_impl->drivers.end() ? it->second.name : "car " + std::to_string(car_id)),
                                    std::string{text});
            m_impl->changed_locked();
        }
        m_impl->notify();
    }

    void LiveMonitor::kick(int car_id) { m_impl->relay->send_to_server(encode_kick_user(static_cast<std::uint8_t>(car_id))); }
    void LiveMonitor::next_session() { m_impl->relay->send_to_server(encode_next_session()); }
    void LiveMonitor::restart_session() { m_impl->relay->send_to_server(encode_restart_session()); }
    void LiveMonitor::admin_command(std::string_view command) { m_impl->relay->send_to_server(encode_admin_command(command)); }

    std::optional<std::string> LiveMonitor::driver_guid(int car_id) const
    {
        std::scoped_lock lock{m_impl->mutex};
        const auto it = m_impl->drivers.find(car_id);
        if (it == m_impl->drivers.end() || it->second.guid.empty())
        {
            return std::nullopt;
        }
        return it->second.guid;
    }
}
