// Session Schedule codec: [BOOK]/[PRACTICE]/[QUALIFY]/[RACE] and the [SERVER] session flow rules
// read from and written into the rendered server_cfg.ini text.
#include <catch_amalgamated.hpp>

#include <ac_srv/core/config/session_schedule.hpp>
#include <ac_srv/core/preset_store.hpp>

using namespace ac_srv::core;

TEST_CASE("The Session Schedule of a new Server Preset is read from its server_cfg.ini", "[sessions]")
{
    const auto schedule = read_session_schedule(default_preset_config("Test").server_cfg);

    CHECK(schedule.pickup_mode);
    CHECK(schedule.loop_mode);
    CHECK(schedule.race_over_time == 180);
    CHECK_FALSE(schedule.booking.enabled);
    CHECK(schedule.practice == TimedSession{true, "Practice", 10, SessionJoin::Open});
    CHECK(schedule.qualify == TimedSession{true, "Qualify", 10, SessionJoin::Open});
    CHECK(schedule.race.enabled);
    CHECK(schedule.race.length == RaceLength::Laps);
    CHECK(schedule.race.laps == 5);
    CHECK(schedule.race.wait_time_seconds == 60);
}

TEST_CASE("Writing an unchanged Session Schedule leaves server_cfg.ini untouched", "[sessions]")
{
    const auto server_cfg = default_preset_config("Test").server_cfg;
    CHECK(write_session_schedule(server_cfg, read_session_schedule(server_cfg)) == server_cfg);
}

TEST_CASE("Every Session Schedule setting survives a round trip through server_cfg.ini", "[sessions]")
{
    SessionSchedule schedule;
    schedule.pickup_mode = false;
    schedule.loop_mode = false;
    schedule.locked_entry_list = true;
    schedule.start_rule = StartRule::DriveThrough;
    schedule.pit_window_start = 10;
    schedule.pit_window_end = 20;
    schedule.reversed_grid_positions = -1;
    schedule.race_over_time = 90;
    schedule.result_screen_time = 30;
    schedule.qualify_max_wait_percent = 150;
    schedule.booking = {true, "Book a slot", 15};
    schedule.practice = {true, "Free practice", 45, SessionJoin::Closed};
    schedule.qualify = {true, "Hot laps", 20, SessionJoin::Open};
    schedule.race.enabled = true;
    schedule.race.name = "Feature race";
    schedule.race.length = RaceLength::Timed;
    schedule.race.minutes = 40;
    schedule.race.extra_lap = true;
    schedule.race.wait_time_seconds = 120;
    schedule.race.join = SessionJoin::CloseAtStart;

    const auto server_cfg = write_session_schedule(default_preset_config("Test").server_cfg, schedule);
    auto expected = schedule;
    expected.race.laps = 5; // the inactive length is not stored; its default is read back
    CHECK(read_session_schedule(server_cfg) == expected);
}

TEST_CASE("A race is either laps-based or timed, and only a timed race adds an extra lap", "[sessions]")
{
    const auto original = default_preset_config("Test").server_cfg;
    auto schedule = read_session_schedule(original);

    schedule.race.length = RaceLength::Timed;
    schedule.race.minutes = 30;
    schedule.race.extra_lap = true;
    const auto timed = write_session_schedule(original, schedule);
    CHECK_THAT(timed, Catch::Matchers::ContainsSubstring("[RACE]\nNAME=Race\nLAPS=0\nWAIT_TIME=60\nIS_OPEN=1\nTIME=30\n"));
    CHECK_THAT(timed, Catch::Matchers::ContainsSubstring("RACE_EXTRA_LAP=1\n"));

    schedule.race.length = RaceLength::Laps;
    schedule.race.laps = 12;
    const auto laps = write_session_schedule(timed, schedule);
    CHECK_THAT(laps, Catch::Matchers::ContainsSubstring("[RACE]\nNAME=Race\nLAPS=12\nWAIT_TIME=60\nIS_OPEN=1\nTIME=0\n"));
    CHECK_THAT(laps, Catch::Matchers::ContainsSubstring("RACE_EXTRA_LAP=0\n"));
    CHECK_FALSE(read_session_schedule(laps).race.extra_lap);
}

