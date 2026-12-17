#include <ac_srv/core/runtime/udp_plugin_relay.hpp>

#include <atomic>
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
        constexpr int kMaxDatagram = 65535;

        struct WinsockSession
        {
            WinsockSession()
            {
                WSADATA data;
                WSAStartup(MAKEWORD(2, 2), &data);
            }
            ~WinsockSession() { WSACleanup(); }
        };

        sockaddr_in loopback(std::uint16_t port)
        {
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_port = htons(port);
            inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
            return address;
        }

        class UdpSocket
        {
        public:
            UdpSocket() = default;
            UdpSocket(const UdpSocket&) = delete;
            UdpSocket& operator=(const UdpSocket&) = delete;
            ~UdpSocket() { close(); }

            // Binds 127.0.0.1:port (0 = ephemeral); false when that fails.
            bool bind_loopback(std::uint16_t port)
            {
                m_socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                if (m_socket == INVALID_SOCKET)
                {
                    return false;
                }
                // A connection-reset ICMP from a closed peer must not fail later receives.
                DWORD no = 0;
                DWORD bytes = 0;
                WSAIoctl(m_socket, _WSAIOW(IOC_VENDOR, 12), &no, sizeof no, nullptr, 0, &bytes, nullptr, nullptr);
                const DWORD timeout_ms = 100;
                setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof timeout_ms);
                auto address = loopback(port);
                if (::bind(m_socket, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0)
                {
                    close();
                    return false;
                }
                int length = sizeof address;
                getsockname(m_socket, reinterpret_cast<sockaddr*>(&address), &length);
                m_port = ntohs(address.sin_port);
                return true;
            }

            void close()
            {
                if (m_socket != INVALID_SOCKET)
                {
                    closesocket(m_socket);
                    m_socket = INVALID_SOCKET;
                }
            }

            [[nodiscard]] std::uint16_t port() const noexcept { return m_port; }

            // Waits up to the receive timeout; false when nothing arrived.
            bool receive(Datagram& out)
            {
                out.resize(kMaxDatagram);
                const int count = ::recvfrom(m_socket, reinterpret_cast<char*>(out.data()), kMaxDatagram, 0, nullptr, nullptr);
                if (count < 0)
                {
                    return false;
                }
                out.resize(static_cast<std::size_t>(count));
                return true;
            }

            void send(const sockaddr_in& to, const Datagram& datagram)
            {
                ::sendto(m_socket, reinterpret_cast<const char*>(datagram.data()), static_cast<int>(datagram.size()), 0,
                         reinterpret_cast<const sockaddr*>(&to), sizeof to);
            }

        private:
            SOCKET m_socket = INVALID_SOCKET;
            std::uint16_t m_port = 0;
        };

        bool resolve(const UdpEndpoint& endpoint, sockaddr_in& out)
        {
            addrinfo hints{};
            hints.ai_family = AF_INET;
            hints.ai_socktype = SOCK_DGRAM;
            addrinfo* found = nullptr;
            if (getaddrinfo(endpoint.host.c_str(), nullptr, &hints, &found) != 0 || !found)
            {
                return false;
            }
            out = *reinterpret_cast<sockaddr_in*>(found->ai_addr);
            out.sin_port = htons(endpoint.port);
            freeaddrinfo(found);
            return true;
        }

        // A port nothing listens on right now, for acServer's UDP_PLUGIN_LOCAL_PORT.
        std::uint16_t free_loopback_port()
        {
            UdpSocket probe;
            return probe.bind_loopback(0) ? probe.port() : 0;
        }
    }

    std::optional<UdpEndpoint> parse_udp_endpoint(std::string_view text)
    {
        while (!text.empty() && text.front() == ' ')
        {
            text.remove_prefix(1);
        }
        while (!text.empty() && text.back() == ' ')
        {
            text.remove_suffix(1);
        }
        const auto colon = text.rfind(':');
        if (colon == std::string_view::npos || colon == 0 || colon + 1 == text.size())
        {
            return std::nullopt;
        }
        unsigned port = 0;
        for (const char c : text.substr(colon + 1))
        {
            if (c < '0' || c > '9' || (port = port * 10 + static_cast<unsigned>(c - '0')) > 65535)
            {
                return std::nullopt;
            }
        }
        if (port == 0)
        {
            return std::nullopt;
        }
        return UdpEndpoint{std::string{text.substr(0, colon)}, static_cast<std::uint16_t>(port)};
    }

    struct UdpPluginRelay::Impl
    {
        WinsockSession winsock;
        UdpSocket server_facing; // acServer sends events here; commands to acServer leave from here
        UdpSocket plugin_facing; // the External UDP Plugin's view of the server
        bool has_plugin = false;
        sockaddr_in plugin_address{};
        std::uint16_t server_port = 0;
        DatagramHandler handler;
        std::atomic<bool> stopping{false};
        std::thread server_thread;
        std::thread plugin_thread;

        void send_to_server(const Datagram& datagram) { server_facing.send(loopback(server_port), datagram); }

        void serve_server_side()
        {
            Datagram datagram;
            while (!stopping)
            {
                if (!server_facing.receive(datagram))
                {
                    continue;
                }
                if (has_plugin)
                {
                    plugin_facing.send(plugin_address, datagram);
                }
                if (handler)
                {
                    handler(datagram);
                }
            }
        }

        void serve_plugin_side()
        {
            Datagram datagram;
            while (!stopping)
            {
                if (plugin_facing.receive(datagram))
                {
                    send_to_server(datagram);
                }
            }
        }
    };

    UdpPluginRelay::UdpPluginRelay(std::unique_ptr<Impl> impl) : m_impl{std::move(impl)} {}

    UdpPluginRelay::~UdpPluginRelay()
    {
        m_impl->stopping = true;
        if (m_impl->server_thread.joinable())
        {
            m_impl->server_thread.join();
        }
        if (m_impl->plugin_thread.joinable())
        {
            m_impl->plugin_thread.join();
        }
    }

    std::unique_ptr<UdpPluginRelay> UdpPluginRelay::open(const PluginRelayOptions& options, DatagramHandler handler)
    {
        auto impl = std::make_unique<Impl>();
        impl->handler = std::move(handler);

        if (const auto plugin = parse_udp_endpoint(options.external_plugin_address))
        {
            if (!resolve(*plugin, impl->plugin_address))
            {
                throw RelayError{"The UDP plugin address " + options.external_plugin_address + " cannot be resolved"};
            }
            if (!impl->plugin_facing.bind_loopback(options.external_local_port))
            {
                throw RelayError{"The UDP plugin port " + std::to_string(options.external_local_port) +
                                 " is already in use, so the UDP Plugin Relay cannot listen there"};
            }
            impl->has_plugin = true;
        }
        if (!impl->server_facing.bind_loopback(0))
        {
            throw RelayError{"The UDP Plugin Relay could not bind a loopback port"};
        }
        impl->server_port = free_loopback_port();
        if (impl->server_port == 0)
        {
            throw RelayError{"The UDP Plugin Relay could not find a free loopback port"};
        }

        auto* raw = impl.get();
        impl->server_thread = std::thread{[raw] { raw->serve_server_side(); }};
        if (impl->has_plugin)
        {
            impl->plugin_thread = std::thread{[raw] { raw->serve_plugin_side(); }};
        }
        return std::unique_ptr<UdpPluginRelay>{new UdpPluginRelay{std::move(impl)}};
    }

    std::uint16_t UdpPluginRelay::server_plugin_port() const noexcept { return m_impl->server_port; }
    std::uint16_t UdpPluginRelay::relay_port() const noexcept { return m_impl->server_facing.port(); }
    std::uint16_t UdpPluginRelay::plugin_port() const noexcept { return m_impl->has_plugin ? m_impl->plugin_facing.port() : 0; }
    void UdpPluginRelay::send_to_server(const Datagram& datagram) { m_impl->send_to_server(datagram); }
}
