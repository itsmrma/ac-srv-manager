#include <ac_srv/core/config/entry_list.hpp>

#include "ini_text.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace ac_srv::core
{
    namespace
    {
        constexpr std::array<std::string_view, 9> kKnownKeys{"MODEL",   "SKIN",    "SPECTATOR_MODE", "DRIVERNAME", "TEAM",
                                                             "GUID",    "BALLAST", "RESTRICTOR",     "FIXED_SETUP"};

        std::string section_name(std::size_t index)
        {
            return "CAR_" + std::to_string(index);
        }

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
                return lower(x) == lower(y);
            });
        }

        bool is_known_key(std::string_view key)
        {
            return std::ranges::any_of(kKnownKeys, [&](std::string_view known) { return iequals(known, key); });
        }

        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t");
            if (first == std::string_view::npos)
            {
                return {};
            }
            const auto last = text.find_last_not_of(" \t");
            return text.substr(first, last - first + 1);
        }

        std::vector<std::string> split_guids(std::string_view value)
        {
            std::vector<std::string> guids;
            while (true)
            {
                const auto end = value.find(';');
                const auto item = trim(value.substr(0, end));
                if (!item.empty())
                {
                    guids.emplace_back(item);
                }
                if (end == std::string_view::npos)
                {
                    break;
                }
                value.remove_prefix(end + 1);
            }
            return guids;
        }

        EntrySlot read_slot(const detail::IniText& ini, const std::string& section)
        {
            const auto value = [&](std::string_view key) { return ini.get(section, key).value_or(""); };
            EntrySlot slot;
            slot.model = value("MODEL");
            slot.skin = value("SKIN");
            slot.spectator_mode = detail::get_int(ini, section, "SPECTATOR_MODE", 0) != 0;
            slot.driver_name = value("DRIVERNAME");
            slot.team = value("TEAM");
            slot.guids = split_guids(value("GUID"));
            slot.ballast = detail::get_int(ini, section, "BALLAST", 0);
            slot.restrictor = detail::get_int(ini, section, "RESTRICTOR", 0);
            slot.fixed_setup = value("FIXED_SETUP");
            for (auto& [key, text] : ini.entries(section))
            {
                if (!is_known_key(key))
                {
                    slot.extra.emplace_back(std::move(key), std::move(text));
                }
            }
            return slot;
        }

        std::string join_guids(const std::vector<std::string>& guids)
        {
            std::string joined;
            for (const auto& guid : guids)
            {
                if (!joined.empty())
                {
                    joined += ';';
                }
                joined += guid;
            }
            return joined;
        }

        // The known fields of a slot as INI values, in kKnownKeys order.
        std::array<std::string, kKnownKeys.size()> field_values(const EntrySlot& slot)
        {
            return {slot.model,
                    slot.skin,
                    slot.spectator_mode ? "1" : "0",
                    slot.driver_name,
                    slot.team,
                    join_guids(slot.guids),
                    std::to_string(slot.ballast),
                    std::to_string(slot.restrictor),
                    slot.fixed_setup};
        }

        // Rewrites only the lines of fields whose value changes, so untouched lines keep their
        // spelling, spacing and formatting.
        void update_slot(detail::IniText& ini, const std::string& section, const EntrySlot& current, const EntrySlot& slot)
        {
            if (current == slot)
            {
                return;
            }
            const auto before = field_values(current);
            const auto after = field_values(slot);
            for (std::size_t f = 0; f < kKnownKeys.size(); ++f)
            {
                if (before[f] != after[f])
                {
                    ini.set(section, kKnownKeys[f], after[f]);
                }
            }
            for (const auto& [key, value] : current.extra)
            {
                if (std::ranges::none_of(slot.extra, [&](const auto& e) { return iequals(e.first, key); }))
                {
                    ini.erase(section, key);
                }
            }
            for (const auto& [key, value] : slot.extra)
            {
                const auto old = std::ranges::find_if(current.extra, [&](const auto& e) { return iequals(e.first, key); });
                if (old == current.extra.end() || old->second != value)
                {
                    ini.set(section, key, value);
                }
            }
        }

        // A new [CAR_n] section with every field acServer.exe reads (FIXED_SETUP only when set).
        void add_slot(detail::IniText& ini, const std::string& section, const EntrySlot& slot)
        {
            const auto values = field_values(slot);
            for (std::size_t f = 0; f < kKnownKeys.size(); ++f)
            {
                if (kKnownKeys[f] != "FIXED_SETUP" || !values[f].empty())
                {
                    ini.set(section, kKnownKeys[f], values[f]);
                }
            }
            for (const auto& [key, value] : slot.extra)
            {
                ini.set(section, key, value);
            }
        }

        std::vector<EntrySlot> read_slots(const detail::IniText& ini)
        {
            std::vector<EntrySlot> slots;
            for (std::size_t i = 0; ini.has_section(section_name(i)); ++i)
            {
                slots.push_back(read_slot(ini, section_name(i)));
            }
            return slots;
        }
    }

    std::vector<EntrySlot> read_entry_list(std::string_view entry_list_ini)
    {
        return read_slots(detail::IniText{entry_list_ini});
    }

    std::string write_entry_list(std::string_view entry_list_ini, std::span<const EntrySlot> slots)
    {
        detail::IniText ini{entry_list_ini};
        const auto current = read_slots(ini);
        for (std::size_t i = 0; i < slots.size(); ++i)
        {
            if (i < current.size())
            {
                update_slot(ini, section_name(i), current[i], slots[i]);
            }
            else
            {
                add_slot(ini, section_name(i), slots[i]);
            }
        }
        for (auto i = slots.size(); i < current.size(); ++i)
        {
            ini.remove_section(section_name(i));
        }
        return ini.str();
    }
}
