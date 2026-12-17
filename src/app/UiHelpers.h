#pragma once

#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.Foundation.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace AcSrvApp::Ui
{
    inline winrt::Microsoft::UI::Xaml::Media::Brush ThemeBrush(wchar_t const* key)
    {
        return winrt::Microsoft::UI::Xaml::Application::Current()
            .Resources()
            .Lookup(winrt::box_value(key))
            .as<winrt::Microsoft::UI::Xaml::Media::Brush>();
    }

    inline winrt::Microsoft::UI::Xaml::Style ThemeStyle(wchar_t const* key)
    {
        return winrt::Microsoft::UI::Xaml::Application::Current()
            .Resources()
            .Lookup(winrt::box_value(key))
            .as<winrt::Microsoft::UI::Xaml::Style>();
    }

    // Decodes the image only when the element is realized, at roughly the size it is shown.
    inline winrt::Microsoft::UI::Xaml::Media::ImageSource LoadImage(std::filesystem::path const& file, int32_t decodeWidth)
    {
        if (file.empty()) return nullptr;
        winrt::Microsoft::UI::Xaml::Media::Imaging::BitmapImage bitmap;
        bitmap.DecodePixelWidth(decodeWidth);
        bitmap.UriSource(winrt::Windows::Foundation::Uri{L"file:///" + file.generic_wstring()});
        return bitmap;
    }

    inline winrt::Microsoft::UI::Xaml::Controls::TextBlock SecondaryText(winrt::hstring const& text, bool noWrap = false)
    {
        winrt::Microsoft::UI::Xaml::Controls::TextBlock block;
        block.Text(text);
        block.Style(ThemeStyle(L"CaptionTextBlockStyle"));
        block.Foreground(ThemeBrush(L"TextFillColorSecondaryBrush"));
        block.TextTrimming(winrt::Microsoft::UI::Xaml::TextTrimming::CharacterEllipsis);
        if (noWrap)
        {
            block.TextWrapping(winrt::Microsoft::UI::Xaml::TextWrapping::NoWrap);
        }
        return block;
    }

    inline winrt::Microsoft::UI::Xaml::Controls::TextBlock StrongText(winrt::hstring const& text)
    {
        winrt::Microsoft::UI::Xaml::Controls::TextBlock block;
        block.Text(text);
        block.Style(ThemeStyle(L"BodyStrongTextBlockStyle"));
        block.TextTrimming(winrt::Microsoft::UI::Xaml::TextTrimming::CharacterEllipsis);
        return block;
    }

    inline std::string LowerAscii(std::string text)
    {
        std::ranges::transform(text, text.begin(), [](char ch) { return static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); });
        return text;
    }

    inline bool SameId(std::string const& a, std::string const& b)
    {
        return LowerAscii(a) == LowerAscii(b);
    }

    inline std::wstring JoinUtf8(std::vector<std::string> const& items, std::wstring_view separator)
    {
        std::wstring joined;
        for (auto const& item : items)
        {
            if (!joined.empty()) joined += separator;
            joined += winrt::to_hstring(item);
        }
        return joined;
    }
}
