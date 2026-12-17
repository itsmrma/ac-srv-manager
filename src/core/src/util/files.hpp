#pragma once

// Private file helpers shared by the core implementation (not part of the public interface).

#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>

namespace ac_srv::core::util
{
    // Whole file as bytes, or nothing when it is not a readable regular file.
    [[nodiscard]] inline std::optional<std::string> read_file(const std::filesystem::path& file)
    {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(file, ec))
        {
            return std::nullopt;
        }
        std::ifstream in{file, std::ios::binary};
        if (!in)
        {
            return std::nullopt;
        }
        std::ostringstream bytes;
        bytes << in.rdbuf();
        return std::move(bytes).str();
    }
}