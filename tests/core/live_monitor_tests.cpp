// Live Monitor: a fake acServer sends Kunos binary datagrams over real loopback UDP sockets, a
// fake HTTP INFO responder stands in for acServer's HTTP endpoint, and the monitor's snapshot and
// admin commands are observed from outside.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/runtime/live_monitor.hpp>

#include <chrono>
#include <cstring>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

using namespace ac_srv::core;

namespace
{
    struct Bytes
    {
        Datagram data;
        Bytes& u8(std::uint8_t v) { data.push_back(v); return *this; }
        Bytes& u16(std::uint16_t v) { u8(v & 0xFF); return u8(v >> 8); }
        Bytes& u32(std::uint32_t v) { u16(v & 0xFFFF); return u16(static_cast<std::uint16_t>(v >> 16)); }
        Bytes& f32(float v) { std::uint32_t b; std::memcpy(&b, &v, 4); return u32(b); }
        Bytes& str(std::string_view s) { u8(static_cast<std::uint8_t>(s.size())); for (char c : s) u8(static_cast<std::uint8_t>(c)); return *this; }
        Bytes& wide(std::string_view s) { u8(static_cast<std::uint8_t>(s.size())); for (char c : s) u32(static_cast<std::uint8_t>(c)); return *this; }
    };

    Datagram connection(int car, std::string_view name, std::string_view guid)
    {
        return Bytes{}.u8(51).wide(name).wide(guid).u8(static_cast<std::uint8_t>(car)).str("abarth500").str("red").data;
    }
    Datagram new_session(std::string_view name, int index = 0)
    {
        return Bytes{}.u8(50).u8(4).u8(static_cast<std::uint8_t>(index)).u8(static_cast<std::uint8_t>(index)).u8(3)
            .wide("Club").str("magione").str("").str(name).u8(3).u16(20).u16(0).u16(60).u8(22).u8(30).str("3_clear").u32(5000).data;
    }
    Datagram lap(int car, std::uint32_t ms, int cuts)
    {
        return Bytes{}.u8(73).u8(static_cast<std::uint8_t>(car)).u32(ms).u8(static_cast<std::uint8_t>(cuts)).u8(0).f32(1.0f).data;
    }
    Datagram chat(int car, std::string_view text) { return Bytes{}.u8(57).u8(static_cast<std::uint8_t>(car)).wide(text).data; }

    class FakeServerSocket
    {
    public:
        explicit FakeServerSocket(std::uint16_t port)
        {
            WSADATA data;
            WSAStartup(MAKEWORD(2, 2), &data);
            m_socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            sockaddr_in a = address(port);
            REQUIRE(::bind(m_socket, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0);
            const DWORD t = 2000;
            setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof t);
        }
        ~FakeServerSocket() { closesocket(m_socket); WSACleanup(); }
        void send(std::uint16_t to, const Datagram& d)
        {
            sockaddr_in a = address(to);
            ::sendto(m_socket, reinterpret_cast<const char*>(d.data()), static_cast<int>(d.size()), 0, reinterpret_cast<sockaddr*>(&a), sizeof a);
        }
        std::optional<Datagram> receive()
        {
            Datagram buffer(2048);
            const int n = ::recvfrom(m_socket, reinterpret_cast<char*>(buffer.data()), 2048, 0, nullptr, nullptr);
            if (n < 0) return std::nullopt;
            buffer.resize(static_cast<std::size_t>(n));
            return buffer;
        }
    private:
        static sockaddr_in address(std::uint16_t port)
        {
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_port = htons(port);
            inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
            return a;
        }
        SOCKET m_socket;
    };

    class FakeHttp : public HttpClient
    {
    public:
        std::mutex mutex;
        std::optional<std::string> body;
        std::string last_path;
        std::uint16_t last_port = 0;

        std::optional<std::string> get(const std::string&, std::uint16_t port, const std::string& path) override
        {
            std::scoped_lock lock{mutex};
            last_path = path;
            last_port = port;
            return body;
        }
        void set(std::optional<std::string> b)
        {
            std::scoped_lock lock{mutex};
            body = std::move(b);
        }
    };

