#include <ac_srv/core/config/mod_download_links.hpp>

#include <ac_srv/core/library/tolerant_json.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace ac_srv::core
{
    namespace
    {
        using Json = nlohmann::ordered_json;

        constexpr std::string_view kCars = "cars";
        constexpr std::string_view kTrack = "track";
        constexpr std::string_view kId = "id";
        constexpr std::string_view kUrl = "url";
        constexpr std::string_view kFile = "file";
        constexpr std::string_view kVersion = "version";

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
                return lower(x) == lower(y);
            });
        }

        bool is_blank(std::string_view text)
        {
            return text.find_first_not_of(" \t\r\n") == std::string_view::npos;
        }

        // The content.json object; nullopt when the text is not a JSON object. Blank text is {}.
        std::optional<Json> parse(std::string_view cm_content)
        {
            if (is_blank(cm_content))
            {
                return Json::object();
            }
            auto json = Json::parse(library::sanitize_ac_json(cm_content).text, nullptr, /*allow_exceptions*/ false);
            if (!json.is_object())
            {
                return std::nullopt;
            }
            return json;
        }

        std::string render(const Json& json)
        {
            return json.empty() ? std::string{} : json.dump(2) + "\n";
        }

        std::string string_of(const Json& entry, std::string_view key)
        {
            if (!entry.is_object())
            {
                return {};
            }
            const auto it = entry.find(key);
            return it != entry.end() && it->is_string() ? it->get<std::string>() : std::string{};
        }

        // The key of `id` in the "cars" object (matched case-insensitively).
        Json::iterator find_car(Json& cars, std::string_view id)
        {
            for (auto it = cars.begin(); it != cars.end(); ++it)
            {
                if (iequals(it.key(), id))
                {
                    return it;
                }
            }
            return cars.end();
        }

        // The track entry applies to `track` when it names no Track or names this one.
        bool track_entry_applies(const Json& entry, std::string_view track)
        {
            const auto id = string_of(entry, kId);
            return id.empty() || iequals(id, track);
        }

        void set_or_erase(Json& entry, std::string_view key, const std::string& value)
        {
            if (value.empty())
            {
                entry.erase(std::string{key});
            }
            else
            {
                entry[std::string{key}] = value;
            }
        }

        // Applies url/version to an entry; a new entry lists "version" before "url" like the
        // AC Server Wrapper documentation.
        void apply_link(Json& entry, const ModDownloadLink& link)
        {
            if (!entry.is_object())
            {
                entry = Json::object();
            }
            if (!entry.contains(kUrl) && !entry.contains(kVersion) && !link.version.empty())
            {
                entry[std::string{kVersion}] = link.version;
            }
            set_or_erase(entry, kVersion, link.version);
            set_or_erase(entry, kUrl, link.url);
        }

        bool offers_download(const Json& entry)
        {
            return !string_of(entry, kUrl).empty() || !string_of(entry, kFile).empty();
        }
    }

    std::vector<ModDownloadLink> read_mod_download_links(std::string_view cm_content, const ContentSelection& selection)
    {
        auto json = parse(cm_content).value_or(Json::object());
        std::vector<ModDownloadLink> links;

        if (!selection.track.empty())
        {
            ModDownloadLink link{ModContentKind::Track, selection.track, {}, {}};
            if (const auto it = json.find(kTrack); it != json.end() && track_entry_applies(*it, selection.track))
            {
                link.url = string_of(*it, kUrl);
                link.version = string_of(*it, kVersion);
            }
            links.push_back(std::move(link));
        }

        auto cars = json.find(kCars);
        for (const auto& id : selection.cars)
        {
            ModDownloadLink link{ModContentKind::Car, id, {}, {}};
            if (cars != json.end() && cars->is_object())
            {
                if (const auto car = find_car(*cars, id); car != cars->end())
                {
                    link.url = string_of(*car, kUrl);
                    link.version = string_of(*car, kVersion);
                }
            }
            links.push_back(std::move(link));
        }
        return links;
    }

    std::string write_mod_download_links(std::string_view cm_content, std::span<const ModDownloadLink> links)
    {
        auto parsed = parse(cm_content);
        if (!parsed)
        {
            throw std::invalid_argument{"cm_content/content.json is not a JSON object"};
        }
        auto& json = *parsed;

        for (const auto& link : links)
        {
            const bool empty = link.url.empty() && link.version.empty();
            if (link.kind == ModContentKind::Track)
            {
                auto track = json.find(kTrack);
                if (track == json.end())
                {
                    if (empty)
                    {
                        continue;
                    }
                    track = json.emplace(std::string{kTrack}, Json::object()).first;
                    (*track)[std::string{kId}] = link.id;
                }
                else if (!track_entry_applies(*track, link.id))
                {
                    // A link written for another Track: replace it.
                    *track = Json::object({{std::string{kId}, link.id}});
                }
                apply_link(*track, link);
                if (!empty && !track->contains(kId))
                {
                    // Record which Track an unnamed entry now links to.
                    (*track)[std::string{kId}] = link.id;
                }
                if (empty)
                {
                    track->erase(std::string{kId});
                }
                if (track->empty())
                {
                    json.erase(std::string{kTrack});
                }
                continue;
            }

            auto cars = json.find(kCars);
            if (cars == json.end() || !cars->is_object())
            {
                if (empty)
                {
                    continue;
                }
                // A new "cars" map goes in front of "track", as Content Manager writes it.
                Json reordered = Json::object();
                for (auto& [key, value] : json.items())
                {
                    if (key == kTrack)
                    {
                        reordered[std::string{kCars}] = Json::object();
                    }
                    reordered[key] = std::move(value);
                }
                if (!reordered.contains(kCars))
                {
                    reordered[std::string{kCars}] = Json::object();
                }
                json = std::move(reordered);
                cars = json.find(kCars);
            }
            auto car = find_car(*cars, link.id);
            if (car == cars->end())
            {
                if (empty)
                {
                    continue;
                }
                (*cars)[link.id] = Json::object();
                car = find_car(*cars, link.id);
            }
            apply_link(*car, link);
            if (car->empty())
            {
                cars->erase(car);
            }
            if (cars->empty())
            {
                json.erase(std::string{kCars});
            }
        }
        return render(json);
    }

    bool is_valid_download_url(std::string_view url)
    {
        const auto scheme_end = url.find("://");
        if (scheme_end == std::string_view::npos)
        {
            return false;
        }
        const auto scheme = url.substr(0, scheme_end);
        if (!iequals(scheme, "http") && !iequals(scheme, "https"))
        {
            return false;
        }
        const auto rest = url.substr(scheme_end + 3);
        const auto host = rest.substr(0, rest.find_first_of("/?#"));
        if (host.empty() || host.starts_with(':'))
        {
            return false;
        }
        return std::ranges::none_of(url, [](char c) {
            const auto byte = static_cast<unsigned char>(c);
            return byte <= 0x20 || byte == 0x7F || c == '"' || c == '<' || c == '>' || c == '\\';
        });
    }

    std::string cm_content_for(std::string_view cm_content, const ContentSelection& selection)
    {
        auto parsed = parse(cm_content);
        if (!parsed)
        {
            return {};
        }
        auto& json = *parsed;

        if (auto cars = json.find(kCars); cars != json.end())
        {
            if (cars->is_object())
            {
                for (auto car = cars->begin(); car != cars->end();)
                {
                    const auto selected = std::ranges::any_of(selection.cars, [&](const auto& id) { return iequals(id, car.key()); });
                    car = selected && offers_download(*car) ? std::next(car) : cars->erase(car);
                }
            }
            if (!cars->is_object() || cars->empty())
            {
                json.erase(std::string{kCars});
            }
        }

        if (auto track = json.find(kTrack); track != json.end())
        {
            if (track->is_object() && !selection.track.empty() && track_entry_applies(*track, selection.track) &&
                offers_download(*track))
            {
                track->erase(std::string{kId});
            }
            else
            {
                json.erase(std::string{kTrack});
            }
        }

        // Without a Car or Track to offer, weather packages alone are not worth a file.
        if (!json.contains(kCars) && !json.contains(kTrack))
        {
            return {};
        }
        return render(json);
    }
}
