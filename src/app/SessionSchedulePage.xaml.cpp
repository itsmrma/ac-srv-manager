#include "pch.h"
#include "SessionSchedulePage.xaml.h"
#if __has_include("SessionSchedulePage.g.cpp")
#include "SessionSchedulePage.g.cpp"
#endif

#include "PresetSession.h"
#include "SettingsCards.h"
#include "Strings.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
using ac_srv::core::RaceLength;
using ac_srv::core::SessionJoin;
using ac_srv::core::SessionSchedule;
using ac_srv::core::StartRule;
using ac_srv::core::TimedSession;
namespace Cards = ::AcSrvApp::SettingsCards;

namespace
{
    hstring S(wchar_t const* key)
    {
        return ::AcSrvApp::Strings::Get(std::wstring_view{key});
    }

    Visibility VisibleIf(bool visible)
    {
        return visible ? Visibility::Visible : Visibility::Collapsed;
    }
}

namespace winrt::AcSrvApp::implementation
{
    SessionSchedulePage::SessionSchedulePage()
    {
        InitializeComponent();

        Loaded([this](auto&&, auto&&) {
            m_subscription = PresetSession::Current().Subscribe([this](PresetChange change) {
                if (::AcSrvApp::HasFlag(change, PresetChange::Content))
                {
                    Build();
                }
            });
            Build();
        });
        Unloaded([this](auto&&, auto&&) { PresetSession::Current().Unsubscribe(m_subscription); });
    }

    void SessionSchedulePage::Apply(std::function<void(Schedule&)> const& change)
    {
        auto& session = PresetSession::Current();
        auto schedule = ac_srv::core::read_session_schedule(session.Working().server_cfg);
        change(schedule);
        session.Edit(&ac_srv::core::PresetConfig::server_cfg,
                     ac_srv::core::write_session_schedule(session.Working().server_cfg, schedule));
        UpdateStates(ac_srv::core::read_session_schedule(session.Working().server_cfg));
    }

    void SessionSchedulePage::UpdateStates(Schedule const& schedule)
    {
        Cards::SetLoading(true);
        for (auto const& update : m_states)
        {
            update(schedule);
        }
        Cards::SetLoading(false);
    }

