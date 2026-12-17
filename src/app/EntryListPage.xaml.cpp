#include "pch.h"
#include "EntryListPage.xaml.h"
#if __has_include("EntryListPage.g.cpp")
#include "EntryListPage.g.cpp"
#endif

#include "LibraryService.h"
#include "LibraryUi.h"
#include "PresetSession.h"
#include "Strings.h"

#include <ac_srv/core/config/blacklist.hpp>
#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/entry_list_generator.hpp>
#include <ac_srv/core/library/content_queries.hpp>

#include <ShObjIdl_core.h>
#include <winrt/Microsoft.UI.Content.h>
#include <winrt/Microsoft.UI.Interop.h>
#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using Windows::Foundation::IInspectable;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
using ::AcSrvApp::LibraryUi::Format;
using ::AcSrvApp::Strings::Get;
namespace core = ac_srv::core;
namespace library = ac_srv::core::library;

namespace
{
    std::string Lower(std::string text)
    {
        std::ranges::transform(text, text.begin(), [](char ch) { return static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); });
        return text;
    }

    bool SameId(std::string const& a, std::string const& b)
    {
        return Lower(a) == Lower(b);
    }

    hstring Text(std::string const& utf8)
    {
        return to_hstring(utf8);
    }

    hstring Res(wchar_t const* key)
    {
        return Get(std::wstring_view{key});
    }

    std::wstring Join(std::vector<std::string> const& items, std::wstring_view separator)
    {
        std::wstring joined;
        for (auto const& item : items)
        {
            if (!joined.empty()) joined += separator;
            joined += to_hstring(item);
        }
        return joined;
    }

    Media::Brush ThemeBrush(wchar_t const* key)
    {
        return Application::Current().Resources().Lookup(box_value(key)).as<Media::Brush>();
    }

    // Decodes the image only when the element is realized, at roughly the size it is shown.
    Media::ImageSource LoadImage(std::filesystem::path const& file, int32_t decodeWidth)
    {
        if (file.empty()) return nullptr;
        Media::Imaging::BitmapImage bitmap;
        bitmap.DecodePixelWidth(decodeWidth);
        bitmap.UriSource(Windows::Foundation::Uri{L"file:///" + file.generic_wstring()});
        return bitmap;
    }

    TextBlock Secondary(hstring const& text)
    {
        TextBlock block;
        block.Text(text);
        block.Style(Application::Current().Resources().Lookup(box_value(L"CaptionTextBlockStyle")).as<Style>());
        block.Foreground(ThemeBrush(L"TextFillColorSecondaryBrush"));
        block.TextTrimming(TextTrimming::CharacterEllipsis);
        block.TextWrapping(TextWrapping::NoWrap);
        return block;
    }

    TextBlock Strong(hstring const& text)
    {
        TextBlock block;
        block.Text(text);
        block.Style(Application::Current().Resources().Lookup(box_value(L"BodyStrongTextBlockStyle")).as<Style>());
        block.TextTrimming(TextTrimming::CharacterEllipsis);
        return block;
    }

    // GUIDs typed into the GUID box: separated by ';', ',' or white space.
    std::vector<std::string> SplitGuids(std::string const& text)
    {
        std::vector<std::string> guids;
        std::string current;
        for (char const ch : text + ";")
        {
            if (ch == ';' || ch == ',' || std::isspace(static_cast<unsigned char>(ch)))
            {
                if (!current.empty()) guids.push_back(std::move(current));
                current.clear();
            }
            else
            {
                current += ch;
            }
        }
        return guids;
    }

    std::string JoinGuids(std::vector<std::string> const& guids)
    {
        std::string joined;
        for (auto const& guid : guids)
        {
            if (!joined.empty()) joined += "; ";
            joined += guid;
        }
        return joined;
    }

    int NumberValue(NumberBox const& box)
    {
        auto const value = box.Value();
        return std::isnan(value) ? 0 : static_cast<int>(std::lround(value));
    }

    // Modal "open file" dialog for a reserved-driver list owned by the window hosting xamlRoot.
    std::optional<std::filesystem::path> PickDriverFile(XamlRoot const& xamlRoot)
    {
        HWND owner = nullptr;
        if (xamlRoot)
        {
            owner = Microsoft::UI::GetWindowFromWindowId(xamlRoot.ContentIslandEnvironment().AppWindowId());
        }
        auto dialog = create_instance<IFileOpenDialog>(CLSID_FileOpenDialog);
        FILEOPENDIALOGOPTIONS options{};
        check_hresult(dialog->GetOptions(&options));
        check_hresult(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST));
        COMDLG_FILTERSPEC const filters[]{{L"CSV / TXT", L"*.csv;*.txt"}, {L"*.*", L"*.*"}};
        check_hresult(dialog->SetFileTypes(static_cast<UINT>(std::size(filters)), filters));
        auto const title = Res(L"EntryList_GeneratorPickerTitle");
        dialog->SetTitle(title.c_str());
        if (FAILED(dialog->Show(owner))) return std::nullopt; // cancelled

        com_ptr<IShellItem> item;
        check_hresult(dialog->GetResult(item.put()));
        PWSTR path = nullptr;
        check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
        std::filesystem::path result{path};
        ::CoTaskMemFree(path);
        return result;
    }

    std::optional<std::string> ReadUtf8File(std::filesystem::path const& file)
    {
        std::ifstream in{file, std::ios::binary};
        if (!in) return std::nullopt;
        std::ostringstream text;
        text << in.rdbuf();
        auto content = text.str();
        if (content.starts_with("\xEF\xBB\xBF")) content.erase(0, 3);
        return content;
    }
}

