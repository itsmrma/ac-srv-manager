// Kunos binary UDP codec: datagrams assembled byte by byte from the protocol description are decoded
// into packets, and admin commands are encoded to the exact bytes acServer expects.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/runtime/kunos_udp.hpp>

#include <cstring>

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
        // wide string from code points
        Bytes& wstr(std::initializer_list<std::uint32_t> cps) { u8(static_cast<std::uint8_t>(cps.size())); for (auto c : cps) u32(c); return *this; }
        Bytes& wascii(std::string_view s) { u8(static_cast<std::uint8_t>(s.size())); for (char c : s) u32(static_cast<std::uint8_t>(c)); return *this; }
    };

    template <typename T>
    T decode_as(const Datagram& d)
    {
        const auto packet = decode_server_packet(d);
        REQUIRE(packet.has_value());
        REQUIRE(std::holds_alternative<T>(*packet));
        return std::get<T>(*packet);
    }
}

TEST_CASE("A new session datagram decodes into session info", "[udp]")
{
    Bytes b;
    b.u8(50).u8(4).u8(0).u8(1).u8(3).wascii("Club").str("magione").str("").str("Race").u8(3)
        .u16(20).u16(0).u16(60).u8(22).u8(30).str("3_clear").u32(125000);
    const auto s = decode_as<SessionInfoPacket>(b.data);
    CHECK(s.is_new);
    CHECK(s.protocol_version == 4);
    CHECK(s.current_session_index == 1);
    CHECK(s.session_count == 3);
    CHECK(s.server_name == "Club");
    CHECK(s.track == "magione");
    CHECK(s.name == "Race");
    CHECK(s.type == 3);
    CHECK(s.time_minutes == 20);
    CHECK(s.wait_time == 60);
    CHECK(s.ambient_temp == 22);
    CHECK(s.road_temp == 30);
    CHECK(s.weather_graphics == "3_clear");
    CHECK(s.elapsed_ms == 125000);
}

TEST_CASE("A session info reply is not marked new", "[udp]")
{
    Bytes b;
    b.u8(59).u8(4).u8(0).u8(0).u8(1).wascii("S").str("t").str("").str("Practice").u8(1).u16(10).u16(0).u16(0)
        .u8(1).u8(2).str("g").u32(0);
    CHECK_FALSE(decode_as<SessionInfoPacket>(b.data).is_new);
}

TEST_CASE("Connections decode wide strings as UTF-8", "[udp]")
{
    Bytes b;
    b.u8(51).wstr({'J', 0xF8, 0x1F600}).wascii("76561198000000001").u8(7).str("abarth500").str("red");
    const auto c = decode_as<ConnectionPacket>(b.data);
    CHECK_FALSE(c.closed);
    CHECK(c.driver_name == "J\xC3\xB8\xF0\x9F\x98\x80");
    CHECK(c.driver_guid == "76561198000000001");
    CHECK(c.car_id == 7);
    CHECK(c.car_model == "abarth500");
    CHECK(c.car_skin == "red");

    b.data[0] = 52;
    CHECK(decode_as<ConnectionPacket>(b.data).closed);
}

TEST_CASE("Car info, chat, laps and client events decode", "[udp]")
{
    {
        Bytes b;
        b.u8(54).u8(2).u8(1).wascii("abarth500").wascii("blue").wascii("Ann").wascii("Team A").wascii("76561198000000002");
        const auto c = decode_as<CarInfoPacket>(b.data);
        CHECK(c.car_id == 2);
        CHECK(c.connected);
        CHECK(c.driver_name == "Ann");
        CHECK(c.driver_team == "Team A");
        CHECK(c.driver_guid == "76561198000000002");
    }
    {
        Bytes b;
        b.u8(57).u8(3).wascii("hello");
        const auto c = decode_as<ChatPacket>(b.data);
        CHECK(c.car_id == 3);
        CHECK(c.message == "hello");
    }
    {
        Bytes b;
        b.u8(73).u8(1).u32(93456).u8(2).u8(2).u8(1).u32(93456).u16(3).u8(0).u8(0).u32(95000).u16(3).u8(1).f32(0.5f);
        const auto l = decode_as<LapCompletedPacket>(b.data);
        CHECK(l.car_id == 1);
        CHECK(l.lap_time_ms == 93456);
        CHECK(l.cuts == 2);
        REQUIRE(l.leaderboard.size() == 2);
        CHECK(l.leaderboard[1].time_ms == 95000);
        CHECK(l.leaderboard[1].has_completed);
        CHECK(l.grip_level == 0.5f);
    }
    {
        Bytes b;
        b.u8(130).u8(10).u8(4).u8(5).f32(12.5f);
        for (int i = 0; i < 6; ++i) b.f32(1.0f);
        const auto e = decode_as<ClientEventPacket>(b.data);
        CHECK(e.event_type == 10);
        CHECK(e.car_id == 4);
        CHECK(e.other_car_id == 5);
        CHECK(e.speed == 12.5f);
        Bytes env;
        env.u8(130).u8(11).u8(4).f32(3.0f);
        for (int i = 0; i < 6; ++i) env.f32(0.0f);
        const auto e2 = decode_as<ClientEventPacket>(env.data);
        CHECK_FALSE(e2.other_car_id.has_value());
        CHECK(e2.speed == 3.0f);
    }
}

