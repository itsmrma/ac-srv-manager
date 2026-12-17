#pragma once

#include "TrackCarsPage.g.h"

#include <ac_srv/core/config/content_selection.hpp>
#include <ac_srv/core/library/content_queries.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace winrt::AcSrvApp::implementation
{
    // Track & Cars: picks the Track and Track Layout (TRACK, CONFIG_TRACK), the cars (CARS) and
    // the legal tyre compounds (LEGAL_TYRES) of the active Server Preset from the Mod Library.
    // A Library Refresh updates the lists in place; selections the library no longer has stay in
    // the preset and are highlighted.
    struct TrackCarsPage : TrackCarsPageT<TrackCarsPage>
    {
        TrackCarsPage();

    private:
        using Car = ac_srv::core::library::Car;
        using Track = ac_srv::core::library::Track;

        void ReloadLibrary();
        void ReloadSelection();
        void Apply(ac_srv::core::ContentSelection selection);
        void Refresh();

        void UpdateLibraryInfo();
        void UpdateMissing();
        void RebuildTrackList();
        void SyncTrackListSelection();
        void UpdateTrackDetails();
        void RebuildCarFilters();
        void RebuildCarList();
        void SyncCarChecks();
        void UpdateSelectedCars();
        void UpdateTyres();

        void SelectTrack(std::string const& id);
        void SetCarSelected(std::string const& id, bool selected);
        void SetTyreLegal(std::string const& shortName, bool legal);

        Microsoft::UI::Xaml::UIElement BuildTrackRow(std::string const& id) const;
        Microsoft::UI::Xaml::UIElement BuildCarRow(std::string const& id);
        Microsoft::UI::Xaml::UIElement BuildSelectedCarRow(std::string const& id);

        [[nodiscard]] Car const* FindCar(std::string const& id) const;
        [[nodiscard]] Track const* FindTrack(std::string const& id) const;
        [[nodiscard]] bool IsCarSelected(std::string const& id) const;

        std::vector<Car> m_cars;
        std::vector<Track> m_tracks;
        std::map<std::string, std::size_t> m_carIndex;   // lower-case id -> m_cars index
        std::map<std::string, std::size_t> m_trackIndex; // lower-case id -> m_tracks index
        ac_srv::core::ContentSelection m_selection;
        std::vector<std::string> m_layoutIds; // LayoutCombo items
        std::string m_layoutTrack;            // track whose layouts LayoutCombo shows
        std::map<std::string, Microsoft::UI::Xaml::Controls::CheckBox> m_carChecks; // realized car rows

        bool m_updating{};
        std::int64_t m_presetSubscription{};
        winrt::event_token m_libraryToken{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct TrackCarsPage : TrackCarsPageT<TrackCarsPage, implementation::TrackCarsPage>
    {
    };
}