TEST_CASE("The Booking session exists only in booking mode", "[sessions]")
{
    const auto original = default_preset_config("Test").server_cfg;
    auto schedule = read_session_schedule(original);
    schedule.booking.enabled = true;

    SECTION("pickup mode drops the Booking session")
    {
        const auto server_cfg = write_session_schedule(original, schedule);
        CHECK_THAT(server_cfg, !Catch::Matchers::ContainsSubstring("[BOOK]"));
        CHECK_FALSE(read_session_schedule(server_cfg).booking.enabled);
    }

    SECTION("booking mode writes the Booking session")
    {
        schedule.pickup_mode = false;
        const auto server_cfg = write_session_schedule(original, schedule);
        CHECK_THAT(server_cfg, Catch::Matchers::ContainsSubstring("PICKUP_MODE_ENABLED=0\n"));
        CHECK_THAT(server_cfg, Catch::Matchers::EndsWith("\n\n[BOOK]\nNAME=Booking\nTIME=10\n"));
        CHECK(read_session_schedule(server_cfg).booking == BookingSession{true, "Booking", 10});
    }
}

TEST_CASE("Disabling a session removes its section and keeps everything else", "[sessions]")
{
    const std::string original = "; league settings\r\n"
                                 "[SERVER]\r\n"
                                 "NAME=League\r\n"
                                 "PICKUP_MODE_ENABLED=1\r\n"
                                 "LOOP_MODE=1\r\n"
                                 "RACE_OVER_TIME=180\r\n"
                                 "CUSTOM_KEY=kept\r\n"
                                 "\r\n"
                                 "[PRACTICE]\r\n"
                                 "NAME=Practice\r\n"
                                 "TIME=10\r\n"
                                 "IS_OPEN=1\r\n"
                                 "\r\n"
                                 "[RACE]\r\n"
                                 "NAME=Race\r\n"
                                 "LAPS=5\r\n"
                                 "WAIT_TIME=60\r\n"
                                 "IS_OPEN=1\r\n"
                                 "\r\n"
                                 "[FTP]\r\n"
                                 "HOST=example\r\n";

    auto schedule = read_session_schedule(original);
    schedule.practice.enabled = false;
    schedule.race.laps = 8;

    CHECK(write_session_schedule(original, schedule) == "; league settings\r\n"
                                                        "[SERVER]\r\n"
                                                        "NAME=League\r\n"
                                                        "PICKUP_MODE_ENABLED=1\r\n"
                                                        "LOOP_MODE=1\r\n"
                                                        "RACE_OVER_TIME=180\r\n"
                                                        "CUSTOM_KEY=kept\r\n"
                                                        "\r\n"
                                                        "[RACE]\r\n"
                                                        "NAME=Race\r\n"
                                                        "LAPS=8\r\n"
                                                        "WAIT_TIME=60\r\n"
                                                        "IS_OPEN=1\r\n"
                                                        "\r\n"
                                                        "[FTP]\r\n"
                                                        "HOST=example\r\n");
}
TEST_CASE("Session flow keys missing from server_cfg.ini read as the values acServer.exe falls back to", "[sessions]")
{
    const auto schedule = read_session_schedule("[SERVER]\nNAME=x\n");

    CHECK(schedule.race_over_time == 30);
    CHECK(schedule.result_screen_time == 10);
    CHECK(schedule.qualify_max_wait_percent == 120);
}

TEST_CASE("A result screen time that differs from acServer's fallback is written out", "[sessions]")
{
    auto server_cfg = default_preset_config("Test").server_cfg;
    auto schedule = read_session_schedule(server_cfg);

    schedule.result_screen_time = 60; // what the stock server preset used to ship; acServer itself falls back to 10
    server_cfg = write_session_schedule(server_cfg, schedule);
    CHECK(server_cfg.find("RESULT_SCREEN_TIME=60") != std::string::npos);
    CHECK(read_session_schedule(server_cfg).result_screen_time == 60);

    schedule.result_screen_time = 10;
    CHECK(write_session_schedule(server_cfg, schedule).find("RESULT_SCREEN_TIME=10") != std::string::npos);
}