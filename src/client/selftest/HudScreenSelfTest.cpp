#include "client/ui/HoverItems.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/screen/screens/HudScreen.hpp"
#include "client/screen/screens/inventory/windows/InventoryWindow.hpp"
#include "client/selftest/Check.hpp"
#include "client/selftest/SelfTestGlobals.hpp"
#include "client/selftest/SelfTests.hpp"
#include "client/systems/player/LocalPlayer.hpp"
#include "client/ui/ChatLog.hpp"

#include <cstdlib>

namespace {
    using namespace perlin;

    struct Rig {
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
            screen::Id::Inventory, screen::Traits{true}, host, selftest::G().uiAssets);
        replay::ReplayController replayCtl;
        screen::TitleScreen titleScreen{screen::Id::Title, screen::Traits{true}};
        std::unique_ptr<RenderContext> renderer;
        std::string runningRenderer;
        std::string javaPackPending;
        mods::UiRequest modUi;
        ShaderPackCache packCache;
        screen::PauseHost pauseHost{options,
                                    renderer,
                                    runningRenderer,
                                    javaPackPending,
                                    replayCtl,
                                    titleScreen,
                                    selftest::G().uiAssets,
                                    selftest::G().modManager,
                                    modUi,
                                    [](const std::string&) {},
                                    [] {
                                        return false;
                                    },
                                    [](const bench::Settings&) {},
                                    [](bool) {},
                                    [](bool) {},
                                    [](ui::Hud&) {},
                                    [] {},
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
                                    [](const std::string&, const std::string&, const std::string&) {}};
        screen::PauseScreen& pause =
            screens.Emplace<screen::PauseScreen>(screen::Id::Pause, screen::Traits{true}, host, pauseHost);
        ui::UiAssets& uiAssets = selftest::G().uiAssets;
        bool underwater = false;
        ui::HudAnimation hudAnim;
        std::unique_ptr<ui::Hud> hud;
        Camera camera;
        std::unique_ptr<FrameLoop> loop = std::make_unique<FrameLoop>(options);
        float hudPartial = 0.0f;
        LocalPlayer player;
        std::unique_ptr<GameSession> session = std::make_unique<bedrock::GameSession>();
        int modSlotCalls = 0, modHudCalls = 0;
        bool covered = false, replayHides = false;
        std::unique_ptr<LevelRenderer> levelRenderer;
        entity::EntityRenderer entityRenderer{selftest::G().uiAssets, selftest::G().mcFont,
                                              selftest::G().blockPalette, selftest::G().serverPacks,
                                              selftest::G().materials};
        std::optional<entity::Entity> dollSelf;
        screen::HudScreen hudScreen{screen::HudScreen::Deps{uiAssets,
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
                                                            [](int, int, bool) {}}};

        void Fill(bool live = true) {
            FrameContext f;
            f.live = live ? session.get() : nullptr;
            hudScreen.FillFrameHud(f);
        }
    };
}

namespace {
    int HudScreenPreview(perlin::selftest::Checker& t) {
        using namespace perlin;
        {
            Rig r;
            r.player.Equipped().selected = 5;
            r.options.showHud = true;
            r.Fill(false);
            t.Check(r.hudState.visible, "preview mode shows the hud without a session");
            t.Equal(r.hudState.selectedSlot, 5, "preview mode follows the preview slot");
            t.Equal(r.hudState.xpLevel, 7, "preview mode shows sample vitals");
            t.Check(r.hudState.health == 20.0f && r.hudState.food == 20, "preview vitals are full");
        }
        return t.Finish();
    }
}

