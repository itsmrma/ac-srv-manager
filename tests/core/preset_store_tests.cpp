// Behaviour of the Server Preset store through its public interface, against real
// temporary directories (no OS adapters involved).
#include <catch_amalgamated.hpp>

#include <ac_srv/core/preset_store.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using ac_srv::core::PresetConfig;
using ac_srv::core::PresetStore;
using ac_srv::core::PresetStoreError;

namespace
{
    // A fresh, empty directory removed again when the test ends.
    class TempDir
    {
    public:
        TempDir()
        {
            static std::atomic<int> counter{0};
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            m_path = fs::temp_directory_path() / ("ac_srv_preset_tests_" + std::to_string(stamp) + "_" + std::to_string(++counter));
            fs::create_directories(m_path);
        }
        ~TempDir()
        {
            std::error_code ec;
            fs::remove_all(m_path, ec);
        }
        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;

        [[nodiscard]] const fs::path& path() const { return m_path; }

    private:
        fs::path m_path;
    };

    std::vector<std::string> names(const PresetStore& store)
    {
        std::vector<std::string> result;
        for (const auto& preset : store.list())
        {
            result.push_back(preset.name);
        }
        return result;
    }
}

TEST_CASE("A created Server Preset is listed and committed with acServer defaults", "[preset]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    REQUIRE(store.list().empty());

    const auto id = store.create("Monza Sprint");

    const auto presets = store.list();
    REQUIRE(presets.size() == 1);
    CHECK(presets[0].id == id);
    CHECK(presets[0].name == "Monza Sprint");
    CHECK_FALSE(presets[0].modified);

    const auto config = store.committed(id);
    CHECK(config.server_cfg.starts_with("[SERVER]\nNAME=Monza Sprint\n"));
    CHECK(config.server_cfg.find("\nUDP_PORT=9600\n") != std::string::npos);
    CHECK(config.entry_list.empty());
    CHECK(store.working(id) == config);

    // Isolated on disk: one directory per preset below the store root.
    CHECK(fs::is_directory(dir.path() / id));
}

TEST_CASE("Draft State edits survive an application restart beside the Committed Snapshot", "[preset]")
{
    TempDir dir;
    std::string id;
    PresetConfig original;
    PresetConfig edited;
    {
        PresetStore store{dir.path()};
        id = store.create("League Night");
        original = store.committed(id);
        edited = original;
        edited.server_cfg += "\n[CUSTOM_SECTION]\nUNKNOWN_KEY=kept\n";
        edited.blacklist = "76561198000000001\n";
        store.save_draft(id, edited);
        CHECK(store.is_modified(id));
    }

    PresetStore restarted{dir.path()};
    CHECK(restarted.working(id) == edited);
    CHECK(restarted.committed(id) == original);
    CHECK(restarted.is_modified(id));
    CHECK(restarted.list().at(0).modified);
}

TEST_CASE("Saving a draft identical to the Committed Snapshot leaves the preset unmodified", "[preset]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    const auto id = store.create("Spa");
    auto edited = store.committed(id);
    edited.welcome_message = "Hello";
    store.save_draft(id, edited);
    REQUIRE(store.is_modified(id));

    store.save_draft(id, store.committed(id));

    CHECK_FALSE(store.is_modified(id));
    CHECK(store.working(id) == store.committed(id));
}

TEST_CASE("Save commits the Draft State as the new Committed Snapshot", "[preset]")
{
    TempDir dir;
    std::string id;
    PresetConfig edited;
    {
        PresetStore store{dir.path()};
        id = store.create("Monza");
        edited = store.working(id);
        edited.entry_list = "[CAR_0]\nMODEL=ks_ferrari_488_gt3\nSKIN=00_official\n";
        store.save_draft(id, edited);

        store.commit(id);

        CHECK_FALSE(store.is_modified(id));
        CHECK(store.committed(id) == edited);
    }

    PresetStore restarted{dir.path()};
    CHECK(restarted.committed(id) == edited);
    CHECK(restarted.working(id) == edited);
    CHECK_FALSE(restarted.is_modified(id));
}

TEST_CASE("Revert rolls the preset back to its Committed Snapshot", "[preset]")
{
    TempDir dir;
    std::string id;
    PresetConfig snapshot;
    {
        PresetStore store{dir.path()};
        id = store.create("Nordschleife");
        snapshot = store.committed(id);
        auto experiment = snapshot;
        experiment.server_cfg = "[SERVER]\nNAME=broken experiment\n";
        store.save_draft(id, experiment);

        store.revert(id);

        CHECK_FALSE(store.is_modified(id));
        CHECK(store.working(id) == snapshot);
    }

    PresetStore restarted{dir.path()};
    CHECK(restarted.working(id) == snapshot);
    CHECK_FALSE(restarted.is_modified(id));
}