namespace winrt::AcSrvApp::implementation
{
    EntryListPage::EntryListPage()
    {
        InitializeComponent();

        HeaderText().Text(Res(L"Nav_EntryList"));
        SubtitleText().Text(Res(L"EntryList_Subtitle"));
        AddButton().Content(box_value(Res(L"EntryList_Add")));
        GenerateButton().Content(box_value(Res(L"EntryList_Generate")));
        EmptyText().Text(Res(L"EntryList_Empty"));
        NoSelectionText().Text(Res(L"EntryList_NoSelection"));
        CarCombo().Header(box_value(Res(L"EntryList_Car")));
        SkinCombo().Header(box_value(Res(L"EntryList_Skin")));
        DriverNameBox().Header(box_value(Res(L"EntryList_DriverName")));
        TeamBox().Header(box_value(Res(L"EntryList_Team")));
        GuidBox().Header(box_value(Res(L"EntryList_Guid")));
        GuidBox().PlaceholderText(Res(L"EntryList_GuidPlaceholder"));
        BallastBox().Header(box_value(Res(L"EntryList_Ballast")));
        RestrictorBox().Header(box_value(Res(L"EntryList_Restrictor")));
        FixedSetupBox().Header(box_value(Res(L"EntryList_FixedSetup")));
        FixedSetupBox().PlaceholderText(Res(L"EntryList_FixedSetupPlaceholder"));
        SpectatorToggle().Header(box_value(Res(L"EntryList_Spectator")));
        MoveUpButton().Content(box_value(Res(L"EntryList_MoveUp")));
        MoveDownButton().Content(box_value(Res(L"EntryList_MoveDown")));
        DuplicateButton().Content(box_value(Res(L"EntryList_Duplicate")));
        RemoveButton().Content(box_value(Res(L"EntryList_Remove")));
        Automation::AutomationProperties::SetName(SlotList(), Res(L"Nav_EntryList"));

        // Rows are built only for realized (visible) containers, so thumbnails load lazily.
        SlotList().ContainerContentChanging([this](ListViewBase const&, ContainerContentChangingEventArgs const& args) {
            if (args.InRecycleQueue()) return;
            if (auto const host = args.ItemContainer().ContentTemplateRoot().try_as<Border>())
            {
                host.Child(BuildSlotRow(IndexOfKey(unbox_value<uint32_t>(args.Item()))));
            }
            args.Handled(true);
        });
        SlotList().SelectionChanged([this](auto&&, auto&&) {
            if (m_updating) return;
            m_selected = SlotList().SelectedIndex();
            ShowEditor();
        });
        SlotList().DragItemsCompleted([this](auto&&, auto&&) { OnDragCompleted(); });

        AddButton().Click([this](auto&&, auto&&) { AddSlot(); });
        GenerateButton().Click([this](auto&&, auto&&) { GenerateAsync(); });
        DuplicateButton().Click([this](auto&&, auto&&) { DuplicateSelected(); });
        RemoveButton().Click([this](auto&&, auto&&) { RemoveSelected(); });
        MoveUpButton().Click([this](auto&&, auto&&) { MoveSelected(-1); });
        MoveDownButton().Click([this](auto&&, auto&&) { MoveSelected(1); });

        CarCombo().SelectionChanged([this](auto&&, auto&&) {
            auto const index = CarCombo().SelectedIndex();
            if (m_updating || index < 0 || static_cast<std::size_t>(index) >= m_carChoices.size()) return;
            auto const model = m_carChoices[static_cast<std::size_t>(index)];
            EditSelected([&](core::EntrySlot& slot) {
                if (SameId(slot.model, model)) return;
                slot.model = model;
                // A new car starts on its first skin.
                auto const* car = FindCar(model);
                slot.skin = car && !car->skins.empty() ? car->skins.front().id : std::string{};
            });
            ShowEditor();
        });
        SkinCombo().SelectionChanged([this](auto&&, auto&&) {
            auto const index = SkinCombo().SelectedIndex();
            if (m_updating || index < 0 || static_cast<std::size_t>(index) >= m_skinChoices.size()) return;
            EditSelected([&](core::EntrySlot& slot) { slot.skin = m_skinChoices[static_cast<std::size_t>(index)]; });
            UpdateSkinPreview(m_slots[static_cast<std::size_t>(m_selected)]);
        });
        DriverNameBox().TextChanged([this](auto&&, auto&&) {
            EditSelected([&](core::EntrySlot& slot) { slot.driver_name = ::AcSrvApp::FromUiText(DriverNameBox().Text()); });
        });
        TeamBox().TextChanged([this](auto&&, auto&&) {
            EditSelected([&](core::EntrySlot& slot) { slot.team = ::AcSrvApp::FromUiText(TeamBox().Text()); });
        });
        GuidBox().TextChanged([this](auto&&, auto&&) {
            EditSelected([&](core::EntrySlot& slot) { slot.guids = SplitGuids(to_string(GuidBox().Text())); });
            if (!m_updating && m_selected >= 0) UpdateGuidError(m_slots[static_cast<std::size_t>(m_selected)]);
        });
        FixedSetupBox().TextChanged([this](auto&&, auto&&) {
            EditSelected([&](core::EntrySlot& slot) { slot.fixed_setup = ::AcSrvApp::FromUiText(FixedSetupBox().Text()); });
        });
        BallastBox().ValueChanged([this](auto&&, auto&&) {
            EditSelected([&](core::EntrySlot& slot) { slot.ballast = NumberValue(BallastBox()); });
        });
        RestrictorBox().ValueChanged([this](auto&&, auto&&) {
            EditSelected([&](core::EntrySlot& slot) { slot.restrictor = NumberValue(RestrictorBox()); });
        });
        SpectatorToggle().Toggled([this](auto&&, auto&&) {
            EditSelected([&](core::EntrySlot& slot) { slot.spectator_mode = SpectatorToggle().IsOn(); });
        });

        Loaded([this](auto&&, auto&&) {
            m_presetSubscription = PresetSession::Current().Subscribe([this](PresetChange) { ReloadFromPreset(); });
            m_libraryToken = ::AcSrvApp::LibraryService::Current().Changed([this] {
                if (!::AcSrvApp::LibraryService::Current().CurrentStatus().refreshing) ReloadLibrary();
            });
            ReloadLibrary();
            m_written.clear();
            ReloadFromPreset();
        });
        Unloaded([this](auto&&, auto&&) {
            PresetSession::Current().Unsubscribe(m_presetSubscription);
            ::AcSrvApp::LibraryService::Current().Changed(m_libraryToken);
        });
    }

