#include <ac_srv/core/config/content_selection.hpp>

#include <ac_srv/core/config/ini_document.hpp>
#include <ac_srv/core/library/content_queries.hpp>

#include <algorithm>
#include <cctype>

namespace ac_srv::core
{
    namespace
    {
        constexpr std::string_view kSection = "SERVER";

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
            });
        }

        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t");
            if (first == std::string_view::npos) return {};
            const auto last = text.find_last_not_of(" \t");
            return text.substr(first, last - first + 1);
        }

        std::vector<std::string> split_list(std::string_view value)
        {
            std::vector<std::string> items;
            while (true)
            {
                const auto end = value.find(';');
                const auto item = trim(value.substr(0, end));
                if (!item.empty()) items.emplace_back(item);
                if (end == std::string_view::npos) break;
                value.remove_prefix(end + 1);
            }
            return items;
        }

        std::string join_list(const std::vector<std::string>& items)
        {
            std::string joined;
            for (const auto& item : items)
            {
                if (!joined.empty()) joined += ';';
                joined += item;
            }
            return joined;
        }

        // CSP encodes a minimum CSP version in TRACK as "csp/<version>/../<track>".
        std::string_view csp_prefix(std::string_view track_value)
        {
            if (!track_value.starts_with("csp/")) return {};
            const auto marker = track_value.rfind("/../");
            return marker == std::string_view::npos ? std::string_view{} : track_value.substr(0, marker + 4);
        }
    }

    ContentSelection read_content_selection(std::string_view server_cfg)
    {
        const auto ini = IniDocument::parse(server_cfg);
        const auto value = [&](std::string_view key) { return ini.get(kSection, key).value_or(""); };
        ContentSelection selection;
        const auto track = value("TRACK");
        selection.track = track.substr(csp_prefix(track).size());
        selection.config_track = value("CONFIG_TRACK");
        selection.cars = split_list(value("CARS"));
        selection.legal_tyres = split_list(value("LEGAL_TYRES"));
        return selection;
    }

    std::string write_content_selection(std::string_view server_cfg, const ContentSelection& selection)
    {
        auto ini = IniDocument::parse(server_cfg);
        const auto current = read_content_selection(server_cfg);
        // Rewrite a key only when its value changes, so hand formatting survives a round trip.
        const auto update = [&](std::string_view key, bool changed, const std::string& value) {
            if (changed || !ini.get(kSection, key)) ini.set(kSection, key, value);
        };

        const auto track = ini.get(kSection, "TRACK").value_or("");
        update("TRACK", current.track != selection.track, std::string{csp_prefix(track)} + selection.track);
        update("CONFIG_TRACK", current.config_track != selection.config_track, selection.config_track);
        update("CARS", current.cars != selection.cars, join_list(selection.cars));
        update("LEGAL_TYRES", current.legal_tyres != selection.legal_tyres, join_list(selection.legal_tyres));
        return ini.render();
    }

    MissingContent find_missing_content(const ContentSelection& selection, std::span<const library::Car> cars,
                                        std::span<const library::Track> tracks)
    {
        MissingContent missing;
        if (!selection.track.empty())
        {
            const auto track = std::ranges::find_if(tracks, [&](const auto& t) { return iequals(t.id, selection.track); });
            if (track == tracks.end()) missing.track = true;
            else missing.layout = library::find_layout(*track, selection.config_track) == nullptr;
        }

        std::vector<library::Car> installed;
        for (const auto& id : selection.cars)
        {
            const auto car = std::ranges::find_if(cars, [&](const auto& c) { return iequals(c.id, id); });
            if (car == cars.end()) missing.cars.push_back(id);
            else installed.push_back(*car);
        }

        const auto offered = library::legal_tyre_options(installed);
        for (const auto& tyre : selection.legal_tyres)
        {
            if (std::ranges::none_of(offered, [&](const auto& o) { return o.short_name == tyre; })) missing.legal_tyres.push_back(tyre);
        }
        return missing;
    }
}
