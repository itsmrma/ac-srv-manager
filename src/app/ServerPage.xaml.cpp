#include "pch.h"
#include "ServerPage.xaml.h"
#if __has_include("ServerPage.g.cpp")
#include "ServerPage.g.cpp"
#endif

#include "Strings.h"
#include "UiHelpers.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Input.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Networking.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.Web.Http.h>

#include <ac_srv/core/config/blacklist.hpp>
#include <ac_srv/core/config/join_link.hpp>

#include <cmath>
#include <string>
#include <optional>

using namespace winrt;
using Windows::Foundation::IInspectable;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
using ::AcSrvApp::Strings::Format;
using ::AcSrvApp::Strings::Get;
using ac_srv::core::PresetConfig;
using ac_srv::core::ServerSettingGroup;
using ac_srv::core::ServerSettingKind;

namespace
{
    // Plain-text public IP lookup used only when the user asks for it.
    constexpr wchar_t kPublicIpService[] = L"https://api.ipify.org";

    // The join address typed or looked up during this session (not persisted).
    std::wstring& JoinAddress()
    {
        static std::wstring address;
        return address;
    }

    template <typename T>
    T Resource(wchar_t const* key)
    {
        return Application::Current().Resources().Lookup(box_value(key)).as<T>();
    }

    std::wstring_view GroupResource(ServerSettingGroup group)
    {
        switch (group)
        {
        case ServerSettingGroup::IdentityAccess: return L"Server_Group_IdentityAccess";
        case ServerSettingGroup::Network: return L"Server_Group_Network";
        case ServerSettingGroup::Plugins: return L"Server_Group_Plugins";
        }
        return {};
    }

    hstring SettingString(ac_srv::core::ServerSetting const& setting, std::string_view suffix = {})
    {
        return Get(std::string_view{"Server_" + std::string{setting.key} + std::string{suffix}});
    }

    std::uint16_t PortOr(std::string_view server_cfg, std::string_view key, std::uint16_t fallback)
    {
        auto const value = ac_srv::core::server_setting_value(server_cfg, key);
        if (auto const* setting = ac_srv::core::find_server_setting(key); setting && ac_srv::core::is_valid_server_setting(*setting, value))
        {
            return static_cast<std::uint16_t>(std::stoi(value));
        }
        return fallback;
    }

    // The first IPv4 address of the adapter used for internet access, as a starting point
    // for the join address on a LAN.
    std::wstring LocalIpv4Address()
    {
        try
        {
            using namespace Windows::Networking;
            auto const profile = Connectivity::NetworkInformation::GetInternetConnectionProfile();
            auto const adapter = profile ? profile.NetworkAdapter() : nullptr;
            for (auto const& host : Connectivity::NetworkInformation::GetHostNames())
            {
                if (host.Type() != HostNameType::Ipv4 || !host.IPInformation())
                {
                    continue;
                }
                if (!adapter || host.IPInformation().NetworkAdapter().NetworkAdapterId() == adapter.NetworkAdapterId())
                {
                    return std::wstring{host.CanonicalName()};
                }
            }
        }
        catch (hresult_error const&)
        {
        }
        return {};
    }
}

