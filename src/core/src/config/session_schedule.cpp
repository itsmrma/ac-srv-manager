#include <ac_srv/core/config/session_schedule.hpp>

#include <ac_srv/core/config/ini_document.hpp>

#include <algorithm>

namespace ac_srv::core
{
    namespace
    {

        // What acServer.exe uses when the key is absent (taken from its own warnings and the stock preset).
        constexpr int kAbsentRaceOverTime = 30;     // it also refuses anything below 30
        constexpr int kAbsentResultScreenTime = 10;
        constexpr int kAbsentQualifyMaxWaitPercent = 120;

        constexpr std::string_view kServer = "SERVER";
        constexpr std::string_view kBook = "BOOK";
        constexpr std::string_view kPractice = "PRACTICE";
        constexpr std::string_view kQualify = "QUALIFY";
        constexpr std::string_view kRace = "RACE";

        SessionJoin join_from(int value, bool allow_close_at_start)
        {
            switch (value)
            {
            case 0: return SessionJoin::Closed;
            case 2: return allow_close_at_start ? SessionJoin::CloseAtStart : SessionJoin::Open;
            default: return SessionJoin::Open;
            }
        }

        StartRule start_rule_from(int value)
        {
            switch (value)
            {
            case 1: return StartRule::Teleport;
            case 2: return StartRule::DriveThrough;
            default: return StartRule::CarLocked;
            }
        }

        std::string text(int value)
        {
            return std::to_string(value);
        }

        std::string text(bool value)
        {
            return value ? "1" : "0";
        }

        TimedSession read_timed(const IniDocument& ini, std::string_view section, TimedSession session)
        {
            session.enabled = ini.has_section(section);
            if (!session.enabled)
            {
                return session;
            }
            session.name = ini.get(section, "NAME").value_or(session.name);
            session.minutes = ini.get_int(section, "TIME", session.minutes);
            session.join = join_from(ini.get_int(section, "IS_OPEN", 1), false);
            return session;
        }

        void write_timed(IniDocument& ini, std::string_view section, const TimedSession& session)
        {
            if (!session.enabled)
            {
                ini.remove_section(section);
                return;
            }
            ini.set(section, "NAME", session.name);
            ini.set(section, "TIME", text(session.minutes));
            ini.set(section, "IS_OPEN", text(static_cast<int>(session.join == SessionJoin::Closed ? 0 : 1)));
        }
    }

    SessionSchedule read_session_schedule(std::string_view server_cfg)
    {
        const auto ini = IniDocument::parse(server_cfg);
        SessionSchedule schedule;

        schedule.pickup_mode = ini.get_int(kServer, "PICKUP_MODE_ENABLED", 1) != 0;
        schedule.loop_mode = ini.get_int(kServer, "LOOP_MODE", 1) != 0;
        schedule.locked_entry_list = ini.get_int(kServer, "LOCKED_ENTRY_LIST", 0) != 0;
        schedule.start_rule = start_rule_from(ini.get_int(kServer, "START_RULE", 0));
        schedule.pit_window_start = ini.get_int(kServer, "RACE_PIT_WINDOW_START", 0);
        schedule.pit_window_end = ini.get_int(kServer, "RACE_PIT_WINDOW_END", 0);
        schedule.reversed_grid_positions = ini.get_int(kServer, "REVERSED_GRID_RACE_POSITIONS", 0);
        schedule.race_over_time = ini.get_int(kServer, "RACE_OVER_TIME", kAbsentRaceOverTime);
        schedule.result_screen_time = ini.get_int(kServer, "RESULT_SCREEN_TIME", kAbsentResultScreenTime);
        schedule.qualify_max_wait_percent = ini.get_int(kServer, "QUALIFY_MAX_WAIT_PERC", kAbsentQualifyMaxWaitPercent);

        schedule.booking.enabled = ini.has_section(kBook);
        if (schedule.booking.enabled)
        {
            schedule.booking.name = ini.get(kBook, "NAME").value_or(schedule.booking.name);
            schedule.booking.minutes = ini.get_int(kBook, "TIME", schedule.booking.minutes);
        }

        schedule.practice = read_timed(ini, kPractice, schedule.practice);
        schedule.qualify = read_timed(ini, kQualify, schedule.qualify);

        auto& race = schedule.race;
        race.enabled = ini.has_section(kRace);
        if (race.enabled)
        {
            race.name = ini.get(kRace, "NAME").value_or(race.name);
            const auto laps = ini.get_int(kRace, "LAPS", 0);
            const auto minutes = ini.get_int(kRace, "TIME", 0);
            race.length = laps <= 0 && minutes > 0 ? RaceLength::Timed : RaceLength::Laps;
            if (laps > 0)
            {
                race.laps = laps;
            }
            if (minutes > 0)
            {
                race.minutes = minutes;
            }
            race.wait_time_seconds = ini.get_int(kRace, "WAIT_TIME", race.wait_time_seconds);
            race.join = join_from(ini.get_int(kRace, "IS_OPEN", 1), true);
        }
        race.extra_lap = ini.get_int(kServer, "RACE_EXTRA_LAP", 0) != 0;

        return schedule;
    }

