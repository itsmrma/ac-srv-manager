#pragma once

// Private: reads a Car's physics data files, either from the unpacked data/ folder or from
// the packed data.acd archive, and extracts its tyre compounds.

#include <ac_srv/core/library/mod_library.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ac_srv::core::library::detail
{
    // The contents of `file_name` (e.g. "tyres.ini") inside a data.acd archive, decoded with the
    // key derived from the car's folder name. Nothing when the archive is malformed or holds no
    // such file. A wrong key (an archive packed for another folder name) yields garbage bytes,
    // which callers must validate.
    [[nodiscard]] std::optional<std::string> read_acd_entry(std::string_view archive, std::string_view car_id,
                                                            std::string_view file_name);

    // The compounds declared by a tyres.ini: [FRONT], [FRONT_1], ... in index order (falling back
    // to [REAR*] when no front section exists), de-duplicated by SHORT_NAME.
    [[nodiscard]] std::vector<TyreCompound> parse_tyre_compounds(std::string_view tyres_ini);

    // Tyre compounds of the car in car_folder: data/tyres.ini when present, else data.acd.
    // Records a diagnostic when physics data exists but no compound can be read from it.
    [[nodiscard]] std::vector<TyreCompound> read_tyre_compounds(const std::filesystem::path& car_folder,
                                                                std::string_view car_id,
                                                                std::vector<LibraryDiagnostic>& diagnostics);
}
