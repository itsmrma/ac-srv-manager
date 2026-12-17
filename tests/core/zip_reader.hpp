#pragma once

// A minimal reader for the ZIP archives the Stage & Export pipeline writes, so tests can check
// what a Server Package ZIP contains. Reads the central directory and stored or empty entries,
// verifying each entry's CRC-32 against an independent bitwise implementation.

#include <catch_amalgamated.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace zip_reader
{
    struct Entry
    {
        std::string data;
        std::uint16_t method = 0;
        std::uint32_t unix_mode = 0; // high 16 bits of the external attributes
        bool directory = false;
        bool utf8 = false;
    };

    inline std::uint32_t crc32_bitwise(const std::string& bytes)
    {
        std::uint32_t crc = 0xFFFFFFFFu;
        for (const char c : bytes)
        {
            crc ^= static_cast<std::uint8_t>(c);
            for (int bit = 0; bit < 8; ++bit)
            {
                crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
            }
        }
        return ~crc;
    }

    inline std::uint32_t u16(const std::string& s, std::size_t at)
    {
        return static_cast<std::uint8_t>(s.at(at)) | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(s.at(at + 1))) << 8);
    }

    inline std::uint32_t u32(const std::string& s, std::size_t at)
    {
        return u16(s, at) | (u16(s, at + 2) << 16);
    }

    // Entries by name ("dir/" names for directories).
    inline std::map<std::string, Entry> read(const std::filesystem::path& file)
    {
        std::ifstream in{file, std::ios::binary};
        REQUIRE(in.good());
        std::ostringstream buffer;
        buffer << in.rdbuf();
        const auto zip = buffer.str();

        const auto eocd = zip.rfind(std::string{"PK\x05\x06", 4});
        REQUIRE(eocd != std::string::npos);
        const auto count = u16(zip, eocd + 10);
        auto at = static_cast<std::size_t>(u32(zip, eocd + 16));

        std::map<std::string, Entry> entries;
        for (std::uint32_t i = 0; i < count; ++i)
        {
            REQUIRE(u32(zip, at) == 0x02014B50u);
            const auto flags = u16(zip, at + 8);
            const auto method = u16(zip, at + 10);
            const auto crc = u32(zip, at + 16);
            const auto compressed = u32(zip, at + 20);
            const auto size = u32(zip, at + 24);
            const auto name_length = u16(zip, at + 28);
            const auto extra_length = u16(zip, at + 30);
            const auto comment_length = u16(zip, at + 32);
            const auto external = u32(zip, at + 38);
            const auto local = static_cast<std::size_t>(u32(zip, at + 42));
            const auto name = zip.substr(at + 46, name_length);

            REQUIRE(u32(zip, local) == 0x04034B50u);
            REQUIRE(u16(zip, local + 26) == name_length);
            REQUIRE(zip.substr(local + 30, name_length) == name);
            const auto data_at = local + 30 + name_length + u16(zip, local + 28);

            Entry entry;
            entry.method = static_cast<std::uint16_t>(method);
            REQUIRE(method == 0); // stored
            REQUIRE(compressed == size);
            entry.data = zip.substr(data_at, size);
            CHECK(crc32_bitwise(entry.data) == crc);
            entry.unix_mode = external >> 16;
            entry.directory = name.ends_with('/');
            entry.utf8 = (flags & 0x0800u) != 0;
            entries.emplace(name, std::move(entry));

            at += 46 + name_length + extra_length + comment_length;
        }
        return entries;
    }
}
