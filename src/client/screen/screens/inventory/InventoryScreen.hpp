#pragma once
#include "client/screen/Frame.hpp"
#include "client/screen/OverlayScreen.hpp"
#include "client/screen/ScreenHost.hpp"
#include "client/screen/screens/ScreenSupport.hpp"
#include "client/screen/screens/inventory/ChestScreen.hpp"
#include "client/screen/screens/inventory/CreativePage.hpp"
#include "client/screen/screens/inventory/InventoryEdition.hpp"
#include "client/screen/screens/inventory/InventoryPointer.hpp"
#include "client/screen/screens/inventory/RecipeBook.hpp"
#include "client/systems/input/InputManager.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "util/Env.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace perlin::screen {
    struct ShownWindow {
        ui::InventoryView view;
        std::string packScreen;
        unsigned packRevision = 0;
        bool operator==(const ShownWindow&) const = default;
    };

    struct InventoryScreen : OverlayScreen {
        using Clock = std::chrono::steady_clock;
        using TimePoint = Clock::time_point;

        InventoryScreen(Id id, Traits traits, const Host& host, ui::UiAssets& assets)
            : OverlayScreen(id, traits), chestUi(assets), host(host) {}
        Claim Update(Frame& frame) override;
        void Leave(GameSession* live) override;
        void Open(TimePoint now);
        void ApplyServerOptions(GameSession& live);

        bool ShowsWorkbench() const;
        // Whether the window leaves room for the player's model, which the HUD draws.
        bool ShowsPlayer(bool creativeMode);
        bool ShowsMount() const;

        BedrockCreative creative;
        JavaCreative javaCreative;
        ui::RecipeBook book;
        ui::ChestUi chestUi;
        const ui::InventoryWindow* window = &ui::playerWindow;
        bool wantsKeyboard = false;
        // Whether a pack's layout is shown instead of Perlin's.
        bool jsonPanel = false;
        float mouseX = 0, mouseY = 0;

    private:
        void OpenWhenAsked(GameSession* live, TimePoint now);
        // Whether a key closes the screen.
        bool HandleKeys(const ui::InventoryView& view, GameSession* live, bool creativeMode, bool closing);
        void HandleSlotKey(const InputManager::Typed& typed, GameSession& live);
        void Close(ui::Hud& hud, GameSession* live);
        InventoryFrame ReadPointer(ui::Hud& hud, GameSession* live, int fbW, int fbH);

        void UpdateWindow(InventoryFrame& frame, ui::InventoryView& view,
                          const std::vector<InputEvent>& events);
        void ReadLecternPage(ui::InventoryView& view) const;
        void ReadRecipes(ui::InventoryView& view, GameSession* live, TimePoint now);
        void Draw(InventoryFrame& frame, const ui::InventoryView& view, const std::string& packScreen);
        bool OutsidePanel(glm::vec2 at, const ui::InventoryView& view, const InventoryFrame& frame) const;
        bool TakesClicks(ui::SlotRef slot, const ui::InventoryView& view) const;

        void HandleEvents(InventoryFrame& frame, const ui::InventoryView& view,
                          const std::vector<InputEvent>& events, bool scrolling);
        void PressInMenu(InventoryFrame& frame, const ui::InventoryView& view, const InputEvent& event,
                         glm::vec2 at, const ui::SceneHit& hit);
        void HandleButtons(InventoryFrame& frame, const ui::InventoryView& view);
        void Press(InventoryFrame& frame, const ui::InventoryView& view, bool secondary);

        bool MatchesBinding(const InputManager::Typed& event, Action action) const {
            return screen::MatchesBinding(host.options, event, action);
        }

        const Host& host;
        const InventoryEdition* edition = &InventoryEditionOf(nullptr);
        const GameSession* editionSession = nullptr;
        InventoryPointer pointer;
        bool rightDown = false, middleDown = false;
        bool closeClicked = false;
        std::optional<Drawn<ShownWindow>> drawn;
        float panel[4] = {}; // of the pack's layout
        std::string packProblem;
        int menuPage = 0;

        const bool preview = PERLIN_ENV("PERLIN_PREVIEW_INVENTORY") != nullptr;
        std::optional<TimePoint> mountAsked;
        bool previewOpened = false, previewBookOpened = false;
        TimePoint lastWarm{};
        GameSession* optionsSession = nullptr;
        uint64_t optionsSerialSeen = 0;
        bool optionsWorkbench = false;
    };
}
