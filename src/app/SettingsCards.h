#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

// Building blocks of the code-built configuration pages (Session Schedule, Weather & Grip,
// Realism & Rules): a page header, grouped Fluent setting cards and the editors they hold.
// Text comes from Strings/en-US/Resources.resw keys.
namespace AcSrvApp::SettingsCards
{
    using winrt::Microsoft::UI::Xaml::Controls::ComboBox;
    using winrt::Microsoft::UI::Xaml::Controls::NumberBox;
    using winrt::Microsoft::UI::Xaml::Controls::Panel;
    using winrt::Microsoft::UI::Xaml::Controls::StackPanel;
    using winrt::Microsoft::UI::Xaml::Controls::TextBox;
    using winrt::Microsoft::UI::Xaml::Controls::ToggleSwitch;
    using winrt::Microsoft::UI::Xaml::FrameworkElement;
    using winrt::Microsoft::UI::Xaml::UIElement;

    // Title and subtitle at the top of a page.
    void AddPageHeader(Panel const& parent, std::wstring_view titleKey, std::wstring_view subtitleKey);

    // A titled group of cards appended to `parent`; returns the panel that holds the cards.
    StackPanel AddGroup(Panel const& parent, winrt::hstring const& title);

    // A card with a header, an optional description and the editor on the right.
    FrameworkElement AddTextCard(Panel const& group, winrt::hstring const& header, winrt::hstring const& description,
                                 UIElement const& editor);
    // Same, with header and description loaded from resource keys (an empty key = none).
    FrameworkElement AddCard(Panel const& group, std::wstring_view headerKey, std::wstring_view descriptionKey,
                             UIElement const& editor);

    // Editors. Change callbacks run only for user edits (not while the page is loading values,
    // see SetLoading).
    ToggleSwitch MakeToggle(bool on, std::function<void(bool)> changed);
    // Integer editor; reverts to the last value when the text is cleared or not a number.
    NumberBox MakeNumber(int value, int min, int max, std::function<void(int)> changed, int step = 1);
    ComboBox MakeChoice(std::vector<winrt::hstring> const& labels, int selected, std::function<void(int)> changed);
    // Text editor that reports the UTF-8 text on every change.
    TextBox MakeText(std::string_view text, std::function<void(std::string)> changed);

    void SetNumber(NumberBox const& box, int value);

    // While loading, editors raise no change callbacks.
    void SetLoading(bool loading);
    [[nodiscard]] bool IsLoading();
}
