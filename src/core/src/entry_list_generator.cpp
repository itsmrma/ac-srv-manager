#include <ac_srv/core/entry_list_generator.hpp>

#include <ac_srv/core/config/blacklist.hpp>

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

namespace ac_srv::core
{
    namespace
    {
        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t\r");
            if (first == std::string_view::npos)
            {
                return {};
            }
            const auto last = text.find_last_not_of(" \t\r");
            return text.substr(first, last - first + 1);
        }

        std::vector<std::string_view> split(std::string_view text, char separator)
        {
            std::vector<std::string_view> parts;
            while (true)
            {
                const auto end = text.find(separator);
                parts.push_back(text.substr(0, end));
                if (end == std::string_view::npos)
                {
                    return parts;
                }
                text.remove_prefix(end + 1);
            }
        }

        bool all_digits(std::string_view text)
        {
            return std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
        }

        // One CSV record; "quoted" fields may hold the separator and "" for a quote.
        std::vector<std::string> csv_fields(std::string_view line, char separator)
        {
            std::vector<std::string> fields(1);
            bool quoted = false;
            for (std::size_t i = 0; i < line.size(); ++i)
            {
                const char c = line[i];
                if (quoted)
                {
                    if (c == '"' && i + 1 < line.size() && line[i + 1] == '"')
                    {
                        fields.back() += '"';
                        ++i;
                    }
                    else if (c == '"')
                    {
                        quoted = false;
                    }
                    else
                    {
                        fields.back() += c;
                    }
                }
                else if (c == '"' && trim(fields.back()).empty())
                {
                    fields.back().clear();
                    quoted = true;
                }
                else if (c == separator)
                {
                    fields.emplace_back();
                }
                else
                {
                    fields.back() += c;
                }
            }
            for (auto& field : fields)
            {
                field = std::string{trim(field)};
            }
            return fields;
        }

        enum class Column
        {
            Other,
            Name,
            Team,
            Guid,
        };

        Column column_of(std::string_view header)
        {
            std::string key;
            for (const char c : header)
            {
                if (std::isalnum(static_cast<unsigned char>(c)))
                {
                    key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
            }
            for (const auto* name : {"name", "driver", "drivername", "player", "playername"})
            {
                if (key == name) return Column::Name;
            }
            for (const auto* name : {"team", "teamname"})
            {
                if (key == name) return Column::Team;
            }
            for (const auto* name : {"guid", "steam", "steamid", "steam64", "steam64id", "steamguid", "steam64guid"})
            {
                if (key == name) return Column::Guid;
            }
            return Column::Other;
        }

        // Column roles when the record is a header row (names a GUID column, holds no GUID).
        std::optional<std::vector<Column>> header_columns(const std::vector<std::string>& fields)
        {
            std::vector<Column> columns;
            for (const auto& field : fields)
            {
                if (is_valid_steam64_guid(field))
                {
                    return std::nullopt;
                }
                columns.push_back(column_of(field));
            }
            if (std::ranges::find(columns, Column::Guid) == columns.end())
            {
                return std::nullopt;
            }
            return columns;
        }

        // Without a header: the first field holding a GUID is the GUID, the other non-empty
        // fields are the name, then the team.
        std::optional<ReservedDriver> driver_from(const std::vector<std::string>& fields)
        {
            ReservedDriver driver;
            std::vector<std::string> others;
            for (const auto& field : fields)
            {
                if (driver.guid.empty() && is_valid_steam64_guid(field))
                {
                    driver.guid = field;
                }
                else if (!field.empty())
                {
                    others.push_back(field);
                }
            }
            if (driver.guid.empty())
            {
                return std::nullopt;
            }
            if (!others.empty()) driver.name = others[0];
            if (others.size() > 1) driver.team = others[1];
            return driver;
        }

        std::optional<ReservedDriver> driver_from(const std::vector<std::string>& fields, const std::vector<Column>& columns)
        {
            ReservedDriver driver;
            for (std::size_t i = 0; i < fields.size() && i < columns.size(); ++i)
            {
                switch (columns[i])
                {
                case Column::Name: driver.name = fields[i]; break;
                case Column::Team: driver.team = fields[i]; break;
                case Column::Guid: driver.guid = fields[i]; break;
                case Column::Other: break;
                }
            }
            if (!is_valid_steam64_guid(driver.guid))
            {
                return std::nullopt;
            }
            return driver;
        }

        void add(ReservedDriverImport& result, ReservedDriver driver)
        {
            if (std::ranges::none_of(result.drivers, [&](const auto& d) { return d.guid == driver.guid; }))
            {
                result.drivers.push_back(std::move(driver));
            }
        }
    }

    ReservedDriverImport parse_reserved_drivers(std::string_view text)
    {
        std::vector<std::string_view> lines;
        for (const auto line : split(text, '\n'))
        {
            if (!trim(line).empty())
            {
                lines.push_back(trim(line));
            }
        }

        ReservedDriverImport result;
        const bool has_comma = std::ranges::any_of(lines, [](auto line) { return line.find(',') != std::string_view::npos; });
        if (!has_comma)
        {
            std::vector<std::string_view> items;
            for (const auto line : lines)
            {
                for (const auto item : split(line, ';'))
                {
                    if (!trim(item).empty())
                    {
                        items.push_back(trim(item));
                    }
                }
            }
            if (std::ranges::all_of(items, all_digits))
            {
                for (const auto item : items)
                {
                    if (is_valid_steam64_guid(item))
                    {
                        add(result, {.guid = std::string{item}});
                    }
                    else
                    {
                        result.rejected.emplace_back(item);
                    }
                }
                return result;
            }
        }

        const char separator = has_comma ? ',' : ';';
        std::optional<std::vector<Column>> columns;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const auto fields = csv_fields(lines[i], separator);
            if (i == 0 && (columns = header_columns(fields)))
            {
                continue;
            }
            auto driver = columns ? driver_from(fields, *columns) : driver_from(fields);
            if (driver)
            {
                add(result, std::move(*driver));
            }
            else
            {
                result.rejected.emplace_back(lines[i]);
            }
        }
        return result;
    }

    GeneratedEntryList generate_entry_list(const EntryListGeneration& request)
    {
        GeneratedEntryList result;
        if (request.cars.empty())
        {
            result.unplaced_drivers = request.drivers.size();
            return result;
        }

        auto count = request.slot_count;
        if (request.pitboxes > 0 && count > static_cast<std::size_t>(request.pitboxes))
        {
            count = static_cast<std::size_t>(request.pitboxes);
            result.capped_by_pitboxes = true;
        }

        const auto per_car = count / request.cars.size();
        const auto with_extra = count % request.cars.size();
        for (std::size_t c = 0; c < request.cars.size(); ++c)
        {
            const auto& car = request.cars[c];
            const auto slots = per_car + (c < with_extra ? 1 : 0);
            for (std::size_t k = 0; k < slots; ++k)
            {
                EntrySlot slot{.model = car.id};
                if (!car.skins.empty())
                {
                    slot.skin = car.skins[k % car.skins.size()].id;
                }
                result.slots.push_back(std::move(slot));
            }
        }

        const auto placed = std::min(request.drivers.size(), result.slots.size());
        for (std::size_t i = 0; i < placed; ++i)
        {
            const auto& driver = request.drivers[i];
            result.slots[i].driver_name = driver.name;
            result.slots[i].team = driver.team;
            result.slots[i].guids = {driver.guid};
        }
        result.unplaced_drivers = request.drivers.size() - placed;
        return result;
    }
}
