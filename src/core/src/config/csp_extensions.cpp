#include <ac_srv/core/config/csp_extensions.hpp>

#include <ac_srv/core/config/ini_document.hpp>

#include "ini_text.hpp"

#include <algorithm>
#include <array>

#include <charconv>
#include <optional>
#include <stdexcept>
#include <vector>

namespace ac_srv::core
{
    namespace
    {
        constexpr std::string_view kServer = "SERVER";
        constexpr std::string_view kTrackKey = "TRACK";
        constexpr std::string_view kCspPrefix = "csp/";
        constexpr std::string_view kParent = "/../";
        constexpr std::string_view kOptionDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-";

        std::optional<std::uint64_t> decode_options(std::string_view text)
        {
            if (text.empty() || text.size() > 10)
            {
                return std::nullopt;
            }
            std::uint64_t bits = 0;
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                const auto digit = kOptionDigits.find(text[i]);
                if (digit == std::string_view::npos)
                {
                    return std::nullopt;
                }
                bits |= static_cast<std::uint64_t>(digit) << (6 * i);
            }
            return bits;
        }

        std::string encode_options(std::uint64_t bits)
        {
            std::string text;
            do
            {
                text += kOptionDigits[bits & 63];
                bits >>= 6;
            } while (bits != 0);
            return text;
        }

        // ---- structured rules ----------------------------------------------------------

        using Group = CspRuleGroup;
        using Kind = CspRuleKind;

        constexpr std::string_view kExtraRules = "EXTRA_RULES";
        constexpr std::string_view kPitsSpeedLimiter = "PITS_SPEED_LIMITER";
        constexpr std::string_view kChat = "CHAT";

        constexpr std::array kSpeedingPenaltyChoices{
            CspRuleChoice{"", "Csp_SpeedingPenalty_Default"},
            CspRuleChoice{"DRIVE_THROUGH", "Csp_SpeedingPenalty_DriveThrough"},
            CspRuleChoice{"TELEPORT_TO_PITS", "Csp_SpeedingPenalty_TeleportToPits"},
        };

        constexpr CspRule toggle(std::string_view section, std::string_view key, Group group, std::string_view label,
                                 std::string_view description)
        {
            return {section, key, group, Kind::Toggle, "0", 0, 1, {}, label, description};
        }

