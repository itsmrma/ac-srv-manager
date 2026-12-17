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

    winrt::hstring Format(std::wstring_view key, winrt::hstring const& arg0)
    {
        std::wstring text{Get(key)};
        if (const auto pos = text.find(L"{0}"); pos != std::wstring::npos)
        {
            text.replace(pos, 3, arg0);
        }
        return winrt::hstring{text};
    }
}