namespace winrt::AcSrvApp::implementation
{
    ServerPage::ServerPage()
    {
        InitializeComponent();
        ::AcSrvApp::Ui::ChainWheelScroll(BlacklistScroll());

        HeaderText().Text(Get(std::wstring_view{L"Nav_Server"}));
        SubtitleText().Text(Get(std::wstring_view{L"Server_Subtitle"}));

        WelcomeHeader().Text(Get(std::wstring_view{L"Welcome_Header"}));
        WelcomeDescription().Text(Get(std::wstring_view{L"Welcome_Description"}));
        WelcomeBox().PlaceholderText(Get(std::wstring_view{L"Welcome_Placeholder"}));
        Automation::AutomationProperties::SetName(WelcomeBox(), Get(std::wstring_view{L"Welcome_Header"}));

        BlacklistHeader().Text(Get(std::wstring_view{L"Blacklist_Header"}));
        BlacklistDescription().Text(Get(std::wstring_view{L"Blacklist_Description"}));
        GuidBox().PlaceholderText(Get(std::wstring_view{L"Blacklist_GuidPlaceholder"}));
        Automation::AutomationProperties::SetName(GuidBox(), Get(std::wstring_view{L"Blacklist_GuidPlaceholder"}));
        BanText().Text(Get(std::wstring_view{L"Blacklist_Add"}));
        Automation::AutomationProperties::SetName(BanButton(), Get(std::wstring_view{L"Blacklist_Add"}));
        BlacklistSearch().PlaceholderText(Get(std::wstring_view{L"Blacklist_SearchPlaceholder"}));
        Automation::AutomationProperties::SetName(BlacklistSearch(), Get(std::wstring_view{L"Blacklist_SearchPlaceholder"}));
        BlacklistEmpty().Text(Get(std::wstring_view{L"Blacklist_Empty"}));

        JoinHeader().Text(Get(std::wstring_view{L"JoinLink_Header"}));
        JoinDescription().Text(Get(std::wstring_view{L"JoinLink_Description"}));
        AddressBox().Header(box_value(Get(std::wstring_view{L"JoinLink_Address"})));
        AddressBox().PlaceholderText(Get(std::wstring_view{L"JoinLink_AddressPlaceholder"}));
        PublicIpText().Text(Get(std::wstring_view{L"JoinLink_LookUpPublicIp"}));
        Automation::AutomationProperties::SetName(PublicIpButton(), Get(std::wstring_view{L"JoinLink_LookUpPublicIp"}));
        PublicIpNote().Text(Get(std::wstring_view{L"JoinLink_PublicIpNote"}));
        IncludePasswordBox().Content(box_value(Get(std::wstring_view{L"JoinLink_IncludePassword"})));
        JoinNeedsAddress().Text(Get(std::wstring_view{L"JoinLink_NeedsAddress"}));
        CopiedText().Text(Get(std::wstring_view{L"JoinLink_Copied"}));

        BuildSettings();
        BuildJoinValues();

        WelcomeBox().TextChanged([this](auto&&, auto&&) { EditWelcomeMessage(); });
        BanButton().Click([this](auto&&, auto&&) { AddToBlacklist(); });
        GuidBox().KeyDown([this](auto&&, Input::KeyRoutedEventArgs const& args) {
            if (args.Key() == Windows::System::VirtualKey::Enter)
            {
                args.Handled(true);
                AddToBlacklist();
            }
        });
        GuidBox().TextChanged([this](auto&&, auto&&) {
            // TextChanged is raised asynchronously: keep the error while the rejected text is shown.
            if (GuidBox().Text() != m_rejectedGuid)
            {
                GuidError().Visibility(Visibility::Collapsed);
            }
        });
        BlacklistSearch().TextChanged([this](auto&&, auto&&) { LoadBlacklist(); });

        if (JoinAddress().empty())
        {
            JoinAddress() = LocalIpv4Address();
        }
        AddressBox().Text(JoinAddress());
        AddressBox().TextChanged([this](auto&&, auto&&) {
            JoinAddress() = std::wstring{AddressBox().Text()};
            UpdateJoinLink();
        });
        IncludePasswordBox().Checked([this](auto&&, auto&&) { UpdateJoinLink(); });
        IncludePasswordBox().Unchecked([this](auto&&, auto&&) { UpdateJoinLink(); });
        PublicIpButton().Click([this](auto&&, auto&&) { LookUpPublicIpAsync(); });

        Loaded([this](auto&&, auto&&) {
            m_subscription = PresetSession::Current().Subscribe([this](PresetChange change) {
                if (::AcSrvApp::HasFlag(change, PresetChange::Content))
                {
                    LoadAll();
                }
                UpdateJoinLink();
            });
            LoadAll();
        });
        Unloaded([this](auto&&, auto&&) { PresetSession::Current().Unsubscribe(m_subscription); });
    }

    // ---- General & Network settings ---------------------------------------------------

