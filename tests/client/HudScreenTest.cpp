#include "ScreenFixture.hpp"
#include "client/ui/HoverItems.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/screen/screens/HudScreen.hpp"
#include "client/screen/screens/inventory/windows/InventoryWindow.hpp"
#include "SelfTestGlobals.hpp"
#include "client/systems/player/LocalPlayer.hpp"
#include "client/ui/ChatLog.hpp"
#include "client/ui/Hud.hpp"
#include "util/FileIo.hpp"
#include "../support/TempDirectory.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <thread>

namespace {
    using namespace perlin;

    struct Rig : test::WorldScreens {
        ui::UiAssets& uiAssets = test::G().uiAssets;
        bool underwater = false;
        ui::HudAnimation hudAnim;
        std::unique_ptr<ui::Hud> hud;
        Camera camera;
        std::unique_ptr<FrameLoop> loop = std::make_unique<FrameLoop>(options);
        float hudPartial = 0.0f;
        LocalPlayer player;
        std::unique_ptr<GameSession> session = std::make_unique<bedrock::GameSession>();
        int modSlotCalls = 0, modHudCalls = 0, ownPlayerCalls = 0;
        bool covered = false, replayHides = false;
        std::unique_ptr<LevelRenderer> levelRenderer;
        entity::EntityRenderer entityRenderer{test::G().uiAssets, test::G().mcFont, test::G().blockRegistry,
                                              test::G().serverPacks, test::G().materials};
        std::optional<entity::Entity> dollSelf;
        screen::HudScreen hudScreen{
            screen::HudScreen::Deps{uiAssets,
                                    underwater,
                                    hudAnim,
                                    options,
                                    inputManager,
                                    hud,
                                    hudState,
                                    camera,
                                    loop,
                                    hudPartial,
                                    player,
                                    chat,
                                    form,
                                    inventory,
                                    pause,
                                    [this](ui::HudState&) {
                                        modSlotCalls++;
                                    },
                                    [this](ui::HudState&) {
                                        modHudCalls++;
                                    },
                                    [this] {
                                        return covered;
                                    },
                                    [this] {
                                        return replayHides;
                                    },
                                    renderer,
                                    levelRenderer,
                                    entityRenderer,
                                    dollSelf,
                                    screens,
                                    replayCtl,
                                    [](int, int) {},
                                    [](int, int, bool) {},
                                    [this](const FrameContext&, entity::EntityRenderer::FrameIn&) {
                                        ownPlayerCalls++;
                                    }}};

        void Fill(bool live = true) {
            FrameContext f;
            f.live = live ? session.get() : nullptr;
            hudScreen.FillFrameHud(f);
        }
    };
}

namespace perlin::test {
    TEST(HudScreenPreview, ShowsSampleVitals) {
        if (!std::getenv("PERLIN_PREVIEW"))
            GTEST_SKIP() << "Set PERLIN_PREVIEW to run the preview tests";
        {
            Rig r;
            r.player.Equipped().selected = 5;
            r.options.showHud = true;
            r.Fill(false);
            EXPECT_TRUE(r.hudState.visible) << "preview mode shows the hud without a session";
            EXPECT_EQ(r.hudState.selectedSlot, 5) << "preview mode follows the preview slot";
            EXPECT_EQ(r.hudState.xpLevel, 7) << "preview mode shows sample vitals";
            EXPECT_EQ(r.hudState.health, 20.0f) << "preview vitals are full";
            EXPECT_EQ(r.hudState.food, 20);
        }
    }

