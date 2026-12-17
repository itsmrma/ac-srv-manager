#include "pch.h"
#include "TrackCarsPage.xaml.h"
#if __has_include("TrackCarsPage.g.cpp")
#include "TrackCarsPage.g.cpp"
#endif

#include "LibraryService.h"
#include "LibraryUi.h"
#include "PresetSession.h"
#include "Strings.h"

#include <winrt/Microsoft.UI.Xaml.Automation.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>

#include <algorithm>
#include <cctype>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using Windows::Foundation::IInspectable;
using ::AcSrvApp::PresetChange;
using ::AcSrvApp::PresetSession;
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

    // "5793" (metres, as most ui_track.json files write it) -> "5793 m"; other text as written.
    hstring FormatLength(std::string const& length)
    {
        if (length.empty()) return Get(std::wstring_view{L"TrackCars_Unknown"});
        const bool numeric = std::ranges::all_of(length, [](char ch) { return (ch >= '0' && ch <= '9') || ch == '.'; });
        return numeric ? Text(length + " m") : Text(length);
    }

    // The value of a filter ComboBox; empty for its first ("All ...") item.
    std::string FilterValue(ComboBox const& box)
    {
        if (box.SelectedIndex() <= 0) return {};
        return to_string(unbox_value<hstring>(box.SelectedItem()));
    }

    void FillFilter(ComboBox const& box, std::wstring_view allKey, std::vector<std::string> const& values)
    {
        auto const previous = FilterValue(box);
        auto items = box.Items();
        items.Clear();
        items.Append(box_value(Get(allKey)));
        int32_t selected = 0;
        for (auto const& value : values)
        {
            if (!previous.empty() && SameId(value, previous)) selected = static_cast<int32_t>(items.Size());
            items.Append(box_value(Text(value)));
        }
        box.SelectedIndex(selected);
    }

    Windows::Foundation::Collections::IVector<IInspectable> IdItems(std::vector<std::string> const& ids)
    {
        std::vector<IInspectable> boxed;
        boxed.reserve(ids.size());
        for (auto const& id : ids) boxed.push_back(box_value(Text(id)));
        return single_threaded_observable_vector<IInspectable>(std::move(boxed));
    }
}