    void ServerPage::BuildSettings()
    {
        auto const settings = ac_srv::core::server_settings();
        StackPanel card_content{nullptr};
        std::optional<ServerSettingGroup> group;
        m_editors.reserve(settings.size());

        for (auto const& setting : settings)
        {
            if (group != setting.group)
            {
                group = setting.group;
                Border card;
                card.Style(Resources().Lookup(box_value(L"ServerCardStyle")).as<Microsoft::UI::Xaml::Style>());
                card_content = StackPanel{};
                card_content.Spacing(4);
                TextBlock header;
                header.Text(Get(GroupResource(setting.group)));
                header.Style(Resource<Microsoft::UI::Xaml::Style>(L"SubtitleTextBlockStyle"));
                header.Margin(ThicknessHelper::FromLengths(0, 0, 0, 4));
                card_content.Children().Append(header);
                card.Child(card_content);
                SettingsHost().Children().Append(card);
            }

            Grid row;
            row.ColumnSpacing(24);
            row.Padding(ThicknessHelper::FromLengths(0, 6, 0, 6));
            row.ColumnDefinitions().Append(ColumnDefinition{});
            ColumnDefinition control_column;
            control_column.Width(GridLengthHelper::FromPixels(300));
            row.ColumnDefinitions().Append(control_column);

            StackPanel labels;
            labels.VerticalAlignment(VerticalAlignment::Center);
            TextBlock label;
            label.Text(SettingString(setting));
            labels.Children().Append(label);
            TextBlock description;
            description.Text(SettingString(setting, "_Description"));
            description.Style(Resources().Lookup(box_value(L"SecondaryTextStyle")).as<Microsoft::UI::Xaml::Style>());
            labels.Children().Append(description);
            row.Children().Append(labels);

            auto& editor = m_editors.emplace_back(SettingEditor{&setting});
            StackPanel control_host;
            control_host.VerticalAlignment(VerticalAlignment::Center);
            Grid::SetColumn(control_host, 1);
            auto const control = MakeEditor(editor);
            Automation::AutomationProperties::SetName(control, SettingString(setting));
            control_host.Children().Append(control);
            if (editor.error)
            {
                control_host.Children().Append(editor.error);
            }
            row.Children().Append(control_host);
            card_content.Children().Append(row);
        }
    }

    Control ServerPage::MakeEditor(SettingEditor& editor)
    {
        auto const key = std::string{editor.setting->key};
        switch (editor.setting->kind)
        {
        case ServerSettingKind::Text: {
            TextBox box;
            box.TextChanged([this, key](IInspectable const& sender, auto&&) { EditSetting(key, to_string(sender.as<TextBox>().Text())); });
            editor.control = box;
            break;
        }
        case ServerSettingKind::Password: {
            PasswordBox box;
            box.PasswordRevealMode(PasswordRevealMode::Peek);
            box.PasswordChanged([this, key](IInspectable const& sender, auto&&) { EditSetting(key, to_string(sender.as<PasswordBox>().Password())); });
            editor.control = box;
            break;
        }
        case ServerSettingKind::Toggle: {
            ToggleSwitch toggle;
            toggle.HorizontalAlignment(HorizontalAlignment::Right);
            toggle.Toggled([this, key](IInspectable const& sender, auto&&) { EditSetting(key, sender.as<ToggleSwitch>().IsOn() ? "1" : "0"); });
            editor.control = toggle;
            break;
        }
        case ServerSettingKind::Integer: {
            NumberBox number;
            number.Minimum(static_cast<double>(editor.setting->min));
            number.Maximum(static_cast<double>(editor.setting->max));
            number.SpinButtonPlacementMode(NumberBoxSpinButtonPlacementMode::Compact);
            number.ValidationMode(NumberBoxValidationMode::InvalidInputOverwritten);
            number.ValueChanged([this, key](NumberBox const& sender, NumberBoxValueChangedEventArgs const& args) {
                if (m_loading)
                {
                    return;
                }
                auto const value = args.NewValue();
                if (std::isnan(value))
                {
                    // Cleared: show the stored value again.
                    LoadSettings();
                    return;
                }
                auto const rounded = std::llround(value);
                if (static_cast<double>(rounded) != value)
                {
                    sender.Value(static_cast<double>(rounded));
                    return;
                }
                EditSetting(key, std::to_string(rounded));
            });
            editor.control = number;
            break;
        }
        case ServerSettingKind::Endpoint: {
            TextBox box;
            TextBlock error;
            error.Text(Get(std::wstring_view{L"Server_InvalidEndpoint"}));
            error.Style(Resource<Microsoft::UI::Xaml::Style>(L"CaptionTextBlockStyle"));
            error.Foreground(Resource<Media::Brush>(L"SystemFillColorCriticalBrush"));
            error.TextWrapping(TextWrapping::WrapWholeWords);
            error.Visibility(Visibility::Collapsed);
            auto const* setting = editor.setting;
            box.TextChanged([this, key, error, setting](IInspectable const& sender, auto&&) {
                auto const value = to_string(sender.as<TextBox>().Text());
                auto const valid = ac_srv::core::is_valid_server_setting(*setting, value);
                error.Visibility(valid ? Visibility::Collapsed : Visibility::Visible);
                if (valid)
                {
                    EditSetting(key, value);
                }
            });
            editor.control = box;
            editor.error = error;
            break;
        }
        }
        return editor.control;
    }