    std::string write_session_schedule(std::string_view server_cfg, const SessionSchedule& schedule)
    {
        auto ini = IniDocument::parse(server_cfg);

        ini.set(kServer, "PICKUP_MODE_ENABLED", text(schedule.pickup_mode));
        ini.set(kServer, "LOOP_MODE", text(schedule.loop_mode));
        ini.set_unless_default(kServer, "LOCKED_ENTRY_LIST", text(schedule.locked_entry_list), "0");
        ini.set_unless_default(kServer, "START_RULE", text(static_cast<int>(schedule.start_rule)), "0");
        ini.set_unless_default(kServer, "RACE_PIT_WINDOW_START", text(schedule.pit_window_start), "0");
        ini.set_unless_default(kServer, "RACE_PIT_WINDOW_END", text(schedule.pit_window_end), "0");
        ini.set_unless_default(kServer, "REVERSED_GRID_RACE_POSITIONS", text(schedule.reversed_grid_positions), "0");
        ini.set(kServer, "RACE_OVER_TIME", text(schedule.race_over_time));
        ini.set_unless_default(kServer, "RESULT_SCREEN_TIME", text(schedule.result_screen_time), text(kAbsentResultScreenTime));
        ini.set_unless_default(kServer, "QUALIFY_MAX_WAIT_PERC", text(schedule.qualify_max_wait_percent), text(kAbsentQualifyMaxWaitPercent));

        const auto& race = schedule.race;
        const bool timed = race.length == RaceLength::Timed;
        ini.set_unless_default(kServer, "RACE_EXTRA_LAP", text(timed && race.extra_lap), "0");

        if (schedule.booking.enabled && !schedule.pickup_mode)
        {
            ini.set(kBook, "NAME", schedule.booking.name);
            ini.set(kBook, "TIME", text(schedule.booking.minutes));
        }
        else
        {
            ini.remove_section(kBook);
        }

        write_timed(ini, kPractice, schedule.practice);
        write_timed(ini, kQualify, schedule.qualify);

        if (!race.enabled)
        {
            ini.remove_section(kRace);
        }
        else
        {
            ini.set(kRace, "NAME", race.name);
            ini.set_unless_default(kRace, "LAPS", text(timed ? 0 : std::max(race.laps, 1)), "0");
            ini.set_unless_default(kRace, "TIME", text(timed ? std::max(race.minutes, 1) : 0), "0");
            ini.set(kRace, "WAIT_TIME", text(race.wait_time_seconds));
            ini.set(kRace, "IS_OPEN", text(static_cast<int>(race.join)));
        }

        return ini.render();
    }
}