namespace perlin::selftest {
    int HudScreen() {
        const bool preview = std::getenv("PERLIN_PREVIEW") != nullptr;
        Checker t(preview ? "hud_screen_preview_test" : "hud_screen_test");
        if (preview)
            return HudScreenPreview(t);

        for (const int height : {270, 540, 1080}) {
            std::vector<ui::OptionsRow> rows(38);
            rows.front().wide = true;
            rows[1].header = true;
            const int width = height * 16 / 9;
            const auto layout = ui::ComputeOptionsLayout(rows, width, height, 0);
            t.Check(layout.listTop == 36 && layout.y.front() == layout.listTop && layout.visible.front(),
                    "video options start just below the title at every GUI scale");
            t.Check(layout.scrolling == (height < 1080), "options scroll when rows exceed the viewport");
            const auto end = ui::ComputeOptionsLayout(rows, width, height, layout.maxScroll);
            t.Check(end.visible.back() && end.y.back() + end.h <= end.doneY,
                    "the last option is reachable above Done");
            if (layout.scrolling)
                t.Check(ui::OptionsScrollbar(layout, 0, width).top == layout.listTop && !end.visible.front(),
                        "the scrollbar follows the list and scrolled rows clear the title");
        }

        {
            Rig r;
            r.options.showHud = true;
            r.Fill();
            t.Check(r.hudState.visible, "a connected, uncovered world shows the hud");
            t.Equal(r.modSlotCalls, 1, "mod slot overlays are applied once per fill");
            t.Equal(r.modHudCalls, 1, "mod hud hook runs once per fill");
            r.Fill();
            t.Equal(r.modHudCalls, 2, "mod hud hook runs on every frame");

            r.options.showHud = false;
            r.Fill();
            t.Check(!r.hudState.visible, "the hud option hides the hud");
            r.options.showHud = true;
            r.covered = true;
            r.Fill();
            t.Check(!r.hudState.visible, "a covering title or loading screen hides the hud");
            r.covered = false;
            r.replayHides = true;
            r.Fill();
            t.Check(!r.hudState.visible, "replay playback can hide the hud");
            r.replayHides = false;
            r.screens.Open(r.form);
            r.Fill();
            t.Check(!r.hudState.visible, "an open form hides the hud");
            r.screens.Close(r.form);
            r.screens.Open(r.inventory);
            r.Fill();
            t.Check(!r.hudState.visible, "an open inventory hides the hud");
            r.screens.Close(r.inventory);
            r.Fill();
            t.Check(r.hudState.visible, "closing the screens restores the hud");
            r.Fill(false);
            t.Check(!r.hudState.visible, "no session and no preview hides the hud");
        }
        {
            Rig r;
            r.underwater = true;
            r.Fill();
            t.Check(r.hudState.inWater, "head-underwater state reaches the hud");
            r.underwater = false;
            r.Fill();
            t.Check(!r.hudState.inWater, "leaving the water clears the flag");
        }
        {
            Rig r;
            r.chat.AddMessage("hello", 0);
            r.hudAnim.ticks = 1000;
            r.Fill();
            t.Check(r.hudState.chatLines.empty(), "old chat lines fade out of the hud");
            r.screens.Open(r.pause);
            r.pause.view = 1;
            r.pause.optionsUi.page = 12;
            r.Fill();
            t.Check(r.hudState.chatLines.size() == 1 && r.hudState.chatLines[0].alpha == 1.0f,
                    "the chat settings page shows faded chat lines at full opacity");
            t.Check(!r.hudState.chatOpen, "the chat settings preview does not open the chat");
            r.pause.optionsUi.page = 0;
            r.Fill();
            t.Check(r.hudState.chatLines.empty(), "other option pages leave faded chat hidden");
            r.pause.optionsUi.page = 12;
            r.screens.Close(r.pause);
            r.Fill();
            t.Check(r.hudState.chatLines.empty(), "closing the pause screen ends the chat preview");
        }
        {
            Rig r;
            ui::Hud hud;
            r.input.RequestFocusPause();
            r.pause.UpdatePauseScreen(hud, r.session.get(), 1280, 720);
            t.Check(!r.pause.IsOpen(), "losing the window focus on a server keeps the game on screen");
            t.Check(!r.input.FocusPausePending(), "the ignored focus pause does not block the mouse capture");
            r.pauseHost.inSingleplayer = [] {
                return true;
            };
            r.input.RequestFocusPause();
            r.pause.UpdatePauseScreen(hud, r.session.get(), 1280, 720);
            t.Check(r.pause.IsOpen(), "losing the window focus in singleplayer pauses the game");
        }
        {
            Rig r;
            r.hudState.bossBars.push_back({"stale", 1.0f, 0, 0});
            r.hudState.sidebarVisible = true;
            r.hudState.sidebar.push_back({"stale", 1});
            r.Fill();
            t.Check(r.hudState.bossBars.empty(), "boss bars are rebuilt from the session each frame");
            t.Check(!r.hudState.sidebarVisible && r.hudState.sidebar.empty(),
                    "stale sidebar rows are cleared");
        }
        {
            Rig r;
            r.Fill();
            t.Check(r.hudState.style == ui::HudStyle::Bedrock, "a Bedrock session shows the Bedrock HUD");
            r.session = std::make_unique<java::GameSession>(java::Version::Release1122);
            r.Fill();
            t.Check(r.hudState.style == ui::HudStyle::Java, "a Java session shows the Java HUD");
            r.Fill(false);
            t.Check(r.hudState.style == ui::HudStyle::Bedrock,
                    "the HUD does not keep the style of the last session");
        }
        {
            Rig r;
            r.hudState.health = 20.0f;
            r.hudScreen.TickHud();
            t.Equal(r.hudAnim.ticks, uint64_t{1}, "ticking advances the hud clock");
            t.Check(r.hudAnim.haveHealth && r.hudAnim.displayHealth == 20, "first tick records the health");

            r.hudState.health = 14.0f;
            r.hudScreen.TickHud();
            t.Equal(r.hudAnim.lastHurtTick, 2, "losing health records the hurt tick");
            t.Check(r.hudAnim.blinkUntil == 22, "losing health starts a 20 tick blink");
            t.Equal(r.hudAnim.displayHealth, 20, "displayed health lags behind during the blink");

            r.hudState.health = 16.0f;
            r.hudScreen.TickHud();
            t.Equal(r.hudAnim.blinkUntil, 22, "regaining health during the blink leaves it running");

            for (int i = 0; i < 30; i++)
                r.hudScreen.TickHud();
            t.Equal(r.hudAnim.displayHealth, 16, "displayed health catches up once the blink window passes");

            r.hudState.health = 18.0f;
            r.hudScreen.TickHud();
            t.Check(r.hudAnim.blinkUntil < static_cast<int>(r.hudAnim.ticks),
                    "healing never blinks the hearts");
        }
        {
            Rig r;
            r.hudState.hotbar[0].name = "minecraft:diamond_sword";
            r.hudState.hotbar[0].count = 1;
            r.hudState.hotbar[0].maxDamage = 1561;
            r.hudState.selectedSlot = 0;
            r.hudScreen.TickHud();
            t.Equal(r.hudAnim.toolTimer, 40, "a newly held item shows its name for 40 ticks");
            r.hudScreen.TickHud();
            r.hudScreen.TickHud();
            t.Equal(r.hudAnim.toolTimer, 38, "the name timer counts down while the same item stays held");
            r.hudState.hotbar[0].name = "minecraft:stone";
            r.hudScreen.TickHud();
            t.Equal(r.hudAnim.toolTimer, 40, "switching items restarts the name timer");
            r.hudState.hotbar[0] = {};
            r.hudScreen.TickHud();
            t.Equal(r.hudAnim.toolTimer, 0, "an empty hand hides the name");
        }
        {
            Rig r;
            bedrock::Of(*r.session).BeginReplayMode("ui", 7, kBedrockProtocol);
            proto::GuiDataPickItemPacket pick;
            pick.itemName = "Server item name";
            pick.itemEffects = "Server item effects";
            pick.hotbarSlot = 8;
            r.session->InjectIncoming(pick.kId, net::Encode(pick));
            r.Fill();
            t.Equal(r.hudState.itemName, std::string("Server item name\nServer item effects"),
                    "pick-item text reaches the item text HUD even with an empty hand");
            t.Equal(r.hudState.selectedSlot, 0, "presentation does not select the flash slot");
            const uint32_t serial = r.hudState.itemNameSerial;
            r.Fill();
            t.Equal(r.hudState.itemNameSerial, serial, "render frames do not replay a consumed popup");
            for (int i = 0; i < 40; ++i) {
                r.hudScreen.TickHud();
                r.session->TickServerGui();
            }
            r.Fill();
            t.Check(r.hudState.itemName.empty(), "popup presentation expires independently of inventory");
            r.session->InjectIncoming(pick.kId, net::Encode(pick));
            r.Fill();
            r.session->ResetServerGui();
            r.Fill();
            t.Check(r.hudState.itemName.empty(), "reset does not leave a popup from the previous server");
        }
        {
            Rig r;
            bedrock::Of(*r.session).BeginReplayMode("ui", 7, kBedrockProtocol);
            proto::SetPlayerInventoryOptionsPacket options;
            options.leftTab = static_cast<decltype(options.leftTab)>(5);
            options.filtering = true;
            options.layout = static_cast<decltype(options.layout)>(2);
            options.craftingLayout = static_cast<decltype(options.craftingLayout)>(1);
            r.session->InjectIncoming(options.kId, net::Encode(options));
            r.inventory.ApplyServerOptions(*r.session);
            t.Check(r.inventory.creative.tab == ui::kCreativeSearchTab && r.inventory.book.open &&
                        r.inventory.book.onlyCraftable,
                    "inventory options select the server tab, book layout and craftable filter");
            r.inventory.book.open = false;
            r.inventory.ApplyServerOptions(*r.session);
            t.Check(!r.inventory.book.open,
                    "unchanged server preferences do not overwrite subsequent UI input");
            r.inventory.window = &ui::workbenchWindow;
            r.inventory.ApplyServerOptions(*r.session);
            t.Check(!r.inventory.book.open, "crafting-table layout is independent of inventory layout");
            options.craftingLayout = static_cast<decltype(options.craftingLayout)>(3);
            options.filtering = false;
            r.session->InjectIncoming(options.kId, net::Encode(options));
            r.inventory.ApplyServerOptions(*r.session);
            t.Check(r.inventory.book.open && !r.inventory.book.onlyCraftable,
                    "a new server snapshot replaces UI preferences");
        }
        {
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
            t.Check(r.hudState.locatorActive && r.hudState.locator.size() == 1 &&
                        r.hudState.locator.front().distance == 10,
                    "an unloaded player's received location reaches the HUD locator");
            location.type = proto::PlayerLocationPacketType::TypeHide;
            location.position.reset();
            r.session->InjectIncoming(location.kId, net::Encode(location));
            r.Fill();
            t.Check(!r.hudState.locatorActive && r.hudState.locator.empty(),
                    "a hidden location removes its HUD marker");
        }
        {
            auto line = java::ReadRichChat(
                R"json({"text":"[Blade]","hoverEvent":{"action":"show_item","value":"{id:\"minecraft:diamond_sword\",Count:1b,tag:{ench:[0:{lvl:5s,id:16s}],display:{Name:\"Blade\",Lore:[0:\"Old\"]}}}"}})json");
            ui::DescribeHoveredItems(line, false);
            const std::string text =
                line.actions.size() == 1 && line.actions[0].hover ? line.actions[0].hover->text : "";
            t.Check(text.contains("Blade\n") && text.contains("Sharpness V\n") && text.contains("Old"),
                    "an item shown in chat lists its name, enchantments and lore");
        }
        return t.Finish();
    }
}
