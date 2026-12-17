#include "pch.h"
#include "WeatherGripPage.xaml.h"
#if __has_include("WeatherGripPage.g.cpp")
#include "WeatherGripPage.g.cpp"
#endif

#include "LibraryService.h"
#include "PresetSession.h"
#include "SettingsCards.h"
#include "Strings.h"

#include <algorithm>
#include <chrono>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
using ac_srv::core::WeatherDescriptor;
using ac_srv::core::WeatherSlot;
namespace Cards = ::AcSrvApp::SettingsCards;
namespace core = ac_srv::core;

namespace
{
    hstring S(wchar_t const* key)
    {
        return ::AcSrvApp::Strings::Get(std::wstring_view{key});
    }

    Button MakeButton(wchar_t const* glyph, hstring const& text)
    {
        StackPanel content;
        content.Orientation(Orientation::Horizontal);
        content.Spacing(6);
        FontIcon icon;
        icon.FontSize(14);
        icon.Glyph(glyph);
        content.Children().Append(icon);
        TextBlock label;
        label.Text(text);
        content.Children().Append(label);
        Button button;
        button.Content(content);
        return button;
    }

    // Weather Profile ids of the Mod Library, for the profile picker.
    std::vector<std::string> LibraryWeatherIds()
    {
        std::vector<std::string> ids;
        try
        {
            for (auto const& profile : ::AcSrvApp::LibraryService::Current().Library().weather_profiles())
            {
                ids.push_back(profile.id);
            }
        }
        catch (...)
        {
            // No Mod Library yet: the picker still accepts typed ids.
        }
        return ids;
    }

    int ParameterInt(WeatherDescriptor const& descriptor, std::string_view key, int fallback)
    {
        try
        {
            if (auto const value = descriptor.parameter(key))
            {
                return std::stoi(*value);
            }
        }
        catch (std::exception const&)
        {
        }
        return fallback;
    }
}

namespace winrt::AcSrvApp::implementation
{
    WeatherGripPage::WeatherGripPage()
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

    void WeatherGripPage::Apply(std::function<void(Settings&)> const& change)
    {
        auto& session = PresetSession::Current();
        auto settings = core::read_weather_grip(session.Working().server_cfg);
        change(settings);
        session.Edit(&core::PresetConfig::server_cfg, core::write_weather_grip(session.Working().server_cfg, settings));
        UpdateStates(core::read_weather_grip(session.Working().server_cfg));
    }

    void WeatherGripPage::UpdateStates(Settings const& settings)
    {
        Cards::SetLoading(true);
        for (auto const& update : m_states)
        {
            update(settings);
        }
        Cards::SetLoading(false);
    }

