#pragma once

namespace AcSrvApp::Dialogs
{
    // Asks for a Server Preset name. Returns an empty string when cancelled.
    winrt::Windows::Foundation::IAsyncOperation<winrt::hstring> PromptForName(winrt::Microsoft::UI::Xaml::XamlRoot root,
                                                                               winrt::hstring title,
                                                                               winrt::hstring initialName);

    // Asks the user to confirm a destructive action.
    winrt::Windows::Foundation::IAsyncOperation<bool> Confirm(winrt::Microsoft::UI::Xaml::XamlRoot root,
                                                              winrt::hstring title,
                                                              winrt::hstring message,
                                                              winrt::hstring confirmText);

    winrt::Windows::Foundation::IAsyncAction ShowError(winrt::Microsoft::UI::Xaml::XamlRoot root, winrt::hstring message);
}