    void ServerPage::EditSetting(std::string_view key, std::string const& value)
    {
        auto& session = PresetSession::Current();
        if (m_loading || session.ActiveId().empty())
        {
            return;
        }
        auto const& cfg = session.Working().server_cfg;
        // Controls echo programmatic loads (TextBox raises TextChanged later): only real
        // changes reach the Draft State, so an absent key is not added with its default.
        if (ac_srv::core::server_setting_value(cfg, key) == value)
        {
            return;
        }
        session.Edit(&PresetConfig::server_cfg, ac_srv::core::set_server_setting(cfg, key, value));
    }

    // ---- Loading ----------------------------------------------------------------------

    void ServerPage::LoadAll()
    {
        LoadSettings();
        m_loading = true;
        WelcomeBox().Text(::AcSrvApp::ToUiText(PresetSession::Current().Working().welcome_message));
        m_loading = false;
        GuidError().Visibility(Visibility::Collapsed);
        LoadBlacklist();
        UpdateJoinLink();
    }

    void ServerPage::LoadSettings()
    {
        auto const& cfg = PresetSession::Current().Working().server_cfg;
        m_loading = true;
        for (auto const& editor : m_editors)
        {
            auto const value = ac_srv::core::server_setting_value(cfg, editor.setting->key);
            switch (editor.setting->kind)
            {
            case ServerSettingKind::Text:
            case ServerSettingKind::Endpoint:
                editor.control.as<TextBox>().Text(to_hstring(value));
                if (editor.error)
                {
                    editor.error.Visibility(Visibility::Collapsed);
                }
                break;
            case ServerSettingKind::Password:
                editor.control.as<PasswordBox>().Password(to_hstring(value));
                break;
            case ServerSettingKind::Toggle:
                editor.control.as<ToggleSwitch>().IsOn(value == "1");
                break;
            case ServerSettingKind::Integer:
                editor.control.as<NumberBox>().Value(ac_srv::core::is_valid_server_setting(*editor.setting, value)
                                                         ? std::stod(value)
                                                         : std::nan(""));
                break;
            }
        }
        m_loading = false;
    }

    // ---- Welcome Message ----------------------------------------------------------------

    void ServerPage::EditWelcomeMessage()
    {
        auto& session = PresetSession::Current();
        auto text = ::AcSrvApp::FromUiText(WelcomeBox().Text());
        if (m_loading || session.ActiveId().empty() || text == session.Working().welcome_message)
        {
            return;
        }
        session.Edit(&PresetConfig::welcome_message, text);
        session.Edit(&PresetConfig::server_cfg, ac_srv::core::wire_welcome_message(session.Working().server_cfg, text));
    }

    // ---- Blacklist ----------------------------------------------------------------------