namespace winrt::AcSrvApp::implementation
{
    TrackCarsPage::TrackCarsPage()
    {
        InitializeComponent();

        HeaderText().Text(Get(std::wstring_view{L"Nav_TrackCars"}));
        SubtitleText().Text(Get(std::wstring_view{L"TrackCars_Subtitle"}));
        TrackHeaderText().Text(Get(std::wstring_view{L"TrackCars_TrackHeader"}));
        TrackSearchBox().PlaceholderText(Get(std::wstring_view{L"TrackCars_TrackSearch"}));
        LayoutCombo().Header(box_value(Get(std::wstring_view{L"TrackCars_Layout"})));
        LengthLabel().Text(Get(std::wstring_view{L"TrackCars_Length"}));
        PitboxesLabel().Text(Get(std::wstring_view{L"TrackCars_Pitboxes"}));
        CountryLabel().Text(Get(std::wstring_view{L"TrackCars_Country"}));
        CarsHeaderText().Text(Get(std::wstring_view{L"TrackCars_CarsHeader"}));
        CarSearchBox().PlaceholderText(Get(std::wstring_view{L"TrackCars_CarSearch"}));
        NoSelectedCarsText().Text(Get(std::wstring_view{L"TrackCars_NoSelectedCars"}));
        TyresHeaderText().Text(Get(std::wstring_view{L"TrackCars_TyresHeader"}));
        TyresDescriptionText().Text(Get(std::wstring_view{L"TrackCars_TyresDescription"}));
        MissingInfo().Title(Get(std::wstring_view{L"TrackCars_MissingTitle"}));
        for (auto const& [box, name] : {std::pair{TrackSearchBox(), L"TrackCars_TrackSearch"}, std::pair{CarSearchBox(), L"TrackCars_CarSearch"}})
        {
            Automation::AutomationProperties::SetName(box, Get(std::wstring_view{name}));
        }
        Automation::AutomationProperties::SetName(BrandFilter(), Get(std::wstring_view{L"TrackCars_AllBrands"}));
        Automation::AutomationProperties::SetName(ClassFilter(), Get(std::wstring_view{L"TrackCars_AllClasses"}));
        Automation::AutomationProperties::SetName(TagFilter(), Get(std::wstring_view{L"TrackCars_AllTags"}));

        // Rows are built only for realized (visible) containers, so thumbnails load lazily.
        TrackList().ContainerContentChanging([this](ListViewBase const&, ContainerContentChangingEventArgs const& args) {
            if (args.InRecycleQueue()) return;
            if (auto const host = args.ItemContainer().ContentTemplateRoot().try_as<Border>())
            {
                host.Child(BuildTrackRow(to_string(unbox_value<hstring>(args.Item()))));
            }
            args.Handled(true);
        });
        CarList().ContainerContentChanging([this](ListViewBase const&, ContainerContentChangingEventArgs const& args) {
            auto const id = to_string(unbox_value<hstring>(args.Item()));
            if (args.InRecycleQueue())
            {
                m_carChecks.erase(Lower(id));
                return;
            }
            if (auto const host = args.ItemContainer().ContentTemplateRoot().try_as<Border>())
            {
                host.Child(BuildCarRow(id));
            }
            args.Handled(true);
        });

        TrackList().SelectionChanged([this](auto&&, auto&&) {
            if (m_updating || !TrackList().SelectedItem()) return;
            SelectTrack(to_string(unbox_value<hstring>(TrackList().SelectedItem())));
        });
        LayoutCombo().SelectionChanged([this](auto&&, auto&&) {
            auto const index = LayoutCombo().SelectedIndex();
            if (m_updating || index < 0 || static_cast<std::size_t>(index) >= m_layoutIds.size()) return;
            auto selection = m_selection;
            selection.config_track = m_layoutIds[static_cast<std::size_t>(index)];
            Apply(std::move(selection));
        });
        TrackSearchBox().TextChanged([this](auto&&, auto&&) { RebuildTrackList(); });
        CarSearchBox().TextChanged([this](auto&&, auto&&) { RebuildCarList(); });
        for (auto const& box : {BrandFilter(), ClassFilter(), TagFilter()})
        {
            box.SelectionChanged([this](auto&&, auto&&) {
                if (!m_updating) RebuildCarList();
            });
        }

        Loaded([this](auto&&, auto&&) {
            m_presetSubscription = PresetSession::Current().Subscribe([this](PresetChange) { ReloadSelection(); });
            m_libraryToken = ::AcSrvApp::LibraryService::Current().Changed([this] {
                // The index is only replaced when a refresh completes; progress ticks only
                // update the indexing notice.
                if (::AcSrvApp::LibraryService::Current().CurrentStatus().refreshing) UpdateLibraryInfo();
                else ReloadLibrary();
            });
            m_selection = core::read_content_selection(PresetSession::Current().Working().server_cfg);
            ReloadLibrary();
        });
        Unloaded([this](auto&&, auto&&) {
            PresetSession::Current().Unsubscribe(m_presetSubscription);
            ::AcSrvApp::LibraryService::Current().Changed(m_libraryToken);
        });
    }

    // ---- data --------------------------------------------------------------------------

