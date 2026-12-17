// Weather & Grip codec: Sun Angle clock mapping, [DYNAMIC_TRACK], TIME_OF_DAY_MULT and the
// [WEATHER_n] Weather Slots with vanilla and CSP/Sol/Pure GRAPHICS descriptors.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/weather_grip.hpp>
#include <ac_srv/core/preset_store.hpp>

using namespace ac_srv::core;

TEST_CASE("Sun Angle maps to a 08:00-18:00 clock readout", "[weather]")
{
    CHECK(format_sun_angle_clock(-80) == "08:00");
    CHECK(format_sun_angle_clock(0) == "13:00");
    CHECK(format_sun_angle_clock(48) == "16:00");
    CHECK(format_sun_angle_clock(80) == "18:00");
    CHECK(format_sun_angle_clock(8) == "13:30");
    CHECK(format_sun_angle_clock(-100) == "08:00");

    CHECK(minutes_to_sun_angle(16 * 60) == 48);
    CHECK(minutes_to_sun_angle(9 * 60 + 30) == -56);
    CHECK(minutes_to_sun_angle(23 * 60) == 80);
    CHECK(sun_angle_to_minutes(-56) == 9 * 60 + 30);
}

TEST_CASE("A vanilla Weather Profile descriptor has no extended parameters", "[weather]")
{
    const auto descriptor = WeatherDescriptor::parse("3_clear");
    CHECK(descriptor.profile == "3_clear");
    CHECK_FALSE(descriptor.is_extended());
    CHECK(descriptor.render() == "3_clear");
}

TEST_CASE("A CSP/Sol/Pure weather descriptor splits into its profile and parameters", "[weather]")
{
    const std::string graphics = "sol_05_broken_clouds_type=17_time=43200_mult=10_start=1666800000_custom=a";
    const auto descriptor = WeatherDescriptor::parse(graphics);

    CHECK(descriptor.profile == "sol_05_broken_clouds");
    CHECK(descriptor.is_extended());
    CHECK(descriptor.parameter(kWeatherTypeParameter) == "17");
    CHECK(descriptor.parameter(kWeatherTimeParameter) == "43200");
    CHECK(descriptor.parameter(kWeatherMultParameter) == "10");
    CHECK(descriptor.parameter(kWeatherStartParameter) == "1666800000");
    CHECK(descriptor.parameter("custom") == "a");
    CHECK(descriptor.render() == graphics);

    auto edited = descriptor;
    edited.set_parameter(kWeatherMultParameter, "1");
    edited.erase_parameter("custom");
    edited.set_parameter("extra", "2");
    CHECK(edited.render() == "sol_05_broken_clouds_type=17_time=43200_mult=1_start=1666800000_extra=2");
}

TEST_CASE("Weather & Grip of a new Server Preset is read from its server_cfg.ini", "[weather]")
{
    const auto settings = read_weather_grip(default_preset_config("Test").server_cfg);

    CHECK(settings.sun_angle == 48);
    CHECK(settings.time_of_day_mult == 1);
    CHECK(settings.dynamic_track == DynamicTrack{true, 89, 3, 80, 50});
    REQUIRE(settings.weather.size() == 1);
    CHECK(settings.weather[0].graphics.render() == "3_clear");
    CHECK(settings.weather[0].ambient_temperature == 18);
    CHECK(settings.weather[0].road_temperature == 6);
}

TEST_CASE("Writing unchanged Weather & Grip leaves server_cfg.ini untouched", "[weather]")
{
    const auto server_cfg = default_preset_config("Test").server_cfg;
    CHECK(write_weather_grip(server_cfg, read_weather_grip(server_cfg)) == server_cfg);
}

TEST_CASE("Dynamic track, sun, wind and vanilla plus Sol/Pure Weather Slots survive a round trip", "[weather]")
{
    WeatherGrip settings;
    settings.sun_angle = -32;
    settings.time_of_day_mult = 8;
    settings.dynamic_track = {true, 95, 1, 90, 12};

    WeatherSlot vanilla;
    vanilla.graphics = WeatherDescriptor::parse("7_heavy_clouds");
    vanilla.ambient_temperature = 12;
    vanilla.road_temperature = 3;
    vanilla.ambient_variation = 2;
    vanilla.road_variation = 0;
    vanilla.wind_speed_min = 5;
    vanilla.wind_speed_max = 15;
    vanilla.wind_direction = 270;
    vanilla.wind_direction_variation = 30;

    WeatherSlot sol;
    sol.graphics = WeatherDescriptor::parse("sol_01_clear_type=0_time=36000_mult=4_start=1700000000");
    sol.ambient_temperature = 26;
    sol.road_temperature = 11;

    WeatherSlot pure;
    pure.graphics = WeatherDescriptor::parse("pure_rain_type=32_time=50400_mult=1");
    pure.ambient_temperature = 9;
    pure.road_temperature = 1;

    settings.weather = {vanilla, sol, pure};

    const auto server_cfg = write_weather_grip(default_preset_config("Test").server_cfg, settings);
    CHECK_THAT(server_cfg, Catch::Matchers::ContainsSubstring(
                               "[WEATHER_1]\nGRAPHICS=sol_01_clear_type=0_time=36000_mult=4_start=1700000000\n"));
    CHECK_THAT(server_cfg, Catch::Matchers::ContainsSubstring("[WEATHER_2]\nGRAPHICS=pure_rain_type=32_time=50400_mult=1\n"));
    CHECK(read_weather_grip(server_cfg) == settings);
}

TEST_CASE("Removing a Weather Slot renumbers the remaining slots and keeps their unknown keys", "[weather]")
{
    const std::string original = "[SERVER]\n"
                                 "SUN_ANGLE=16\n"
                                 "\n"
                                 "[WEATHER_0]\n"
                                 "GRAPHICS=3_clear\n"
                                 "BASE_TEMPERATURE_AMBIENT=20\n"
                                 "BASE_TEMPERATURE_ROAD=7\n"
                                 "VARIATION_AMBIENT=1\n"
                                 "VARIATION_ROAD=1\n"
                                 "\n"
                                 "[WEATHER_1]\n"
                                 "GRAPHICS=4_mid_clear\n"
                                 "BASE_TEMPERATURE_AMBIENT=15\n"
                                 "BASE_TEMPERATURE_ROAD=4\n"
                                 "VARIATION_AMBIENT=0\n"
                                 "VARIATION_ROAD=0\n"
                                 "CSP_EXTRA=yes\n"
                                 "\n"
                                 "[FTP]\n"
                                 "HOST=x\n";

    auto settings = read_weather_grip(original);
    REQUIRE(settings.weather.size() == 2);
    CHECK(settings.weather[1].other_keys == std::vector<std::pair<std::string, std::string>>{{"CSP_EXTRA", "yes"}});

    settings.weather.erase(settings.weather.begin());
    settings.dynamic_track.enabled = false;

    CHECK(write_weather_grip(original, settings) == "[SERVER]\n"
                                                    "SUN_ANGLE=16\n"
                                                    "\n"
                                                    "[WEATHER_0]\n"
                                                    "GRAPHICS=4_mid_clear\n"
                                                    "BASE_TEMPERATURE_AMBIENT=15\n"
                                                    "BASE_TEMPERATURE_ROAD=4\n"
                                                    "VARIATION_AMBIENT=0\n"
                                                    "VARIATION_ROAD=0\n"
                                                    "CSP_EXTRA=yes\n"
                                                    "\n"
                                                    "[FTP]\n"
                                                    "HOST=x\n");
}