    // ---- data --------------------------------------------------------------------------

    void EntryListPage::ReloadLibrary()
    {
        m_cars.clear();
        for (auto& car : ::AcSrvApp::LibraryService::Current().Library().cars())
        {
            auto key = Lower(car.id);
            m_cars.emplace(std::move(key), std::move(car));
        }
        RefreshRows();
        ShowEditor();
        UpdateSummary();
    }

    // Picks up preset switches, reverts and Raw INI edits; the page's own edits are already shown.
    void EntryListPage::ReloadFromPreset()
    {
        auto const& text = PresetSession::Current().Working().entry_list;
        if (!m_written.empty() && text == m_written)
        {
            UpdateSummary(); // Track & Cars may have changed the layout or the cars
            return;
        }
        m_written = text;
        auto slots = core::read_entry_list(text);
        if (slots == m_slots && m_items)
        {
            UpdateSummary();
            return;
        }
        m_slots = std::move(slots);
        m_keys.clear();
        for (std::size_t i = 0; i < m_slots.size(); ++i) m_keys.push_back(m_nextKey++);
        RebuildItems(m_slots.empty() ? -1 : std::clamp(m_selected, 0, static_cast<int32_t>(m_slots.size()) - 1));
    }

    void EntryListPage::Commit()
    {
        auto& session = PresetSession::Current();
        m_written = core::write_entry_list(session.Working().entry_list, m_slots);
        session.Edit(&core::PresetConfig::entry_list, m_written);
        UpdateSummary();
    }

