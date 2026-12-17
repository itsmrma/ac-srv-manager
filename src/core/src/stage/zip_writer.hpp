#pragma once

#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core::detail
{
    // Streams a ZIP archive of stored (uncompressed) entries. Names are UTF-8 with '/' separators;
    // entries carry Unix permissions so Linux hosts keep acServer and the launch script executable.
    // Archives are limited to 4 GiB and 65535 entries (no ZIP64), far above any Server Package.
    class ZipWriter
    {
    public:
        explicit ZipWriter(std::ostream& out);

        void add_file(std::string_view name, std::string_view data, bool executable = false);
        void add_directory(std::string_view name); // "name/" is stored

        // Writes the central directory. Nothing may be added afterwards.
        void finish();

    private:
        struct CentralEntry
        {
            std::string name;
            std::uint32_t crc = 0;
            std::uint32_t size = 0;
            std::uint32_t offset = 0;
            std::uint32_t external_attributes = 0;
        };

        void add_entry(std::string name, std::string_view data, std::uint32_t external_attributes);

        std::ostream& m_out;
        std::uint64_t m_offset = 0;
        std::uint16_t m_dos_time = 0;
        std::uint16_t m_dos_date = 0;
        std::vector<CentralEntry> m_entries;
    };

    [[nodiscard]] std::uint32_t crc32(std::string_view data) noexcept;
}
