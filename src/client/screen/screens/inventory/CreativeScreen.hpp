#pragma once
#include "client/screen/screens/inventory/CreativeCatalogView.hpp"
#include "client/screen/screens/inventory/CreativeScroll.hpp"
#include "client/screen/screens/inventory/InventoryView.hpp"

#include <array>
#include <string>
#include <vector>

namespace perlin::ui {
    // What the creative screens of both editions show around their own tabs.
    struct CreativeCommon {
        int tab = 0;
        std::array<HudItem, screen::creative_scroll::kVisibleCells> grid;
        float scroll = 0.0f;
        bool scrollable = false;
        std::string search;
        std::array<HudItem, inventory::kInventoryCount> slots;
        std::array<HudItem, 4> armor;
        HudItem offhand, cursor;
        SceneHit hovered;
        std::vector<EffectRow> effects;
        std::vector<int> dialFrames;
        bool advancedTooltips = false;

        void ReadPlayer(const InventoryView& inventory);
        bool operator==(const CreativeCommon&) const = default;
    };

    struct CreativeView : CreativeCommon {
        std::array<std::string, 6> tabTitles;
        std::array<bool, 6> tabPresent{};
        std::array<std::string, screen::creative_scroll::kVisibleCells> gridNames;
        std::array<creative::CellKind, screen::creative_scroll::kVisibleCells> gridKinds{};
        bool operator==(const CreativeView&) const = default;
    };

    // GuiContainerCreative: twelve tabs, item icons on the tabs.
    struct JavaCreativeView : CreativeCommon {
        std::array<HudItem, 12> icons;
        std::array<std::string, 12> titles;
        bool hasOffhand = false;
        bool operator==(const JavaCreativeView&) const = default;
    };

    inline constexpr int kCreativeW = 195;
    inline constexpr int kCreativeH = 136;
    inline constexpr int kCreativeTabs = 6;
    inline constexpr int kCreativeSearchTab = 4;
    inline constexpr int kCreativeSurvivalTab = 5;
    void CreativeTabPos(int tab, int& x, int& y, bool& top);
    void JavaCreativeTabPos(int tab, int& x, int& y, bool& top);
    SceneDoc BuildCreativeScreen(const CreativeView& view, glm::vec2 pointer, int guiW, int guiH);
    SceneDoc BuildJavaCreativeScreen(const JavaCreativeView& view, glm::vec2 pointer, int guiW, int guiH);
}
