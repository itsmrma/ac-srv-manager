#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core
{
    // True for a 17-digit Steam64 ID of an individual Steam account
    // (76561197960265729 ..= 76561202255233023), with no surrounding spaces.
    [[nodiscard]] bool is_valid_steam64_guid(std::string_view text);

    enum class BlacklistAddResult
    {
        Added,
        Invalid,   // not a Steam64 GUID
        Duplicate, // already on the Blacklist
    };

    // The Blacklist of a Server Preset: the banned Steam64 GUIDs of blacklist.txt, one per line.
    // Lines already in the file are kept as they are, even when they are not valid GUIDs,
    // so the UI can flag them rather than silently drop them.
    class Blacklist
    {
    public:
        [[nodiscard]] static Blacklist parse(std::string_view text);
        // One entry per line, each terminated by "\n"; empty for an empty Blacklist.
        [[nodiscard]] std::string render() const;

        [[nodiscard]] const std::vector<std::string>& entries() const noexcept { return m_entries; }

        // Adds the GUID (surrounding spaces ignored) at the end.
        BlacklistAddResult add(std::string_view guid);
        // False when the entry was not on the Blacklist.
        bool remove(std::string_view entry);
        // Entries containing `query` (surrounding spaces ignored); all entries for an empty query.
        [[nodiscard]] std::vector<std::string> search(std::string_view query) const;

    private:
        std::vector<std::string> m_entries;
    };
}
