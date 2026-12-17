// UDP Plugin Relay over real 127.0.0.1 loopback sockets on ephemeral ports: a fake acServer, a
// fake External UDP Plugin and the relay between them.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/runtime/udp_plugin_relay.hpp>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

using namespace ac_srv::core;

namespace
{
    // A loopback UDP peer standing in for acServer or a plugin.
    class Peer
    {
    public:
        explicit Peer(std::uint16_t port = 0)
        {
            WSADATA data;
            WSAStartup(MAKEWORD(2, 2), &data);
            m_socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            sockaddr_in address = to(port);
            REQUIRE(::bind(m_socket, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0);
            int length = sizeof address;
            getsockname(m_socket, reinterpret_cast<sockaddr*>(&address), &length);
            m_port = ntohs(address.sin_port);
            const DWORD timeout_ms = 2000;
            setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof timeout_ms);
        }
        ~Peer()
        {
            closesocket(m_socket);
            WSACleanup();
        }

        std::uint16_t port() const { return m_port; }

        void send(std::uint16_t to_port, const Datagram& datagram)
        {
            auto address = to(to_port);
            ::sendto(m_socket, reinterpret_cast<const char*>(datagram.data()), static_cast<int>(datagram.size()), 0,
                     reinterpret_cast<sockaddr*>(&address), sizeof address);
        }

        // The next datagram and the port it came from; nullopt after 2 seconds of silence.
        std::optional<std::pair<Datagram, std::uint16_t>> receive(int timeout_ms = 2000)
        {
            const DWORD t = static_cast<DWORD>(timeout_ms);
            setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof t);
            Datagram buffer(65535);
            sockaddr_in from{};
            int length = sizeof from;
            const int count = ::recvfrom(m_socket, reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0,
                                         reinterpret_cast<sockaddr*>(&from), &length);
            if (count < 0)
            {
                return std::nullopt;
            }
            buffer.resize(static_cast<std::size_t>(count));
            return std::make_pair(std::move(buffer), static_cast<std::uint16_t>(ntohs(from.sin_port)));
        }

    private:
        static sockaddr_in to(std::uint16_t port)
        {
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_port = htons(port);
            inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
            return address;
        }
        SOCKET m_socket;
        std::uint16_t m_port = 0;
    };

    struct Received
    {
        std::mutex mutex;
        std::condition_variable changed;
        std::vector<Datagram> datagrams;

        void add(const Datagram& d)
        {
            std::scoped_lock lock{mutex};
            datagrams.push_back(d);
            changed.notify_all();
        }
        bool wait_for(std::size_t count)
        {
            std::unique_lock lock{mutex};
            return changed.wait_for(lock, std::chrono::seconds{2}, [&] { return datagrams.size() >= count; });
        }
    };
}

TEST_CASE("Plugin endpoints parse as host:port", "[relay]")
{
    CHECK(parse_udp_endpoint("127.0.0.1:12000")->port == 12000);
    CHECK(parse_udp_endpoint(" localhost:9 ")->host == "localhost");
    CHECK_FALSE(parse_udp_endpoint("").has_value());
    CHECK_FALSE(parse_udp_endpoint("127.0.0.1").has_value());
    CHECK_FALSE(parse_udp_endpoint("127.0.0.1:0").has_value());
    CHECK_FALSE(parse_udp_endpoint("127.0.0.1:70000").has_value());
    CHECK_FALSE(parse_udp_endpoint(":80").has_value());
}

TEST_CASE("Without an External UDP Plugin the relay hands acServer's events to the monitor and sends it commands", "[relay]")
{
    Received seen;
    auto relay = UdpPluginRelay::open({}, [&](const Datagram& d) { seen.add(d); });
    CHECK(relay->plugin_port() == 0);
    Peer server{relay->server_plugin_port()};

    server.send(relay->relay_port(), {57, 1, 2, 3});
    REQUIRE(seen.wait_for(1));
    CHECK(seen.datagrams[0] == Datagram{57, 1, 2, 3});

    relay->send_to_server(encode_next_session());
    const auto command = server.receive();
    REQUIRE(command.has_value());
    CHECK(command->first == Datagram{207});
}

TEST_CASE("With an External UDP Plugin datagrams flow both ways unmodified, unknown packet ids included", "[relay]")
{
    Peer plugin;
    Received seen;
    PluginRelayOptions options;
    options.external_plugin_address = "127.0.0.1:" + std::to_string(plugin.port());
    auto relay = UdpPluginRelay::open(options, [&](const Datagram& d) { seen.add(d); });
    Peer server{relay->server_plugin_port()};
    REQUIRE(relay->plugin_port() != 0);

    // acServer -> plugin, and the monitor sees it too.
    const Datagram known{57, 1, 'a'};
    const Datagram future{250, 9, 8, 7, 0, 255};
    server.send(relay->relay_port(), known);
    server.send(relay->relay_port(), future);
    const auto first = plugin.receive();
    const auto second = plugin.receive();
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    CHECK(first->first == known);
    CHECK(second->first == future);
    CHECK(first->second == relay->plugin_port()); // the plugin can answer to the source address
    REQUIRE(seen.wait_for(2));
    CHECK(seen.datagrams[1] == future);

    // plugin -> acServer, including an id the codec does not know.
    plugin.send(relay->plugin_port(), Datagram{203, 1, 0, 0, 0, 'x'});
    plugin.send(relay->plugin_port(), Datagram{251, 1});
    const auto c1 = server.receive();
    const auto c2 = server.receive();
    REQUIRE(c1.has_value());
    REQUIRE(c2.has_value());
    CHECK(c1->first == Datagram{203, 1, 0, 0, 0, 'x'});
    CHECK(c2->first == Datagram{251, 1});

    // Admin commands from the manager still reach acServer while the plugin is attached.
    relay->send_to_server(encode_kick_user(4));
    const auto kick = server.receive();
    REQUIRE(kick.has_value());
    CHECK(kick->first == Datagram{206, 4});
}

TEST_CASE("The relay listens on the plugin's original local port so the plugin keeps working unchanged", "[relay]")
{
    Peer plugin;
    Peer reserve;
    const auto original_local_port = reserve.port();
    // (the reserve peer only found a free port number; release it by letting a second instance bind it)
    PluginRelayOptions options;
    options.external_plugin_address = "127.0.0.1:" + std::to_string(plugin.port());
    options.external_local_port = original_local_port;

    SECTION("a port that is taken is an error")
    {
        CHECK_THROWS_AS(UdpPluginRelay::open(options, nullptr), RelayError);
    }
}

TEST_CASE("The relay binds the plugin's original local port when it is free", "[relay]")
{
    std::uint16_t free_port = 0;
    {
        Peer probe;
        free_port = probe.port();
    }
    Peer plugin;
    PluginRelayOptions options;
    options.external_plugin_address = "127.0.0.1:" + std::to_string(plugin.port());
    options.external_local_port = free_port;
    auto relay = UdpPluginRelay::open(options, nullptr);
    CHECK(relay->plugin_port() == free_port);
}
