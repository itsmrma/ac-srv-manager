#pragma once

#include <string>
#include <string_view>

namespace ac_srv::core
{
    // Session Schedule: the [BOOK], [PRACTICE], [QUALIFY] and [RACE] sessions of
    // server_cfg.ini plus the [SERVER] session-flow rules.
    //
    // read_session_schedule() and write_session_schedule() work on the rendered
    // server_cfg.ini text: writing changes only the keys and sections of the Session Schedule,
    // in place, so comments and every other key survive.

    // START_RULE: how a race start is controlled.
    enum class StartRule
    {
        CarLocked = 0,    // cars are locked until the green light
        Teleport = 1,     // a jump start teleports the car back to the pits
        DriveThrough = 2, // a jump start earns a drive-through penalty
    };

    // IS_OPEN of a session: whether drivers may join while it runs.
    enum class SessionJoin
    {
        Closed = 0,
        Open = 1,
        CloseAtStart = 2, // race only: joinable until the start
    };

    struct BookingSession
    {
        bool enabled = false; // only honoured in booking mode (pickup mode off)
        std::string name = "Booking";
        int minutes = 10;

        friend bool operator==(const BookingSession&, const BookingSession&) = default;
    };

    struct TimedSession
    {
        bool enabled = false;
        std::string name;
        int minutes = 10;
        SessionJoin join = SessionJoin::Open;

        friend bool operator==(const TimedSession&, const TimedSession&) = default;
    };

    enum class RaceLength
    {
        Laps,  // LAPS > 0, TIME = 0
        Timed, // TIME > 0, LAPS = 0; may add an extra lap after the time runs out
    };

    struct RaceSession
    {
        bool enabled = false;
        std::string name = "Race";
        RaceLength length = RaceLength::Laps;
        int laps = 5;
        int minutes = 15;
        bool extra_lap = false; // RACE_EXTRA_LAP; only written for timed races
        int wait_time_seconds = 60;
        SessionJoin join = SessionJoin::Open;

        friend bool operator==(const RaceSession&, const RaceSession&) = default;
    };

    struct SessionSchedule
    {
        // Session flow rules ([SERVER]).
        bool pickup_mode = true;        // PICKUP_MODE_ENABLED; false = booking mode
        bool loop_mode = true;          // LOOP_MODE
        bool locked_entry_list = false; // LOCKED_ENTRY_LIST (pickup mode)
        StartRule start_rule = StartRule::CarLocked;
        int pit_window_start = 0; // RACE_PIT_WINDOW_START (laps or minutes); 0 = no window
        int pit_window_end = 0;   // RACE_PIT_WINDOW_END
        int reversed_grid_positions = 0; // REVERSED_GRID_RACE_POSITIONS; 0 = off, -1 = all
        int race_over_time = 180;        // RACE_OVER_TIME, seconds after the winner finishes (acServer minimum: 30)
        int result_screen_time = 60;     // RESULT_SCREEN_TIME, seconds (acServer falls back to 10 when absent)
        int qualify_max_wait_percent = 120; // QUALIFY_MAX_WAIT_PERC

        BookingSession booking;
        TimedSession practice{false, "Practice"};
        TimedSession qualify{false, "Qualify"};
        RaceSession race;

        friend bool operator==(const SessionSchedule&, const SessionSchedule&) = default;
    };

    [[nodiscard]] SessionSchedule read_session_schedule(std::string_view server_cfg);

    // server_cfg.ini with the Session Schedule applied. Disabled sessions are removed; the
    // [BOOK] session is written only in booking mode. A race is either laps-based or timed:
    // the other length is written as 0 and RACE_EXTRA_LAP is 0 for laps-based races.
    [[nodiscard]] std::string write_session_schedule(std::string_view server_cfg, const SessionSchedule& schedule);
}