    template <typename Change>
    void EntryListPage::EditSelected(Change&& change)
    {
        if (m_updating || m_selected < 0 || static_cast<std::size_t>(m_selected) >= m_slots.size()) return;
        auto& slot = m_slots[static_cast<std::size_t>(m_selected)];
        auto const before = slot;
        change(slot);
        if (slot == before) return;
        Commit();
        RefreshRow(m_selected);
    }

    EntryListPage::Car const* EntryListPage::FindCar(std::string const& id) const
    {
        auto const it = m_cars.find(Lower(id));
        return it == m_cars.end() ? nullptr : &it->second;
    }

    hstring EntryListPage::CarName(std::string const& id) const
    {
        if (id.empty()) return Res(L"EntryList_NoCar");
        auto const* car = FindCar(id);
        if (!car) return Format(L"EntryList_CarNotInstalled", {Text(id)});
        return Text(car->name.empty() ? car->id : car->name);
    }

    std::vector<std::string> EntryListPage::SelectedCars() const
    {
        return core::read_content_selection(PresetSession::Current().Working().server_cfg).cars;
    }

    std::optional<EntryListPage::Capacity> EntryListPage::CurrentCapacity() const
    {
        auto const selection = core::read_content_selection(PresetSession::Current().Working().server_cfg);
        if (selection.track.empty()) return std::nullopt;
        auto const track = ::AcSrvApp::LibraryService::Current().Library().find_track(selection.track);
        if (!track) return std::nullopt;
        auto const* layout = library::find_layout(*track, selection.config_track);
        if (!layout || layout->pitboxes <= 0) return std::nullopt;
        return Capacity{layout->name.empty() ? track->name : layout->name, layout->pitboxes};
    }

    int32_t EntryListPage::IndexOfKey(uint32_t key) const
    {
        auto const it = std::ranges::find(m_keys, key);
        return it == m_keys.end() ? -1 : static_cast<int32_t>(it - m_keys.begin());
    }

    // ---- list --------------------------------------------------------------------------

    void EntryListPage::RebuildItems(int32_t select)
    {
        std::vector<IInspectable> boxed;
        for (auto const key : m_keys) boxed.push_back(box_value(key));
        m_updating = true;
        m_items = single_threaded_observable_vector<IInspectable>(std::move(boxed));
        SlotList().ItemsSource(m_items);
        SlotList().SelectedIndex(select);
        m_updating = false;
        m_selected = select;
        if (select > 0) SlotList().ScrollIntoView(m_items.GetAt(static_cast<uint32_t>(select)));
        ShowEditor();
        UpdateSummary();
    }

    void EntryListPage::RefreshRows()
    {
        for (int32_t i = 0; i < static_cast<int32_t>(m_slots.size()); ++i) RefreshRow(i);
    }

    void EntryListPage::RefreshRow(int32_t index)
    {
        if (!m_items || index < 0) return;
        auto const container = SlotList().ContainerFromIndex(index).try_as<ListViewItem>();
        if (!container) return; // not realized: built when it scrolls into view
        if (auto const host = container.ContentTemplateRoot().try_as<Border>()) host.Child(BuildSlotRow(index));
    }