TEST_CASE("Committing or reverting without a draft changes nothing", "[preset]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    const auto id = store.create("Imola");
    const auto snapshot = store.committed(id);

    store.commit(id);
    store.revert(id);

    CHECK(store.committed(id) == snapshot);
    CHECK(store.working(id) == snapshot);
}

TEST_CASE("Presets are listed by name and keep distinct ids for equal names", "[preset]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    const auto first = store.create("spa 24h");
    const auto second = store.create("Brands Hatch");
    const auto third = store.create("spa 24h");

    CHECK(first != third);
    CHECK(names(store) == std::vector<std::string>{"Brands Hatch", "spa 24h", "spa 24h"});
    CHECK_THROWS_AS(store.create("   "), PresetStoreError);
    (void)second;
}

TEST_CASE("Duplicating a preset copies its snapshot and draft into an independent preset", "[preset]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    const auto source = store.create("GT3 Monza");
    auto draft = store.working(source);
    draft.welcome_message = "Welcome to GT3 night";
    store.save_draft(source, draft);

    const auto copy = store.duplicate(source, "GT3 Monza (copy)");

    CHECK(copy != source);
    CHECK(names(store) == std::vector<std::string>{"GT3 Monza", "GT3 Monza (copy)"});
    CHECK(store.committed(copy) == store.committed(source));
    CHECK(store.working(copy) == draft);
    CHECK(store.is_modified(copy));

    // Edits to the copy never leak back into the source.
    store.commit(copy);
    auto changed = store.working(copy);
    changed.blacklist = "76561198000000002\n";
    store.save_draft(copy, changed);
    CHECK(store.working(source) == draft);
    CHECK(store.is_modified(source));
}

TEST_CASE("Renaming a preset keeps its id and configuration", "[preset]")
{
    TempDir dir;
    std::string id;
    PresetConfig config;
    {
        PresetStore store{dir.path()};
        id = store.create("Old name");
        config = store.working(id);
        store.rename(id, "New name");
    }

    PresetStore restarted{dir.path()};
    REQUIRE(restarted.list().size() == 1);
    CHECK(restarted.list()[0].id == id);
    CHECK(restarted.list()[0].name == "New name");
    CHECK(restarted.working(id) == config);
}

TEST_CASE("Deleting a preset removes it and its directory", "[preset]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    const auto keep = store.create("Keep");
    const auto drop = store.create("Drop");
    auto draft = store.working(drop);
    draft.welcome_message = "bye";
    store.save_draft(drop, draft);

    store.remove(drop);

    REQUIRE(store.list().size() == 1);
    CHECK(store.list()[0].id == keep);
    CHECK_FALSE(fs::exists(dir.path() / drop));
    CHECK_THROWS_AS(store.working(drop), PresetStoreError);
}

TEST_CASE("Operations on unknown or malformed preset ids are rejected", "[preset]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    store.create("Real");

    CHECK_THROWS_AS(store.committed("missing"), PresetStoreError);
    CHECK_THROWS_AS(store.remove("../outside"), PresetStoreError);
    CHECK_THROWS_AS(store.duplicate("missing", "x"), PresetStoreError);
    CHECK_THROWS_AS(store.rename("missing", "x"), PresetStoreError);
    CHECK_THROWS_AS(store.save_draft("missing", PresetConfig{}), PresetStoreError);
    CHECK(store.list().size() == 1);
}

TEST_CASE("Preset files are replaced atomically and crash leftovers are ignored", "[preset]")
{
    TempDir dir;
    const auto root = dir.path() / "nested" / "presets"; // created on demand
    PresetStore store{root};
    const auto id = store.create("Atomic");
    auto draft = store.working(id);
    draft.server_cfg += "MAX_BALLAST_KG=50\n";
    store.save_draft(id, draft);
    store.commit(id);
    store.duplicate(id, "Atomic copy");

    // Only final files remain: no temporary files or staging directories.
    for (const auto& entry : fs::recursive_directory_iterator{root})
    {
        INFO(entry.path().string());
        CHECK(entry.path().extension() != ".tmp");
        CHECK_FALSE(entry.path().filename().string().starts_with("."));
    }

    // Simulate a crash in the middle of writes: a half-written temporary file next to the
    // snapshot and a half-built preset directory.
    {
        std::ofstream torn{root / id / "committed" / "server_cfg.ini.tmp", std::ios::binary};
        torn << "[SERV";
    }
    fs::create_directories(root / ".half-built.new" / "committed");

    PresetStore restarted{root};
    CHECK(restarted.list().size() == 2);
    CHECK(restarted.committed(id) == draft);
}