    void TrackCarsPage::ReloadLibrary()
    {
        auto const& library = ::AcSrvApp::LibraryService::Current().Library();
        m_cars = library.cars();
        m_tracks = library.tracks();
        m_carIndex.clear();
        m_trackIndex.clear();
        m_layoutTrack.clear(); // layout names may have changed
        for (std::size_t i = 0; i < m_cars.size(); ++i) m_carIndex.emplace(Lower(m_cars[i].id), i);
        for (std::size_t i = 0; i < m_tracks.size(); ++i) m_trackIndex.emplace(Lower(m_tracks[i].id), i);

        RebuildCarFilters();
        RebuildTrackList();
        RebuildCarList();
        Refresh();
        UpdateLibraryInfo();
    }

    // Picks up preset switches, reverts and Raw INI edits; our own edits are already shown.
    void TrackCarsPage::ReloadSelection()
    {
        auto selection = core::read_content_selection(PresetSession::Current().Working().server_cfg);
        if (selection == m_selection) return;
        m_selection = std::move(selection);
        SyncTrackListSelection();
        SyncCarChecks();
        Refresh();
    }

    void TrackCarsPage::Apply(core::ContentSelection selection)
    {
        m_selection = std::move(selection);
        auto& session = PresetSession::Current();
        session.Edit(&core::PresetConfig::server_cfg, core::write_content_selection(session.Working().server_cfg, m_selection));
        SyncCarChecks();
        Refresh();
    }

    void TrackCarsPage::Refresh()
    {
        UpdateTrackDetails();
        UpdateSelectedCars();
        UpdateTyres();
        UpdateMissing();
    }

    TrackCarsPage::Car const* TrackCarsPage::FindCar(std::string const& id) const
    {
        auto const it = m_carIndex.find(Lower(id));
        return it == m_carIndex.end() ? nullptr : &m_cars[it->second];
    }

    TrackCarsPage::Track const* TrackCarsPage::FindTrack(std::string const& id) const
    {
        auto const it = m_trackIndex.find(Lower(id));
        return it == m_trackIndex.end() ? nullptr : &m_tracks[it->second];
    }

    bool TrackCarsPage::IsCarSelected(std::string const& id) const
    {
        return std::ranges::any_of(m_selection.cars, [&](auto const& c) { return SameId(c, id); });
    }

    void TrackCarsPage::SelectTrack(std::string const& id)
    {
        if (SameId(id, m_selection.track)) return;
        auto selection = m_selection;
        selection.track = id;
        auto const* track = FindTrack(id);
        selection.config_track = track && !track->layouts.empty() ? track->layouts.front().id : std::string{};
        Apply(std::move(selection));
    }

    void TrackCarsPage::SetCarSelected(std::string const& id, bool selected)
    {
        if (selected == IsCarSelected(id)) return;
        auto selection = m_selection;
        if (selected) selection.cars.push_back(id);
        else std::erase_if(selection.cars, [&](auto const& c) { return SameId(c, id); });
        Apply(std::move(selection));
    }

    void TrackCarsPage::SetTyreLegal(std::string const& shortName, bool legal)
    {
        auto selection = m_selection;
        auto& tyres = selection.legal_tyres;
        const bool present = std::ranges::find(tyres, shortName) != tyres.end();
        if (legal == present) return;
        if (legal) tyres.push_back(shortName);
        else std::erase(tyres, shortName);
        Apply(std::move(selection));
    }

    // ---- notices -----------------------------------------------------------------------

    void TrackCarsPage::UpdateLibraryInfo()
    {
        auto const status = ::AcSrvApp::LibraryService::Current().CurrentStatus();
        if (status.refreshing)
        {
            LibraryInfo().Severity(InfoBarSeverity::Informational);
            LibraryInfo().Message(Get(std::wstring_view{L"TrackCars_LibraryIndexing"}));
            LibraryInfo().IsOpen(true);
        }
        else if (m_cars.empty() && m_tracks.empty())
        {
            LibraryInfo().Severity(InfoBarSeverity::Warning);
            LibraryInfo().Message(Get(std::wstring_view{L"TrackCars_LibraryEmpty"}));
            LibraryInfo().IsOpen(true);
        }
        else
        {
            LibraryInfo().IsOpen(false);
        }
    }

