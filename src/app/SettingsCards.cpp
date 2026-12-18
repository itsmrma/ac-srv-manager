#include "pch.h"
#include "SettingsCards.h"

#include "PresetSession.h"
#include "Strings.h"
#include "UiHelpers.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>

#include <cmath>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;

namespace AcSrvApp::SettingsCards
{
    namespace
    {
        int g_loading = 0;

        using ::AcSrvApp::Ui::ThemeBrush;
        using ::AcSrvApp::Ui::ThemeStyle;
    }

    void SetLoading(bool loading)
    {
        g_loading += loading ? 1 : -1;
    }

    bool IsLoading()
    {
        return g_loading > 0;
    }

    void AddPageHeader(Panel const& parent, std::wstring_view titleKey, std::wstring_view subtitleKey)
    {
        StackPanel header;
        header.Spacing(4);
        header.Margin(ThicknessHelper::FromLengths(0, 0, 0, 8));

        TextBlock title;
        title.Text(Strings::Get(titleKey));
        title.Style(ThemeStyle(L"TitleTextBlockStyle"));
        header.Children().Append(title);

        TextBlock subtitle;
        subtitle.Text(Strings::Get(subtitleKey));
        subtitle.Style(ThemeStyle(L"BodyTextBlockStyle"));
        subtitle.Foreground(ThemeBrush(L"TextFillColorSecondaryBrush"));
        subtitle.TextWrapping(TextWrapping::WrapWholeWords);
        header.Children().Append(subtitle);

        parent.Children().Append(header);
    }

    StackPanel AddGroup(Panel const& parent, hstring const& title)
    {
        // Groups are collapsible so a long page reads as a few sections; the first one starts open.
        bool first = true;
        for (auto const& child : parent.Children())
        {
            if (child.try_as<Expander>())
            {
                first = false;
                break;
            }
        }

        TextBlock heading;
        heading.Text(title);
        heading.Style(ThemeStyle(L"BodyStrongTextBlockStyle"));

        StackPanel cards;
        cards.Spacing(4);

        Expander group;
        group.Header(heading);
        group.Content(cards);
        group.IsExpanded(first);
        group.HorizontalAlignment(HorizontalAlignment::Stretch);
        group.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        group.Margin(ThicknessHelper::FromLengths(0, 8, 0, 0));
        Automation::AutomationProperties::SetName(group, title);
        parent.Children().Append(group);
        return cards;
    }

    FrameworkElement AddTextCard(Panel const& group, hstring const& header, hstring const& description, UIElement const& editor)
    {
        Grid grid;
        grid.ColumnSpacing(24);
        ColumnDefinition text;
        text.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        ColumnDefinition control;
        control.Width(GridLengthHelper::Auto());
        grid.ColumnDefinitions().Append(text);
        grid.ColumnDefinitions().Append(control);

        StackPanel labels;
        labels.VerticalAlignment(VerticalAlignment::Center);
        TextBlock headerText;
        headerText.Text(header);
        headerText.TextWrapping(TextWrapping::WrapWholeWords);
        labels.Children().Append(headerText);
        if (!description.empty())
        {
            TextBlock descriptionText;
            descriptionText.Text(description);
            descriptionText.TextWrapping(TextWrapping::WrapWholeWords);
            descriptionText.Style(ThemeStyle(L"CaptionTextBlockStyle"));
            descriptionText.Foreground(ThemeBrush(L"TextFillColorSecondaryBrush"));
            labels.Children().Append(descriptionText);
        }
        grid.Children().Append(labels);

        if (auto element = editor.try_as<FrameworkElement>())
        {
            element.VerticalAlignment(VerticalAlignment::Center);
            Automation::AutomationProperties::SetName(element, header);
        }
        Grid::SetColumn(editor.as<FrameworkElement>(), 1);
        grid.Children().Append(editor);

        Border card;
        card.Padding(ThicknessHelper::FromLengths(16, 12, 16, 12));
        card.MinHeight(64);
        card.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        card.BorderThickness(ThicknessHelper::FromUniformLength(1));
        card.Background(ThemeBrush(L"CardBackgroundFillColorDefaultBrush"));
        card.BorderBrush(ThemeBrush(L"CardStrokeColorDefaultBrush"));
        card.Child(grid);
        group.Children().Append(card);
        return card;
    }

    FrameworkElement AddCard(Panel const& group, std::wstring_view headerKey, std::wstring_view descriptionKey,
                             UIElement const& editor)
    {
        return AddTextCard(group, Strings::Get(headerKey), descriptionKey.empty() ? hstring{} : Strings::Get(descriptionKey), editor);
    }

    ToggleSwitch MakeToggle(bool on, std::function<void(bool)> changed)
    {
        ToggleSwitch toggle;
        toggle.IsOn(on);
        toggle.MinWidth(0);
        toggle.Toggled([toggle, changed = std::move(changed)](auto&&, auto&&) {
            if (!IsLoading())
            {
                changed(toggle.IsOn());
            }
        });
        return toggle;
    }

    NumberBox MakeNumber(int value, int min, int max, std::function<void(int)> changed, int step)
    {
        NumberBox box;
        box.Minimum(min);
        box.Maximum(max);
        box.SmallChange(step);
        box.LargeChange(step * 10.0);
        box.Value(value);
        box.MinWidth(140);
        box.SpinButtonPlacementMode(NumberBoxSpinButtonPlacementMode::Compact);
        box.ValidationMode(NumberBoxValidationMode::InvalidInputOverwritten);
        box.ValueChanged([changed = std::move(changed)](NumberBox const& sender, NumberBoxValueChangedEventArgs const& args) {
            if (IsLoading())
            {
                return;
            }
            if (std::isnan(args.NewValue()))
            {
                // Cleared: restore the previous value instead of writing an empty key.
                if (!std::isnan(args.OldValue()))
                {
                    sender.Value(args.OldValue());
                }
                return;
            }
            const auto rounded = std::lround(args.NewValue());
            if (static_cast<double>(rounded) != args.NewValue())
            {
                sender.Value(static_cast<double>(rounded));
                return;
            }
            changed(static_cast<int>(rounded));
        });
        return box;
    }

    void SetNumber(NumberBox const& box, int value)
    {
        if (box.Value() != value)
        {
            box.Value(value);
        }
    }

    ComboBox MakeChoice(std::vector<hstring> const& labels, int selected, std::function<void(int)> changed)
    {
        ComboBox combo;
        for (auto const& label : labels)
        {
            combo.Items().Append(box_value(label));
        }
        combo.SelectedIndex(selected);
        combo.MinWidth(200);
        combo.SelectionChanged([combo, changed = std::move(changed)](auto&&, auto&&) {
            if (!IsLoading() && combo.SelectedIndex() >= 0)
            {
                changed(combo.SelectedIndex());
            }
        });
        return combo;
    }

    TextBox MakeText(std::string_view text, std::function<void(std::string)> changed)
    {
        TextBox box;
        box.Text(ToUiText(text));
        box.MinWidth(240);
        box.TextChanged([box, changed = std::move(changed)](auto&&, auto&&) {
            if (!IsLoading())
            {
                changed(FromUiText(box.Text()));
            }
        });
        return box;
    }
}
