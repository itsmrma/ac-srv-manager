#include "car_data.hpp"

#include "library_io.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cwctype>
#include <map>
#include <system_error>

namespace ac_srv::core::library::detail
{
    namespace fs = std::filesystem;

    namespace
    {
        // ---- data.acd ----------------------------------------------------------------

        // 32-bit two's complement wrap-around, as the reference implementation computes in int.
        std::int32_t wrap(std::int64_t value)
        {
            return static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(value)));
        }

        // The archive key: eight byte values derived from the lower-case folder name, joined by '-'.
        std::string acd_key(std::string_view car_id)
        {
            std::vector<std::int32_t> c;
            for (const wchar_t ch : from_utf8(car_id).wstring())
            {
                c.push_back(static_cast<std::int32_t>(std::towlower(ch)));
            }
            const auto n = static_cast<std::int64_t>(c.size());

            std::array<std::int32_t, 8> v{};
            for (const auto ch : c) v[0] = wrap(std::int64_t{v[0]} + ch);
            for (std::int64_t i = 0; i < n - 1; i += 2)
            {
                v[1] = wrap(std::int64_t{v[1]} * c[i]);
                v[1] = wrap(std::int64_t{v[1]} - c[i + 1]);
            }
            for (std::int64_t i = 1; i < n - 3; i += 3)
            {
                v[2] = wrap(std::int64_t{v[2]} * c[i]);
                v[2] = v[2] / (c[i + 1] + 0x1b);
                v[2] = wrap(std::int64_t{v[2]} - 0x1b - c[i - 1]);
            }
            v[3] = 0x1683;
            for (std::int64_t i = 1; i < n; ++i) v[3] = wrap(std::int64_t{v[3]} - c[i]);
            v[4] = 0x42;
            for (std::int64_t i = 1; i < n - 4; i += 4)
            {
                v[4] = wrap(wrap(std::int64_t{c[i] + 0xf} * v[4]) * std::int64_t{c[i - 1] + 0xf} + 0x16);
            }
            v[5] = 0x65;
            for (std::int64_t i = 0; i < n - 2; i += 2) v[5] = wrap(std::int64_t{v[5]} - c[i]);
            v[6] = 0xab;
            for (std::int64_t i = 0; i < n - 2; i += 2)
            {
                if (c[i] != 0) v[6] = v[6] % c[i];
            }
            v[7] = 0xab;
            for (std::int64_t i = 0; i < n - 1; ++i)
            {
                if (c[i] != 0) v[7] = v[7] / c[i];
                v[7] = wrap(std::int64_t{v[7]} + c[i + 1]);
            }

            std::string key;
            for (std::size_t i = 0; i < v.size(); ++i)
            {
                if (i > 0) key += '-';
                key += std::to_string(static_cast<std::uint32_t>(v[i]) & 0xFF);
            }
            return key;
        }

        class Reader
        {
        public:
            explicit Reader(std::string_view bytes) : m_bytes{bytes} {}

            [[nodiscard]] std::size_t remaining() const { return m_bytes.size() - m_pos; }

            std::optional<std::int32_t> int32()
            {
                if (remaining() < 4) return std::nullopt;
                std::uint32_t value = 0;
                for (int i = 0; i < 4; ++i) value |= std::uint32_t{static_cast<std::uint8_t>(m_bytes[m_pos + i])} << (8 * i);
                m_pos += 4;
                return static_cast<std::int32_t>(value);
            }

            std::optional<std::string_view> take(std::size_t count)
            {
                if (remaining() < count) return std::nullopt;
                const auto part = m_bytes.substr(m_pos, count);
                m_pos += count;
                return part;
            }

            void rewind() { m_pos = 0; }

        private:
            std::string_view m_bytes;
            std::size_t m_pos = 0;
        };

        bool iequals(std::string_view a, std::string_view b)
        {
            return std::ranges::equal(a, b, [](char x, char y) {
                return std::towlower(static_cast<unsigned char>(x)) == std::towlower(static_cast<unsigned char>(y));
            });
        }

        // ---- tyres.ini ---------------------------------------------------------------

        std::string_view trim(std::string_view text)
        {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos) return {};
            const auto last = text.find_last_not_of(" \t\r\n");
            return text.substr(first, last - first + 1);
        }

        // Index of a [PREFIX] or [PREFIX_<n>] section name, or nothing for any other section.
        std::optional<int> compound_index(std::string_view section, std::string_view prefix)
        {
            if (section.size() < prefix.size() || !iequals(section.substr(0, prefix.size()), prefix)) return std::nullopt;
            auto rest = section.substr(prefix.size());
            if (rest.empty()) return 0;
            if (rest.front() != '_' || rest.size() < 2) return std::nullopt;
            rest.remove_prefix(1);
            int value = 0;
            for (const char ch : rest)
            {
                if (ch < '0' || ch > '9' || value > 10000) return std::nullopt;
                value = value * 10 + (ch - '0');
            }
            return value + 1; // [FRONT] comes before [FRONT_0]/[FRONT_1]
        }

        std::vector<TyreCompound> compounds_with_prefix(std::string_view ini, std::string_view prefix)
        {
            std::map<int, TyreCompound> by_index;
            std::optional<int> current;
            while (!ini.empty())
            {
                const auto eol = ini.find('\n');
                auto line = ini.substr(0, eol);
                ini = eol == std::string_view::npos ? std::string_view{} : ini.substr(eol + 1);
                line = trim(line.substr(0, line.find(';')));
                if (line.starts_with('['))
                {
                    const auto close = line.find(']');
                    current = compound_index(trim(line.substr(1, close == std::string_view::npos ? line.npos : close - 1)), prefix);
                    if (current) by_index.try_emplace(*current);
                    continue;
                }
                if (!current) continue;
                const auto equals = line.find('=');
                if (equals == std::string_view::npos) continue;
                const auto key = trim(line.substr(0, equals));
                const auto value = std::string{trim(line.substr(equals + 1))};
                if (iequals(key, "SHORT_NAME")) by_index[*current].short_name = value;
                else if (iequals(key, "NAME")) by_index[*current].name = value;
            }

            std::vector<TyreCompound> compounds;
            for (auto& [index, compound] : by_index)
            {
                if (compound.short_name.empty()) continue;
                if (std::ranges::any_of(compounds, [&](const auto& c) { return c.short_name == compound.short_name; })) continue;
                if (compound.name.empty()) compound.name = compound.short_name;
                compounds.push_back(std::move(compound));
            }
            return compounds;
        }

        // Decoded text with a wrong key is mostly control characters; real INI text has none
        // besides tabs and line breaks.
        bool looks_like_text(std::string_view text)
        {
            return !text.empty() && std::ranges::none_of(text, [](char ch) {
                const auto byte = static_cast<unsigned char>(ch);
                return byte < 0x20 && byte != '\t' && byte != '\r' && byte != '\n';
            });
        }
    }

    std::optional<std::string> read_acd_entry(std::string_view archive, std::string_view car_id, std::string_view file_name)
    {
        Reader reader{archive};
        if (reader.int32() != -1111) reader.rewind();
        else if (!reader.int32()) return std::nullopt; // version of the newer archive format

        while (reader.remaining() > 0)
        {
            const auto name_length = reader.int32();
            if (!name_length || *name_length < 0) return std::nullopt;
            const auto name = reader.take(static_cast<std::size_t>(*name_length));
            const auto size = reader.int32();
            if (!name || !size || *size < 0 || static_cast<std::size_t>(*size) > reader.remaining() / 4) return std::nullopt;
            const auto data = reader.take(static_cast<std::size_t>(*size) * 4);
            if (!iequals(*name, file_name)) continue;

            const auto key = acd_key(car_id);
            std::string decoded(static_cast<std::size_t>(*size), '\0');
            for (std::size_t i = 0; i < decoded.size(); ++i)
            {
                const auto stored = static_cast<std::uint8_t>((*data)[i * 4]);
                decoded[i] = static_cast<char>(static_cast<std::uint8_t>(stored - static_cast<std::uint8_t>(key[i % key.size()])));
            }
            return decoded;
        }
        return std::nullopt;
    }

    std::vector<TyreCompound> parse_tyre_compounds(std::string_view tyres_ini)
    {
        auto compounds = compounds_with_prefix(tyres_ini, "FRONT");
        if (compounds.empty()) compounds = compounds_with_prefix(tyres_ini, "REAR");
        return compounds;
    }

    std::vector<TyreCompound> read_tyre_compounds(const fs::path& car_folder, std::string_view car_id,
                                                  std::vector<LibraryDiagnostic>& diagnostics)
    {
        const auto unpacked = car_folder / "data" / "tyres.ini";
        if (const auto ini = read_file(unpacked))
        {
            auto compounds = parse_tyre_compounds(*ini);
            if (compounds.empty()) diagnostics.push_back({unpacked, "tyres.ini declares no tyre compounds"});
            return compounds;
        }

        const auto packed = car_folder / "data.acd";
        const auto archive = read_file(packed);
        if (!archive) return {};
        if (const auto ini = read_acd_entry(*archive, car_id, "tyres.ini"); ini && looks_like_text(*ini))
        {
            auto compounds = parse_tyre_compounds(*ini);
            if (!compounds.empty()) return compounds;
        }
        diagnostics.push_back({packed, "tyre compounds could not be read from data.acd (packed for another folder name?)"});
        return {};
    }
}
