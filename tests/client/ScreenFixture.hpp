#pragma once
#include "client/screen/screens/forms/FormScreen.hpp"
#include "client/screen/screens/inventory/InventoryScreen.hpp"
#include "client/screen/screens/pause/PauseScreen.hpp"
#include "SelfTestGlobals.hpp"
#include "client/systems/gfx/RenderContext.hpp"
#include "client/systems/input/InputManager.hpp"
#include "client/ui/ChatLog.hpp"

#include <memory>
#include <string>
#include <vector>

namespace perlin::test {
    // Real scene layout and hit testing without a window or a graphics device.
    struct UiRenderer : RenderContext {
        uint32_t next = 1;
        bool Initialize(RenderSurface&, const Options&) override {
            return true;
        }
        void Shutdown() override {}
        void BeginFrame(const FrameParams&) override {}
        bool EndFrame() override {
            return false;
        }
        void RequestScreenshot(const std::string&) override {}
        void UploadCrosshair(const Texture&) override {}
        void DrawHudCursor(const ui::CursorLayers&) override {}
        void UploadSkyTextures(const Texture&, const Texture&, const Texture&) override {}
        void UploadAtlas(const uint8_t*, int, int) override {}
        void UpdateAtlasRegion(int, const uint8_t*) override {}
        uint32_t UiCreateTexture(int, int, const uint8_t*, bool, bool = false) override {
            return next++;
        }
        void UiDestroyTexture(uint32_t) override {}
        uint32_t UiCreateMesh(const UiVertex*, uint32_t, const uint32_t*, uint32_t) override {
            return next++;
        }
        void UiDestroyMesh(uint32_t) override {}
        void UiSubmit(UiLayer, const UiDraw&) override {}
        void FramebufferSize(int& width, int& height) const override {
            width = 640;
            height = 480;
        }
        void UpdateChunkMesh(int, int, const Tessellator&, uint64_t) override {}
        void RemoveChunkMesh(int, int) override {}
        void ClearChunkMeshes() override {}
        void DrawChunkMeshes(const Frustum&, float, float) override {}
    };

    // The screens a player opens in a world, without the application around them.
    struct WorldScreens {
        Options options;
        Input input;
        InputManager inputManager{input, options};
        screen::Manager screens;
        ui::ChatLog chat;
        ui::HudState hudState;
        bool advancedTooltips = false;
        screen::Host host{screens,
                          input,
                          inputManager,
                          options,
                          [](bool) {},
                          [] {
                              return std::vector<std::string>{};
                          },
                          chat,
                          hudState,
                          [](int, bool, bool) {
                              return false;
                          },
                          advancedTooltips};
        screen::FormScreen& form =
            screens.Emplace<screen::FormScreen>(screen::Id::Form, screen::Traits{true}, host);
        screen::InventoryScreen& inventory = screens.Emplace<screen::InventoryScreen>(
            screen::Id::Inventory, screen::Traits{true}, host, G().uiAssets);
        replay::ReplayController replayCtl;
        screen::TitleScreen titleScreen{screen::Id::Title, screen::Traits{true}};
        std::unique_ptr<RenderContext> renderer;
        std::string runningRenderer;
        std::string javaPackPending;
        mods::UiRequest modUi;
        ShaderPackCache packCache;
        int texturePackCommits = 0;
        std::vector<report::Draft> sentReports;
        report::Sender reports{[this](const report::Draft& draft) -> report::Sender::Job {
                                   return [this, draft]() -> report::Outcome {
                                       sentReports.push_back(draft);
                                       return {"7K3QF2"};
                                   };
                               },
                               [](std::function<void()> job) {
                                   job();
                                   return true;
                               }};
        report::Setup reportSetup{.hasLog = true};
        screen::PauseHost pauseHost{options,
                                    renderer,
                                    runningRenderer,
                                    javaPackPending,
                                    replayCtl,
                                    titleScreen,
                                    G().uiAssets,
                                    G().modManager,
                                    modUi,
                                    [](const std::string&) {},
                                    [] {
                                        return false;
                                    },
                                    [](const bench::Settings&) {},
                                    [](bool) {},
                                    [](bool) {},
                                    [](ui::Hud&) {},
                                    [this] {
                                        texturePackCommits++;
                                    },
                                    [] {},
                                    [] {},
                                    [] {
                                        return false;
                                    },
                                    [] {
                                        return false;
                                    },
                                    [](const std::string&) {},
                                    [](const char*) {
                                        return false;
                                    },
                                    packCache,
                                    [] {
                                        return std::string();
                                    },
                                    [](const std::string&, const std::string&, const std::string&) {},
                                    reports,
                                    reportSetup};
        screen::PauseScreen& pause =
            screens.Emplace<screen::PauseScreen>(screen::Id::Pause, screen::Traits{true}, host, pauseHost);
    };
}
