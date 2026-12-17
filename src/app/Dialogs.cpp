#include "pch.h"
#include "Dialogs.h"

#include "Strings.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;

namespace AcSrvApp::Dialogs
{
    Windows::Foundation::IAsyncOperation<hstring> PromptForName(XamlRoot root, hstring title, hstring initialName)
    {
        TextBox nameBox;
        nameBox.Text(initialName);
        nameBox.PlaceholderText(Strings::Get(std::wstring_view{L"Preset_NamePlaceholder"}));
        nameBox.SelectAll();

        ContentDialog dialog;
        dialog.XamlRoot(root);
        dialog.Title(box_value(title));
        dialog.Content(nameBox);
        dialog.PrimaryButtonText(Strings::Get(std::wstring_view{L"Dialog_Ok"}));
        dialog.CloseButtonText(Strings::Get(std::wstring_view{L"Dialog_Cancel"}));
        dialog.DefaultButton(ContentDialogButton::Primary);
        dialog.IsPrimaryButtonEnabled(!initialName.empty());
        nameBox.TextChanged([dialog, nameBox](auto&&, auto&&) {
            std::wstring_view const text{nameBox.Text()};
            dialog.IsPrimaryButtonEnabled(text.find_first_not_of(L' ') != std::wstring_view::npos);
        });

        auto const result = co_await dialog.ShowAsync();
        co_return result == ContentDialogResult::Primary ? nameBox.Text() : hstring{};
    }

    Windows::Foundation::IAsyncOperation<bool> Confirm(XamlRoot root, hstring title, hstring message, hstring confirmText)
    {
        ContentDialog dialog;
        dialog.XamlRoot(root);
        dialog.Title(box_value(title));
        TextBlock body;
        body.Text(message);
        body.TextWrapping(TextWrapping::WrapWholeWords);
        dialog.Content(body);
        dialog.PrimaryButtonText(confirmText);
        dialog.CloseButtonText(Strings::Get(std::wstring_view{L"Dialog_Cancel"}));
        dialog.DefaultButton(ContentDialogButton::Close);
        co_return co_await dialog.ShowAsync() == ContentDialogResult::Primary;
    }

    Windows::Foundation::IAsyncAction ShowError(XamlRoot root, hstring message)
    {
        if (!root)
        {
            co_return;
        }
        ContentDialog dialog;
        dialog.XamlRoot(root);
        dialog.Title(box_value(Strings::Get(std::wstring_view{L"Dialog_ErrorTitle"})));
        TextBlock body;
        body.Text(message);
        body.TextWrapping(TextWrapping::WrapWholeWords);
        dialog.Content(body);
        dialog.CloseButtonText(Strings::Get(std::wstring_view{L"Dialog_Ok"}));
        co_await dialog.ShowAsync();
    }
}
