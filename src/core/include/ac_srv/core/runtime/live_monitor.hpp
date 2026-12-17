#pragma once

#include <ac_srv/core/runtime/kunos_udp.hpp>
#include <ac_srv/core/runtime/udp_plugin_relay.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // ---- HTTP adapter ------------------------------------------------------------------------
    // The second OS boundary of the Server Runtime that tests replace (a fake INFO responder).

    class HttpClient
    {
    public:
        virtual ~HttpClient() = default;
        // GET http://host:port/path; the body of a 200 response, nullopt for any failure.
        virtual std::optional<std::string> get(const std::string& host, std::uint16_t port, const std::string& path) = 0;
    };

    // Winsock HTTP/1.0 client with short timeouts.
    [[nodiscard]] std::unique_ptr<HttpClient> make_http_client();

    // What acServer's HTTP "/INFO" endpoint reports.
    struct HttpInfo
    {
        std::string name;
        std::string track;
        int clients = 0;
        int max_clients = 0;
        int session = -1;        // index of the running session
        int time_left_s = -1;    // seconds left in the session, when reported
        int time_of_day = -1;
        bool password = false;
        std::vector<std::string> cars;
    };

    // nullopt when the text is not an INFO document.
    [[nodiscard]] std::optional<HttpInfo> parse_http_info(std::string_view json);

    // ---- Live state ----------------------------------------------------------------------------

    enum class ServerHealth
    {
        Unknown,     // no poll finished yet
        Healthy,     // the last HTTP INFO poll succeeded
        Unreachable, // the last HTTP INFO poll failed
    };

    struct LiveDriver
    {
        int car_id = 0;
        std::string name;
        std::string guid; // Steam64
        std::string team;
        std::string car_model;
        std::string skin;
        bool loaded = false;
        int laps = 0;
        int cuts = 0;                    // cuts of the last lap
        std::optional<std::uint32_t> last_lap_ms;
        std::optional<std::uint32_t> best_lap_ms;
        int incidents = 0; // collisions reported for the car
    };

    struct LiveSession
    {
        bool known = false;
        int index = 0;
        int count = 0;
        std::string server_name;
        std::string track;
        std::string track_config;
        std::string name;
        int type = 0; // 1 Practice, 2 Qualify, 3 Race
        int time_minutes = 0;
        int laps = 0;
        int ambient_temp = 0;
        int road_temp = 0;
        std::string weather;
        std::int64_t elapsed_ms = 0; // since the session started, advancing with the clock
    };

    struct LiveChatLine
    {
        std::chrono::system_clock::time_point time;
        std::optional<int> car_id; // nullopt for the manager's own messages
        std::string author;        // driver name, or "Server"
        std::string text;
    };

    struct LiveSnapshot
    {
        LiveSession session;
        std::vector<LiveDriver> drivers; // connected drivers by car id
        std::vector<LiveChatLine> chat;  // oldest first
        ServerHealth health = ServerHealth::Unknown;
        std::optional<HttpInfo> info;    // the last successful INFO poll
        bool udp_active = false;         // acServer has sent at least one UDP packet
        std::uint64_t version = 0;       // grows with every change
    };

    struct LiveMonitorOptions
    {
        PluginRelayOptions relay;
        std::shared_ptr<HttpClient> http;                      // null: no HTTP polling
        std::uint16_t http_port = 8081;
        std::chrono::milliseconds poll_interval{2000};
    };

    // The live view of one running Server Instance: decodes the datagrams of its UDP Plugin Relay
    // into drivers, session, laps and chat, polls HTTP INFO, and sends admin commands.
    // Thread-safe.
    class LiveMonitor
    {
    public:
        // Opens the relay (throws RelayError) and starts polling.
        explicit LiveMonitor(const LiveMonitorOptions& options);
        ~LiveMonitor();
        LiveMonitor(const LiveMonitor&) = delete;
        LiveMonitor& operator=(const LiveMonitor&) = delete;

        // Ports for the staged server_cfg.ini: UDP_PLUGIN_LOCAL_PORT and UDP_PLUGIN_ADDRESS.
        [[nodiscard]] std::uint16_t server_plugin_port() const noexcept;
        [[nodiscard]] std::uint16_t relay_port() const noexcept;
        [[nodiscard]] std::uint16_t plugin_port() const noexcept;

        [[nodiscard]] LiveSnapshot snapshot() const;
        // Called (from a background thread, no locks held) after every change of the snapshot.
        void on_change(std::function<void()> listener);

        void broadcast_chat(std::string_view text);
        void send_chat(int car_id, std::string_view text);
        void kick(int car_id);
        void next_session();
        void restart_session();
        // An in-game admin command such as "/ban_id 3".
        void admin_command(std::string_view command);
        // Steam64 GUID of a connected driver, if known.
        [[nodiscard]] std::optional<std::string> driver_guid(int car_id) const;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };
}
