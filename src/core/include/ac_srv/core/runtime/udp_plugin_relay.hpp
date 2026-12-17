#pragma once

#include <ac_srv/core/runtime/kunos_udp.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace ac_srv::core
{
    // The UDP Plugin Relay (ADR 0003): loopback sockets standing between acServer.exe and an
    // optional External UDP Plugin so the manager's live monitor and the plugin work together.
    //
    //   acServer --events--> relay_port() --+--> handler (the manager's monitor)
    //                                       +--> External UDP Plugin (from its original local port)
    //   External UDP Plugin --commands--> original local port --> acServer (server_plugin_port())
    //   manager --admin commands (send_to_server)--> acServer
    //
    // Every datagram is forwarded byte for byte, whether or not the codec knows its packet id.
    // The staged server_cfg.ini points UDP_PLUGIN_LOCAL_PORT at server_plugin_port() and
    // UDP_PLUGIN_ADDRESS at 127.0.0.1:relay_port(); the Server Preset keeps the user's values.

    struct UdpEndpoint
    {
        std::string host; // IPv4 address or name
        std::uint16_t port = 0;
    };

    // "host:port" with port 1..65535 (the UDP_PLUGIN_ADDRESS format); nullopt otherwise.
    [[nodiscard]] std::optional<UdpEndpoint> parse_udp_endpoint(std::string_view text);

    struct PluginRelayOptions
    {
        // The preset's UDP_PLUGIN_ADDRESS; empty or invalid when no External UDP Plugin is configured.
        std::string external_plugin_address;
        // The preset's UDP_PLUGIN_LOCAL_PORT: where the External UDP Plugin sends its commands.
        // The relay listens there when a plugin is configured; 0 lets the relay pick a port.
        std::uint16_t external_local_port = 0;
    };

    class RelayError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    class UdpPluginRelay
    {
    public:
        // Called from a background thread with every datagram acServer sent, after it was forwarded.
        using DatagramHandler = std::function<void(const Datagram&)>;

        // Binds the loopback sockets and starts forwarding. Throws RelayError when a socket cannot
        // be bound (for instance the plugin's local port is taken).
        [[nodiscard]] static std::unique_ptr<UdpPluginRelay> open(const PluginRelayOptions& options, DatagramHandler handler);
        ~UdpPluginRelay();
        UdpPluginRelay(const UdpPluginRelay&) = delete;
        UdpPluginRelay& operator=(const UdpPluginRelay&) = delete;

        // Port acServer receives plugin commands on (UDP_PLUGIN_LOCAL_PORT of the staged config).
        [[nodiscard]] std::uint16_t server_plugin_port() const noexcept;
        // Port acServer sends its events to (127.0.0.1:port is the staged UDP_PLUGIN_ADDRESS).
        [[nodiscard]] std::uint16_t relay_port() const noexcept;
        // Port the External UDP Plugin talks to; 0 when no plugin is configured.
        [[nodiscard]] std::uint16_t plugin_port() const noexcept;

        // Sends an admin command to acServer.
        void send_to_server(const Datagram& datagram);

    private:
        struct Impl;
        explicit UdpPluginRelay(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
}
