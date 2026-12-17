#pragma once

#include <ac_srv/core/library/game_root.hpp>
#include <ac_srv/core/library/mod_library.hpp>

#include <filesystem>
#include <initializer_list>
#include <optional>

namespace AcSrvApp::LibraryUi
{
    // Loads a resource string and replaces {0}, {1}, ... with the arguments.
    winrt::hstring Format(std::wstring_view key, std::initializer_list<std::wstring_view> args);

    // Modal Windows folder picker owned by the window hosting xamlRoot.
    std::optional<std::filesystem::path> PickFolder(winrt::Microsoft::UI::Xaml::XamlRoot const& xamlRoot,
                                                    std::optional<std::filesystem::path> const& initialFolder);

    // "196 cars · 27 tracks" style summary of a candidate Game Root.
    winrt::hstring DescribeContents(ac_srv::core::library::GameRootInspection const& inspection);

    // Why a folder is not a usable Game Root, or the "valid" confirmation.
    winrt::hstring DescribeValidity(ac_srv::core::library::GameRootInspection const& inspection);

    // Builds a list row showing a detected installation (path, counts, acServer.exe check).
    winrt::Microsoft::UI::Xaml::UIElement InstallationRow(ac_srv::core::library::GameRootInspection const& inspection);
}
