#include <ac_srv/core/runtime/kunos_udp.hpp>

#include <cstring>

namespace ac_srv::core
{
    namespace
    {
        // Reads little-endian values; any read past the end marks the reader failed.
        class Reader
        {
        public:
            explicit Reader(std::span<const std::uint8_t> bytes) : m_bytes{bytes} {}

            [[nodiscard]] bool ok() const noexcept { return !m_failed; }

            std::uint8_t u8()
            {
                std::uint8_t value = 0;
                raw(&value, 1);
                return value;
            }
            std::uint16_t u16() { return integer<std::uint16_t>(); }
            std::int16_t i16() { return static_cast<std::int16_t>(u16()); }
            std::uint32_t u32() { return integer<std::uint32_t>(); }
            std::int32_t i32() { return static_cast<std::int32_t>(u32()); }
            float f32()
            {
                const auto bits = u32();
                float value;
                std::memcpy(&value, &bits, sizeof value);
                return value;
            }
            void vec3(float (&out)[3])
            {
                for (auto& component : out)
                {
                    component = f32();
                }
            }

            // Length byte + bytes (UTF-8 in practice).
            std::string string()
            {
                const auto length = u8();
                std::string text(length, '\0');
                raw(text.data(), length);
                return text;
            }

            // Length byte (characters) + UTF-32LE code units, returned as UTF-8.
            std::string wide_string()
            {
                const auto length = u8();
                std::string text;
                for (int i = 0; i < length && ok(); ++i)
                {
                    append_utf8(text, u32());
                }
                return text;
            }

        private:
            template <typename T>
            T integer()
            {
                std::uint8_t bytes[sizeof(T)]{};
                raw(bytes, sizeof(T));
                T value = 0;
                for (std::size_t i = 0; i < sizeof(T); ++i)
                {
                    value |= static_cast<T>(static_cast<T>(bytes[i]) << (8 * i));
                }
                return value;
            }

            void raw(void* out, std::size_t count)
            {
                if (m_failed || m_bytes.size() - m_offset < count)
                {
                    m_failed = true;
                    std::memset(out, 0, count);
                    return;
                }
                std::memcpy(out, m_bytes.data() + m_offset, count);
                m_offset += count;
            }

            static void append_utf8(std::string& text, std::uint32_t cp)
            {
                if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
                {
                    cp = 0xFFFD;
                }
                if (cp < 0x80)
                {
                    text += static_cast<char>(cp);
                }
                else if (cp < 0x800)
                {
                    text += static_cast<char>(0xC0 | (cp >> 6));
                    text += static_cast<char>(0x80 | (cp & 0x3F));
                }
                else if (cp < 0x10000)
                {
                    text += static_cast<char>(0xE0 | (cp >> 12));
                    text += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                    text += static_cast<char>(0x80 | (cp & 0x3F));
                }
                else
                {
                    text += static_cast<char>(0xF0 | (cp >> 18));
                    text += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                    text += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                    text += static_cast<char>(0x80 | (cp & 0x3F));
                }
            }

            std::span<const std::uint8_t> m_bytes;
            std::size_t m_offset = 0;
            bool m_failed = false;
        };

        void put_u32(Datagram& out, std::uint32_t value)
        {
            for (int i = 0; i < 4; ++i)
            {
                out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
            }
        }

        // UTF-8 to code points, at most 255 of them.
        std::vector<std::uint32_t> code_points(std::string_view text)
        {
            std::vector<std::uint32_t> result;
            for (std::size_t i = 0; i < text.size() && result.size() < 255;)
            {
                const auto lead = static_cast<std::uint8_t>(text[i]);
                std::uint32_t cp = 0xFFFD;
                std::size_t length = 1;
                if (lead < 0x80)
                {
                    cp = lead;
                }
                else if (lead >= 0xC0)
                {
                    length = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
                    cp = lead & (0xFF >> (length + 1));
                    for (std::size_t k = 1; k < length; ++k)
                    {
                        if (i + k >= text.size() || (static_cast<std::uint8_t>(text[i + k]) & 0xC0) != 0x80)
                        {
                            cp = 0xFFFD;
                            length = k;
                            break;
                        }
                        cp = (cp << 6) | (static_cast<std::uint8_t>(text[i + k]) & 0x3F);
                    }
                }
                result.push_back(cp);
                i += length;
            }
            return result;
        }

        void put_wide_string(Datagram& out, std::string_view text)
        {
            const auto points = code_points(text);
            out.push_back(static_cast<std::uint8_t>(points.size()));
            for (const auto cp : points)
            {
                put_u32(out, cp);
            }
        }

        SessionInfoPacket decode_session(Reader& r, bool is_new)
        {
            SessionInfoPacket p;
            p.is_new = is_new;
            p.protocol_version = r.u8();
            p.session_index = r.i16();
            p.current_session_index = r.i16();
            p.session_count = r.i16();
            p.server_name = r.wide_string();
            p.track = r.string();
            p.track_config = r.string();
            p.name = r.string();
            p.type = r.u8();
            p.time_minutes = r.u16();
            p.laps = r.u16();
            p.wait_time = r.u16();
            p.ambient_temp = r.u8();
            p.road_temp = r.u8();
            p.weather_graphics = r.string();
            p.elapsed_ms = r.i32();
            return p;
        }
    }