    UIElement EntryListPage::BuildSlotRow(int32_t index) const
    {
        Grid row;
        row.ColumnSpacing(10);
        row.Padding(ThicknessHelper::FromLengths(0, 4, 0, 4));
        for (auto const width : {GridLengthHelper::FromPixels(28), GridLengthHelper::FromPixels(72),
                                 GridLengthHelper::FromValueAndType(1, GridUnitType::Star), GridLengthHelper::Auto()})
        {
            ColumnDefinition column;
            column.Width(width);
            row.ColumnDefinitions().Append(column);
        }
        if (index < 0 || static_cast<std::size_t>(index) >= m_slots.size()) return row;
        auto const& slot = m_slots[static_cast<std::size_t>(index)];

        auto number = Secondary(hstring{std::to_wstring(index + 1)});
        number.VerticalAlignment(VerticalAlignment::Center);
        row.Children().Append(number);

        // Thumbnail: the slot's skin preview, else the car badge.
        Image thumbnail;
        thumbnail.Width(72);
        thumbnail.Height(40);
        thumbnail.Stretch(Media::Stretch::UniformToFill);
        if (auto const* car = FindCar(slot.model))
        {
            auto const skin = std::ranges::find_if(car->skins, [&](auto const& s) { return SameId(s.id, slot.skin); });
            auto const& file = skin != car->skins.end() && !skin->preview.empty() ? skin->preview : car->badge;
            thumbnail.Source(LoadImage(file, 144));
        }
        Grid::SetColumn(thumbnail, 1);
        row.Children().Append(thumbnail);

        StackPanel text;
        text.VerticalAlignment(VerticalAlignment::Center);
        auto title = Strong(CarName(slot.model));
        if (!slot.model.empty() && !FindCar(slot.model)) title.Foreground(ThemeBrush(L"SystemFillColorCautionBrush"));
        text.Children().Append(title);
        std::wstring details;
        if (!slot.skin.empty()) details = to_hstring(slot.skin).c_str();
        std::wstring driver;
        if (!slot.driver_name.empty()) driver = to_hstring(slot.driver_name).c_str();
        else if (!slot.guids.empty()) driver = Join(slot.guids, L"; ");
        else driver = Res(L"EntryList_OpenSlot").c_str();
        if (!details.empty()) details += L" \u00B7 ";
        details += driver;
        if (!slot.team.empty()) details += L" \u00B7 " + std::wstring{to_hstring(slot.team)};
        text.Children().Append(Secondary(hstring{details}));
        Grid::SetColumn(text, 2);
        row.Children().Append(text);

        if (slot.spectator_mode)
        {
            Border chip;
            chip.Padding(ThicknessHelper::FromLengths(8, 2, 8, 2));
            chip.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
            chip.VerticalAlignment(VerticalAlignment::Center);
            chip.Background(ThemeBrush(L"SubtleFillColorSecondaryBrush"));
            chip.Child(Secondary(Res(L"EntryList_SpectatorBadge")));
            Grid::SetColumn(chip, 3);
            row.Children().Append(chip);
        }
        return row;
    }

    void EntryListPage::UpdateSummary()
    {
        auto const count = m_slots.size();
        SlotCountText().Text(Format(L"EntryList_SlotCount", {std::to_wstring(count)}));
        EmptyText().Visibility(count == 0 ? Visibility::Visible : Visibility::Collapsed);
        EditorCard().Visibility(count == 0 ? Visibility::Collapsed : Visibility::Visible);

        auto const capacity = CurrentCapacity();
        if (!capacity)
        {
            CapacityInfo().IsOpen(false);
            return;
        }
        auto const pitboxes = static_cast<std::size_t>(capacity->pitboxes);
        if (count > pitboxes)
        {
            CapacityInfo().Severity(InfoBarSeverity::Warning);
            CapacityInfo().Message(Format(L"EntryList_Overflow", {std::to_wstring(count), Text(capacity->layout_name), std::to_wstring(pitboxes)}));
        }
        else
        {
            CapacityInfo().Severity(InfoBarSeverity::Informational);
            CapacityInfo().Message(Format(L"EntryList_Capacity", {std::to_wstring(count), std::to_wstring(pitboxes), Text(capacity->layout_name)}));
        }
        CapacityInfo().IsOpen(true);
    }

    // ---- editor ------------------------------------------------------------------------

    void EntryListPage::ShowEditor()
    {
        bool const has = m_selected >= 0 && static_cast<std::size_t>(m_selected) < m_slots.size();
        Editor().Visibility(has ? Visibility::Visible : Visibility::Collapsed);
        NoSelectionText().Visibility(has || m_slots.empty() ? Visibility::Collapsed : Visibility::Visible);
        if (!has) return;

        auto const& slot = m_slots[static_cast<std::size_t>(m_selected)];
        m_updating = true;
        SlotTitleText().Text(Format(L"EntryList_SlotTitle", {std::to_wstring(m_selected + 1)}));
        auto const* car = FindCar(slot.model);
        CarBadge().Source(car ? LoadImage(car->badge, 80) : nullptr);
        FillCarChoices(slot);
        FillSkinChoices(slot);
        UpdateSkinPreview(slot);

        bool const inCars = std::ranges::any_of(SelectedCars(), [&](auto const& id) { return SameId(id, slot.model); });
        CarProblemText().Text(Res(L"EntryList_CarNotInCars"));
        CarProblemText().Visibility(!slot.model.empty() && !inCars ? Visibility::Visible : Visibility::Collapsed);

        // Rewriting a TextBox the user is typing in would move the caret; only sync on change.
        auto sync = [](TextBox const& box, hstring const& value) {
            if (box.Text() != value) box.Text(value);
        };
        sync(DriverNameBox(), Text(slot.driver_name));
        sync(TeamBox(), Text(slot.team));
        if (SplitGuids(to_string(GuidBox().Text())) != slot.guids) GuidBox().Text(Text(JoinGuids(slot.guids)));
        sync(FixedSetupBox(), Text(slot.fixed_setup));
        BallastBox().Value(slot.ballast);
        RestrictorBox().Value(slot.restrictor);
        SpectatorToggle().IsOn(slot.spectator_mode);
        MoveUpButton().IsEnabled(m_selected > 0);
        MoveDownButton().IsEnabled(static_cast<std::size_t>(m_selected) + 1 < m_slots.size());
        UpdateGuidError(slot);
        m_updating = false;
    }