    TEST(HudScreen, VideoOptionsLayout) {
        for (const int height : {270, 540, 1080}) {
            std::vector<ui::OptionsRow> rows(38);
            rows.front().wide = true;
            rows[1].header = true;
            const int width = height * 16 / 9;
            const auto layout = ui::ComputeOptionsLayout(rows, width, height, 0);
            EXPECT_EQ(layout.listTop, 36) << "video options start just below the title at every GUI scale";
            EXPECT_EQ(layout.y.front(), layout.listTop);
            EXPECT_TRUE(layout.visible.front());
            EXPECT_EQ(layout.scrolling, (height < 1080)) << "options scroll when rows exceed the viewport";
            const auto end = ui::ComputeOptionsLayout(rows, width, height, layout.maxScroll);
            EXPECT_TRUE(end.visible.back()) << "the last option is reachable above Done";
            EXPECT_LE(end.y.back() + end.h, end.doneY);
            if (layout.scrolling) {
                EXPECT_EQ(ui::OptionsScrollbar(layout, 0, width).top, layout.listTop)
                    << "the scrollbar follows the list and scrolled rows clear the title";
                EXPECT_FALSE(end.visible.front());
            }
        }
    }

    TEST(HudScreen, PaperDollShowsWhatThePlayerDoes) {
        Rig r;
        test::UiRenderer renderer;
        r.hud = std::make_unique<ui::Hud>();
        r.hud->Initialize(renderer, "", testing::TempDir(), true);
        r.hudState.visible = r.hudState.paperDoll = true;
        r.dollSelf.emplace().isPlayer = true;
        r.options.bedrockAnimations = false;
        FrameContext f;
        r.hudScreen.Present(f, 640, 480);
        EXPECT_EQ(r.ownPlayerCalls, 0) << "the Java doll keeps its own clock";
        r.options.bedrockAnimations = true;
        r.hudScreen.Present(f, 640, 480);
        EXPECT_EQ(r.ownPlayerCalls, 1);
        r.hud.reset();
    }

