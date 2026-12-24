#include "client/features/debug/DebugOverlay.hpp"
#include "SelfTestGlobals.hpp"
#include "client/systems/bindings/Keys.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "util/Paths.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <gtest/gtest.h>
#include <algorithm>

namespace {
    using namespace perlin;

    struct Rig {
        Options options;
        Input input;
        InputManager inputManager{input, options};
        Camera camera;
        ui::ChatLog chat;
        entity::EntityRenderer entityRenderer{test::G().uiAssets, test::G().mcFont, test::G().blockRegistry,
                                              test::G().serverPacks, test::G().materials};
        audio::AudioEngine engine;
        audio::SoundSystem sounds{engine};
        std::unique_ptr<LevelRenderer> levelRenderer;
        std::unique_ptr<RenderContext> renderer;
        std::unique_ptr<ui::Hud> hud;
        AimHit aim;
        uint64_t ticks = 0;
        std::vector<std::string> clipboard;
        int modHookCalls = 0;
        debug::Overlay overlay{debug::Overlay::Deps{
            options, test::G().blockRegistry, test::G().uiAssets, input, inputManager, camera, chat,
            entityRenderer, sounds, levelRenderer, renderer, hud, aim, ticks,
            [](int& w, int& h) {
                w = 1280;
                h = 720;
            },
            [this](const std::string& text) {
                clipboard.push_back(text);
            },
            [this](std::vector<std::string>& left, std::vector<std::string>&) {
                modHookCalls++;
                left.push_back("mod line");
            },
            [] {}}};

        void Frame() {
            FrameContext f;
            overlay.HandleKeys(f, nullptr);
        }
        void Hold(int key) {
            input.OnKeyDown(key);
            Frame();
        }
        void Release(int key) {
            input.OnKeyUp(key);
            Frame();
        }
        void Combo(int key) {
            Hold(Key::F3);
            Hold(key);
            Release(key);
            Release(Key::F3);
        }
        bool ChatMentions(const std::string& needle) {
            const auto lines = chat.RecentLines(20);
            return std::ranges::any_of(lines, [&](const std::string& l) {
                return l.find(needle) != std::string::npos;
            });
        }
    };

    bool AnyLineHas(const std::vector<std::string>& lines, const std::string& needle) {
        return std::ranges::any_of(lines, [&](const std::string& l) {
            return l.find(needle) != std::string::npos;
        });
    }
}

namespace perlin::test {
    class DebugOverlayTest : public testing::Test {
    protected:
        DebugOverlayTest() {
            i18n::Lang::Get().Configure(std::string(), paths::DataDir(), "en_US");
        }
    };

    TEST_F(DebugOverlayTest, ReleasingF3TogglesTheOverlay) {
        Rig r;
        EXPECT_FALSE(r.overlay.state.on) << "overlay starts hidden";
        r.Hold(Key::F3);
        EXPECT_FALSE(r.overlay.state.on) << "holding F3 alone does not toggle yet";
        r.Release(Key::F3);
        EXPECT_TRUE(r.overlay.state.on) << "releasing F3 shows the overlay";
        r.Hold(Key::F3);
        r.Release(Key::F3);
        EXPECT_FALSE(r.overlay.state.on) << "a second tap hides the overlay";
    }

    TEST_F(DebugOverlayTest, CombosNeedF3) {
        Rig r;
        r.Hold('B');
        r.Release('B');
        EXPECT_FALSE(r.overlay.state.hitboxes) << "combo keys without F3 do nothing";

        r.Combo('B');
        EXPECT_TRUE(r.overlay.state.hitboxes) << "F3+B enables hitboxes";
        EXPECT_FALSE(r.overlay.state.on) << "a combo does not toggle the overlay on release";
        EXPECT_TRUE(r.ChatMentions("")) << "toggle reports to chat";
        r.Combo('B');
        EXPECT_FALSE(r.overlay.state.hitboxes) << "F3+B again disables hitboxes";

        r.Combo('G');
        EXPECT_TRUE(r.overlay.state.chunkBorders) << "F3+G enables chunk borders";
        r.Combo('G');
        EXPECT_FALSE(r.overlay.state.chunkBorders) << "F3+G again disables chunk borders";
        r.Combo('H');
        EXPECT_TRUE(r.overlay.state.advancedTooltips) << "F3+H enables advanced tooltips";
        const bool pauseBefore = r.input.pauseOnLostFocus;
        r.Combo('P');
        EXPECT_NE(r.input.pauseOnLostFocus, pauseBefore) << "F3+P toggles pause on lost focus";
        EXPECT_FALSE(r.overlay.state.on) << "none of the combos toggled the overlay";
    }

    TEST_F(DebugOverlayTest, CopiesTheTeleportCommand) {
        Rig r;
        r.camera.x = 12.5f;
        r.camera.y = 71.62f;
        r.camera.z = -3.25f;
        r.camera.yaw = 0.0f;
        r.camera.pitch = 10.0f;
        r.Combo('C');
        EXPECT_EQ(r.clipboard.size(), size_t{1}) << "F3+C copies once";
        if (!r.clipboard.empty())
            EXPECT_EQ(r.clipboard[0], std::string("/tp @s 12.50 70.00 -3.25 -90.00 -10.00"))
                << "F3+C copies the feet position and rotation as a teleport command";
    }

    TEST_F(DebugOverlayTest, ClearsTheChat) {
        Rig r;
        r.chat.AddMessage("old", 0);
        r.Combo('D');
        EXPECT_FALSE(r.ChatMentions("old")) << "F3+D clears earlier chat";
    }

