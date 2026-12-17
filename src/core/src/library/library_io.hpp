#pragma once

// Private file helpers shared by the Mod Library implementation.

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace ac_srv::core::library::detail
{
    // Writes to a sibling temporary file, then atomically replaces the target.
    // Throws std::filesystem::filesystem_error on failure.
    void write_file_atomically(const std::filesystem::path& file, std::string_view bytes);

    [[nodiscard]] std::string to_utf8(const std::filesystem::path& p);
    [[nodiscard]] std::filesystem::path from_utf8(std::string_view text);

    // Case-insensitive normalized identity for comparing/de-duplicating Windows paths.
    [[nodiscard]] std::wstring path_identity(const std::filesystem::path& p);
}