    std::optional<ServerPacket> decode_server_packet(std::span<const std::uint8_t> datagram)
    {
        if (datagram.empty())
        {
            return std::nullopt;
        }
        Reader r{datagram.subspan(1)};
        std::optional<ServerPacket> packet;
        switch (datagram[0])
        {
        case acsp::kNewSession:
        case acsp::kSessionInfo:
            packet = decode_session(r, datagram[0] == acsp::kNewSession);
            break;
        case acsp::kNewConnection:
        case acsp::kConnectionClosed:
        {
            ConnectionPacket p;
            p.closed = datagram[0] == acsp::kConnectionClosed;
            p.driver_name = r.wide_string();
            p.driver_guid = r.wide_string();
            p.car_id = r.u8();
            p.car_model = r.string();
            p.car_skin = r.string();
            packet = std::move(p);
            break;
        }
        case acsp::kCarInfo:
        {
            CarInfoPacket p;
            p.car_id = r.u8();
            p.connected = r.u8() != 0;
            p.car_model = r.wide_string();
            p.car_skin = r.wide_string();
            p.driver_name = r.wide_string();
            p.driver_team = r.wide_string();
            p.driver_guid = r.wide_string();
            packet = std::move(p);
            break;
        }
        case acsp::kCarUpdate:
        {
            CarUpdatePacket p;
            p.car_id = r.u8();
            r.vec3(p.position);
            r.vec3(p.velocity);
            p.gear = r.u8();
            p.engine_rpm = r.u16();
            p.normalized_spline_position = r.f32();
            packet = p;
            break;
        }
        case acsp::kLapCompleted:
        {
            LapCompletedPacket p;
            p.car_id = r.u8();
            p.lap_time_ms = r.u32();
            p.cuts = r.u8();
            const auto count = r.u8();
            for (int i = 0; i < count && r.ok(); ++i)
            {
                LapCompletedPacket::LeaderboardEntry entry;
                entry.car_id = r.u8();
                entry.time_ms = r.u32();
                entry.laps = r.u16();
                entry.has_completed = r.u8() != 0;
                p.leaderboard.push_back(entry);
            }
            p.grip_level = r.f32();
            packet = std::move(p);
            break;
        }
        case acsp::kChat:
        {
            ChatPacket p;
            p.car_id = r.u8();
            p.message = r.wide_string();
            packet = std::move(p);
            break;
        }
        case acsp::kClientLoaded:
            packet = ClientLoadedPacket{r.u8()};
            break;
        case acsp::kEndSession:
            packet = EndSessionPacket{r.wide_string()};
            break;
        case acsp::kVersion:
            packet = VersionPacket{r.u8()};
            break;
        case acsp::kError:
            packet = ErrorPacket{r.wide_string()};
            break;
        case acsp::kClientEvent:
        {
            ClientEventPacket p;
            p.event_type = r.u8();
            p.car_id = r.u8();
            if (p.event_type == ClientEventPacket::kCollisionWithCar)
            {
                p.other_car_id = r.u8();
            }
            p.speed = r.f32();
            r.vec3(p.world_position);
            r.vec3(p.relative_position);
            packet = p;
            break;
        }
        default:
            return std::nullopt;
        }
        if (!r.ok())
        {
            return std::nullopt;
        }
        return packet;
    }

    Datagram encode_broadcast_chat(std::string_view message)
    {
        Datagram out{acsp::kBroadcastChat};
        put_wide_string(out, message);
        return out;
    }

    Datagram encode_send_chat(std::uint8_t car_id, std::string_view message)
    {
        Datagram out{acsp::kSendChat, car_id};
        put_wide_string(out, message);
        return out;
    }

    Datagram encode_kick_user(std::uint8_t car_id) { return {acsp::kKickUser, car_id}; }
    Datagram encode_next_session() { return {acsp::kNextSession}; }
    Datagram encode_restart_session() { return {acsp::kRestartSession}; }
    Datagram encode_get_car_info(std::uint8_t car_id) { return {acsp::kGetCarInfo, car_id}; }

    Datagram encode_get_session_info(std::int16_t session_index)
    {
        const auto raw = static_cast<std::uint16_t>(session_index);
        return {acsp::kGetSessionInfo, static_cast<std::uint8_t>(raw & 0xFF), static_cast<std::uint8_t>(raw >> 8)};
    }

    Datagram encode_admin_command(std::string_view command)
    {
        Datagram out{acsp::kAdminCommand};
        put_wide_string(out, command);
        return out;
    }

    Datagram encode_realtime_position_interval(std::uint16_t milliseconds)
    {
        return {acsp::kRealtimePosInterval, static_cast<std::uint8_t>(milliseconds & 0xFF),
                static_cast<std::uint8_t>(milliseconds >> 8)};
    }
}