    void TrackCarsPage::UpdateMissing()
    {
        auto const missing = core::find_missing_content(m_selection, m_cars, m_tracks);
        std::wstring message;
        auto add = [&](hstring const& line) {
            if (!message.empty()) message += L" ";
            message += line;
        };
        using ::AcSrvApp::LibraryUi::Format;
        if (missing.track) add(Format(L"TrackCars_MissingTrack", {Text(m_selection.track)}));
        if (missing.layout) add(Format(L"TrackCars_MissingLayout", {Text(m_selection.track), Text(m_selection.config_track)}));
        if (!missing.cars.empty()) add(Format(L"TrackCars_MissingCars", {Join(missing.cars, L", ")}));
        if (!missing.legal_tyres.empty()) add(Format(L"TrackCars_MissingTyres", {Join(missing.legal_tyres, L", ")}));
        MissingInfo().Message(message);
        MissingInfo().IsOpen(missing.any());
    }

    // ---- track -------------------------------------------------------------------------

    void TrackCarsPage::RebuildTrackList()
    {
        std::vector<std::string> ids;
        for (auto const& track : library::filter_tracks(m_tracks, to_string(TrackSearchBox().Text()))) ids.push_back(track.id);
        m_updating = true;
        TrackList().ItemsSource(IdItems(ids));
        m_updating = false;
        SyncTrackListSelection();
    }

    void TrackCarsPage::SyncTrackListSelection()
    {
        m_updating = true;
        int32_t index = -1;
        if (auto const items = TrackList().ItemsSource().try_as<Windows::Foundation::Collections::IVector<IInspectable>>())
        {
            for (uint32_t i = 0; i < items.Size(); ++i)
            {
                if (SameId(to_string(unbox_value<hstring>(items.GetAt(i))), m_selection.track))
                {
                    index = static_cast<int32_t>(i);
                    break;
                }
            }
        }
        TrackList().SelectedIndex(index);
        if (index >= 0) TrackList().ScrollIntoView(TrackList().SelectedItem());
        m_updating = false;
    }

    UIElement TrackCarsPage::BuildTrackRow(std::string const& id) const
    {
        StackPanel row;
        row.Padding(ThicknessHelper::FromLengths(0, 4, 0, 4));
        auto const* track = FindTrack(id);
        if (!track) return row;
        row.Children().Append(Strong(Text(track->name)));
        std::wstring details = to_hstring(track->id).c_str();
        if (track->layouts.size() > 1)
        {
            details += L" \u00B7 ";
            details += ::AcSrvApp::LibraryUi::Format(L"TrackCars_LayoutCount", {std::to_wstring(track->layouts.size())});
        }
        if (!track->layouts.empty() && !track->layouts.front().country.empty())
        {
            details += L" \u00B7 ";
            details += to_hstring(track->layouts.front().country);
        }
        row.Children().Append(Secondary(hstring{details}));
        return row;
    }

