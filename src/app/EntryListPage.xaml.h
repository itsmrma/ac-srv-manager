#pragma once

#include "EntryListPage.g.h"

#include <ac_srv/core/config/entry_list.hpp>
#include <ac_srv/core/library/mod_library.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace winrt::AcSrvApp::implementation
{
    // Entry List: the Entry Slots ([CAR_n]) of the active Server Preset's entry_list.ini, with an
    // editor for the selected slot (car, skin, driver, GUIDs, ballast, restrictor, spectator mode,
    // fixed setup), reordering by drag or buttons, and the pitbox-aware Auto-Generator.
    struct EntryListPage : EntryListPageT<EntryListPage>
    {
        EntryListPage();

    private:
        using Car = ac_srv::core::library::Car;

        // The pitbox capacity of the preset's Track Layout, when the Mod Library knows it.
        struct Capacity
        {
            std::string layout_name;
            int pitboxes = 0;
        };

        void ReloadLibrary();
        void ReloadFromPreset();
        void Commit();

        void RebuildItems(int32_t select);
        void RefreshRows();
        void RefreshRow(int32_t index);
        void UpdateSummary();
        void ShowEditor();
        void FillCarChoices(ac_srv::core::EntrySlot const& slot);
        void FillSkinChoices(ac_srv::core::EntrySlot const& slot);
        void UpdateSkinPreview(ac_srv::core::EntrySlot const& slot);
        void UpdateGuidError(ac_srv::core::EntrySlot const& slot);

        template <typename Change>
        void EditSelected(Change&& change);

        void AddSlot();
        void DuplicateSelected();
        void RemoveSelected();
        void MoveSelected(int32_t delta);
        void OnDragCompleted();
        winrt::fire_and_forget GenerateAsync();

        Microsoft::UI::Xaml::UIElement BuildSlotRow(int32_t index) const;
        [[nodiscard]] int32_t IndexOfKey(uint32_t key) const;
        [[nodiscard]] Car const* FindCar(std::string const& id) const;
        [[nodiscard]] std::vector<std::string> SelectedCars() const;
        [[nodiscard]] std::optional<Capacity> CurrentCapacity() const;
        [[nodiscard]] hstring CarName(std::string const& id) const;

        std::vector<ac_srv::core::EntrySlot> m_slots;
        std::vector<uint32_t> m_keys; // stable identity of each slot for the ListView
        uint32_t m_nextKey{1};
        Windows::Foundation::Collections::IObservableVector<Windows::Foundation::IInspectable> m_items{nullptr};
        int32_t m_selected{-1};
        std::string m_written; // entry_list.ini as last written by this page

        std::map<std::string, Car> m_cars; // lower-case id -> Mod Library car
        std::vector<std::string> m_carChoices;  // CarCombo items
        std::vector<std::string> m_skinChoices; // SkinCombo items

        bool m_updating{};
        std::int64_t m_presetSubscription{};
        winrt::event_token m_libraryToken{};
    };
}

namespace winrt::AcSrvApp::factory_implementation
{
    struct EntryListPage : EntryListPageT<EntryListPage, implementation::EntryListPage>
    {
    };
}
