#include "pch.h"
#include "RuntimeUi.h"

#include "ServerRuntimeService.h"
#include "Strings.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::Strings::Format;
using ::AcSrvApp::Strings::Get;

namespace AcSrvApp::RuntimeUi
{
    namespace
    {
        Media::Brush Lookup(wchar_t const* key)
        {
            return Application::Current().Resources().Lookup(box_value(key)).as<Media::Brush>();
        }
    }

    hstring StatusText(std::string const& presetId)
    {
        auto& runtime = ServerRuntimeService::Current();
        if (runtime.IsBusy(presetId))
        {
            return Get(std::wstring_view{L"Runtime_StatusBusy"});
        }
        switch (runtime.State(presetId).status)
        {
        case ac_srv::core::InstanceStatus::Running: return Get(std::wstring_view{L"Runtime_StatusRunning"});
        case ac_srv::core::InstanceStatus::Error: return Get(std::wstring_view{L"Runtime_StatusError"});
        case ac_srv::core::InstanceStatus::Stopped: break;
        }
        return Get(std::wstring_view{L"Runtime_StatusStopped"});
    }

    Media::Brush StatusBrush(std::string const& presetId)
    {
        auto& runtime = ServerRuntimeService::Current();
        if (runtime.IsBusy(presetId))
        {
            return Lookup(L"AccentFillColorDefaultBrush");
        }
        switch (runtime.State(presetId).status)
        {
        case ac_srv::core::InstanceStatus::Running: return Lookup(L"SystemFillColorSuccessBrush");
        case ac_srv::core::InstanceStatus::Error: return Lookup(L"SystemFillColorCriticalBrush");
        case ac_srv::core::InstanceStatus::Stopped: break;
        }
        return Lookup(L"ControlStrongFillColorDisabledBrush");
    }

    UIElement StatusPill(std::string const& presetId)
    {
        StackPanel pill;
        pill.Orientation(Orientation::Horizontal);
        pill.Spacing(6);
        pill.VerticalAlignment(VerticalAlignment::Center);
        Shapes::Ellipse dot;
        dot.Width(8);
        dot.Height(8);
        dot.VerticalAlignment(VerticalAlignment::Center);
        dot.Fill(StatusBrush(presetId));
        TextBlock text;
        text.Text(StatusText(presetId));
        text.VerticalAlignment(VerticalAlignment::Center);
        text.Style(Application::Current().Resources().Lookup(box_value(L"CaptionTextBlockStyle")).as<Style>());
        pill.Children().Append(dot);
        pill.Children().Append(text);
        return pill;
    }

    hstring RunningSummary(std::size_t count)
    {
        if (count == 0)
        {
            return Get(std::wstring_view{L"Runtime_NoneRunning"});
        }
        if (count == 1)
        {
            return Get(std::wstring_view{L"Runtime_OneRunning"});
        }
        return Format(L"Runtime_ManyRunning", to_hstring(count));
    }
}