    void TrackCarsPage::UpdateTrackDetails()
    {
        m_updating = true;
        auto const* track = m_selection.track.empty() ? nullptr : FindTrack(m_selection.track);
        TrackProblemText().Visibility(Visibility::Collapsed);
        LayoutDetails().Visibility(Visibility::Collapsed);
        LayoutCombo().Visibility(Visibility::Collapsed);

        if (m_selection.track.empty())
        {
            TrackNameText().Text(Get(std::wstring_view{L"TrackCars_NoTrack"}));
        }
        else if (!track)
        {
            TrackNameText().Text(Text(m_selection.track));
            TrackProblemText().Text(Get(std::wstring_view{L"TrackCars_TrackNotInstalled"}));
            TrackProblemText().Visibility(Visibility::Visible);
        }
        else
        {
            TrackNameText().Text(Text(track->name));
            // Rebuild the layout choices only when they change: this also runs from the
            // ComboBox's own SelectionChanged.
            std::vector<std::string> layoutIds;
            for (auto const& layout : track->layouts) layoutIds.push_back(layout.id);
            if (layoutIds != m_layoutIds || m_layoutTrack != track->id)
            {
                m_layoutIds = std::move(layoutIds);
                m_layoutTrack = track->id;
                LayoutCombo().Items().Clear();
                for (auto const& layout : track->layouts)
                {
                    auto label = Text(layout.name);
                    if (layout.id.empty() && track->layouts.size() > 1)
                    {
                        label = ::AcSrvApp::LibraryUi::Format(L"TrackCars_DefaultLayout", {label});
                    }
                    LayoutCombo().Items().Append(box_value(label));
                }
            }
            LayoutCombo().Visibility(track->layouts.size() > 1 ? Visibility::Visible : Visibility::Collapsed);

            auto const* layout = library::find_layout(*track, m_selection.config_track);
            if (!layout)
            {
                LayoutCombo().Visibility(Visibility::Visible);
                LayoutCombo().SelectedIndex(-1);
                TrackProblemText().Text(::AcSrvApp::LibraryUi::Format(L"TrackCars_LayoutNotInstalled", {Text(m_selection.config_track)}));
                TrackProblemText().Visibility(Visibility::Visible);
            }
            else
            {
                LayoutCombo().SelectedIndex(static_cast<int32_t>(layout - track->layouts.data()));
                LayoutPreview().Source(LoadImage(layout->preview, 720));
                LayoutOutline().Source(LoadImage(layout->outline, 360));
                LengthValue().Text(FormatLength(layout->length));
                PitboxesValue().Text(layout->pitboxes > 0 ? hstring{std::to_wstring(layout->pitboxes)} : Get(std::wstring_view{L"TrackCars_Unknown"}));
                CountryValue().Text(layout->country.empty() ? Get(std::wstring_view{L"TrackCars_Unknown"}) : Text(layout->country));
                LayoutDetails().Visibility(Visibility::Visible);
            }
        }
        m_updating = false;
    }

    // ---- cars --------------------------------------------------------------------------

    void TrackCarsPage::RebuildCarFilters()
    {
        auto const facets = library::car_facets(m_cars);
        m_updating = true;
        FillFilter(BrandFilter(), L"TrackCars_AllBrands", facets.brands);
        FillFilter(ClassFilter(), L"TrackCars_AllClasses", facets.classes);
        FillFilter(TagFilter(), L"TrackCars_AllTags", facets.tags);
        m_updating = false;
    }

    void TrackCarsPage::RebuildCarList()
    {
        library::CarFilter filter;
        filter.search = to_string(CarSearchBox().Text());
        filter.brand = FilterValue(BrandFilter());
        filter.car_class = FilterValue(ClassFilter());
        filter.tag = FilterValue(TagFilter());
        std::vector<std::string> ids;
        for (auto const& car : library::filter_cars(m_cars, filter)) ids.push_back(car.id);

        m_carChecks.clear();
        CarList().ItemsSource(IdItems(ids));
        CarCountText().Text(::AcSrvApp::LibraryUi::Format(L"TrackCars_CarCount", {std::to_wstring(ids.size()), std::to_wstring(m_cars.size())}));
    }

    void TrackCarsPage::SyncCarChecks()
    {
        m_updating = true;
        for (auto const& [id, check] : m_carChecks) check.IsChecked(IsCarSelected(id));
        m_updating = false;
    }