    void WeatherGripPage::Build()
    {
        Cards::SetLoading(true);
        m_states.clear();
        Body().Children().Clear();
        Cards::AddPageHeader(Body(), L"Nav_Conditions", L"Weather_Subtitle");

        auto const settings = core::read_weather_grip(PresetSession::Current().Working().server_cfg);

        // ---- Time of day -------------------------------------------------------------------
        auto time = Cards::AddGroup(Body(), S(L"Weather_Group_Time"));

        StackPanel sun;
        sun.Orientation(Orientation::Horizontal);
        sun.Spacing(16);
        TextBlock clock;
        clock.Text(to_hstring(core::format_sun_angle_clock(settings.sun_angle)));
        clock.MinWidth(48);
        clock.VerticalAlignment(VerticalAlignment::Center);
        clock.Style(Application::Current().Resources().Lookup(box_value(L"BodyStrongTextBlockStyle")).as<Microsoft::UI::Xaml::Style>());
        Slider slider;
        slider.Minimum(core::kMinSunAngle);
        slider.Maximum(core::kMaxSunAngle);
        slider.StepFrequency(1);
        slider.Width(280);
        slider.Value(settings.sun_angle);
        slider.ValueChanged([this, clock](auto&&, Controls::Primitives::RangeBaseValueChangedEventArgs const& args) {
            auto const angle = static_cast<int>(args.NewValue());
            clock.Text(to_hstring(core::format_sun_angle_clock(angle)));
            if (!Cards::IsLoading())
            {
                Apply([&](Settings& s) { s.sun_angle = angle; });
            }
        });
        sun.Children().Append(clock);
        sun.Children().Append(slider);
        Cards::AddCard(time, L"Weather_SunAngle", L"Weather_SunAngle_Description", sun);

        Cards::AddCard(time, L"Weather_TimeMult", L"Weather_TimeMult_Description",
                       Cards::MakeNumber(settings.time_of_day_mult, 0, 360,
                                         [this](int v) { Apply([&](Settings& s) { s.time_of_day_mult = v; }); }));

        // ---- Dynamic Track ---------------------------------------------------------------------
        auto const& track = settings.dynamic_track;
        auto grip = Cards::AddGroup(Body(), S(L"Weather_Group_DynamicTrack"));
        Cards::AddCard(grip, L"Weather_DynamicTrack", L"Weather_DynamicTrack_Description",
                       Cards::MakeToggle(track.enabled,
                                         [this](bool on) { Apply([&](Settings& s) { s.dynamic_track.enabled = on; }); }));
        auto start = Cards::MakeNumber(track.session_start, 0, 100,
                                       [this](int v) { Apply([&](Settings& s) { s.dynamic_track.session_start = v; }); });
        Cards::AddCard(grip, L"Weather_GripStart", L"Weather_GripStart_Description", start);
        auto randomness = Cards::MakeNumber(track.randomness, 0, 100,
                                            [this](int v) { Apply([&](Settings& s) { s.dynamic_track.randomness = v; }); });
        Cards::AddCard(grip, L"Weather_GripRandomness", L"Weather_GripRandomness_Description", randomness);
        auto transfer = Cards::MakeNumber(track.session_transfer, 0, 100,
                                          [this](int v) { Apply([&](Settings& s) { s.dynamic_track.session_transfer = v; }); });
        Cards::AddCard(grip, L"Weather_GripTransfer", L"Weather_GripTransfer_Description", transfer);
        auto lapGain = Cards::MakeNumber(track.lap_gain, 1, 1000,
                                         [this](int v) { Apply([&](Settings& s) { s.dynamic_track.lap_gain = v; }); });
        Cards::AddCard(grip, L"Weather_GripLapGain", L"Weather_GripLapGain_Description", lapGain);
        m_states.push_back([=](Settings const& s) {
            for (Control const control : {start.as<Control>(), randomness.as<Control>(), transfer.as<Control>(), lapGain.as<Control>()})
            {
                control.IsEnabled(s.dynamic_track.enabled);
            }
        });

        // ---- Weather Slots ---------------------------------------------------------------------
        for (std::size_t index = 0; index < settings.weather.size(); ++index)
        {
            BuildSlot(index, settings);
        }

        auto add = MakeButton(L"\uE710", S(L"Weather_AddSlot"));
        add.Margin(ThicknessHelper::FromLengths(0, 16, 0, 0));
        add.Click([this](auto&&, auto&&) {
            Apply([](Settings& s) { s.weather.push_back(s.weather.empty() ? WeatherSlot{} : s.weather.back()); });
            Build();
        });
        Body().Children().Append(add);

        Cards::SetLoading(false);
        UpdateStates(settings);
    }