    // The preset's cars (CARS) are offered first; the slot's own car stays selectable even
    // when it is not among them.
    void EntryListPage::FillCarChoices(core::EntrySlot const& slot)
    {
        std::vector<std::string> choices = SelectedCars();
        if (!slot.model.empty() && std::ranges::none_of(choices, [&](auto const& id) { return SameId(id, slot.model); }))
        {
            choices.push_back(slot.model);
        }
        m_carChoices = std::move(choices);
        CarCombo().Items().Clear();
        int32_t selected = -1;
        for (std::size_t i = 0; i < m_carChoices.size(); ++i)
        {
            CarCombo().Items().Append(box_value(CarName(m_carChoices[i])));
            if (SameId(m_carChoices[i], slot.model)) selected = static_cast<int32_t>(i);
        }
        CarCombo().SelectedIndex(selected);
    }

    void EntryListPage::FillSkinChoices(core::EntrySlot const& slot)
    {
        m_skinChoices.clear();
        SkinCombo().Items().Clear();
        auto const* car = FindCar(slot.model);
        if (car)
        {
            for (auto const& skin : car->skins)
            {
                m_skinChoices.push_back(skin.id);
                SkinCombo().Items().Append(box_value(Text(skin.name.empty() ? skin.id : skin.name)));
            }
        }
        if (std::ranges::none_of(m_skinChoices, [&](auto const& id) { return SameId(id, slot.skin); }))
        {
            // Keep a skin the library does not have (or the default) selectable.
            m_skinChoices.push_back(slot.skin);
            SkinCombo().Items().Append(box_value(slot.skin.empty() ? Res(L"EntryList_DefaultSkin") : Text(slot.skin)));
        }
        auto const it = std::ranges::find_if(m_skinChoices, [&](auto const& id) { return SameId(id, slot.skin); });
        SkinCombo().SelectedIndex(static_cast<int32_t>(it - m_skinChoices.begin()));
    }

    // Only the selected slot's skin preview is decoded.
    void EntryListPage::UpdateSkinPreview(core::EntrySlot const& slot)
    {
        Media::ImageSource source{nullptr};
        if (auto const* car = FindCar(slot.model))
        {
            auto const skin = std::ranges::find_if(car->skins, [&](auto const& s) { return SameId(s.id, slot.skin); });
            if (skin != car->skins.end()) source = LoadImage(skin->preview, 640);
        }
        SkinPreview().Source(source);
        SkinPreview().Visibility(source ? Visibility::Visible : Visibility::Collapsed);
    }

    void EntryListPage::UpdateGuidError(core::EntrySlot const& slot)
    {
        std::vector<std::string> invalid;
        for (auto const& guid : slot.guids)
        {
            if (!core::is_valid_steam64_guid(guid)) invalid.push_back(guid);
        }
        GuidErrorText().Text(Format(L"EntryList_GuidInvalid", {Join(invalid, L", ")}));
        GuidErrorText().Visibility(invalid.empty() ? Visibility::Collapsed : Visibility::Visible);
    }

    // ---- commands ----------------------------------------------------------------------

    void EntryListPage::AddSlot()
    {
        core::EntrySlot slot;
        auto const cars = SelectedCars();
        // Continue with the selected slot's car, else the preset's first car.
        if (m_selected >= 0 && static_cast<std::size_t>(m_selected) < m_slots.size()) slot.model = m_slots[static_cast<std::size_t>(m_selected)].model;
        else if (!cars.empty()) slot.model = cars.front();
        if (auto const* car = FindCar(slot.model); car && !car->skins.empty())
        {
            // Rotate to the next skin the list does not use yet.
            auto const used = std::ranges::count_if(m_slots, [&](auto const& s) { return SameId(s.model, slot.model); });
            slot.skin = car->skins[static_cast<std::size_t>(used) % car->skins.size()].id;
        }
        m_slots.push_back(std::move(slot));
        m_keys.push_back(m_nextKey++);
        Commit();
        RebuildItems(static_cast<int32_t>(m_slots.size()) - 1);
    }

