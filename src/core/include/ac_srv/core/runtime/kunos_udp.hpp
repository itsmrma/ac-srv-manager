#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace ac_srv::core
{
    // Codec of the Kunos binary UDP plugin protocol spoken between acServer.exe and a plugin
    // (ADR 0003). All integers are little-endian; strings are a length byte followed by the
    // bytes, or by UTF-32 code units for "wide" strings (the length counts characters).

    using Datagram = std::vector<std::uint8_t>;

    // Packet ids acServer sends to the plugin.
    namespace acsp
    {
        inline constexpr std::uint8_t kNewSession = 50;
        inline constexpr std::uint8_t kNewConnection = 51;
        inline constexpr std::uint8_t kConnectionClosed = 52;
        inline constexpr std::uint8_t kCarUpdate = 53;
        inline constexpr std::uint8_t kCarInfo = 54;
        inline constexpr std::uint8_t kEndSession = 55;
        inline constexpr std::uint8_t kVersion = 56;
        inline constexpr std::uint8_t kChat = 57;
        inline constexpr std::uint8_t kClientLoaded = 58;
        inline constexpr std::uint8_t kSessionInfo = 59;
        inline constexpr std::uint8_t kError = 60;
        inline constexpr std::uint8_t kLapCompleted = 73;
        inline constexpr std::uint8_t kClientEvent = 130;
        // Packet ids a plugin sends to acServer.
        inline constexpr std::uint8_t kRealtimePosInterval = 200;
        inline constexpr std::uint8_t kGetCarInfo = 201;
        inline constexpr std::uint8_t kSendChat = 202;
        inline constexpr std::uint8_t kBroadcastChat = 203;
        inline constexpr std::uint8_t kGetSessionInfo = 204;
        inline constexpr std::uint8_t kKickUser = 206;
        inline constexpr std::uint8_t kNextSession = 207;
        inline constexpr std::uint8_t kRestartSession = 208;
        inline constexpr std::uint8_t kAdminCommand = 209;
    }

    struct SessionInfoPacket
    {
        bool is_new = false; // ACSP_NEW_SESSION (a session started) rather than ACSP_SESSION_INFO (a reply)
        std::uint8_t protocol_version = 0;
        std::uint8_t session_index = 0;
        std::uint8_t current_session_index = 0;
        std::uint8_t session_count = 0;
        std::string server_name;
        std::string track;
        std::string track_config;
        std::string name;
        std::uint8_t type = 0; // 1 Practice, 2 Qualify, 3 Race
        std::uint16_t time_minutes = 0;
        std::uint16_t laps = 0;
        std::uint16_t wait_time = 0;
        std::uint8_t ambient_temp = 0;
        std::uint8_t road_temp = 0;
        std::string weather_graphics;
        std::int32_t elapsed_ms = 0;
    };

    struct ConnectionPacket
    {
        bool closed = false; // ACSP_CONNECTION_CLOSED rather than ACSP_NEW_CONNECTION
        std::string driver_name;
        std::string driver_guid;
        std::uint8_t car_id = 0;
        std::string car_model;
        std::string car_skin;
    };

    struct CarInfoPacket
    {
        std::uint8_t car_id = 0;
        bool connected = false;
        std::string car_model;
        std::string car_skin;
        std::string driver_name;
        std::string driver_team;
        std::string driver_guid;
    };

    struct CarUpdatePacket
    {
        std::uint8_t car_id = 0;
        float position[3]{};
        float velocity[3]{};
        std::uint8_t gear = 0;
        std::uint16_t engine_rpm = 0;
        float normalized_spline_position = 0;
    };

    struct LapCompletedPacket
    {
        struct LeaderboardEntry
        {
            std::uint8_t car_id = 0;
            std::uint32_t time_ms = 0;
            std::uint16_t laps = 0;
            bool has_completed = false;
        };
        std::uint8_t car_id = 0;
        std::uint32_t lap_time_ms = 0;
        std::uint8_t cuts = 0;
        std::vector<LeaderboardEntry> leaderboard;
        float grip_level = 0;
    };

    struct ChatPacket
    {
        std::uint8_t car_id = 0;
        std::string message;
    };

    struct ClientLoadedPacket
    {
        std::uint8_t car_id = 0;
    };

    struct EndSessionPacket
    {
        std::string results_file;
    };

    struct VersionPacket
    {
        std::uint8_t version = 0;
    };

    struct ErrorPacket
    {
        std::string message;
    };

    struct ClientEventPacket
    {
        static constexpr std::uint8_t kCollisionWithCar = 10;
        static constexpr std::uint8_t kCollisionWithEnvironment = 11;
        std::uint8_t event_type = 0;
        std::uint8_t car_id = 0;
        std::optional<std::uint8_t> other_car_id; // collisions with a car
        float speed = 0;
        float world_position[3]{};
        float relative_position[3]{};
    };

    using ServerPacket = std::variant<SessionInfoPacket, ConnectionPacket, CarInfoPacket, CarUpdatePacket,
                                      LapCompletedPacket, ChatPacket, ClientLoadedPacket, EndSessionPacket,
                                      VersionPacket, ErrorPacket, ClientEventPacket>;

    // Decodes a datagram acServer sent. nullopt for a packet id this codec does not know and for a
    // truncated packet; callers still forward such datagrams untouched.
    [[nodiscard]] std::optional<ServerPacket> decode_server_packet(std::span<const std::uint8_t> datagram);

    // Admin commands, as acServer expects them. Chat and admin strings are limited to 255 characters.
    [[nodiscard]] Datagram encode_broadcast_chat(std::string_view utf8_message);
    [[nodiscard]] Datagram encode_send_chat(std::uint8_t car_id, std::string_view utf8_message);
    [[nodiscard]] Datagram encode_kick_user(std::uint8_t car_id);
    [[nodiscard]] Datagram encode_next_session();
    [[nodiscard]] Datagram encode_restart_session();
    [[nodiscard]] Datagram encode_get_car_info(std::uint8_t car_id);
    [[nodiscard]] Datagram encode_get_session_info(std::int16_t session_index = -1);
    [[nodiscard]] Datagram encode_admin_command(std::string_view utf8_command);
    [[nodiscard]] Datagram encode_realtime_position_interval(std::uint16_t milliseconds);
}