    UIElement TrackCarsPage::BuildCarRow(std::string const& id)
    {
        Grid row;
        row.ColumnSpacing(12);
        row.Padding(ThicknessHelper::FromLengths(0, 4, 0, 4));
        for (auto const width : {GridLengthHelper::Auto(), GridLengthHelper::FromPixels(40), GridLengthHelper::FromValueAndType(1, GridUnitType::Star), GridLengthHelper::Auto()})
        {
            ColumnDefinition column;
            column.Width(width);
            row.ColumnDefinitions().Append(column);
        }
        auto const* car = FindCar(id);
        if (!car) return row;

        CheckBox check;
        check.MinWidth(0);
        check.IsChecked(IsCarSelected(id));
        check.VerticalAlignment(VerticalAlignment::Center);
        Automation::AutomationProperties::SetName(check, Text(car->name));
        check.Checked([this, id](auto&&, auto&&) {
            if (!m_updating) SetCarSelected(id, true);
        });
        check.Unchecked([this, id](auto&&, auto&&) {
            if (!m_updating) SetCarSelected(id, false);
        });
        m_carChecks.insert_or_assign(Lower(id), check);
        row.Children().Append(check);

        Image badge;
        badge.Width(32);
        badge.Height(32);
        badge.Source(LoadImage(car->badge, 64));
        Grid::SetColumn(badge, 1);
        row.Children().Append(badge);

        StackPanel text;
        text.VerticalAlignment(VerticalAlignment::Center);
        text.Children().Append(Strong(Text(car->name)));
        std::string details;
        for (auto const* part : {&car->brand, &car->car_class, &car->id})
        {
            if (part->empty()) continue;
            if (!details.empty()) details += " \u00B7 ";
            details += *part;
        }
        text.Children().Append(Secondary(Text(details)));
        Grid::SetColumn(text, 2);
        row.Children().Append(text);

        // Checksum source badge.
        auto const source = library::checksum_source(*car);
        wchar_t const* label = L"TrackCars_ChecksumMissing";
        wchar_t const* tip = L"TrackCars_ChecksumMissing_Tip";
        if (source == library::ChecksumSource::DataAcd)
        {
            label = L"TrackCars_ChecksumAcd";
            tip = L"TrackCars_ChecksumAcd_Tip";
        }
        else if (source == library::ChecksumSource::DataFolder)
        {
            label = L"TrackCars_ChecksumFolder";
            tip = L"TrackCars_ChecksumFolder_Tip";
        }
        Border chip;
        chip.Padding(ThicknessHelper::FromLengths(8, 2, 8, 2));
        chip.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        chip.VerticalAlignment(VerticalAlignment::Center);
        chip.Background(ThemeBrush(source == library::ChecksumSource::Missing ? L"SystemFillColorCriticalBackgroundBrush"
                                                                               : L"SubtleFillColorSecondaryBrush"));
        auto chipText = Secondary(Get(std::wstring_view{label}));
        if (source == library::ChecksumSource::Missing) chipText.Foreground(ThemeBrush(L"SystemFillColorCriticalBrush"));
        chip.Child(chipText);
        ToolTipService::SetToolTip(chip, box_value(Get(std::wstring_view{tip})));
        Grid::SetColumn(chip, 3);
        row.Children().Append(chip);
        return row;
    }

    void TrackCarsPage::UpdateSelectedCars()
    {
        std::vector<IInspectable> rows;
        for (auto const& id : m_selection.cars) rows.push_back(BuildSelectedCarRow(id));
        SelectedCarList().ItemsSource(single_threaded_observable_vector<IInspectable>(std::move(rows)));
        SelectedCarsText().Text(::AcSrvApp::LibraryUi::Format(L"TrackCars_SelectedCars", {std::to_wstring(m_selection.cars.size())}));
        NoSelectedCarsText().Visibility(m_selection.cars.empty() ? Visibility::Visible : Visibility::Collapsed);
    }

