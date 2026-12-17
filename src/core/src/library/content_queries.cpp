#include <ac_srv/core/library/content_queries.hpp>

#include <algorithm>
#include <cctype>

namespace ac_srv::core::library
{
    namespace
    {
        char lower(char ch)
        {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }

        std::string lowered(std::string_view text)
        {
            std::string result{text};
            std::ranges::transform(result, result.begin(), lower);
            return result;
        }

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) { return lower(x) == lower(y); });
        }

        bool iless(const std::string& a, const std::string& b)
        {
            return std::ranges::lexicographical_compare(a, b, [](char x, char y) { return lower(x) < lower(y); });
        }

        // Lower-cased whitespace-separated words of a search text.
        std::vector<std::string> words(std::string_view search)
        {
            std::vector<std::string> result;
            std::size_t pos = 0;
            while (pos < search.size())
            {
                const auto start = search.find_first_not_of(" \t\r\n", pos);
                if (start == std::string_view::npos) break;
                const auto end = std::min(search.find_first_of(" \t\r\n", start), search.size());
                result.push_back(lowered(search.substr(start, end - start)));
                pos = end;
            }
            return result;
        }

        // True when every word occurs in at least one of the (lower-cased) fields.
        bool matches_all(const std::vector<std::string>& search_words, const std::vector<std::string>& fields)
        {
            return std::ranges::all_of(search_words, [&](const std::string& word) {
                return std::ranges::any_of(fields, [&](const std::string& field) { return field.find(word) != std::string::npos; });
            });
        }

        void add_distinct(std::vector<std::string>& values, const std::string& value)
        {
            if (value.empty()) return;
            if (std::ranges::any_of(values, [&](const std::string& v) { return iequals(v, value); })) return;
            values.push_back(value);
        }
    }

    std::vector<Car> filter_cars(std::span<const Car> cars, const CarFilter& filter)
    {
        const auto search_words = words(filter.search);
        std::vector<Car> result;
        for (const auto& car : cars)
        {
            if (!filter.brand.empty() && !iequals(car.brand, filter.brand)) continue;
            if (!filter.car_class.empty() && !iequals(car.car_class, filter.car_class)) continue;
            if (!filter.tag.empty() && std::ranges::none_of(car.tags, [&](const auto& tag) { return iequals(tag, filter.tag); })) continue;
            if (!matches_all(search_words, {lowered(car.id), lowered(car.name), lowered(car.brand)})) continue;
            result.push_back(car);
        }
        return result;
    }

    CarFacets car_facets(std::span<const Car> cars)
    {
        CarFacets facets;
        for (const auto& car : cars)
        {
            add_distinct(facets.brands, car.brand);
            add_distinct(facets.classes, car.car_class);
            for (const auto& tag : car.tags) add_distinct(facets.tags, tag);
        }
        for (auto* values : {&facets.brands, &facets.classes, &facets.tags}) std::ranges::stable_sort(*values, iless);
        return facets;
    }

    std::vector<Track> filter_tracks(std::span<const Track> tracks, std::string_view search)
    {
        const auto search_words = words(search);
        std::vector<Track> result;
        for (const auto& track : tracks)
        {
            std::vector<std::string> fields{lowered(track.id), lowered(track.name)};
            for (const auto& l : track.layouts)
            {
                fields.push_back(lowered(l.id));
                fields.push_back(lowered(l.name));
                fields.push_back(lowered(l.country));
            }
            if (matches_all(search_words, fields)) result.push_back(track);
        }
        return result;
    }

    const TrackLayout* find_layout(const Track& track, std::string_view config_track)
    {
        const auto it = std::ranges::find_if(track.layouts, [&](const TrackLayout& l) { return iequals(l.id, config_track); });
        return it == track.layouts.end() ? nullptr : &*it;
    }

    ChecksumSource checksum_source(const Car& car)
    {
        if (car.has_data_acd) return ChecksumSource::DataAcd;
        if (car.has_data_folder) return ChecksumSource::DataFolder;
        return ChecksumSource::Missing;
    }

    std::vector<TyreCompound> legal_tyre_options(std::span<const Car> cars)
    {
        std::vector<TyreCompound> options;
        for (const auto& car : cars)
        {
            for (const auto& compound : car.tyre_compounds)
            {
                if (std::ranges::none_of(options, [&](const auto& o) { return o.short_name == compound.short_name; }))
                {
                    options.push_back(compound);
                }
            }
        }
        std::ranges::sort(options, {}, &TyreCompound::short_name);
        return options;
    }
}