    void ServerPage::LoadBlacklist()
    {
        auto const blacklist = ac_srv::core::Blacklist::parse(PresetSession::Current().Working().blacklist);
        auto const matches = blacklist.search(to_string(BlacklistSearch().Text()));

        BlacklistCount().Text(Format(L"Blacklist_Count", to_hstring(blacklist.entries().size())));
        BlacklistEmpty().Visibility(blacklist.entries().empty() ? Visibility::Visible : Visibility::Collapsed);

        auto items = BlacklistItems().Children();
        items.Clear();
        auto const mono = Resources().Lookup(box_value(L"MonoFont")).as<Media::FontFamily>();
        auto const secondary = Resources().Lookup(box_value(L"SecondaryTextStyle")).as<Microsoft::UI::Xaml::Style>();
        for (auto const& entry : matches)
        {
            Grid row;
            row.ColumnSpacing(12);
            row.Padding(ThicknessHelper::FromLengths(4, 2, 0, 2));
            ColumnDefinition text_column;
            row.ColumnDefinitions().Append(text_column);
            ColumnDefinition button_column;
            button_column.Width(GridLengthHelper::Auto());
            row.ColumnDefinitions().Append(button_column);

            StackPanel text;
            text.Orientation(Orientation::Horizontal);
            text.Spacing(12);
            text.VerticalAlignment(VerticalAlignment::Center);
            TextBlock guid;
            guid.Text(to_hstring(entry));
            guid.FontFamily(mono);
            guid.IsTextSelectionEnabled(true);
            text.Children().Append(guid);
            if (!ac_srv::core::is_valid_steam64_guid(entry))
            {
                TextBlock warning;
                warning.Text(Get(std::wstring_view{L"Blacklist_InvalidEntry"}));
                warning.Style(secondary);
                warning.Foreground(Resource<Media::Brush>(L"SystemFillColorCautionBrush"));
                text.Children().Append(warning);
            }
            row.Children().Append(text);

            Button remove;
            Grid::SetColumn(remove, 1);
            FontIcon icon;
            icon.Glyph(L"\uE74D"); // Delete
            icon.FontSize(14);
            remove.Content(icon);
            auto const label = Get(std::wstring_view{L"Blacklist_Remove"});
            ToolTipService::SetToolTip(remove, box_value(label));
            Automation::AutomationProperties::SetName(remove, label + L" " + to_hstring(entry));
            remove.Click([this, entry](auto&&, auto&&) { RemoveFromBlacklist(entry); });
            row.Children().Append(remove);

            items.Append(row);
        }
    }

    void ServerPage::AddToBlacklist()
    {
        auto& session = PresetSession::Current();
        if (session.ActiveId().empty())
        {
            return;
        }
        auto blacklist = ac_srv::core::Blacklist::parse(session.Working().blacklist);
        switch (blacklist.add(to_string(GuidBox().Text())))
        {
        case ac_srv::core::BlacklistAddResult::Added:
            session.Edit(&PresetConfig::blacklist, blacklist.render());
            GuidBox().Text(L"");
            GuidError().Visibility(Visibility::Collapsed);
            LoadBlacklist();
            break;
        case ac_srv::core::BlacklistAddResult::Invalid:
            m_rejectedGuid = GuidBox().Text();
            GuidError().Text(Get(std::wstring_view{L"Blacklist_Invalid"}));
            GuidError().Visibility(Visibility::Visible);
            break;
        case ac_srv::core::BlacklistAddResult::Duplicate:
            m_rejectedGuid = GuidBox().Text();
            GuidError().Text(Get(std::wstring_view{L"Blacklist_Duplicate"}));
            GuidError().Visibility(Visibility::Visible);
            break;
        }
    }

    void ServerPage::RemoveFromBlacklist(std::string const& entry)
    {
        auto& session = PresetSession::Current();
        auto blacklist = ac_srv::core::Blacklist::parse(session.Working().blacklist);
        if (blacklist.remove(entry))
        {
            session.Edit(&PresetConfig::blacklist, blacklist.render());
        }
        LoadBlacklist();
    }

    // ---- Join Link ----------------------------------------------------------------------