    void SessionSchedulePage::Build()
    {
        Cards::SetLoading(true);
        m_states.clear();
        Body().Children().Clear();
        Cards::AddPageHeader(Body(), L"Nav_Sessions", L"Sessions_Subtitle");

        auto const schedule = ac_srv::core::read_session_schedule(PresetSession::Current().Working().server_cfg);

        // ---- Session flow ----------------------------------------------------------------
        auto flow = Cards::AddGroup(Body(), S(L"Sessions_Group_Flow"));

        Cards::AddCard(flow, L"Sessions_JoinMode", L"Sessions_JoinMode_Description",
                       Cards::MakeChoice({S(L"Sessions_JoinMode_Pickup"), S(L"Sessions_JoinMode_Booking")},
                                         schedule.pickup_mode ? 0 : 1,
                                         [this](int index) { Apply([&](Schedule& s) { s.pickup_mode = index == 0; }); }));

        Cards::AddCard(flow, L"Sessions_LoopMode", L"Sessions_LoopMode_Description",
                       Cards::MakeToggle(schedule.loop_mode, [this](bool on) { Apply([&](Schedule& s) { s.loop_mode = on; }); }));

        auto locked = Cards::MakeToggle(schedule.locked_entry_list,
                                        [this](bool on) { Apply([&](Schedule& s) { s.locked_entry_list = on; }); });
        Cards::AddCard(flow, L"Sessions_LockedEntryList", L"Sessions_LockedEntryList_Description", locked);
        m_states.push_back([locked](Schedule const& s) { locked.IsEnabled(s.pickup_mode); });

        Cards::AddCard(flow, L"Sessions_StartRule", L"Sessions_StartRule_Description",
                       Cards::MakeChoice({S(L"Sessions_StartRule_CarLocked"), S(L"Sessions_StartRule_Teleport"),
                                          S(L"Sessions_StartRule_DriveThrough")},
                                         static_cast<int>(schedule.start_rule), [this](int index) {
                                             Apply([&](Schedule& s) { s.start_rule = static_cast<StartRule>(index); });
                                         }));

        Cards::AddCard(flow, L"Sessions_PitWindowStart", L"Sessions_PitWindowStart_Description",
                       Cards::MakeNumber(schedule.pit_window_start, 0, 999,
                                         [this](int v) { Apply([&](Schedule& s) { s.pit_window_start = v; }); }));
        Cards::AddCard(flow, L"Sessions_PitWindowEnd", L"Sessions_PitWindowEnd_Description",
                       Cards::MakeNumber(schedule.pit_window_end, 0, 999,
                                         [this](int v) { Apply([&](Schedule& s) { s.pit_window_end = v; }); }));
        Cards::AddCard(flow, L"Sessions_ReversedGrid", L"Sessions_ReversedGrid_Description",
                       Cards::MakeNumber(schedule.reversed_grid_positions, -1, 99,
                                         [this](int v) { Apply([&](Schedule& s) { s.reversed_grid_positions = v; }); }));
        Cards::AddCard(flow, L"Sessions_RaceOverTime", L"Sessions_RaceOverTime_Description",
                       Cards::MakeNumber(schedule.race_over_time, 30, 3600,
                                         [this](int v) { Apply([&](Schedule& s) { s.race_over_time = v; }); }, 10));
        Cards::AddCard(flow, L"Sessions_ResultScreenTime", L"Sessions_ResultScreenTime_Description",
                       Cards::MakeNumber(schedule.result_screen_time, 10, 3600,
                                         [this](int v) { Apply([&](Schedule& s) { s.result_screen_time = v; }); }, 10));
        Cards::AddCard(flow, L"Sessions_QualifyMaxWait", L"Sessions_QualifyMaxWait_Description",
                       Cards::MakeNumber(schedule.qualify_max_wait_percent, 0, 1000,
                                         [this](int v) { Apply([&](Schedule& s) { s.qualify_max_wait_percent = v; }); }, 10));

        // ---- Booking -----------------------------------------------------------------------
        auto book = Cards::AddGroup(Body(), S(L"Sessions_Group_Booking"));
        auto bookOn = Cards::MakeToggle(schedule.booking.enabled,
                                        [this](bool on) { Apply([&](Schedule& s) { s.booking.enabled = on; }); });
        Cards::AddCard(book, L"Sessions_BookingEnabled", L"Sessions_BookingEnabled_Description", bookOn);
        auto bookName = Cards::MakeText(schedule.booking.name,
                                        [this](std::string text) { Apply([&](Schedule& s) { s.booking.name = text; }); });
        Cards::AddCard(book, L"Sessions_Name", L"", bookName);
        auto bookTime = Cards::MakeNumber(schedule.booking.minutes, 1, 600,
                                          [this](int v) { Apply([&](Schedule& s) { s.booking.minutes = v; }); });
        Cards::AddCard(book, L"Sessions_Minutes", L"", bookTime);
        m_states.push_back([bookOn, bookName, bookTime](Schedule const& s) {
            bookOn.IsEnabled(!s.pickup_mode);
            bookOn.IsOn(s.booking.enabled);
            bookName.IsEnabled(s.booking.enabled);
            bookTime.IsEnabled(s.booking.enabled);
        });

        // ---- Practice and Qualifying --------------------------------------------------------
        auto addTimed = [this](wchar_t const* groupKey, TimedSession const& session, TimedSession Schedule::*member) {
            auto group = Cards::AddGroup(Body(), S(groupKey));
            Cards::AddCard(group, L"Sessions_Enabled", L"",
                           Cards::MakeToggle(session.enabled,
                                             [this, member](bool on) { Apply([&](Schedule& s) { (s.*member).enabled = on; }); }));
            auto name = Cards::MakeText(session.name, [this, member](std::string text) {
                Apply([&](Schedule& s) { (s.*member).name = text; });
            });
            Cards::AddCard(group, L"Sessions_Name", L"", name);
            auto minutes = Cards::MakeNumber(session.minutes, 1, 600, [this, member](int v) {
                Apply([&](Schedule& s) { (s.*member).minutes = v; });
            });
            Cards::AddCard(group, L"Sessions_Minutes", L"", minutes);
            auto open = Cards::MakeToggle(session.join != SessionJoin::Closed, [this, member](bool on) {
                Apply([&](Schedule& s) { (s.*member).join = on ? SessionJoin::Open : SessionJoin::Closed; });
            });
            Cards::AddCard(group, L"Sessions_CanJoin", L"Sessions_CanJoin_Description", open);
            m_states.push_back([member, name, minutes, open](Schedule const& s) {
                auto const enabled = (s.*member).enabled;
                name.IsEnabled(enabled);
                minutes.IsEnabled(enabled);
                open.IsEnabled(enabled);
            });
        };
        addTimed(L"Sessions_Group_Practice", schedule.practice, &Schedule::practice);
        addTimed(L"Sessions_Group_Qualify", schedule.qualify, &Schedule::qualify);

        // ---- Race ----------------------------------------------------------------------------
        auto const& race = schedule.race;
        auto raceGroup = Cards::AddGroup(Body(), S(L"Sessions_Group_Race"));
        Cards::AddCard(raceGroup, L"Sessions_Enabled", L"",
                       Cards::MakeToggle(race.enabled, [this](bool on) { Apply([&](Schedule& s) { s.race.enabled = on; }); }));
        auto raceName = Cards::MakeText(race.name, [this](std::string text) { Apply([&](Schedule& s) { s.race.name = text; }); });
        Cards::AddCard(raceGroup, L"Sessions_Name", L"", raceName);
        auto length = Cards::MakeChoice({S(L"Sessions_RaceLength_Laps"), S(L"Sessions_RaceLength_Timed")},
                                        race.length == RaceLength::Laps ? 0 : 1, [this](int index) {
                                            Apply([&](Schedule& s) { s.race.length = index == 0 ? RaceLength::Laps : RaceLength::Timed; });
                                        });
        Cards::AddCard(raceGroup, L"Sessions_RaceLength", L"Sessions_RaceLength_Description", length);
        auto laps = Cards::MakeNumber(race.laps, 1, 999, [this](int v) { Apply([&](Schedule& s) { s.race.laps = v; }); });
        auto lapsCard = Cards::AddCard(raceGroup, L"Sessions_Laps", L"", laps);
        auto minutes = Cards::MakeNumber(race.minutes, 1, 600, [this](int v) { Apply([&](Schedule& s) { s.race.minutes = v; }); });
        auto minutesCard = Cards::AddCard(raceGroup, L"Sessions_Minutes", L"", minutes);
        auto extraLap = Cards::MakeToggle(race.extra_lap, [this](bool on) { Apply([&](Schedule& s) { s.race.extra_lap = on; }); });
        auto extraLapCard = Cards::AddCard(raceGroup, L"Sessions_ExtraLap", L"Sessions_ExtraLap_Description", extraLap);
        auto wait = Cards::MakeNumber(race.wait_time_seconds, 0, 3600,
                                      [this](int v) { Apply([&](Schedule& s) { s.race.wait_time_seconds = v; }); }, 10);
        Cards::AddCard(raceGroup, L"Sessions_WaitTime", L"Sessions_WaitTime_Description", wait);
        auto join = Cards::MakeChoice({S(L"Sessions_RaceJoin_Closed"), S(L"Sessions_RaceJoin_Open"),
                                       S(L"Sessions_RaceJoin_CloseAtStart")},
                                      static_cast<int>(race.join), [this](int index) {
                                          Apply([&](Schedule& s) { s.race.join = static_cast<SessionJoin>(index); });
                                      });
        Cards::AddCard(raceGroup, L"Sessions_CanJoin", L"Sessions_RaceJoin_Description", join);
        m_states.push_back([=](Schedule const& s) {
            auto const enabled = s.race.enabled;
            auto const timed = s.race.length == RaceLength::Timed;
            for (Control const control : {raceName.as<Control>(), length.as<Control>(), laps.as<Control>(),
                                          minutes.as<Control>(), extraLap.as<Control>(), wait.as<Control>(), join.as<Control>()})
            {
                control.IsEnabled(enabled);
            }
            lapsCard.Visibility(VisibleIf(!timed));
            minutesCard.Visibility(VisibleIf(timed));
            extraLapCard.Visibility(VisibleIf(timed));
            extraLap.IsOn(s.race.extra_lap);
        });

        Cards::SetLoading(false);
        UpdateStates(schedule);
    }
}
