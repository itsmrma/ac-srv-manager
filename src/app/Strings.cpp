#include "pch.h"
#include "Strings.h"

namespace AcSrvApp::Strings
{
    namespace
    {
        winrt::Microsoft::Windows::ApplicationModel::Resources::ResourceLoader& Loader()
        {
            static winrt::Microsoft::Windows::ApplicationModel::Resources::ResourceLoader loader;
            return loader;
        }
    }

    winrt::hstring Get(std::wstring_view key)
    {
        return Loader().GetString(winrt::hstring{key});
    }

    winrt::hstring Get(std::string_view key)
    {
        return Get(std::wstring_view{winrt::to_hstring(key)});
    }

    winrt::hstring Format(std::wstring_view key, std::initializer_list<std::wstring_view> args)
    {
        std::wstring text{Get(key)};
        int index = 0;
        for (const auto arg : args)
        {
            const auto token = L"{" + std::to_wstring(index++) + L"}";
            if (const auto pos = text.find(token); pos != std::wstring::npos)
            {
                text.replace(pos, token.size(), arg);
            }
        }
        return winrt::hstring{text};
    }

    winrt::hstring Format(std::wstring_view key, winrt::hstring const& arg0)
    {
        return Format(key, {std::wstring_view{arg0}});
    }
}
