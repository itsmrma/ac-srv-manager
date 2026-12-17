#include "pch.h"
#include "LibraryUi.h"

#include "FilePickers.h"
#include "Strings.h"
#include "UiHelpers.h"

namespace AcSrvApp::LibraryUi
{
    using namespace winrt::Microsoft::UI::Xaml;
    using namespace winrt::Microsoft::UI::Xaml::Controls;
    using ::AcSrvApp::Strings::Format;
    using ::AcSrvApp::Strings::Get;

    std::optional<std::filesystem::path> PickFolder(XamlRoot const& xamlRoot, std::optional<std::filesystem::path> const& initialFolder)
    {
        return FilePickers::PickFolder(xamlRoot, Get(std::wstring_view{L"GameRoot_PickerTitle"}), initialFolder);
    }

    winrt::hstring DescribeContents(ac_srv::core::library::GameRootInspection const& inspection)
    {
        return Format(L"GameRoot_Contents", {std::to_wstring(inspection.car_count), std::to_wstring(inspection.track_count)});
    }

    winrt::hstring DescribeValidity(ac_srv::core::library::GameRootInspection const& inspection)
    {
        if (!inspection.has_content_folders) return Get(std::wstring_view{L"GameRoot_MissingContent"});
        if (!inspection.has_server_executable) return Get(std::wstring_view{L"GameRoot_MissingServer"});
        return Get(std::wstring_view{L"GameRoot_Valid"});
    }

    UIElement InstallationRow(ac_srv::core::library::GameRootInspection const& inspection)
    {
        Grid row;
        row.Padding(ThicknessHelper::FromLengths(0, 8, 0, 8));
        row.ColumnSpacing(12);
        ColumnDefinition iconColumn;
        iconColumn.Width(GridLengthHelper::Auto());
        row.ColumnDefinitions().Append(iconColumn);
        row.ColumnDefinitions().Append(ColumnDefinition{});

        FontIcon icon;
        icon.Glyph(inspection.is_valid() ? L"\uE73E" : L"\uE7BA"); // CheckMark / Warning
        icon.VerticalAlignment(VerticalAlignment::Center);
        row.Children().Append(icon);

        StackPanel text;
        Grid::SetColumn(text, 1);
        TextBlock path;
        path.Text(inspection.path.wstring());
        path.TextWrapping(TextWrapping::Wrap);
        path.Style(Ui::ThemeStyle(L"BodyStrongTextBlockStyle"));
        TextBlock details;
        details.Text(DescribeContents(inspection) + L" \u00B7 " + DescribeValidity(inspection));
        details.Style(Ui::ThemeStyle(L"CaptionTextBlockStyle"));
        details.Foreground(Ui::ThemeBrush(L"TextFillColorSecondaryBrush"));
        text.Children().Append(path);
        text.Children().Append(details);
        row.Children().Append(text);
        return row;
    }
}
