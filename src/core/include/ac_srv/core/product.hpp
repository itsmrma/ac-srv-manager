#pragma once

#include <string_view>

namespace ac_srv::core
{
    // Static identity of the application, shared by the UI shell, packaging and
    // exported Server Packages. Pure data: no OS or UI dependencies.
    struct ProductInfo
    {
        std::string_view name;           // machine name, e.g. used for %LocalAppData% folders
        std::string_view display_name;   // human-readable title shown in the UI
        std::string_view version;        // semantic version of this build
        std::string_view license;        // SPDX identifier
        std::string_view repository_url; // canonical source repository
    };

    [[nodiscard]] ProductInfo product_info() noexcept;
}
