#include <ac_srv/core/config/blacklist.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>

namespace ac_srv::core
{
    namespace
    {
        // SteamID64 of individual accounts: universe 1, type 1, instance 1, 32-bit account
        // number above 0 (76561197960265728 + account number).
        constexpr std::uint64_t kFirstIndividual = 76561197960265729ULL;
        constexpr std::uint64_t kLastIndividual = 76561202255233023ULL;

        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos)
            {
                return {};
            }
            return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
        }
    }

    bool is_valid_steam64_guid(std::string_view text)
    {
        if (text.size() != 17 || !std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; }))
        {
            return false;
        }
        std::uint64_t value{};
        std::from_chars(text.data(), text.data() + text.size(), value);
        return value >= kFirstIndividual && value <= kLastIndividual;
    }

    Blacklist Blacklist::parse(std::string_view text)
    {
        Blacklist blacklist;
        while (!text.empty())
        {
            const auto end = text.find('\n');
            const auto line = trim(text.substr(0, end));
            if (!line.empty())
            {
                blacklist.m_entries.emplace_back(line);
            }
            text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        }
        return blacklist;
    }

    std::string Blacklist::render() const
    {
        std::string text;
        for (const auto& entry : m_entries)
        {
            text += entry;
            text += '\n';
        }
        return text;
    }

    BlacklistAddResult Blacklist::add(std::string_view guid)
    {
        guid = trim(guid);
        if (!is_valid_steam64_guid(guid))
        {
            return BlacklistAddResult::Invalid;
        }
        if (std::ranges::find(m_entries, guid) != m_entries.end())
        {
            return BlacklistAddResult::Duplicate;
        }
        m_entries.emplace_back(guid);
        return BlacklistAddResult::Added;
    }

    bool Blacklist::remove(std::string_view entry)
    {
        const auto it = std::ranges::find(m_entries, trim(entry));
        if (it == m_entries.end())
        {
            return false;
        }
        m_entries.erase(it);
        return true;
    }

    std::vector<std::string> Blacklist::search(std::string_view query) const
    {
        query = trim(query);
        std::vector<std::string> matches;
        for (const auto& entry : m_entries)
        {
            if (entry.find(query) != std::string::npos)
            {
                matches.push_back(entry);
            }
        }
        return matches;
    }
}