    void EntryListPage::DuplicateSelected()
    {
        if (m_selected < 0) return;
        auto const at = static_cast<std::size_t>(m_selected) + 1;
        m_slots.insert(m_slots.begin() + static_cast<std::ptrdiff_t>(at), m_slots[static_cast<std::size_t>(m_selected)]);
        m_keys.insert(m_keys.begin() + static_cast<std::ptrdiff_t>(at), m_nextKey++);
        Commit();
        RebuildItems(static_cast<int32_t>(at));
    }

    void EntryListPage::RemoveSelected()
    {
        if (m_selected < 0) return;
        m_slots.erase(m_slots.begin() + m_selected);
        m_keys.erase(m_keys.begin() + m_selected);
        Commit();
        RebuildItems(m_slots.empty() ? -1 : std::min(m_selected, static_cast<int32_t>(m_slots.size()) - 1));
    }

    void EntryListPage::MoveSelected(int32_t delta)
    {
        auto const target = m_selected + delta;
        if (m_selected < 0 || target < 0 || static_cast<std::size_t>(target) >= m_slots.size()) return;
        std::swap(m_slots[static_cast<std::size_t>(m_selected)], m_slots[static_cast<std::size_t>(target)]);
        std::swap(m_keys[static_cast<std::size_t>(m_selected)], m_keys[static_cast<std::size_t>(target)]);
        Commit();
        RebuildItems(target);
    }

    // The ListView has already moved the dragged item in m_items; follow its order.
    void EntryListPage::OnDragCompleted()
    {
        std::vector<core::EntrySlot> slots;
        std::vector<uint32_t> keys;
        for (auto const& item : m_items)
        {
            auto const key = unbox_value<uint32_t>(item);
            auto const index = IndexOfKey(key);
            if (index < 0) continue;
            slots.push_back(m_slots[static_cast<std::size_t>(index)]);
            keys.push_back(key);
        }
        if (keys == m_keys) return;
        m_slots = std::move(slots);
        m_keys = std::move(keys);
        Commit();
        m_selected = SlotList().SelectedIndex();
        RefreshRows(); // slot numbers changed
        ShowEditor();
    }

    // ---- Auto-Generator ----------------------------------------------------------------