TEST_CASE("Unknown and truncated datagrams do not decode", "[udp]")
{
    CHECK_FALSE(decode_server_packet(Datagram{}).has_value());
    CHECK_FALSE(decode_server_packet(Datagram{99, 1, 2, 3}).has_value());
    Bytes b;
    b.u8(57).u8(3).u8(5).u32('h'); // announces 5 characters, carries 1
    CHECK_FALSE(decode_server_packet(b.data).has_value());
}

TEST_CASE("Admin commands encode to the bytes acServer expects", "[udp]")
{
    CHECK(encode_next_session() == Datagram{207});
    CHECK(encode_restart_session() == Datagram{208});
    CHECK(encode_kick_user(9) == Datagram{206, 9});
    CHECK(encode_get_car_info(3) == Datagram{201, 3});
    CHECK(encode_get_session_info() == Datagram{204, 0xFF, 0xFF});
    CHECK(encode_broadcast_chat("hi") == Datagram{203, 2, 'h', 0, 0, 0, 'i', 0, 0, 0});
    CHECK(encode_send_chat(5, "\xC3\xB8") == Datagram{202, 5, 1, 0xF8, 0, 0, 0});
    CHECK(encode_admin_command("/x") == Datagram{209, 2, '/', 0, 0, 0, 'x', 0, 0, 0});
    CHECK(encode_realtime_position_interval(1000) == Datagram{200, 0xE8, 0x03});
    CHECK(encode_broadcast_chat(std::string(300, 'a'))[1] == 255);
}

TEST_CASE("A session packet captured from a real acServer decodes", "[udp]")
{
    // ACSP_NEW_SESSION sent by the Kunos acServer.exe of the Assetto Corsa installation.
    Datagram captured{50, 4, 0, 0, 3};
    auto wide = [&](std::string_view s) { captured.push_back(static_cast<std::uint8_t>(s.size())); for (char c : s) { captured.push_back(static_cast<std::uint8_t>(c)); captured.insert(captured.end(), {0, 0, 0}); } };
    wide("ac-srv-manager live smoke");
    const Datagram tail{7, 'm', 'a', 'g', 'i', 'o', 'n', 'e', 0, 8, 'P', 'r', 'a', 'c', 't', 'i', 'c', 'e', 1, 10, 0, 0, 0, 0, 0, 14, 12, 14,
                        '7', '_', 'h', 'e', 'a', 'v', 'y', '_', 'c', 'l', 'o', 'u', 'd', 's', 0, 0, 0, 0};
    captured.insert(captured.end(), tail.begin(), tail.end());
    const auto s = decode_as<SessionInfoPacket>(captured);
    CHECK(s.session_count == 3);
    CHECK(s.server_name == "ac-srv-manager live smoke");
    CHECK(s.track == "magione");
    CHECK(s.track_config == "");
    CHECK(s.name == "Practice");
    CHECK(s.type == 1);
    CHECK(s.time_minutes == 10);
    CHECK(s.ambient_temp == 14);
    CHECK(s.road_temp == 12);
    CHECK(s.weather_graphics == "7_heavy_clouds");
    CHECK(s.elapsed_ms == 0);
}