    TEST_F(DebugOverlayTest, CopiesNothingWithoutATarget) {
        Rig r;
        r.Combo('I');
        EXPECT_TRUE(r.clipboard.empty()) << "F3+I with nothing targeted copies nothing";
    }

    TEST_F(DebugOverlayTest, PausesWithEscape) {
        Rig r;
        EXPECT_FALSE(r.overlay.state.softPaused) << "not paused initially";
        EXPECT_FALSE(r.inputManager.Blocked());
        r.Combo(Key::Escape);
        EXPECT_TRUE(r.overlay.state.softPaused) << "F3+Esc soft-pauses and blocks input";
        EXPECT_TRUE(r.inputManager.Blocked());
        r.Combo(Key::Escape);
        EXPECT_FALSE(r.overlay.state.softPaused) << "F3+Esc again resumes";
        EXPECT_FALSE(r.inputManager.Blocked());
    }

    TEST_F(DebugOverlayTest, SwitchesTheGameMode) {
        Rig r;
        r.Hold(Key::F3);
        EXPECT_EQ(r.overlay.state.switcherIndex, -1) << "no switcher before F4";
        r.Hold(Key::F4);
        r.Release(Key::F4);
        EXPECT_GE(r.overlay.state.switcherIndex, 0) << "F3+F4 opens the game mode switcher";
        ui::HudState shown;
        r.overlay.ShowSwitcher(shown);
        EXPECT_FALSE(shown.actionBar.empty()) << "the open switcher takes the action bar";
        EXPECT_EQ(shown.actionBarAlpha, 1.0f);
        const int first = r.overlay.state.switcherIndex;
        r.Hold(Key::F4);
        r.Release(Key::F4);
        EXPECT_EQ(r.overlay.state.switcherIndex, (first + 1) % 4) << "F4 cycles the selected mode";
        r.Release(Key::F3);
        EXPECT_EQ(r.overlay.state.switcherIndex, -1) << "releasing F3 closes the switcher";
        shown = {};
        r.overlay.ShowSwitcher(shown);
        EXPECT_TRUE(shown.actionBar.empty()) << "a closed switcher leaves the action bar alone";
        EXPECT_FALSE(r.overlay.state.on) << "using the switcher does not toggle the overlay";
    }

    TEST_F(DebugOverlayTest, FillsBothColumns) {
        Rig r;
        ui::HudState state;
        state.visible = true;
        r.overlay.state.on = false;
        r.overlay.Fill(state, nullptr, nullptr);
        EXPECT_FALSE(state.debug) << "hidden overlay produces nothing";
        EXPECT_TRUE(state.debugLeft.empty());
        EXPECT_TRUE(state.debugRight.empty());
        EXPECT_EQ(r.modHookCalls, 0) << "hidden overlay skips the mod hook";

        r.overlay.state.on = true;
        state.visible = false;
        r.overlay.Fill(state, nullptr, nullptr);
        EXPECT_FALSE(state.debug) << "overlay stays off while the hud is hidden";

        state.visible = true;
        r.camera.x = 100.0f;
        r.camera.z = 200.0f;
        r.overlay.state.fps = 144;
        r.overlay.Fill(state, nullptr, nullptr);
        EXPECT_TRUE(state.debug) << "visible hud with the overlay on is in debug mode";
        ASSERT_FALSE(state.debugLeft.empty()) << "both columns are filled";
        EXPECT_FALSE(state.debugRight.empty());
        EXPECT_TRUE(AnyLineHas(state.debugLeft, "Perlin")) << "left column starts with the version";
        EXPECT_TRUE(AnyLineHas(state.debugLeft, "144")) << "fps is reported";
        EXPECT_TRUE(AnyLineHas(state.debugLeft, "100.000")) << "x coordinate is reported";
        EXPECT_TRUE(AnyLineHas(state.debugLeft, "200.000")) << "z coordinate is reported";
        EXPECT_TRUE(AnyLineHas(state.debugRight, "1280")) << "display size reaches the right column";
        EXPECT_EQ(state.debugLeft.back(), "mod line") << "mod hook can append lines";
        EXPECT_EQ(r.modHookCalls, 1) << "mod hook runs once per fill";

        r.overlay.state.customSky = "sky_pack";
        r.overlay.Fill(state, nullptr, nullptr);
        EXPECT_EQ(r.modHookCalls, 2) << "mod hook runs on every fill";
    }

    TEST_F(DebugOverlayTest, ReportsLoadedChunks) {
        Rig r;
        ui::HudState state;
        state.visible = true;
        r.overlay.state.on = true;
        Level level;
        level.EnsureChunk(0, 0);
        level.MarkComplete(0, 0);
        r.camera.x = 8.5f;
        r.camera.z = 8.5f;
        r.camera.y = 70.0f + 1.62f;
        r.overlay.Fill(state, nullptr, &level);
        EXPECT_TRUE(AnyLineHas(state.debugLeft, "1")) << "level fill reports loaded chunks";
        EXPECT_FALSE(AnyLineHas(state.debugLeft, "Outside"))
            << "camera over a loaded chunk is not reported as outside";

        Rig distantRig;
        ui::HudState farState;
        farState.visible = true;
        distantRig.overlay.state.on = true;
        distantRig.camera.x = 4000.0f;
        distantRig.camera.z = 4000.0f;
        distantRig.overlay.Fill(farState, nullptr, &level);
        EXPECT_FALSE(farState.debugLeft.empty()) << "camera over unloaded terrain still reports";
    }
}
