#include <ac_srv/core/config/csp_extensions.hpp>

#include <ac_srv/core/config/ini_document.hpp>

#include <charconv>
#include <optional>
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
}
