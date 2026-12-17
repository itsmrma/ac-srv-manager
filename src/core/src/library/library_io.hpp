#pragma once

// Private file helpers shared by the Mod Library implementation.

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace ac_srv::core::library::detail
{
    // Whole file as bytes, or nothing when it cannot be opened.
    [[nodiscard]] std::optional<std::string> read_file(const std::filesystem::path& file);

    // Writes to a sibling temporary file, then atomically replaces the target.
    // Throws std::filesystem::filesystem_error on failure.
    void write_file_atomically(const std::filesystem::path& file, std::string_view bytes);

    [[nodiscard]] std::string to_utf8(const std::filesystem::path& p);
    [[nodiscard]] std::filesystem::path from_utf8(std::string_view text);
}
