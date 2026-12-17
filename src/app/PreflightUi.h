#pragma once

#include <ac_srv/core/preflight.hpp>

#include <string>

namespace AcSrvApp::PreflightUi
{
    // Runs the Preflight Check on a preset's configuration against the current Mod Library, the
    // Game Root and the other Server Presets (local ports are probed for a launch).
    ac_srv::core::PreflightReport Run(ac_srv::core::PresetConfig const& config, std::string const& presetId,
                                      ac_srv::core::PreflightTarget target);

    // The issue's localized message with its arguments filled in.
    winrt::hstring Message(ac_srv::core::PreflightIssue const& issue);

    // "2 errors, 1 warning" or "No problems found".
    winrt::hstring Summary(ac_srv::core::PreflightReport const& report);

    // A list row: severity icon, message and the page where the issue is fixed.
    winrt::Microsoft::UI::Xaml::UIElement IssueRow(ac_srv::core::PreflightIssue const& issue);

    // A read-only list of the issues for dialogs.
    winrt::Microsoft::UI::Xaml::UIElement IssueList(ac_srv::core::PreflightReport const& report);
}