    void ServerPage::BuildJoinValues()
    {
        auto const mono = Resources().Lookup(box_value(L"MonoFont")).as<Media::FontFamily>();
        for (auto const* label : {L"JoinLink_Link", L"JoinLink_GameAddress", L"JoinLink_HttpAddress"})
        {
            Grid row;
            row.ColumnSpacing(8);
            row.ColumnDefinitions().Append(ColumnDefinition{});
            ColumnDefinition button_column;
            button_column.Width(GridLengthHelper::Auto());
            row.ColumnDefinitions().Append(button_column);

            TextBox value;
            value.IsReadOnly(true);
            value.FontFamily(mono);
            value.Header(box_value(Get(std::wstring_view{label})));
            Automation::AutomationProperties::SetName(value, Get(std::wstring_view{label}));
            row.Children().Append(value);

            Button copy;
            Grid::SetColumn(copy, 1);
            copy.VerticalAlignment(VerticalAlignment::Bottom);
            StackPanel content;
            content.Orientation(Orientation::Horizontal);
            content.Spacing(6);
            FontIcon icon;
            icon.Glyph(L"\uE8C8"); // Copy
            icon.FontSize(14);
            content.Children().Append(icon);
            TextBlock text;
            text.Text(Get(std::wstring_view{L"JoinLink_Copy"}));
            content.Children().Append(text);
            copy.Content(content);
            Automation::AutomationProperties::SetName(copy, Get(std::wstring_view{L"JoinLink_Copy"}) + L" " + Get(std::wstring_view{label}));
            copy.Click([this, value](auto&&, auto&&) { CopyToClipboard(value.Text()); });
            row.Children().Append(copy);

            JoinValues().Children().Append(row);
            m_joinBoxes.push_back(value);
        }
    }

    void ServerPage::UpdateJoinLink()
    {
        auto const& cfg = PresetSession::Current().Working().server_cfg;
        auto const address = to_string(AddressBox().Text());
        auto const password = ac_srv::core::server_setting_value(cfg, "PASSWORD");

        IncludePasswordBox().IsEnabled(!password.empty());
        auto const hasAddress = address.find_first_not_of(" \t") != std::string::npos;
        JoinNeedsAddress().Visibility(hasAddress ? Visibility::Collapsed : Visibility::Visible);
        JoinValues().Visibility(hasAddress ? Visibility::Visible : Visibility::Collapsed);
        CopiedText().Visibility(Visibility::Collapsed);
        if (!hasAddress)
        {
            return;
        }

        auto const http = PortOr(cfg, "HTTP_PORT", 8081);
        auto const tcp = PortOr(cfg, "TCP_PORT", 9600);
        auto const includePassword = IncludePasswordBox().IsChecked() && IncludePasswordBox().IsChecked().Value();
        m_joinBoxes[0].Text(to_hstring(ac_srv::core::content_manager_join_link(address, http, includePassword ? password : std::string{})));
        m_joinBoxes[1].Text(to_hstring(ac_srv::core::address_with_port(address, tcp)));
        m_joinBoxes[2].Text(to_hstring(ac_srv::core::address_with_port(address, http)));
    }

    void ServerPage::CopyToClipboard(hstring const& text)
    {
        Windows::ApplicationModel::DataTransfer::DataPackage package;
        package.SetText(text);
        Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
        CopiedText().Visibility(Visibility::Visible);
    }

    fire_and_forget ServerPage::LookUpPublicIpAsync()
    {
        auto const strong = get_strong();
        apartment_context ui;

        PublicIpButton().IsEnabled(false);
        PublicIpProgress().IsActive(true);
        PublicIpProgress().Visibility(Visibility::Visible);
        PublicIpNote().Text(Get(std::wstring_view{L"JoinLink_PublicIpNote"}));

        std::optional<std::string> ip;
        try
        {
            Windows::Web::Http::HttpClient client;
            auto const response = co_await client.GetStringAsync(Windows::Foundation::Uri{kPublicIpService});
            ip = ac_srv::core::parse_public_ip(to_string(response));
        }
        catch (hresult_error const&)
        {
        }
        co_await ui;

        PublicIpButton().IsEnabled(true);
        PublicIpProgress().IsActive(false);
        PublicIpProgress().Visibility(Visibility::Collapsed);
        if (ip)
        {
            AddressBox().Text(to_hstring(*ip));
        }
        else
        {
            PublicIpNote().Text(Get(std::wstring_view{L"JoinLink_PublicIpFailed"}));
        }
    }
}
