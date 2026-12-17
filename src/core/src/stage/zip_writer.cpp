#include "zip_writer.hpp"

#include <array>
#include <chrono>
#include <ctime>
#include <limits>
#include <stdexcept>

namespace ac_srv::core::detail
{
    namespace
    {
        constexpr std::uint32_t kLocalHeader = 0x04034B50;
        constexpr std::uint32_t kCentralHeader = 0x02014B50;
        constexpr std::uint32_t kEndOfCentralDirectory = 0x06054B50;
        constexpr std::uint16_t kVersionNeeded = 20;          // 2.0: directories
        constexpr std::uint16_t kVersionMadeByUnix = 0x031E;  // Unix host, spec 3.0: external attributes are a Unix mode
        constexpr std::uint16_t kUtf8Names = 0x0800;          // general purpose flag bit 11
        constexpr std::uint32_t kRegularFile = 0100644;
        constexpr std::uint32_t kExecutableFile = 0100755;
        constexpr std::uint32_t kDirectory = 040755;
        constexpr std::uint32_t kMsDosDirectory = 0x10;

        constexpr std::array<std::uint32_t, 256> make_crc_table() noexcept
        {
            std::array<std::uint32_t, 256> table{};
            for (std::uint32_t n = 0; n < 256; ++n)
            {
                auto c = n;
                for (int k = 0; k < 8; ++k)
                {
                    c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                }
                table[n] = c;
            }
            return table;
        }

        constexpr auto kCrcTable = make_crc_table();

        void put16(std::string& out, std::uint32_t value)
        {
            out.push_back(static_cast<char>(value & 0xFF));
            out.push_back(static_cast<char>((value >> 8) & 0xFF));
        }

        void put32(std::string& out, std::uint32_t value)
        {
            put16(out, value & 0xFFFF);
            put16(out, value >> 16);
        }

        std::uint32_t checked32(std::uint64_t value)
        {
            if (value > std::numeric_limits<std::uint32_t>::max())
            {
                throw std::length_error{"ZIP archive larger than 4 GiB"};
            }
            return static_cast<std::uint32_t>(value);
        }
    }

    std::uint32_t crc32(std::string_view data) noexcept
    {
        std::uint32_t crc = 0xFFFFFFFFu;
        for (const char c : data)
        {
            crc = kCrcTable[(crc ^ static_cast<std::uint8_t>(c)) & 0xFF] ^ (crc >> 8);
        }
        return ~crc;
    }

    ZipWriter::ZipWriter(std::ostream& out) : m_out{out}
    {
        const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm local{};
        localtime_s(&local, &now);
        const auto year = local.tm_year + 1900 < 1980 ? 1980 : local.tm_year + 1900;
        m_dos_time = static_cast<std::uint16_t>((local.tm_hour << 11) | (local.tm_min << 5) | (local.tm_sec / 2));
        m_dos_date = static_cast<std::uint16_t>(((year - 1980) << 9) | ((local.tm_mon + 1) << 5) | local.tm_mday);
    }

    void ZipWriter::add_file(std::string_view name, std::string_view data, bool executable)
    {
        add_entry(std::string{name}, data, (executable ? kExecutableFile : kRegularFile) << 16);
    }

    void ZipWriter::add_directory(std::string_view name)
    {
        std::string dir{name};
        if (!dir.ends_with('/'))
        {
            dir.push_back('/');
        }
        add_entry(std::move(dir), {}, (kDirectory << 16) | kMsDosDirectory);
    }

    void ZipWriter::add_entry(std::string name, std::string_view data, std::uint32_t external_attributes)
    {
        if (m_entries.size() >= 0xFFFF)
        {
            throw std::length_error{"Too many ZIP entries"};
        }
        CentralEntry entry{std::move(name), crc32(data), checked32(data.size()), checked32(m_offset), external_attributes};

        std::string header;
        put32(header, kLocalHeader);
        put16(header, kVersionNeeded);
        put16(header, kUtf8Names);
        put16(header, 0); // stored
        put16(header, m_dos_time);
        put16(header, m_dos_date);
        put32(header, entry.crc);
        put32(header, entry.size);
        put32(header, entry.size);
        put16(header, checked32(entry.name.size()));
        put16(header, 0); // extra field length
        header += entry.name;

        m_out.write(header.data(), static_cast<std::streamsize>(header.size()));
        m_out.write(data.data(), static_cast<std::streamsize>(data.size()));
        m_offset += header.size() + data.size();
        checked32(m_offset);
        m_entries.push_back(std::move(entry));
    }

    void ZipWriter::finish()
    {
        const auto directory_offset = checked32(m_offset);
        std::string central;
        for (const auto& entry : m_entries)
        {
            put32(central, kCentralHeader);
            put16(central, kVersionMadeByUnix);
            put16(central, kVersionNeeded);
            put16(central, kUtf8Names);
            put16(central, 0); // stored
            put16(central, m_dos_time);
            put16(central, m_dos_date);
            put32(central, entry.crc);
            put32(central, entry.size);
            put32(central, entry.size);
            put16(central, checked32(entry.name.size()));
            put16(central, 0); // extra field length
            put16(central, 0); // comment length
            put16(central, 0); // disk number
            put16(central, 0); // internal attributes
            put32(central, entry.external_attributes);
            put32(central, entry.offset);
            central += entry.name;
        }
        const auto directory_size = checked32(central.size());
        put32(central, kEndOfCentralDirectory);
        put16(central, 0); // this disk
        put16(central, 0); // disk with the central directory
        put16(central, static_cast<std::uint32_t>(m_entries.size()));
        put16(central, static_cast<std::uint32_t>(m_entries.size()));
        put32(central, directory_size);
        put32(central, directory_offset);
        put16(central, 0); // comment length
        m_out.write(central.data(), static_cast<std::streamsize>(central.size()));
        m_out.flush();
        if (!m_out)
        {
            throw std::runtime_error{"Cannot write the ZIP archive"};
        }
    }
}