    winrt::fire_and_forget EntryListPage::GenerateAsync()
    {
        auto const strong = get_strong();
        auto const capacity = CurrentCapacity();
        auto const cars = SelectedCars();

        StackPanel content;
        content.Spacing(12);
        content.MinWidth(460);

        TextBlock capacityText;
        capacityText.TextWrapping(TextWrapping::WrapWholeWords);
        capacityText.Text(capacity ? Format(L"EntryList_GeneratorCapacity", {Text(capacity->layout_name), std::to_wstring(capacity->pitboxes)})
                                   : Res(L"EntryList_GeneratorNoLayout"));
        content.Children().Append(capacityText);

        NumberBox slotCount;
        slotCount.Header(box_value(Res(L"EntryList_GeneratorSlots")));
        slotCount.Minimum(1);
        slotCount.Maximum(capacity ? capacity->pitboxes : 999);
        slotCount.SpinButtonPlacementMode(NumberBoxSpinButtonPlacementMode::Inline);
        slotCount.Value(capacity ? capacity->pitboxes : static_cast<double>(std::max<std::size_t>(m_slots.size(), 1)));
        content.Children().Append(slotCount);

        TextBlock carsHeader;
        carsHeader.Text(Res(L"EntryList_GeneratorCars"));
        carsHeader.TextWrapping(TextWrapping::WrapWholeWords);
        content.Children().Append(carsHeader);
        std::vector<std::pair<std::string, CheckBox>> carChecks;
        StackPanel carPanel;
        for (auto const& id : cars)
        {
            CheckBox check;
            check.Content(box_value(CarName(id)));
            check.IsChecked(true);
            carPanel.Children().Append(check);
            carChecks.emplace_back(id, check);
        }
        if (cars.empty())
        {
            auto none = Secondary(Res(L"EntryList_GeneratorNoCars"));
            none.Foreground(ThemeBrush(L"SystemFillColorCautionBrush"));
            carPanel.Children().Append(none);
        }
        ScrollViewer carScroll;
        carScroll.MaxHeight(160);
        carScroll.Content(carPanel);
        content.Children().Append(carScroll);

        TextBox drivers;
        drivers.Header(box_value(Res(L"EntryList_GeneratorDrivers")));
        drivers.PlaceholderText(Res(L"EntryList_GeneratorDriversPlaceholder"));
        drivers.AcceptsReturn(true);
        drivers.TextWrapping(TextWrapping::NoWrap);
        drivers.Height(120);
        content.Children().Append(drivers);

        Button load;
        load.Content(box_value(Res(L"EntryList_GeneratorLoadCsv")));
        content.Children().Append(load);

        TextBlock driverStatus;
        driverStatus.TextWrapping(TextWrapping::WrapWholeWords);
        driverStatus.Visibility(Visibility::Collapsed);
        content.Children().Append(driverStatus);

        if (!m_slots.empty())
        {
            auto replace = Secondary(Format(L"EntryList_GeneratorReplace", {std::to_wstring(m_slots.size())}));
            replace.TextWrapping(TextWrapping::WrapWholeWords);
            content.Children().Append(replace);
        }

        auto const updateDrivers = [drivers, driverStatus] {
            auto const text = ::AcSrvApp::FromUiText(drivers.Text());
            auto const imported = core::parse_reserved_drivers(text);
            std::wstring status;
            if (!imported.drivers.empty() || !imported.rejected.empty())
            {
                status = Format(L"EntryList_GeneratorDriverStatus", {std::to_wstring(imported.drivers.size())}).c_str();
            }
            if (!imported.rejected.empty())
            {
                status += L" ";
                status += Format(L"EntryList_GeneratorRejected", {Join(imported.rejected, L", ")}).c_str();
            }
            driverStatus.Text(hstring{status});
            driverStatus.Foreground(ThemeBrush(imported.rejected.empty() ? L"TextFillColorSecondaryBrush" : L"SystemFillColorCautionBrush"));
            driverStatus.Visibility(status.empty() ? Visibility::Collapsed : Visibility::Visible);
        };
        drivers.TextChanged([updateDrivers](auto&&, auto&&) { updateDrivers(); });
        load.Click([this, drivers, driverStatus](auto&&, auto&&) {
            auto const file = PickDriverFile(XamlRoot());
            if (!file) return;
            if (auto const text = ReadUtf8File(*file))
            {
                drivers.Text(::AcSrvApp::ToUiText(*text));
            }
            else
            {
                driverStatus.Text(Format(L"EntryList_GeneratorFileError", {file->wstring()}));
                driverStatus.Foreground(ThemeBrush(L"SystemFillColorCriticalBrush"));
                driverStatus.Visibility(Visibility::Visible);
            }
        });

        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(Res(L"EntryList_GeneratorTitle")));
        ScrollViewer scroll;
        scroll.Content(content);
        dialog.Content(scroll);
        dialog.PrimaryButtonText(Res(L"EntryList_GeneratorRun"));
        dialog.CloseButtonText(Res(L"Dialog_Cancel"));
        dialog.DefaultButton(ContentDialogButton::Primary);
        dialog.IsPrimaryButtonEnabled(!cars.empty());

        if (co_await dialog.ShowAsync() != ContentDialogResult::Primary) co_return;

        core::EntryListGeneration request;
        request.slot_count = static_cast<std::size_t>(std::max(1, NumberValue(slotCount)));
        request.pitboxes = capacity ? capacity->pitboxes : 0;
        for (auto const& [id, check] : carChecks)
        {
            if (!check.IsChecked().Value()) continue;
            auto const* car = FindCar(id);
            request.cars.push_back(car ? *car : library::Car{.id = id});
        }
        request.drivers = core::parse_reserved_drivers(::AcSrvApp::FromUiText(drivers.Text())).drivers;
        auto const generated = core::generate_entry_list(request);
        if (generated.slots.empty()) co_return;

        m_slots = generated.slots;
        m_keys.clear();
        for (std::size_t i = 0; i < m_slots.size(); ++i) m_keys.push_back(m_nextKey++);
        Commit();
        RebuildItems(0);

        std::wstring result = Format(L"EntryList_Generated", {std::to_wstring(generated.slots.size())}).c_str();
        if (generated.capped_by_pitboxes)
        {
            result += L" ";
            result += Format(L"EntryList_GeneratedCapped", {std::to_wstring(request.pitboxes)}).c_str();
        }
        if (generated.unplaced_drivers > 0)
        {
            result += L" ";
            result += Format(L"EntryList_GeneratedUnplaced", {std::to_wstring(generated.unplaced_drivers)}).c_str();
        }
        ResultInfo().Severity(generated.unplaced_drivers > 0 ? InfoBarSeverity::Warning : InfoBarSeverity::Success);
        ResultInfo().Message(hstring{result});
        ResultInfo().IsOpen(true);
    }
}