    bool eventually(const std::function<bool()>& condition)
    {
        for (int i = 0; i < 200; ++i)
        {
            if (condition())
            {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
        }
        return false;
    }

    const char* kInfoJson = R"({"name":"Club Race","track":"magione","clients":2,"maxclients":16,"session":1,"timeleft":540,"pass":1,"cars":["abarth500"]})";
}

TEST_CASE("HTTP INFO documents parse into server status", "[monitor]")
{
    const auto info = parse_http_info(kInfoJson);
    REQUIRE(info.has_value());
    CHECK(info->name == "Club Race");
    CHECK(info->clients == 2);
    CHECK(info->max_clients == 16);
    CHECK(info->session == 1);
    CHECK(info->time_left_s == 540);
    CHECK(info->password);
    CHECK(info->cars == std::vector<std::string>{"abarth500"});
    CHECK_FALSE(parse_http_info("<html>nope</html>").has_value());
    CHECK_FALSE(parse_http_info("{}").has_value());
}

TEST_CASE("Periodic HTTP INFO polling supplements the live status and reports health", "[monitor]")
{
    auto http = std::make_shared<FakeHttp>();
    LiveMonitorOptions options;
    options.http = http;
    options.http_port = 8199;
    options.poll_interval = std::chrono::milliseconds{20};
    LiveMonitor monitor{options};

    REQUIRE(eventually([&] { return monitor.snapshot().health == ServerHealth::Unreachable; }));
    http->set(kInfoJson);
    REQUIRE(eventually([&] { return monitor.snapshot().health == ServerHealth::Healthy; }));
    const auto s = monitor.snapshot();
    REQUIRE(s.info.has_value());
    CHECK(s.info->clients == 2);
    CHECK(http->last_path == "/INFO");
    CHECK(http->last_port == 8199);

    http->set(std::nullopt);
    REQUIRE(eventually([&] { return monitor.snapshot().health == ServerHealth::Unreachable; }));
}

TEST_CASE("The monitor tracks session, drivers, laps and chat from the server's UDP packets", "[monitor]")
{
    LiveMonitor monitor{LiveMonitorOptions{}};
    FakeServerSocket server{monitor.server_plugin_port()};

    server.send(monitor.relay_port(), new_session("Race"));
    server.send(monitor.relay_port(), connection(0, "Ann", "76561198000000001"));
    server.send(monitor.relay_port(), connection(1, "Bob", "76561198000000002"));
    server.send(monitor.relay_port(), lap(0, 95000, 0));
    server.send(monitor.relay_port(), lap(0, 93000, 0));
    server.send(monitor.relay_port(), lap(0, 90000, 2)); // cut: counts, never a best lap
    server.send(monitor.relay_port(), chat(1, "gl hf"));
    server.send(monitor.relay_port(), Datagram{250, 1, 2}); // unknown packet: ignored

    REQUIRE(eventually([&] { return monitor.snapshot().chat.size() == 1; }));
    const auto s = monitor.snapshot();
    CHECK(s.udp_active);
    CHECK(s.session.known);
    CHECK(s.session.name == "Race");
    CHECK(s.session.track == "magione");
    CHECK(s.session.type == 3);
    CHECK(s.session.elapsed_ms >= 5000);
    REQUIRE(s.drivers.size() == 2);
    CHECK(s.drivers[0].name == "Ann");
    CHECK(s.drivers[0].laps == 3);
    CHECK(s.drivers[0].last_lap_ms == 90000u);
    CHECK(s.drivers[0].best_lap_ms == 93000u);
    CHECK(s.chat[0].author == "Bob");
    CHECK(s.chat[0].text == "gl hf");

    SECTION("a driver who disconnects leaves the list")
    {
        server.send(monitor.relay_port(), Bytes{}.u8(52).wide("Bob").wide("76561198000000002").u8(1).str("abarth500").str("red").data);
        REQUIRE(eventually([&] { return monitor.snapshot().drivers.size() == 1; }));
        CHECK(monitor.snapshot().drivers[0].name == "Ann");
    }
    SECTION("a new session resets lap statistics")
    {
        server.send(monitor.relay_port(), new_session("Qualify", 1));
        REQUIRE(eventually([&] { return monitor.snapshot().session.name == "Qualify"; }));
        CHECK(monitor.snapshot().drivers[0].laps == 0);
        CHECK_FALSE(monitor.snapshot().drivers[0].best_lap_ms.has_value());
    }
}

TEST_CASE("Admin commands reach acServer as Kunos packets", "[monitor]")
{
    LiveMonitor monitor{LiveMonitorOptions{}};
    FakeServerSocket server{monitor.server_plugin_port()};
    server.send(monitor.relay_port(), connection(3, "Cy", "76561198000000003"));
    REQUIRE(eventually([&] { return monitor.driver_guid(3).has_value(); }));
    CHECK(*monitor.driver_guid(3) == "76561198000000003");
    CHECK_FALSE(monitor.driver_guid(9).has_value());
    // The first packet makes the monitor ask for the session that is already running.
    CHECK(*server.receive() == encode_get_session_info());

    monitor.broadcast_chat("hello all");
    CHECK(*server.receive() == encode_broadcast_chat("hello all"));
    monitor.send_chat(3, "psst");
    CHECK(*server.receive() == encode_send_chat(3, "psst"));
    monitor.kick(3);
    CHECK(*server.receive() == encode_kick_user(3));
    monitor.next_session();
    CHECK(*server.receive() == encode_next_session());
    monitor.restart_session();
    CHECK(*server.receive() == encode_restart_session());

    const auto s = monitor.snapshot();
    REQUIRE(s.chat.size() == 2);
    CHECK(s.chat[0].author == "Server");
    CHECK(s.chat[0].text == "hello all");
}
