#pragma once

#include <cstddef>
#include <string>

// Presentation of Server Instance status shared by the title bar, the Dashboard, the Live
// Console page and the System Tray.
namespace AcSrvApp::RuntimeUi
{
    // "Stopped", "Running", "Error", or "Working..." while a start or stop is in progress.
    winrt::hstring StatusText(std::string const& presetId);

    // Status colour: grey, green, red, or the accent colour while busy.
    winrt::Microsoft::UI::Xaml::Media::Brush StatusBrush(std::string const& presetId);

    // A small coloured dot followed by the status text.
    winrt::Microsoft::UI::Xaml::UIElement StatusPill(std::string const& presetId);

    // "No servers running", "1 server running", "3 servers running".
    winrt::hstring RunningSummary(std::size_t count);
}
