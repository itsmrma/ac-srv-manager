#pragma once

#include <ac_srv/core/library/mod_library.hpp>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core::library
{
    // Track & Cars picker queries over Mod Library items. All text matching ignores case.

    struct CarFilter
    {
        std::string search;    // every whitespace-separated word must occur in the id, name or brand
        std::string brand;     // empty: any brand
        std::string car_class; // empty: any class
        std::string tag;       // empty: any tag
    };

    // The cars matching the filter, in their original order.
    [[nodiscard]] std::vector<Car> filter_cars(std::span<const Car> cars, const CarFilter& filter);

    // The distinct values the car filters can take, each listed once (first spelling wins)
    // and sorted without regard to case.
    struct CarFacets
    {
        std::vector<std::string> brands;
        std::vector<std::string> classes;
        std::vector<std::string> tags;
    };
    [[nodiscard]] CarFacets car_facets(std::span<const Car> cars);

    // Tracks whose id or name, or any layout's id, name or country, contains every word of search.
    [[nodiscard]] std::vector<Track> filter_tracks(std::span<const Track> tracks, std::string_view search);

    // The Track Layout server_cfg.ini CONFIG_TRACK selects: the default layout for an empty
    // value, else the layout with that folder id. nullptr when there is no such layout (an
    // empty CONFIG_TRACK on a track that only has named layouts, or an unknown id).
    [[nodiscard]] const TrackLayout* find_layout(const Track& track, std::string_view config_track);

    // Where acServer.exe takes a car's checksum data from.
    enum class ChecksumSource
    {
        Missing,    // neither data.acd nor data/
        DataAcd,    // packed data.acd (used whenever present)
        DataFolder, // unpacked data/ folder
    };
    [[nodiscard]] ChecksumSource checksum_source(const Car& car);

    // The tyre compounds the selected cars offer for LEGAL_TYRES: each short name once,
    // sorted by short name.
    [[nodiscard]] std::vector<TyreCompound> legal_tyre_options(std::span<const Car> cars);
}
