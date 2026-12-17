#include "library_io.hpp"

#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <fstream>
#include <sstream>
#include <system_error>

namespace ac_srv::core::library::detail
{
    namespace fs = std::filesystem;

    void write_file_atomically(const fs::path& file, std::string_view bytes)
    {
        if (file.has_parent_path()) fs::create_directories(file.parent_path());

        auto temp = file;
        temp += L".tmp" + std::to_wstring(::GetCurrentProcessId()) + L"_" + std::to_wstring(::GetCurrentThreadId());
        {
            std::ofstream out{temp, std::ios::binary | std::ios::trunc};
            out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            out.flush();
            if (!out)
            {
                std::error_code ignored;
                fs::remove(temp, ignored);
                throw fs::filesystem_error{"cannot write file", temp, std::make_error_code(std::errc::io_error)};
            }
        }
        if (!::MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            const std::error_code ec{static_cast<int>(::GetLastError()), std::system_category()};
            std::error_code ignored;
            fs::remove(temp, ignored);
            throw fs::filesystem_error{"cannot replace file", file, ec};
        }
    }

    std::string to_utf8(const fs::path& p)
    {
        const auto u8 = p.u8string();
        return std::string{u8.begin(), u8.end()};
    }

    fs::path from_utf8(std::string_view text)
    {
        return fs::path{std::u8string{text.begin(), text.end()}};
    }

    std::wstring path_identity(const fs::path& p)
    {
        std::error_code ec;
        auto normal = fs::weakly_canonical(p, ec);
        if (ec) normal = p.lexically_normal();
        auto text = normal.make_preferred().wstring();
        while (text.size() > 3 && text.back() == L'\\') text.pop_back();
        std::ranges::transform(text, text.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
        return text;
    }
}
