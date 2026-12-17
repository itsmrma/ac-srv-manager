#pragma once

#include <ac_srv/core/preset_store.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace AcSrvApp
{
    // What changed in the PresetSession, so listeners refresh only what they show.
    enum class PresetChange : std::uint32_t
    {
        None = 0,
        List = 1,    // presets added, removed, renamed or their modified flags changed
        Content = 2, // the active preset's working configuration was replaced (switch, revert)
        Status = 4,  // modified state / diff of the active preset changed
        All = List | Content | Status,
    };

    constexpr PresetChange operator|(PresetChange a, PresetChange b)
    {
        return static_cast<PresetChange>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
    }

    constexpr bool HasFlag(PresetChange value, PresetChange flag)
    {
        return (static_cast<std::uint32_t>(value) & static_cast<std::uint32_t>(flag)) != 0;
    }

    // UI-thread state of the active Server Preset shared by the title bar and the pages.
    // Persistence is delegated to ac_srv::core::PresetStore; this class only adds the
    // active selection, the in-memory working copy and the debounced Draft State save
    // (ADR 0005).
    class PresetSession
    {
    public:
        using Listener = std::function<void(PresetChange)>;

        static PresetSession& Current();

        // Opens the store under %LocalAppData% and selects the last used preset, creating a
        // first preset when the store is empty. Call once on the UI thread.
        void Initialize(std::wstring_view defaultPresetName);

        [[nodiscard]] std::vector<ac_srv::core::PresetSummary> const& Presets() const noexcept { return m_presets; }
        [[nodiscard]] std::string const& ActiveId() const noexcept { return m_activeId; }
        [[nodiscard]] ac_srv::core::PresetConfig const& Working() const noexcept { return m_working; }
        [[nodiscard]] ac_srv::core::PresetConfig const& Committed() const noexcept { return m_committed; }
        [[nodiscard]] bool IsModified() const noexcept { return m_working != m_committed; }
        [[nodiscard]] bool IsModified(std::string const& id) const;

        void Select(std::string const& id);
        void Create(std::string_view name);
        void Duplicate(std::string const& id, std::string_view name);
        void Rename(std::string const& id, std::string_view name);
        void Delete(std::string const& id);
        // Stores an imported configuration as a new committed preset and makes it active.
        void Import(std::string_view name, ac_srv::core::PresetConfig const& config);

        // The working configuration of any preset: the in-memory copy for the active one,
        // the Draft State or Committed Snapshot on disk for the others.
        [[nodiscard]] ac_srv::core::PresetConfig WorkingOf(std::string const& id) const;
        // The preset's Runtime Stage folder (see PresetStore::runtime_stage_dir).
        [[nodiscard]] std::filesystem::path RuntimeStageDir(std::string const& id) const;

        // Replaces one file of the working copy; the Draft State is written after a short pause.
        void Edit(std::string ac_srv::core::PresetConfig::*file, std::string text);
        // Writes pending edits to the Draft State now (e.g. before closing the window).
        void FlushDraft();
        // Commits the working copy as the Committed Snapshot (Ctrl+S).
        void Save();
        // Discards the Draft State and restores the Committed Snapshot.
        void Revert();
        // Adds a banned Steam64 GUID to the preset's Blacklist (Draft State), whether or not it is active.
        void AddToBlacklist(std::string const& id, std::string const& guid);

        std::int64_t Subscribe(Listener listener);
        void Unsubscribe(std::int64_t token);

    private:
        PresetSession() = default;

        void Load(std::string const& id);
        void RefreshList();
        void Notify(PresetChange change);

        std::unique_ptr<ac_srv::core::PresetStore> m_store;
        std::vector<ac_srv::core::PresetSummary> m_presets;
        std::string m_activeId;
        ac_srv::core::PresetConfig m_working;
        ac_srv::core::PresetConfig m_committed;
        bool m_draftPending{};
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_draftTimer{nullptr};
        std::map<std::int64_t, Listener> m_listeners;
        std::int64_t m_nextToken{1};
    };

    // UTF-8 <-> UI text helpers. TextBox reports line breaks as "\r"; preset files use "\n".
    winrt::hstring ToUiText(std::string_view utf8);
    std::string FromUiText(winrt::hstring const& text);
}
