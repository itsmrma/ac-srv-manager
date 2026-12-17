#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ac_srv::core
{
    // Weather & Grip: [DYNAMIC_TRACK], the [SERVER] SUN_ANGLE / TIME_OF_DAY_MULT keys and the
    // numbered [WEATHER_n] Weather Slots of server_cfg.ini.
    //
    // read_weather_grip() and write_weather_grip() work on the rendered server_cfg.ini text:
    // writing changes only these keys and sections, in place, so comments and every other key
    // survive.

    // ---- Sun Angle -------------------------------------------------------------------------

    // SUN_ANGLE covers the time of day acServer.exe supports, 08:00 (-80) to 18:00 (80):
    // 16 degrees per hour, 0 at 13:00.
    inline constexpr int kMinSunAngle = -80;
    inline constexpr int kMaxSunAngle = 80;

    // Minutes after midnight shown for a SUN_ANGLE (clamped to the supported range).
    [[nodiscard]] int sun_angle_to_minutes(int sun_angle) noexcept;
    // SUN_ANGLE for a time of day in minutes after midnight (clamped to 08:00-18:00).
    [[nodiscard]] int minutes_to_sun_angle(int minutes) noexcept;
    // "HH:MM" clock readout of a SUN_ANGLE, e.g. 48 -> "16:00".
    [[nodiscard]] std::string format_sun_angle_clock(int sun_angle);

    // ---- Weather descriptors -----------------------------------------------------------------

    // The GRAPHICS value of a Weather Slot: a Weather Profile id, optionally followed by the
    // CSP/Sol/Pure dynamic weather parameters Content Manager appends as `_key=value` pairs,
    // e.g. "sol_05_broken_clouds_type=17_time=0_mult=10_start=1666800000".
    // Parameters keep their order, so unknown ones survive a round trip.
    struct WeatherDescriptor
    {
        std::string profile; // Weather Profile id (folder under content/weather/)
        std::vector<std::pair<std::string, std::string>> parameters;

        [[nodiscard]] static WeatherDescriptor parse(std::string_view graphics);
        [[nodiscard]] std::string render() const;

        // True when the descriptor carries CSP/Sol/Pure dynamic weather parameters.
        [[nodiscard]] bool is_extended() const noexcept { return !parameters.empty(); }

        [[nodiscard]] std::optional<std::string> parameter(std::string_view key) const;
        // Replaces the parameter's value, or appends it.
        void set_parameter(std::string_view key, std::string_view value);
        void erase_parameter(std::string_view key);

        friend bool operator==(const WeatherDescriptor&, const WeatherDescriptor&) = default;
    };

    // Parameter keys of the CSP extended weather descriptor written by Content Manager.
    inline constexpr std::string_view kWeatherTypeParameter = "type";       // CSP weather type id
    inline constexpr std::string_view kWeatherTimeParameter = "time";       // time of day, seconds after midnight
    inline constexpr std::string_view kWeatherMultParameter = "mult";       // time progression multiplier
    inline constexpr std::string_view kWeatherStartParameter = "start";     // start date, Unix time

    // ---- Settings --------------------------------------------------------------------------

    struct DynamicTrack
    {
        bool enabled = false;      // [DYNAMIC_TRACK] present
        int session_start = 89;    // SESSION_START, % grip at the start of the first session
        int randomness = 3;        // RANDOMNESS, % random variation of the start grip
        int session_transfer = 80; // SESSION_TRANSFER, % of gained grip kept into the next session
        int lap_gain = 50;         // LAP_GAIN, laps needed to gain 1% grip

        friend bool operator==(const DynamicTrack&, const DynamicTrack&) = default;
    };

    struct WeatherSlot
    {
        WeatherDescriptor graphics{"3_clear", {}};
        int ambient_temperature = 18; // BASE_TEMPERATURE_AMBIENT, degrees C
        int road_temperature = 6;     // BASE_TEMPERATURE_ROAD, degrees C above ambient
        int ambient_variation = 1;    // VARIATION_AMBIENT
        int road_variation = 1;       // VARIATION_ROAD
        int wind_speed_min = 0;       // WIND_BASE_SPEED_MIN, km/h
        int wind_speed_max = 0;       // WIND_BASE_SPEED_MAX, km/h
        int wind_direction = 0;       // WIND_BASE_DIRECTION, degrees
        int wind_direction_variation = 0; // WIND_VARIATION_DIRECTION, degrees
        // Keys of the [WEATHER_n] section the application does not model, in file order.
        std::vector<std::pair<std::string, std::string>> other_keys;

        friend bool operator==(const WeatherSlot&, const WeatherSlot&) = default;
    };

    struct WeatherGrip
    {
        int sun_angle = 48;       // [SERVER] SUN_ANGLE
        int time_of_day_mult = 1; // [SERVER] TIME_OF_DAY_MULT
        DynamicTrack dynamic_track;
        std::vector<WeatherSlot> weather; // [WEATHER_0], [WEATHER_1], ...

        friend bool operator==(const WeatherGrip&, const WeatherGrip&) = default;
    };

    [[nodiscard]] WeatherGrip read_weather_grip(std::string_view server_cfg);

    // server_cfg.ini with the Weather & Grip settings applied. A disabled Dynamic Track removes
    // [DYNAMIC_TRACK]; Weather Slots are renumbered from [WEATHER_0] and surplus slots removed.
    [[nodiscard]] std::string write_weather_grip(std::string_view server_cfg, const WeatherGrip& settings);
}
