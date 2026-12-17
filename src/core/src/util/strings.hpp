#pragma once

// Private text helpers shared by the core implementation (not part of the public interface).

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace ac_srv::core::util
{
    inline constexpr std::string_view kBlanks = " \t";
    inline constexpr std::string_view kWhitespace = " \t\r\n";

    // `text` without leading and trailing characters from `chars`.
    [[nodiscard]] constexpr std::string_view trim(std::string_view text, std::string_view chars = kWhitespace) noexcept
    {
        const auto first = text.find_first_not_of(chars);
        if (first == std::string_view::npos)
        {
            return {};
        }
        return text.substr(first, text.find_last_not_of(chars) - first + 1);
    }

    [[nodiscard]] constexpr char lower_ascii(char c) noexcept
    {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }

    [[nodiscard]] inline std::string to_lower(std::string_view text)
    {
        std::string result{text};
        std::ranges::transform(result, result.begin(), lower_ascii);
        return result;
    }

    // ASCII case-insensitive equality.
    [[nodiscard]] inline bool iequals(std::string_view a, std::string_view b) noexcept
    {
        return std::ranges::equal(a, b, [](char x, char y) { return lower_ascii(x) == lower_ascii(y); });
    }

    // The whole of `text` as a number, or nothing when it is empty, has trailing characters
    // or does not fit `T`.
    template <typename T>
    [[nodiscard]] std::optional<T> parse_integer(std::string_view text) noexcept
    {
        T value{};
        const auto* last = text.data() + text.size();
        const auto [end, error] = std::from_chars(text.data(), last, value);
        if (text.empty() || error != std::errc{} || end != last)
        {
            return std::nullopt;
        }
        return value;
    }
}