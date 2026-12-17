#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace AcSrvApp::FilePickers
{
    // Display name and pattern list of a file type filter, e.g. {L"INI", L"*.ini"}.
    using Filter = std::pair<std::wstring, std::wstring>;

    // Modal "open file" dialog owned by the window hosting xamlRoot. nullopt when cancelled.
    std::optional<std::filesystem::path> PickOpenFile(winrt::Microsoft::UI::Xaml::XamlRoot const& xamlRoot,
                                                      winrt::hstring const& title, std::vector<Filter> const& filters,
                                                      std::optional<std::filesystem::path> const& initialFolder = std::nullopt,
                                                      std::wstring const& fileName = {});

    // Modal folder picker. nullopt when cancelled.
    std::optional<std::filesystem::path> PickFolder(winrt::Microsoft::UI::Xaml::XamlRoot const& xamlRoot, winrt::hstring const& title,
                                                    std::optional<std::filesystem::path> const& initialFolder = std::nullopt);

    // Modal "save file" dialog. nullopt when cancelled.
    std::optional<std::filesystem::path> PickSaveFile(winrt::Microsoft::UI::Xaml::XamlRoot const& xamlRoot,
                                                      winrt::hstring const& title, std::vector<Filter> const& filters,
                                                      std::wstring const& fileName, std::wstring const& defaultExtension);
}
