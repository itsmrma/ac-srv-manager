#include <ac_srv/core/config/weather_grip.hpp>

#include "ini_text.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>

namespace ac_srv::core
{
    namespace
    {
        using detail::get_int;
        using detail::IniText;

        constexpr std::string_view kServer = "SERVER";
        constexpr std::string_view kDynamicTrack = "DYNAMIC_TRACK";
        constexpr std::string_view kWeatherPrefix = "WEATHER_";

        constexpr int kNoonMinutes = 13 * 60; // SUN_ANGLE 0
        constexpr int kMinMinutes = 8 * 60;
        constexpr int kMaxMinutes = 18 * 60;

        // Keys of a [WEATHER_n] section modelled by WeatherSlot.
        constexpr std::array kWeatherKeys{
            std::string_view{"GRAPHICS"},
            std::string_view{"BASE_TEMPERATURE_AMBIENT"},
            std::string_view{"BASE_TEMPERATURE_ROAD"},
            std::string_view{"VARIATION_AMBIENT"},
            std::string_view{"VARIATION_ROAD"},
            std::string_view{"WIND_BASE_SPEED_MIN"},
            std::string_view{"WIND_BASE_SPEED_MAX"},
            std::string_view{"WIND_BASE_DIRECTION"},
            std::string_view{"WIND_VARIATION_DIRECTION"},
        };

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                const auto upper = [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; };
                return upper(x) == upper(y);
            });
        }

        bool is_weather_key(std::string_view key)
        {
            return std::ranges::any_of(kWeatherKeys, [&](std::string_view known) { return iequals(known, key); });
        }

        std::string weather_section(std::size_t index)
        {
            return std::string{kWeatherPrefix} + std::to_string(index);
        }

        // Index of a "WEATHER_<n>" section name.
        std::optional<std::size_t> weather_index(std::string_view section)
        {
            if (section.size() <= kWeatherPrefix.size() || !iequals(section.substr(0, kWeatherPrefix.size()), kWeatherPrefix))
            {
                return std::nullopt;
            }
            const auto digits = section.substr(kWeatherPrefix.size());
            std::size_t index = 0;
            const auto [ptr, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), index);
            if (ec != std::errc{} || ptr != digits.data() + digits.size())
            {
                return std::nullopt;
            }
            return index;
        }

        // Position of the `_key=` that starts the next descriptor parameter at or after `from`.
        std::size_t next_parameter(std::string_view text, std::size_t from)
        {
            for (auto pos = text.find('_', from); pos != std::string_view::npos; pos = text.find('_', pos + 1))
            {
                auto end = pos + 1;
                while (end < text.size() && ((text[end] >= 'a' && text[end] <= 'z') || (text[end] >= 'A' && text[end] <= 'Z')))
                {
                    ++end;
                }
                if (end > pos + 1 && end < text.size() && text[end] == '=')
                {
                    return pos;
                }
            }
            return std::string_view::npos;
        }

        std::string text(int value)
        {
            return std::to_string(value);
        }

        int rounded_div(int numerator, int denominator)
        {
            return static_cast<int>(std::lround(static_cast<double>(numerator) / denominator));
        }
    }

    // ---- Sun Angle -------------------------------------------------------------------------

    int sun_angle_to_minutes(int sun_angle) noexcept
    {
        const auto angle = std::clamp(sun_angle, kMinSunAngle, kMaxSunAngle);
        return kNoonMinutes + rounded_div(angle * 60, 16);
    }

    int minutes_to_sun_angle(int minutes) noexcept
    {
        const auto clamped = std::clamp(minutes, kMinMinutes, kMaxMinutes);
        return rounded_div((clamped - kNoonMinutes) * 16, 60);
    }

    std::string format_sun_angle_clock(int sun_angle)
    {
        const auto minutes = sun_angle_to_minutes(sun_angle);
        std::array<char, 8> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%02d:%02d", minutes / 60, minutes % 60);
        return buffer.data();
    }

    // ---- Weather descriptors -----------------------------------------------------------------

    WeatherDescriptor WeatherDescriptor::parse(std::string_view graphics)
    {
        WeatherDescriptor descriptor;
        auto start = next_parameter(graphics, 0);
        descriptor.profile = std::string{graphics.substr(0, start)};
        while (start != std::string_view::npos)
        {
            const auto eq = graphics.find('=', start);
            const auto next = next_parameter(graphics, eq + 1);
            const auto value_end = next == std::string_view::npos ? graphics.size() : next;
            descriptor.parameters.emplace_back(std::string{graphics.substr(start + 1, eq - start - 1)},
                                               std::string{graphics.substr(eq + 1, value_end - eq - 1)});
            start = next;
        }
        return descriptor;
    }

    std::string WeatherDescriptor::render() const
    {
        auto result = profile;
        for (const auto& [key, value] : parameters)
        {
            result += '_';
            result += key;
            result += '=';
            result += value;
        }
        return result;
    }

    std::optional<std::string> WeatherDescriptor::parameter(std::string_view key) const
    {
        const auto it = std::ranges::find(parameters, key, &std::pair<std::string, std::string>::first);
        if (it == parameters.end())
        {
            return std::nullopt;
        }
        return it->second;
    }

    void WeatherDescriptor::set_parameter(std::string_view key, std::string_view value)
    {
        const auto it = std::ranges::find(parameters, key, &std::pair<std::string, std::string>::first);
        if (it == parameters.end())
        {
            parameters.emplace_back(std::string{key}, std::string{value});
            return;
        }
        it->second = std::string{value};
    }

    void WeatherDescriptor::erase_parameter(std::string_view key)
    {
        std::erase_if(parameters, [&](const auto& entry) { return entry.first == key; });
    }

    // ---- Settings --------------------------------------------------------------------------

    WeatherGrip read_weather_grip(std::string_view server_cfg)
    {
        const IniText ini{server_cfg};
        WeatherGrip settings;

        settings.sun_angle = get_int(ini, kServer, "SUN_ANGLE", settings.sun_angle);
        settings.time_of_day_mult = get_int(ini, kServer, "TIME_OF_DAY_MULT", settings.time_of_day_mult);

        auto& track = settings.dynamic_track;
        track.enabled = ini.has_section(kDynamicTrack);
        if (track.enabled)
        {
            track.session_start = get_int(ini, kDynamicTrack, "SESSION_START", track.session_start);
            track.randomness = get_int(ini, kDynamicTrack, "RANDOMNESS", track.randomness);
            track.session_transfer = get_int(ini, kDynamicTrack, "SESSION_TRANSFER", track.session_transfer);
            track.lap_gain = get_int(ini, kDynamicTrack, "LAP_GAIN", track.lap_gain);
        }

        for (std::size_t index = 0;; ++index)
        {
            const auto section = weather_section(index);
            if (!ini.has_section(section))
            {
                break;
            }
            WeatherSlot slot;
            slot.graphics = WeatherDescriptor::parse(ini.get(section, "GRAPHICS").value_or(slot.graphics.render()));
            slot.ambient_temperature = get_int(ini, section, "BASE_TEMPERATURE_AMBIENT", slot.ambient_temperature);
            slot.road_temperature = get_int(ini, section, "BASE_TEMPERATURE_ROAD", slot.road_temperature);
            slot.ambient_variation = get_int(ini, section, "VARIATION_AMBIENT", slot.ambient_variation);
            slot.road_variation = get_int(ini, section, "VARIATION_ROAD", slot.road_variation);
            slot.wind_speed_min = get_int(ini, section, "WIND_BASE_SPEED_MIN", 0);
            slot.wind_speed_max = get_int(ini, section, "WIND_BASE_SPEED_MAX", 0);
            slot.wind_direction = get_int(ini, section, "WIND_BASE_DIRECTION", 0);
            slot.wind_direction_variation = get_int(ini, section, "WIND_VARIATION_DIRECTION", 0);
            for (auto& entry : ini.entries(section))
            {
                if (!is_weather_key(entry.first))
                {
                    slot.other_keys.push_back(std::move(entry));
                }
            }
            settings.weather.push_back(std::move(slot));
        }
        return settings;
    }

    std::string write_weather_grip(std::string_view server_cfg, const WeatherGrip& settings)
    {
        IniText ini{server_cfg};

        ini.set(kServer, "SUN_ANGLE", text(settings.sun_angle));
        ini.set_unless_default(kServer, "TIME_OF_DAY_MULT", text(settings.time_of_day_mult), "1");

        const auto& track = settings.dynamic_track;
        if (track.enabled)
        {
            ini.set(kDynamicTrack, "SESSION_START", text(track.session_start));
            ini.set(kDynamicTrack, "RANDOMNESS", text(track.randomness));
            ini.set(kDynamicTrack, "SESSION_TRANSFER", text(track.session_transfer));
            ini.set(kDynamicTrack, "LAP_GAIN", text(track.lap_gain));
        }
        else
        {
            ini.remove_section(kDynamicTrack);
        }

        for (std::size_t index = 0; index < settings.weather.size(); ++index)
        {
            const auto& slot = settings.weather[index];
            const auto section = weather_section(index);

            // Keys of the slot that previously held this number and are no longer wanted.
            for (const auto& [key, value] : ini.entries(section))
            {
                const bool kept = is_weather_key(key) ||
                                  std::ranges::any_of(slot.other_keys, [&](const auto& other) { return iequals(other.first, key); });
                if (!kept)
                {
                    ini.erase(section, key);
                }
            }

            ini.set(section, "GRAPHICS", slot.graphics.render());
            ini.set(section, "BASE_TEMPERATURE_AMBIENT", text(slot.ambient_temperature));
            ini.set(section, "BASE_TEMPERATURE_ROAD", text(slot.road_temperature));
            ini.set(section, "VARIATION_AMBIENT", text(slot.ambient_variation));
            ini.set(section, "VARIATION_ROAD", text(slot.road_variation));
            ini.set_unless_default(section, "WIND_BASE_SPEED_MIN", text(slot.wind_speed_min), "0");
            ini.set_unless_default(section, "WIND_BASE_SPEED_MAX", text(slot.wind_speed_max), "0");
            ini.set_unless_default(section, "WIND_BASE_DIRECTION", text(slot.wind_direction), "0");
            ini.set_unless_default(section, "WIND_VARIATION_DIRECTION", text(slot.wind_direction_variation), "0");
            for (const auto& [key, value] : slot.other_keys)
            {
                ini.set(section, key, value);
            }
        }

        for (const auto& name : ini.section_names())
        {
            if (const auto index = weather_index(name); index && *index >= settings.weather.size())
            {
                ini.remove_section(name);
            }
        }

        return ini.str();
    }
}
