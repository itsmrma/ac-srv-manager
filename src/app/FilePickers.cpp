#include "pch.h"
#include "FilePickers.h"

#include <ShObjIdl_core.h>
#include <winrt/Microsoft.UI.Content.h>
#include <winrt/Microsoft.UI.Interop.h>

namespace AcSrvApp::FilePickers
{
    namespace
    {
        HWND OwnerOf(winrt::Microsoft::UI::Xaml::XamlRoot const& xamlRoot)
        {
            return xamlRoot ? winrt::Microsoft::UI::GetWindowFromWindowId(xamlRoot.ContentIslandEnvironment().AppWindowId()) : nullptr;
        }

        void Configure(IFileDialog* dialog, winrt::hstring const& title, std::vector<Filter> const& filters, std::wstring const& fileName)
        {
            std::vector<COMDLG_FILTERSPEC> specs;
            for (auto const& [name, pattern] : filters)
            {
                specs.push_back({name.c_str(), pattern.c_str()});
            }
            if (!specs.empty())
            {
                winrt::check_hresult(dialog->SetFileTypes(static_cast<UINT>(specs.size()), specs.data()));
            }
            dialog->SetTitle(title.c_str());
            if (!fileName.empty())
            {
                dialog->SetFileName(fileName.c_str());
            }
        }

        std::optional<std::filesystem::path> Show(IFileDialog* dialog, HWND owner)
        {
            if (FAILED(dialog->Show(owner)))
            {
                return std::nullopt; // cancelled
            }
            winrt::com_ptr<IShellItem> item;
            winrt::check_hresult(dialog->GetResult(item.put()));
            PWSTR path = nullptr;
            winrt::check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
            std::filesystem::path result{path};
            ::CoTaskMemFree(path);
            return result;
        }
    }

    namespace
    {
        void SetInitialFolder(IFileDialog* dialog, std::optional<std::filesystem::path> const& initialFolder)
        {
            if (initialFolder && !initialFolder->empty())
            {
                winrt::com_ptr<IShellItem> folder;
                if (SUCCEEDED(::SHCreateItemFromParsingName(initialFolder->c_str(), nullptr, IID_PPV_ARGS(folder.put()))))
                {
                    dialog->SetFolder(folder.get());
                }
            }
        }
    }

    std::optional<std::filesystem::path> PickFolder(winrt::Microsoft::UI::Xaml::XamlRoot const& xamlRoot, winrt::hstring const& title,
                                                    std::optional<std::filesystem::path> const& initialFolder)
    {
        auto dialog = winrt::create_instance<IFileOpenDialog>(CLSID_FileOpenDialog);
        FILEOPENDIALOGOPTIONS options{};
        winrt::check_hresult(dialog->GetOptions(&options));
        winrt::check_hresult(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST));
        dialog->SetTitle(title.c_str());
        SetInitialFolder(dialog.get(), initialFolder);
        return Show(dialog.get(), OwnerOf(xamlRoot));
    }

    std::optional<std::filesystem::path> PickOpenFile(winrt::Microsoft::UI::Xaml::XamlRoot const& xamlRoot, winrt::hstring const& title,
                                                      std::vector<Filter> const& filters,
                                                      std::optional<std::filesystem::path> const& initialFolder, std::wstring const& fileName)
    {
        auto dialog = winrt::create_instance<IFileOpenDialog>(CLSID_FileOpenDialog);
        FILEOPENDIALOGOPTIONS options{};
        winrt::check_hresult(dialog->GetOptions(&options));
        winrt::check_hresult(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST));
        Configure(dialog.get(), title, filters, fileName);
        SetInitialFolder(dialog.get(), initialFolder);
        return Show(dialog.get(), OwnerOf(xamlRoot));
    }

    std::optional<std::filesystem::path> PickSaveFile(winrt::Microsoft::UI::Xaml::XamlRoot const& xamlRoot, winrt::hstring const& title,
                                                      std::vector<Filter> const& filters, std::wstring const& fileName,
                                                      std::wstring const& defaultExtension)
    {
        auto dialog = winrt::create_instance<IFileSaveDialog>(CLSID_FileSaveDialog);
        FILEOPENDIALOGOPTIONS options{};
        winrt::check_hresult(dialog->GetOptions(&options));
        winrt::check_hresult(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT));
        Configure(dialog.get(), title, filters, fileName);
        dialog->SetDefaultExtension(defaultExtension.c_str());
        return Show(dialog.get(), OwnerOf(xamlRoot));
    }
}
