#include "pch.h"
#include "LibraryUi.h"

#include "Strings.h"

#include <ShObjIdl_core.h>
#include <winrt/Microsoft.UI.Content.h>
#include <winrt/Microsoft.UI.Interop.h>

namespace AcSrvApp::LibraryUi
{
    using namespace winrt::Microsoft::UI::Xaml;
    using namespace winrt::Microsoft::UI::Xaml::Controls;
    using ::AcSrvApp::Strings::Get;

    namespace
    {
        winrt::hstring Replace(winrt::hstring const& text, std::wstring_view token, std::wstring_view value)
        {
            std::wstring result{text};
            if (const auto pos = result.find(token); pos != std::wstring::npos) result.replace(pos, token.size(), value);
            return winrt::hstring{result};
        }
    }

    winrt::hstring Format(std::wstring_view key, std::initializer_list<std::wstring_view> args)
    {
        auto text = Get(key);
        int index = 0;
        for (const auto arg : args)
        {
            text = Replace(text, L"{" + std::to_wstring(index++) + L"}", arg);
        }
        return text;
    }

    std::optional<std::filesystem::path> PickFolder(XamlRoot const& xamlRoot, std::optional<std::filesystem::path> const& initialFolder)
    {
        HWND owner = nullptr;
        if (xamlRoot)
        {
            owner = winrt::Microsoft::UI::GetWindowFromWindowId(xamlRoot.ContentIslandEnvironment().AppWindowId());
        }

        auto dialog = winrt::create_instance<IFileOpenDialog>(CLSID_FileOpenDialog);
        FILEOPENDIALOGOPTIONS options{};
        winrt::check_hresult(dialog->GetOptions(&options));
        winrt::check_hresult(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST));
        const auto title = Get(std::wstring_view{L"GameRoot_PickerTitle"});
        dialog->SetTitle(title.c_str());
        if (initialFolder && !initialFolder->empty())
        {
            winrt::com_ptr<IShellItem> folder;
            if (SUCCEEDED(::SHCreateItemFromParsingName(initialFolder->c_str(), nullptr, IID_PPV_ARGS(folder.put()))))
            {
                dialog->SetFolder(folder.get());
            }
        }

        if (FAILED(dialog->Show(owner))) return std::nullopt; // cancelled

        winrt::com_ptr<IShellItem> item;
        winrt::check_hresult(dialog->GetResult(item.put()));
        PWSTR path = nullptr;
        winrt::check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
        std::filesystem::path result{path};
        ::CoTaskMemFree(path);
        return result;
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
        path.Style(Application::Current().Resources().Lookup(winrt::box_value(L"BodyStrongTextBlockStyle")).as<Style>());
        TextBlock details;
        details.Text(DescribeContents(inspection) + L" \u00B7 " + DescribeValidity(inspection));
        details.Style(Application::Current().Resources().Lookup(winrt::box_value(L"CaptionTextBlockStyle")).as<Style>());
        details.Foreground(Application::Current().Resources().Lookup(winrt::box_value(L"TextFillColorSecondaryBrush")).as<winrt::Microsoft::UI::Xaml::Media::Brush>());
        text.Children().Append(path);
        text.Children().Append(details);
        row.Children().Append(text);
        return row;
    }
}