    void WeatherGripPage::BuildSlot(std::size_t index, Settings const& settings)
    {
        auto const& slot = settings.weather[index];
        auto group = Cards::AddGroup(Body(), ::AcSrvApp::Strings::Format(L"Weather_SlotTitle", to_hstring(index + 1)));

        // Weather Profile: Mod Library ids, or any typed id (e.g. a Sol/Pure profile not installed here).
        ComboBox profile;
        profile.IsEditable(true);
        profile.MinWidth(260);
        for (auto const& id : LibraryWeatherIds())
        {
            profile.Items().Append(box_value(to_hstring(id)));
            if (id == slot.graphics.profile)
            {
                profile.SelectedIndex(static_cast<int32_t>(profile.Items().Size() - 1));
            }
        }
        if (profile.SelectedIndex() < 0)
        {
            profile.Text(to_hstring(slot.graphics.profile));
        }
        auto const setProfile = [this, index](hstring const& text) {
            auto const id = to_string(text);
            if (!id.empty())
            {
                Apply([&](Settings& s) { s.weather[index].graphics.profile = id; });
            }
        };
        profile.TextSubmitted([setProfile](auto&&, ComboBoxTextSubmittedEventArgs const& args) { setProfile(args.Text()); });
        profile.SelectionChanged([profile, setProfile](auto&&, auto&&) {
            if (!Cards::IsLoading() && profile.SelectedItem())
            {
                setProfile(unbox_value<hstring>(profile.SelectedItem()));
            }
        });
        Cards::AddCard(group, L"Weather_Profile", L"Weather_Profile_Description", profile);

        auto number = [this, index, &group](wchar_t const* header, wchar_t const* description, int value, int min, int max,
                                            int WeatherSlot::*member) {
            Cards::AddCard(group, header, description, Cards::MakeNumber(value, min, max, [this, index, member](int v) {
                               Apply([&](Settings& s) { s.weather[index].*member = v; });
                           }));
        };
        number(L"Weather_Ambient", L"Weather_Ambient_Description", slot.ambient_temperature, -40, 60, &WeatherSlot::ambient_temperature);
        number(L"Weather_Road", L"Weather_Road_Description", slot.road_temperature, -40, 60, &WeatherSlot::road_temperature);
        number(L"Weather_AmbientVariation", L"", slot.ambient_variation, 0, 50, &WeatherSlot::ambient_variation);
        number(L"Weather_RoadVariation", L"", slot.road_variation, 0, 50, &WeatherSlot::road_variation);
        number(L"Weather_WindMin", L"Weather_WindSpeed_Description", slot.wind_speed_min, 0, 200, &WeatherSlot::wind_speed_min);
        number(L"Weather_WindMax", L"Weather_WindSpeed_Description", slot.wind_speed_max, 0, 200, &WeatherSlot::wind_speed_max);
        number(L"Weather_WindDirection", L"Weather_WindDirection_Description", slot.wind_direction, 0, 359,
               &WeatherSlot::wind_direction);
        number(L"Weather_WindVariation", L"", slot.wind_direction_variation, 0, 180, &WeatherSlot::wind_direction_variation);

        // CSP/Sol/Pure extended descriptor.
        auto const& graphics = slot.graphics;
        Cards::AddCard(group, L"Weather_Extended", L"Weather_Extended_Description",
                       Cards::MakeToggle(graphics.is_extended(), [this, index](bool on) {
                           Apply([&](Settings& s) {
                               auto& descriptor = s.weather[index].graphics;
                               if (!on)
                               {
                                   descriptor.parameters.clear();
                                   return;
                               }
                               descriptor.set_parameter(core::kWeatherTimeParameter,
                                                        std::to_string(core::sun_angle_to_minutes(s.sun_angle) * 60));
                               descriptor.set_parameter(core::kWeatherMultParameter, std::to_string(s.time_of_day_mult));
                           });
                           Build();
                       }));
        if (graphics.is_extended())
        {
            // Numeric descriptor parameter; an empty value removes it.
            auto const setOptional = [this, index](std::string_view key, std::string const& value) {
                if (!std::ranges::all_of(value, [](char c) { return c >= '0' && c <= '9'; }))
                {
                    return;
                }
                Apply([&](Settings& s) {
                    auto& descriptor = s.weather[index].graphics;
                    if (value.empty())
                    {
                        descriptor.erase_parameter(key);
                    }
                    else
                    {
                        descriptor.set_parameter(key, value);
                    }
                });
            };
            Cards::AddCard(group, L"Weather_CspType", L"Weather_CspType_Description",
                           Cards::MakeText(graphics.parameter(core::kWeatherTypeParameter).value_or(""),
                                           [setOptional](std::string text) { setOptional(core::kWeatherTypeParameter, text); }));

            TimePicker clockTime;
            clockTime.ClockIdentifier(L"24HourClock");
            clockTime.MinuteIncrement(1);
            clockTime.Time(std::chrono::seconds{ParameterInt(graphics, core::kWeatherTimeParameter, 13 * 3600)});
            clockTime.TimeChanged([setOptional](auto&&, TimePickerValueChangedEventArgs const& args) {
                if (!Cards::IsLoading())
                {
                    auto const seconds = std::chrono::duration_cast<std::chrono::seconds>(args.NewTime()).count();
                    setOptional(core::kWeatherTimeParameter, std::to_string(seconds));
                }
            });
            Cards::AddCard(group, L"Weather_CspTime", L"Weather_CspTime_Description", clockTime);

            Cards::AddCard(group, L"Weather_CspMult", L"Weather_CspMult_Description",
                           Cards::MakeNumber(ParameterInt(graphics, core::kWeatherMultParameter, 1), 0, 10000, [setOptional](int v) {
                               setOptional(core::kWeatherMultParameter, std::to_string(v));
                           }));
            Cards::AddCard(group, L"Weather_CspStart", L"Weather_CspStart_Description",
                           Cards::MakeText(graphics.parameter(core::kWeatherStartParameter).value_or(""),
                                           [setOptional](std::string text) { setOptional(core::kWeatherStartParameter, text); }));
        }

        auto remove = MakeButton(L"\uE74D", S(L"Weather_RemoveSlot"));
        remove.IsEnabled(settings.weather.size() > 1); // acServer.exe needs at least one Weather Slot
        remove.Click([this, index](auto&&, auto&&) {
            Apply([index](Settings& s) {
                if (s.weather.size() > 1 && index < s.weather.size())
                {
                    s.weather.erase(s.weather.begin() + static_cast<std::ptrdiff_t>(index));
                }
            });
            Build();
        });
        group.Children().Append(remove);
    }
}