        // Keys and meanings from the CSP "Server extra options" documentation.
        constexpr std::array kRules{
            toggle(kExtraRules, "ALLOW_WRONG_WAY", Group::Racing, "Csp_AllowWrongWay", "Csp_AllowWrongWay_Description"),
            toggle(kExtraRules, "NO_BACK_TO_PITS", Group::Racing, "Csp_NoBackToPits", "Csp_NoBackToPits_Description"),
            toggle(kExtraRules, "ENFORCE_BACK_TO_PITS_PENALTY", Group::Racing, "Csp_BackToPitsPenalty",
                   "Csp_BackToPitsPenalty_Description"),
            toggle(kExtraRules, "INVALIDATE_LAP_TIME_IN_PITS", Group::Racing, "Csp_InvalidateLapInPits",
                   "Csp_InvalidateLapInPits_Description"),
            toggle(kPitsSpeedLimiter, "DISABLE_FORCED", Group::PitLane, "Csp_DisableForcedLimiter",
                   "Csp_DisableForcedLimiter_Description"),
            CspRule{kPitsSpeedLimiter, "SPEED_KMH", Group::PitLane, Kind::Integer, "80", 5, 400, {}, "Csp_PitSpeed",
                    "Csp_PitSpeed_Description"},
            CspRule{kPitsSpeedLimiter, "SPEEDING_PENALTY", Group::PitLane, Kind::Choice, "", 0, 0, kSpeedingPenaltyChoices,
                    "Csp_SpeedingPenalty", "Csp_SpeedingPenalty_Description"},
            toggle(kPitsSpeedLimiter, "KEEP_COLLISIONS", Group::PitLane, "Csp_PitCollisions", "Csp_PitCollisions_Description"),
            toggle(kExtraRules, "DISABLE_RAIN_PHYSICS", Group::Weather, "Csp_DisableRainPhysics",
                   "Csp_DisableRainPhysics_Description"),
            toggle(kChat, "SERVER_MESSAGES_ONLY", Group::ChatAndVisuals, "Csp_ServerMessagesOnly",
                   "Csp_ServerMessagesOnly_Description"),
            toggle(kExtraRules, "HIDE_MAP", Group::ChatAndVisuals, "Csp_HideMap", "Csp_HideMap_Description"),
        };

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
                return lower(x) == lower(y);
            });
        }

        // "1 ; comment" -> "1".
        std::string_view without_comment(std::string_view value)
        {
            value = value.substr(0, value.find(';'));
            const auto last = value.find_last_not_of(" \t");
            return last == std::string_view::npos ? std::string_view{} : value.substr(0, last + 1);
        }

        // A zlib stream (RFC 1950) holding `data` in stored (uncompressed) deflate blocks: valid
        // input for any inflater, without a compression library.
        std::string zlib_stored(std::string_view data)
        {
            std::string out{"\x78\x01"};
            std::size_t offset = 0;
            do
            {
                const auto size = std::min<std::size_t>(data.size() - offset, 0xFFFF);
                const bool last = offset + size == data.size();
                out += static_cast<char>(last ? 1 : 0);
                const auto len = static_cast<std::uint16_t>(size);
                const auto nlen = static_cast<std::uint16_t>(~len);
                out += static_cast<char>(len & 0xFF);
                out += static_cast<char>(len >> 8);
                out += static_cast<char>(nlen & 0xFF);
                out += static_cast<char>(nlen >> 8);
                out.append(data.substr(offset, size));
                offset += size;
            } while (offset < data.size());

            std::uint32_t a = 1;
            std::uint32_t b = 0;
            for (const auto c : data)
            {
                a = (a + static_cast<unsigned char>(c)) % 65521;
                b = (b + a) % 65521;
            }
            const auto adler = (b << 16) | a;
            for (int shift = 24; shift >= 0; shift -= 8)
            {
                out += static_cast<char>((adler >> shift) & 0xFF);
            }
            return out;
        }

        std::string base64_unpadded(std::string_view data)
        {
            constexpr std::string_view kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            std::string out;
            std::uint32_t buffer = 0;
            int bits = 0;
            for (const auto c : data)
            {
                buffer = (buffer << 8) | static_cast<unsigned char>(c);
                bits += 8;
                while (bits >= 6)
                {
                    bits -= 6;
                    out += kAlphabet[(buffer >> bits) & 63];
                }
            }
            if (bits > 0)
            {
                out += kAlphabet[(buffer << (6 - bits)) & 63];
            }
            return out;
        }

        std::vector<std::string_view> split_parents(std::string_view value)
        {
            std::vector<std::string_view> parts;
            while (true)
            {
                const auto marker = value.find(kParent);
                parts.push_back(value.substr(0, marker));
                if (marker == std::string_view::npos)
                {
                    return parts;
                }
                value.remove_prefix(marker + kParent.size());
            }
        }
    }

    CspTrack CspTrack::parse(std::string_view track_value)
    {
        if (!track_value.starts_with(kCspPrefix) || track_value.find(kParent) == std::string_view::npos)
        {
            return {std::string{track_value}, {}};
        }

        // Whatever the prefix holds, the Track id follows the last "/../".
        CspTrack result{std::string{track_value.substr(track_value.rfind(kParent) + kParent.size())}, {}};
        const auto parts = split_parents(track_value.substr(kCspPrefix.size()));
        if (parts.size() > 3)
        {
            return result;
        }
        std::uint32_t version = 0;
        const auto version_text = parts.front();
        const auto [end, error] = std::from_chars(version_text.data(), version_text.data() + version_text.size(), version);
        if (error != std::errc{} || end != version_text.data() + version_text.size())
        {
            return result;
        }
        std::uint64_t options = 0;
        if (parts.size() == 3)
        {
            const auto decoded = decode_options(parts[1]);
            if (!decoded)
            {
                return result;
            }
            options = *decoded;
        }
        result.requirement = {version, options};
        return result;
    }

    std::string CspTrack::render() const
    {
        if (!requirement.required())
        {
            return track;
        }
        std::string value{kCspPrefix};
        value += std::to_string(requirement.min_version);
        value += kParent;
        if (requirement.options != 0)
        {
            value += encode_options(requirement.options);
            value += kParent;
        }
        return value + track;
    }

    CspRequirement read_csp_requirement(std::string_view server_cfg)
    {
        const auto ini = IniDocument::parse(server_cfg);
        return CspTrack::parse(ini.get(kServer, kTrackKey).value_or("")).requirement;
    }

    std::string write_csp_requirement(std::string_view server_cfg, const CspRequirement& requirement)
    {
        auto ini = IniDocument::parse(server_cfg);
        auto track = CspTrack::parse(ini.get(kServer, kTrackKey).value_or(""));
        if (track.requirement == requirement)
        {
            return std::string{server_cfg};
        }
        track.requirement = requirement;
        ini.set(kServer, kTrackKey, track.render());
        return ini.render();
    }

    std::span<const CspRule> csp_rules() noexcept
    {
        return kRules;
    }

    const CspRule* find_csp_rule(std::string_view section, std::string_view key) noexcept
    {
        const auto it = std::ranges::find_if(kRules, [&](const CspRule& rule) {
            return iequals(rule.section, section) && iequals(rule.key, key);
        });
        return it == kRules.end() ? nullptr : &*it;
    }

    bool is_valid_csp_value(const CspRule& rule, std::string_view value)
    {
        switch (rule.kind)
        {
        case CspRuleKind::Toggle:
            return value == "0" || value == "1";
        case CspRuleKind::Choice:
            return std::ranges::any_of(rule.choices, [&](const CspRuleChoice& choice) { return choice.value == value; });
        case CspRuleKind::Integer:
        default:
        {
            std::int64_t number = 0;
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
            return !value.empty() && error == std::errc{} && end == value.data() + value.size() && number >= rule.min &&
                   number <= rule.max;
        }
        }
    }

    std::string csp_rule_value(std::string_view csp_extra_options, const CspRule& rule)
    {
        const auto value = detail::IniText{csp_extra_options}.get(rule.section, rule.key);
        if (!value)
        {
            return std::string{rule.default_value};
        }
        const auto clean = without_comment(*value);
        return is_valid_csp_value(rule, clean) ? std::string{clean} : std::string{rule.default_value};
    }

    std::string set_csp_rule(std::string_view csp_extra_options, const CspRule& rule, std::string_view value)
    {
        if (!is_valid_csp_value(rule, value))
        {
            throw std::invalid_argument{"Invalid value for " + std::string{rule.section} + "/" + std::string{rule.key} + ": " +
                                        std::string{value}};
        }
        detail::IniText ini{csp_extra_options};
        if (rule.kind == CspRuleKind::Choice && value.empty())
        {
            ini.erase(rule.section, rule.key);
        }
        else
        {
            ini.set_unless_default(rule.section, rule.key, value, rule.default_value);
        }
        return ini.str();
    }

    std::string welcome_message_with_csp_options(std::string_view welcome_message, std::string_view csp_extra_options)
    {
        std::string message{welcome_message};
        if (csp_extra_options.find_first_not_of(" \t\r\n") == std::string_view::npos)
        {
            return message;
        }
        message.append(32, '\t');
        message += "$CSP0:";
        message += base64_unpadded(zlib_stored(csp_extra_options));
        return message;
    }
}
