#include "pch.h"
#include "PresetSession.h"

#include <ac_srv/core/config/blacklist.hpp>

#include <algorithm>
#include <chrono>

using namespace std::chrono_literals;
using ac_srv::core::PresetConfig;
using ac_srv::core::PresetStore;

namespace AcSrvApp
{
    namespace
    {
        // Pause after the last keystroke before the Draft State is written.
        constexpr auto kDraftDebounce = 600ms;
    }

    PresetSession& PresetSession::Current()
    {
        static PresetSession session;
        return session;
    }

    void PresetSession::Initialize(std::wstring_view defaultPresetName)
    {
        m_store = std::make_unique<PresetStore>(ac_srv::core::default_preset_store_root());

        m_draftTimer = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().CreateTimer();
        m_draftTimer.Interval(kDraftDebounce);
        m_draftTimer.IsRepeating(false);
        m_draftTimer.Tick([this](auto&&, auto&&) {
            try
            {
                FlushDraft();
            }
            catch (std::exception const&)
            {
                // Keep the edits in memory; the next edit or Save retries the write.
                m_draftPending = true;
            }
        });

        RefreshList();
        if (m_presets.empty())
        {
            m_store->create(winrt::to_string(defaultPresetName));
            RefreshList();
        }
        Load(m_store->last_selected().value_or(m_presets.front().id));
    }

    bool PresetSession::IsModified(std::string const& id) const
    {
        if (id == m_activeId)
        {
            return IsModified();
        }
        auto const it = std::ranges::find(m_presets, id, &ac_srv::core::PresetSummary::id);
        return it != m_presets.end() && it->modified;
    }

    void PresetSession::Select(std::string const& id)
    {
        if (id == m_activeId)
        {
            return;
        }
        FlushDraft();
        Load(id);
        RefreshList();
        Notify(PresetChange::All);
    }

    void PresetSession::Create(std::string_view name)
    {
        FlushDraft();
        auto const id = m_store->create(name);
        Load(id);
        RefreshList();
        Notify(PresetChange::All);
    }

    void PresetSession::Duplicate(std::string const& id, std::string_view name)
    {
        FlushDraft();
        auto const copy = m_store->duplicate(id, name);
        Load(copy);
        RefreshList();
        Notify(PresetChange::All);
    }

    void PresetSession::Import(std::string_view name, PresetConfig const& config)
    {
        FlushDraft();
        auto const id = m_store->create_from(name, config);
        Load(id);
        RefreshList();
        Notify(PresetChange::All);
    }

    PresetConfig PresetSession::WorkingOf(std::string const& id) const
    {
        return id == m_activeId ? m_working : m_store->working(id);
    }

    std::filesystem::path PresetSession::RuntimeStageDir(std::string const& id) const
    {
        return m_store->runtime_stage_dir(id);
    }

    void PresetSession::Rename(std::string const& id, std::string_view name)
    {
        m_store->rename(id, name);
        RefreshList();
        Notify(PresetChange::List);
    }

    void PresetSession::Delete(std::string const& id)
    {
        if (id == m_activeId)
        {
            m_draftTimer.Stop();
            m_draftPending = false;
        }
        m_store->remove(id);
        RefreshList();
        if (id == m_activeId)
        {
            if (m_presets.empty())
            {
                m_activeId.clear();
                return;
            }
            Load(m_presets.front().id);
            Notify(PresetChange::All);
            return;
        }
        Notify(PresetChange::List);
    }

    void PresetSession::Edit(std::string PresetConfig::*file, std::string text)
    {
        if (m_activeId.empty() || m_working.*file == text)
        {
            return;
        }
        auto const wasModified = IsModified();
        m_working.*file = std::move(text);
        m_draftPending = true;
        m_draftTimer.Stop();
        m_draftTimer.Start();
        Notify(wasModified != IsModified() ? PresetChange::Status | PresetChange::List : PresetChange::Status);
    }

    void PresetSession::AddToBlacklist(std::string const& id, std::string const& guid)
    {
        auto config = WorkingOf(id);
        auto list = ac_srv::core::Blacklist::parse(config.blacklist);
        if (list.add(guid) != ac_srv::core::BlacklistAddResult::Added)
        {
            return;
        }
        if (id == m_activeId)
        {
            Edit(&PresetConfig::blacklist, list.render());
            FlushDraft();
            Notify(PresetChange::Content);
        }
        else
        {
            config.blacklist = list.render();
            m_store->save_draft(id, config);
            RefreshList();
            Notify(PresetChange::List);
        }
    }

    void PresetSession::FlushDraft()
    {
        m_draftTimer.Stop();
        if (!m_draftPending || m_activeId.empty())
        {
            return;
        }
        m_store->save_draft(m_activeId, m_working);
        m_draftPending = false;
    }

    void PresetSession::Save()
    {
        FlushDraft();
        m_store->commit(m_activeId);
        m_committed = m_store->committed(m_activeId);
        RefreshList();
        Notify(PresetChange::Status | PresetChange::List);
    }

    void PresetSession::Revert()
    {
        m_draftTimer.Stop();
        m_draftPending = false;
        m_store->revert(m_activeId);
        m_working = m_store->working(m_activeId);
        RefreshList();
        Notify(PresetChange::All);
    }

    std::int64_t PresetSession::Subscribe(Listener listener)
    {
        auto const token = m_nextToken++;
        m_listeners.emplace(token, std::move(listener));
        return token;
    }

    void PresetSession::Unsubscribe(std::int64_t token)
    {
        m_listeners.erase(token);
    }

    void PresetSession::Load(std::string const& id)
    {
        m_committed = m_store->committed(id);
        m_working = m_store->working(id);
        m_activeId = id;
        m_draftPending = false;
        m_store->remember_selection(id);
    }

    void PresetSession::RefreshList()
    {
        m_presets = m_store->list();
    }

    void PresetSession::Notify(PresetChange change)
    {
        // Copy: a listener may unsubscribe (e.g. a page unloading) while being notified.
        auto const listeners = m_listeners;
        for (auto const& [token, listener] : listeners)
        {
            listener(change);
        }
    }

    winrt::hstring ToUiText(std::string_view utf8)
    {
        std::string text;
        text.reserve(utf8.size());
        for (std::size_t i = 0; i < utf8.size(); ++i)
        {
            if (utf8[i] == '\r' && i + 1 < utf8.size() && utf8[i + 1] == '\n')
            {
                continue;
            }
            text += utf8[i] == '\n' ? '\r' : utf8[i];
        }
        return winrt::to_hstring(text);
    }

    std::string FromUiText(winrt::hstring const& text)
    {
        auto utf8 = winrt::to_string(text);
        std::string result;
        result.reserve(utf8.size());
        for (std::size_t i = 0; i < utf8.size(); ++i)
        {
            if (utf8[i] == '\r')
            {
                result += '\n';
                if (i + 1 < utf8.size() && utf8[i + 1] == '\n')
                {
                    ++i;
                }
                continue;
            }
            result += utf8[i];
        }
        return result;
    }
}