    UIElement TrackCarsPage::BuildSelectedCarRow(std::string const& id)
    {
        Grid row;
        row.ColumnSpacing(10);
        row.Padding(ThicknessHelper::FromLengths(0, 4, 0, 4));
        for (auto const width : {GridLengthHelper::FromPixels(72), GridLengthHelper::FromValueAndType(1, GridUnitType::Star), GridLengthHelper::Auto()})
        {
            ColumnDefinition column;
            column.Width(width);
            row.ColumnDefinitions().Append(column);
        }

        auto const* car = FindCar(id);
        if (car)
        {
            Image preview;
            preview.Height(40);
            preview.Stretch(Media::Stretch::Uniform);
            auto const skin = std::ranges::find_if(car->skins, [](auto const& s) { return !s.preview.empty(); });
            preview.Source(LoadImage(skin != car->skins.end() ? skin->preview : car->badge, 144));
            row.Children().Append(preview);
        }
        else
        {
            FontIcon warning;
            warning.Glyph(L"\uE7BA"); // Warning
            warning.Foreground(ThemeBrush(L"SystemFillColorCriticalBrush"));
            row.Children().Append(warning);
        }

        StackPanel text;
        text.VerticalAlignment(VerticalAlignment::Center);
        text.Children().Append(Strong(Text(car ? car->name : id)));
        auto detail = Secondary(car ? Text(id) : Get(std::wstring_view{L"TrackCars_CarNotInstalled"}));
        if (!car) detail.Foreground(ThemeBrush(L"SystemFillColorCriticalBrush"));
        text.Children().Append(detail);
        Grid::SetColumn(text, 1);
        row.Children().Append(text);

        Button remove;
        FontIcon removeIcon;
        removeIcon.Glyph(L"\uE711"); // Cancel
        removeIcon.FontSize(12);
        remove.Content(removeIcon);
        remove.VerticalAlignment(VerticalAlignment::Center);
        auto const removeLabel = Get(std::wstring_view{L"TrackCars_Remove"});
        ToolTipService::SetToolTip(remove, box_value(removeLabel));
        Automation::AutomationProperties::SetName(remove, removeLabel);
        remove.Click([this, id](auto&&, auto&&) { SetCarSelected(id, false); });
        Grid::SetColumn(remove, 2);
        row.Children().Append(remove);
        return row;
    }

    // ---- LEGAL_TYRES -------------------------------------------------------------------

    void TrackCarsPage::UpdateTyres()
    {
        std::vector<Car> selected;
        for (auto const& id : m_selection.cars)
        {
            if (auto const* car = FindCar(id)) selected.push_back(*car);
        }
        auto const options = library::legal_tyre_options(selected);

        auto children = TyrePanel().Children();
        children.Clear();
        auto addCheck = [&](std::string const& shortName, hstring const& label, bool offered) {
            CheckBox check;
            check.Content(box_value(label));
            check.IsChecked(std::ranges::find(m_selection.legal_tyres, shortName) != m_selection.legal_tyres.end());
            if (!offered) check.Foreground(ThemeBrush(L"SystemFillColorCriticalBrush"));
            check.Checked([this, shortName](auto&&, auto&&) { SetTyreLegal(shortName, true); });
            check.Unchecked([this, shortName](auto&&, auto&&) { SetTyreLegal(shortName, false); });
            children.Append(check);
        };
        for (auto const& compound : options)
        {
            addCheck(compound.short_name, Text(compound.short_name + "  \u00B7  " + compound.name), true);
        }
        for (auto const& tyre : m_selection.legal_tyres)
        {
            if (std::ranges::none_of(options, [&](auto const& o) { return o.short_name == tyre; }))
            {
                addCheck(tyre, ::AcSrvApp::LibraryUi::Format(L"TrackCars_TyreUnavailable", {Text(tyre)}), false);
            }
        }

        if (m_selection.legal_tyres.empty())
        {
            TyresStatusText().Text(Get(std::wstring_view{options.empty() ? L"TrackCars_TyresNoCars" : L"TrackCars_TyresAll"}));
        }
        else
        {
            TyresStatusText().Text(::AcSrvApp::LibraryUi::Format(L"TrackCars_TyresRestricted", {Join(m_selection.legal_tyres, L";")}));
        }
    }
}