    TEST(HudScreen, ReloadingTheHudKeepsItOnScreen) {
        const test::TempDirectory sandbox;
        const auto vanilla = sandbox.Path() / "vanilla";
        std::filesystem::create_directories(vanilla / "ui");
        ASSERT_TRUE(file::Write(vanilla / "ui" / "hud_screen.json", R"UI({
            "namespace": "hud",
            "fade": {"anim_type": "alpha", "from": 0, "to": 1, "duration": 0.05},
            "hud_screen": {"type": "screen", "controls": [{"note": {"type": "label", "text": "Still here",
                "localize": false, "alpha": "@hud.fade"}}]}
        })UI"));
        test::UiRenderer renderer;
        ui::Hud hud;
        ASSERT_TRUE(hud.Initialize(renderer, vanilla.string(), (sandbox.Path() / "data").string()));
        ui::HudState state;
        state.visible = true;
        const auto shown = [&] {
            const auto& nodes = hud.LastDocument().scene.nodes;
            return std::ranges::any_of(nodes, [](const auto& node) {
                return node.alpha.empty() && std::ranges::any_of(node.runs, [](const auto& run) {
                           return run.text == "Still here";
                       });
            });
        };
        const auto update = [&](const auto& done) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            do {
                hud.Update(state, 640, 480, 2);
                if (done())
                    return true;
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            } while (std::chrono::steady_clock::now() < end);
            return false;
        };
        ASSERT_TRUE(update(shown));
        const auto built = hud.Rebuilds();
        hud.Reload();
        ASSERT_TRUE(update([&] {
            return hud.Rebuilds() != built;
        }));
        EXPECT_TRUE(shown()) << "the entrance of the interface plays again";
    }

    TEST(HudScreen, ScreensHideTheHud) {
        Rig r;
        r.options.showHud = true;
        r.Fill();
        EXPECT_TRUE(r.hudState.visible) << "a connected, uncovered world shows the hud";
        EXPECT_EQ(r.modSlotCalls, 1) << "mod slot overlays are applied once per fill";
        EXPECT_EQ(r.modHudCalls, 1) << "mod hud hook runs once per fill";
        r.Fill();
        EXPECT_EQ(r.modHudCalls, 2) << "mod hud hook runs on every frame";

        r.options.showHud = false;
        r.Fill();
        EXPECT_FALSE(r.hudState.visible) << "the hud option hides the hud";
        r.options.showHud = true;
        r.covered = true;
        r.Fill();
        EXPECT_FALSE(r.hudState.visible) << "a covering title or loading screen hides the hud";
        r.covered = false;
        r.replayHides = true;
        r.Fill();
        EXPECT_FALSE(r.hudState.visible) << "replay playback can hide the hud";
        r.replayHides = false;
        r.screens.Open(r.form);
        r.Fill();
        EXPECT_FALSE(r.hudState.visible) << "an open form hides the hud";
        r.screens.Close(r.form);
        r.screens.Open(r.inventory);
        r.Fill();
        EXPECT_FALSE(r.hudState.visible) << "an open inventory hides the hud";
        r.screens.Close(r.inventory);
        r.Fill();
        EXPECT_TRUE(r.hudState.visible) << "closing the screens restores the hud";
        r.Fill(false);
        EXPECT_FALSE(r.hudState.visible) << "no session and no preview hides the hud";
    }

    TEST(HudScreen, HeadUnderWater) {
        Rig r;
        r.underwater = true;
        r.Fill();
        EXPECT_TRUE(r.hudState.inWater) << "head-underwater state reaches the hud";
        r.underwater = false;
        r.Fill();
        EXPECT_FALSE(r.hudState.inWater) << "leaving the water clears the flag";
    }

    TEST(HudScreen, ChatSettingsShowFadedLines) {
        Rig r;
        r.chat.AddMessage("hello", 0);
        r.hudAnim.ticks = 1000;
        r.Fill();
        EXPECT_TRUE(r.hudState.chatLines.empty()) << "old chat lines fade out of the hud";
        r.screens.Open(r.pause);
        r.pause.view = 1;
        r.pause.optionsUi.page = 12;
        r.Fill();
        ASSERT_EQ(r.hudState.chatLines.size(), 1)
            << "the chat settings page shows faded chat lines at full opacity";
        EXPECT_EQ(r.hudState.chatLines[0].alpha, 1.0f);
        EXPECT_FALSE(r.hudState.chatOpen) << "the chat settings preview does not open the chat";
        r.pause.optionsUi.page = 0;
        r.Fill();
        EXPECT_TRUE(r.hudState.chatLines.empty()) << "other option pages leave faded chat hidden";
        r.pause.optionsUi.page = 12;
        r.screens.Close(r.pause);
        r.Fill();
        EXPECT_TRUE(r.hudState.chatLines.empty()) << "closing the pause screen ends the chat preview";
    }

    TEST(HudScreen, LosingFocusPausesOnlySingleplayer) {
        Rig r;
        ui::Hud hud;
        r.input.RequestFocusPause();
        r.pause.UpdatePauseScreen(hud, r.session.get(), 1280, 720);
        EXPECT_FALSE(r.pause.IsOpen()) << "losing the window focus on a server keeps the game on screen";
        EXPECT_FALSE(r.input.FocusPausePending())
            << "the ignored focus pause does not block the mouse capture";
        r.pauseHost.inSingleplayer = [] {
            return true;
        };
        r.input.RequestFocusPause();
        r.pause.UpdatePauseScreen(hud, r.session.get(), 1280, 720);
        EXPECT_TRUE(r.pause.IsOpen()) << "losing the window focus in singleplayer pauses the game";
    }

    TEST(HudScreen, StaleRowsAreCleared) {
        Rig r;
        r.hudState.bossBars.push_back({"stale", 1.0f, 0, 0});
        r.hudState.sidebarVisible = true;
        r.hudState.sidebar.push_back({"stale", 1});
        r.Fill();
        EXPECT_TRUE(r.hudState.bossBars.empty()) << "boss bars are rebuilt from the session each frame";
        EXPECT_FALSE(r.hudState.sidebarVisible) << "stale sidebar rows are cleared";
        EXPECT_TRUE(r.hudState.sidebar.empty());
    }

    TEST(HudScreen, StyleFollowsTheSession) {
        Rig r;
        r.Fill();
        EXPECT_EQ(r.hudState.style, ui::HudStyle::Bedrock) << "a Bedrock session shows the Bedrock HUD";
        r.session = std::make_unique<java::GameSession>(java::Version::Release1122);
        r.Fill();
        EXPECT_EQ(r.hudState.style, ui::HudStyle::Java) << "a Java session shows the Java HUD";
        r.Fill(false);
        EXPECT_EQ(r.hudState.style, ui::HudStyle::Bedrock)
            << "the HUD does not keep the style of the last session";
    }

    TEST(HudScreen, HealthBlink) {
        Rig r;
        r.hudState.health = 20.0f;
        r.hudScreen.TickHud();
        EXPECT_EQ(r.hudAnim.ticks, uint64_t{1}) << "ticking advances the hud clock";
        EXPECT_TRUE(r.hudAnim.haveHealth) << "first tick records the health";
        EXPECT_EQ(r.hudAnim.displayHealth, 20);

        r.hudState.health = 14.0f;
        r.hudScreen.TickHud();
        EXPECT_EQ(r.hudAnim.lastHurtTick, 2) << "losing health records the hurt tick";
        EXPECT_EQ(r.hudAnim.blinkUntil, 22) << "losing health starts a 20 tick blink";
        EXPECT_EQ(r.hudAnim.displayHealth, 20) << "displayed health lags behind during the blink";

        r.hudState.health = 16.0f;
        r.hudScreen.TickHud();
        EXPECT_EQ(r.hudAnim.blinkUntil, 22) << "regaining health during the blink leaves it running";

        for (int i = 0; i < 30; i++)
            r.hudScreen.TickHud();
        EXPECT_EQ(r.hudAnim.displayHealth, 16) << "displayed health catches up once the blink window passes";

        r.hudState.health = 18.0f;
        r.hudScreen.TickHud();
        EXPECT_LT(r.hudAnim.blinkUntil, static_cast<int>(r.hudAnim.ticks))
            << "healing never blinks the hearts";
    }

    TEST(HudScreen, ItemNameTimer) {
        Rig r;
        r.hudState.hotbar[0].name = "minecraft:diamond_sword";
        r.hudState.hotbar[0].count = 1;
        r.hudState.hotbar[0].maxDamage = 1561;
        r.hudState.selectedSlot = 0;
        r.hudScreen.TickHud();
        EXPECT_EQ(r.hudAnim.toolTimer, 40) << "a newly held item shows its name for 40 ticks";
        r.hudScreen.TickHud();
        r.hudScreen.TickHud();
        EXPECT_EQ(r.hudAnim.toolTimer, 38) << "the name timer counts down while the same item stays held";
        r.hudState.hotbar[0].name = "minecraft:stone";
        r.hudScreen.TickHud();
        EXPECT_EQ(r.hudAnim.toolTimer, 40) << "switching items restarts the name timer";
        r.hudState.hotbar[0] = {};
        r.hudScreen.TickHud();
        EXPECT_EQ(r.hudAnim.toolTimer, 0) << "an empty hand hides the name";
    }

    TEST(HudScreen, PickItemNotice) {
        Rig r;
        bedrock::Of(*r.session).BeginReplayMode("ui", 7, kBedrockProtocol);
        proto::GuiDataPickItemPacket pick;
        pick.itemName = "Server item name";
        pick.itemEffects = "Server item effects";
        pick.hotbarSlot = 8;
        r.session->InjectIncoming(pick.kId, net::Encode(pick));
        r.Fill();
        EXPECT_EQ(r.hudState.itemName, std::string("Server item name\nServer item effects"))
            << "pick-item text reaches the item text HUD even with an empty hand";
        EXPECT_EQ(r.hudState.selectedSlot, 0) << "presentation does not select the flash slot";
        const uint32_t serial = r.hudState.itemNameSerial;
        r.Fill();
        EXPECT_EQ(r.hudState.itemNameSerial, serial) << "render frames do not replay a consumed popup";
        for (int i = 0; i < 40; ++i) {
            r.hudScreen.TickHud();
            r.session->ServerUi().guiData.Tick();
        }
        r.Fill();
        EXPECT_TRUE(r.hudState.itemName.empty()) << "popup presentation expires independently of inventory";
        r.session->InjectIncoming(pick.kId, net::Encode(pick));
        r.Fill();
        r.session->ServerUi().Reset();
        r.Fill();
        EXPECT_TRUE(r.hudState.itemName.empty()) << "reset does not leave a popup from the previous server";
    }

    TEST(HudScreen, ServerInventoryOptions) {
        Rig r;
        bedrock::Of(*r.session).BeginReplayMode("ui", 7, kBedrockProtocol);
        proto::SetPlayerInventoryOptionsPacket options;
        options.leftTab = static_cast<decltype(options.leftTab)>(5);
        options.filtering = true;
        options.layout = static_cast<decltype(options.layout)>(2);
        options.craftingLayout = static_cast<decltype(options.craftingLayout)>(1);
        r.session->InjectIncoming(options.kId, net::Encode(options));
        r.inventory.ApplyServerOptions(*r.session);
        EXPECT_EQ(r.inventory.creative.tab, ui::kCreativeSearchTab)
            << "inventory options select the server tab, book layout and craftable filter";
        EXPECT_TRUE(r.inventory.book.open);
        EXPECT_TRUE(r.inventory.book.onlyCraftable);
        r.inventory.book.open = false;
        r.inventory.ApplyServerOptions(*r.session);
        EXPECT_FALSE(r.inventory.book.open)
            << "unchanged server preferences do not overwrite subsequent UI input";
        r.inventory.window = &ui::workbenchWindow;
        r.inventory.ApplyServerOptions(*r.session);
        EXPECT_FALSE(r.inventory.book.open) << "crafting-table layout is independent of inventory layout";
        options.craftingLayout = static_cast<decltype(options.craftingLayout)>(3);
        options.filtering = false;
        r.session->InjectIncoming(options.kId, net::Encode(options));
        r.inventory.ApplyServerOptions(*r.session);
        EXPECT_TRUE(r.inventory.book.open) << "a new server snapshot replaces UI preferences";
        EXPECT_FALSE(r.inventory.book.onlyCraftable);
    }

    TEST(HudScreen, LocatorBar) {
        Rig r;
        bedrock::Of(*r.session).BeginReplayMode("locator", 7, kBedrockProtocol);
        r.camera.x = r.camera.y = r.camera.z = 0;
        r.camera.yaw = 0;
        proto::PlayerLocationPacket location;
        location.entityUniqueId = 100;
        location.type = proto::PlayerLocationPacketType::Coordinates;
        location.position = proto::Vec3F{10, 0, 0};
        r.session->InjectIncoming(location.kId, net::Encode(location));
        r.Fill();
        EXPECT_TRUE(r.hudState.locatorActive)
            << "an unloaded player's received location reaches the HUD locator";
        ASSERT_EQ(r.hudState.locator.size(), 1);
        EXPECT_EQ(r.hudState.locator.front().distance, 10);
        location.type = proto::PlayerLocationPacketType::TypeHide;
        location.position.reset();
        r.session->InjectIncoming(location.kId, net::Encode(location));
        r.Fill();
        EXPECT_FALSE(r.hudState.locatorActive) << "a hidden location removes its HUD marker";
        EXPECT_TRUE(r.hudState.locator.empty());
    }

    TEST(HudScreen, HoveredItemLines) {
        auto line = java::ReadRichChat(
            R"json({"text":"[Blade]","hoverEvent":{"action":"show_item","value":"{id:\"minecraft:diamond_sword\",Count:1b,tag:{ench:[0:{lvl:5s,id:16s}],display:{Name:\"Blade\",Lore:[0:\"Old\"]}}}"}})json");
        ui::DescribeHoveredItems(line, false);
        const std::string text =
            line.actions.size() == 1 && line.actions[0].hover ? line.actions[0].hover->text : "";
        EXPECT_TRUE(text.contains("Blade\n"))
            << "an item shown in chat lists its name, enchantments and lore";
        EXPECT_TRUE(text.contains("Sharpness V\n"));
        EXPECT_TRUE(text.contains("Old"));
    }
}
