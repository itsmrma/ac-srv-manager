#pragma once

#include <initializer_list>
#include <string_view>

namespace AcSrvApp::Strings
{
    // Loads an English UI string from Strings/en-US/Resources.resw (via resources.pri).
    winrt::hstring Get(std::wstring_view key);

    // Same, for keys provided by ac_srv_core as UTF-8.
    winrt::hstring Get(std::string_view key);

    // Replaces "{0}", "{1}", ... in the resource string with the given arguments.
    winrt::hstring Format(std::wstring_view key, std::initializer_list<std::wstring_view> args);

    // Convenience overload replacing "{0}" with a single hstring argument.
    winrt::hstring Format(std::wstring_view key, winrt::hstring const& arg0);
}