TEST_CASE("The last selected preset is remembered across restarts", "[preset]")
{
    TempDir dir;
    std::string first;
    std::string second;
    {
        PresetStore store{dir.path()};
        CHECK_FALSE(store.last_selected().has_value());
        first = store.create("First");
        second = store.create("Second");
        store.remember_selection(second);
    }

    PresetStore restarted{dir.path()};
    CHECK(restarted.last_selected() == second);

    restarted.remove(second);
    CHECK_FALSE(restarted.last_selected().has_value());
    CHECK_THROWS_AS(restarted.remember_selection("missing"), PresetStoreError);
}

TEST_CASE("The preset diff compares every preset file against the Committed Snapshot", "[preset][diff]")
{
    PresetConfig committed;
    committed.server_cfg = "[SERVER]\nNAME=Race\nMAX_CLIENTS=10\n";
    committed.entry_list = "[CAR_0]\nMODEL=a\n";
    auto draft = committed;
    CHECK(ac_srv::core::diff_preset(committed, draft).empty());

    draft.server_cfg = "[SERVER]\nNAME=Race\nMAX_CLIENTS=12\n";
    draft.csp_extra_options = "[EXTRA_RULES]\nALLOW_WRONG_WAY=1\n";

    CHECK(ac_srv::core::diff_preset(committed, draft) ==
          "--- committed/server_cfg.ini\n"
          "+++ draft/server_cfg.ini\n"
          "@@ -1,3 +1,3 @@\n"
          " [SERVER]\n"
          " NAME=Race\n"
          "-MAX_CLIENTS=10\n"
          "+MAX_CLIENTS=12\n"
          "--- committed/csp_extra_options.ini\n"
          "+++ draft/csp_extra_options.ini\n"
          "@@ -0,0 +1,2 @@\n"
          "+[EXTRA_RULES]\n"
          "+ALLOW_WRONG_WAY=1\n");
}

TEST_CASE("Preset files list the rendered configuration in display order", "[preset]")
{
    std::vector<std::string> files;
    for (const auto& file : ac_srv::core::preset_files())
    {
        files.emplace_back(file.file_name);
    }
    CHECK(files == std::vector<std::string>{"server_cfg.ini", "entry_list.ini", "csp_extra_options.ini",
                                            "welcome_message.txt", "blacklist.txt", "cm_content/content.json"});
}

TEST_CASE("Unicode preset names round-trip and foreign folders in the store are ignored", "[preset]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    const std::string name = "Gara \xC3\x9C" "ber N\xC3\xBC" "rburgring"; // "Gara Über Nürburgring" in UTF-8
    const auto id = store.create(name);
    fs::create_directories(dir.path() / L"cartella \u00E8");
    fs::create_directories(dir.path() / "not-a-preset");

    REQUIRE(store.list().size() == 1);
    CHECK(store.list()[0].id == id);
    CHECK(store.list()[0].name == name);
}

TEST_CASE("Each Server Preset owns its Runtime Stage folder, which copies and deletes leave alone", "[preset][runtime]")
{
    TempDir dir;
    PresetStore store{dir.path()};
    const auto id = store.create("Club Race");
    const auto other = store.create("League Night");

    const auto stage = store.runtime_stage_dir(id);
    CHECK(stage == dir.path() / id / "runtime");
    CHECK(store.runtime_stage_dir(other) != stage);
    CHECK_THROWS_AS(store.runtime_stage_dir("missing"), PresetStoreError);

    fs::create_directories(stage / "results");
    std::ofstream{stage / "results" / "race.json"} << "{}";

    // A staged server is not part of the preset's configuration: a copy starts without one.
    const auto copy = store.duplicate(id, "Club Race (copy)");
    CHECK_FALSE(fs::exists(store.runtime_stage_dir(copy)));
    CHECK(names(store) == std::vector<std::string>{"Club Race", "Club Race (copy)", "League Night"});

    store.remove(id);
    CHECK_FALSE(fs::exists(stage));
}
