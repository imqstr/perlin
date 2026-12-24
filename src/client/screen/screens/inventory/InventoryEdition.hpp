#pragma once
#include "client/screen/ScreenHost.hpp"
#include "client/screen/screens/inventory/InventoryView.hpp"

#include <chrono>
#include <string>
#include <vector>

namespace perlin {
    class GameSession;
}
namespace perlin::ui {
    class ChestUi;
}

namespace perlin::screen {
    class CreativePage;
    struct InventoryScreen;

    // How the inventory behaves in the version that is played, chosen when the screen opens.
    class InventoryEdition {
    public:
        virtual ~InventoryEdition() = default;

        virtual CreativePage& Creative(InventoryScreen& screen) const = 0;
        virtual void Read(ui::InventoryView& view, GameSession* live, const Host& host) const = 0;
        virtual std::vector<session::RecipeEntry> Recipes(GameSession* live, int grid) const = 0;
        virtual void ReadRecipePreview(ui::InventoryView&, GameSession&, std::chrono::milliseconds) const {}
        virtual void RecipeBookToggled(GameSession&, bool) const {}

        // Pointer input is ignored for this long after the screen opened.
        virtual std::chrono::milliseconds OpeningDelay() const = 0;
        // Whether a window that the server opens over another one starts afresh.
        virtual bool RestartsForNewWindow() const = 0;
        // Whether every press in this window counts, even when several arrive in one frame.
        virtual bool HandlesEveryPress(const ui::InventoryView& view) const = 0;
        // The JSON UI screen that a server pack restyles this window with, if packs can.
        virtual bool HasPackLayouts() const = 0;
        virtual std::string PackScreen(const ui::InventoryView& view, const ui::ChestUi& packs) const = 0;
    };

    const InventoryEdition& InventoryEditionOf(const GameSession* live);
}
