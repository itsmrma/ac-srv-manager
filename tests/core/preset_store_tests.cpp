// Behaviour of the Server Preset store through its public interface, against real
// temporary directories (no OS adapters involved).
#include <catch_amalgamated.hpp>

#include <ac_srv/core/preset_store.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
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
