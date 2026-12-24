#include "client/screen/screens/connection/AssetDownloadController.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/screen/screens/DeathScreen.hpp"
#include "client/screen/screens/ScreenSupport.hpp"
#include "client/screen/screens/connection/DisconnectController.hpp"
#include "client/screen/screens/connection/LoadingController.hpp"
#include "client/screen/screens/forms/FormScreen.hpp"
#include "client/selftest/Check.hpp"
#include "client/ui/TenFont.hpp"
#include "client/selftest/ScreenFixture.hpp"
#include "client/selftest/SelfTestGlobals.hpp"
#include "client/selftest/SelfTests.hpp"
#include "client/selftest/TestEnvironment.hpp"
#include "client/screen/PauseNavigation.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/TexturePack.hpp"

#include <algorithm>
#include <fstream>
#include <functional>
#include <memory>

namespace {
    using namespace perlin;

    class FakeConnection final : public screen::ConnectionPorts {
    public:
        std::vector<std::string> calls;
        screen::ConnectionPorts::VersionOverride override;
        std::string hint;
        bool modHides = false;
        bool ready = false;
        bool local = false;
        bool online = false;
        GameSession* session = nullptr;
        bool replay = false;
        BedrockSamples::RefreshState refreshState = BedrockSamples::RefreshState::Idle;
        assets::Job samplesJob, clientJob, refreshJob;

        int Count(const std::string& s) const {
            return static_cast<int>(std::count(calls.begin(), calls.end(), s));
        }

        GameSession* Session() override {
            return session;
        }
        LevelRenderer* Level() override {
            return nullptr;
        }
        bool SessionReady() override {
            return ready;
        }
        void SetSessionReady(bool value) override {
            ready = value;
            calls.push_back("SetSessionReady");
        }
        std::string StatusHint() override {
            return hint;
        }
        bool OnlineThisRun() override {
            return online;
        }
        bool InSingleplayer() override {
            return local;
        }
        bool ReplayPlaying() override {
            return replay;
        }
        bool ModHidesLoading() override {
            return modHides;
        }
        bool TakeLeaseJoinFailed() override {
            return false;
        }
        void PollLeaseJoin() override {
            calls.push_back("PollLeaseJoin");
        }
        VersionOverride& Override() override {
            return override;
        }
        void Connect() override {
            calls.push_back("Connect");
        }
        void LeaveToServerList(ui::Hud&) override {
            calls.push_back("LeaveToServerList");
        }
        void StartAssetDownloads() override {
            calls.push_back("StartAssetDownloads");
        }
        std::array<assets::Job*, 2> AssetJobs() override {
            return {&samplesJob, &clientJob};
        }
        BedrockSamples::RefreshState SamplesRefreshState() override {
            return refreshState;
        }
        assets::Job& SamplesRefreshJob() override {
            return refreshJob;
        }
        std::function<void()> closeGameplayScreens;
        void CloseGameplayScreens() override {
            calls.push_back("CloseGameplayScreens");
            if (closeGameplayScreens)
                closeGameplayScreens();
        }
    };

    struct Rig {
        perlin::Options options;
        perlin::Input input;
        std::unique_ptr<RenderContext> noRenderer;
        ui::PanoramaBackdrop panorama{options, noRenderer, selftest::G().uiAssets, selftest::G().texturePack,
                                      selftest::G().serverPacks};
        screen::Manager screens;
        ui::ChatLog chat;
        screen::TitleScreen& titleScreen =
            screens.Emplace<screen::TitleScreen>(screen::Id::Title, screen::Traits{true});
        screen::LoadingScreen& loading =
            screens.Emplace<screen::LoadingScreen>(screen::Id::Loading, screen::Traits{true});
        screen::DisconnectScreen& disconnect =
            screens.Emplace<screen::DisconnectScreen>(screen::Id::Disconnect, screen::Traits{true});
        screen::AssetDownloadScreen& asset =
            screens.Emplace<screen::AssetDownloadScreen>(screen::Id::Asset, screen::Traits{false});
        FakeConnection ports;
        screen::AssetDownloadController assetController{
            screen::AssetDownloadController::Deps{asset, titleScreen, screens, input, options, ports}};
        screen::LoadingController loadingController{screen::LoadingController::Deps{
            loading, titleScreen, screens, input, options, chat, panorama, ports}};
        screen::DisconnectController disconnectController{
            screen::DisconnectController::Deps{disconnect, screens, input, options, chat, panorama, ports}};
        ui::Hud hud;
    };

    // A player in a world, with the real screens and the real way out of them.
    struct WorldRig : selftest::WorldScreens {
        ui::PanoramaBackdrop panorama{options, renderer, selftest::G().uiAssets, selftest::G().texturePack,
                                      selftest::G().serverPacks};
        screen::LoadingScreen& loading =
            screens.Emplace<screen::LoadingScreen>(screen::Id::Loading, screen::Traits{true});
        screen::DeathScreen& death =
            screens.Emplace<screen::DeathScreen>(screen::Id::Death, screen::Traits{true}, host);
        screen::CallbackScreen& chatScreen =
            screens.Emplace<screen::CallbackScreen>(screen::Id::Chat, screen::Traits{false});
        FakeConnection ports;
        screen::LoadingController controller{screen::LoadingController::Deps{
            loading, titleScreen, screens, input, options, chat, panorama, ports}};
        selftest::UiRenderer overlayRenderer;
        ui::Hud hud;
        std::unique_ptr<GameSession> session;

        explicit WorldRig(std::unique_ptr<GameSession> joined) : session(std::move(joined)) {
            titleScreen.active = false;
            loading.done = true;
            ports.session = session.get();
            ports.ready = true;
            ports.closeGameplayScreens = [this] {
                screen::LeaveWorldScreens(host, hud, session.get());
            };
            chatScreen.isOpen = [this] {
                return chat.IsOpen();
            };
            chatScreen.leave = [this] {
                chat.Close();
            };
            hud.Overlay().Initialize(overlayRenderer);
        }
        ~WorldRig() {
            hud.Overlay().Shutdown();
        }

        void UpdatePause() {
            pause.UpdatePauseScreen(hud, session.get(), 640, 480);
        }
        void OpenPause() {
            pauseHost.inSingleplayer = [] {
                return true;
            };
            input.RequestFocusPause();
            UpdatePause();
        }
        void OpenVideoSettings() {
            OpenPause();
            pause.view = pause_view::kOptions;
            pause.optionsUi.page = options_page::kVideo;
            hud.Overlay().ClearOverlay();
            UpdatePause();
        }
        void ShowPicture() {
            std::string error;
            hud.Overlay().SetOverlay(ui::BuildLoadingScreen({.title = "a screen"}, 640, 480), error);
            input.SetTextMode(true);
        }
        void OpenInventory() {
            inventory.Open(std::chrono::steady_clock::now());
            ShowPicture();
        }
        void OpenForm() {
            screens.Open(form);
            ShowPicture();
        }
        void OpenChat() {
            chat.Open("half a message", 0);
            ShowPicture();
        }
        void OpenDeath() {
            screens.Open(death);
            death.textMode = true;
            ShowPicture();
        }

        bool UpdateLoading() {
            return controller.Update(hud, 640, 480);
        }
        void ArriveInWorld() {
            loading.done = true;
            UpdateLoading();
            UpdatePause();
        }
        bool ShowsAScreen() {
            return screens.AnyOpen() && hud.Overlay().HasOverlay() && input.TextMode();
        }
        bool Playing() {
            return !screens.AnyOpen() && !hud.Overlay().HasOverlay() && !input.TextMode() &&
                   pause.view == pause_view::kMenu;
        }
    };

    struct OpenScreen {
        const char* name;
        void (WorldRig::*open)();
    };
    constexpr OpenScreen openScreens[] = {
        {"pause menu", &WorldRig::OpenPause},    {"video settings", &WorldRig::OpenVideoSettings},
        {"inventory", &WorldRig::OpenInventory}, {"server form", &WorldRig::OpenForm},
        {"chat", &WorldRig::OpenChat},           {"death screen", &WorldRig::OpenDeath},
    };

    void CheckWorldChanges(selftest::Checker& t) {
        using namespace std::chrono_literals;
        using Transition = screen::WorldTransition;
        const auto bedrockWorld = [] {
            return std::make_unique<bedrock::GameSession>();
        };
        const auto now = std::chrono::steady_clock::now;

        for (const auto& [name, open] : openScreens) {
            const auto check = [&](bool ok, const char* what) {
                t.Check(ok, (std::string(name) + ": " + what).c_str());
            };
            {
                WorldRig r(bedrockWorld());
                (r.*open)();
                check(r.ShowsAScreen(), "opens in the old world");
                r.controller.WorldChanged(now());
                check(r.Playing(), "a world change gives control back at once");
                check(!r.UpdateLoading() && r.Playing(), "nothing opens while the old picture stays up");
                (r.*open)();
                r.controller.WorldChanged(now());
                check(r.Playing(), "the second half of the same move closes what was opened in between");
                r.ArriveInWorld();
                check(r.Playing() && r.ports.Count("CloseGameplayScreens") == 2,
                      "a switch too short for the loading screen leaves no screen behind");
            }
            {
                WorldRig r(bedrockWorld());
                (r.*open)();
                r.controller.WorldChanged(now() - Transition::kHoldLimit - 1ms);
                (r.*open)();
                check(r.UpdateLoading() && r.loading.IsOpen() && r.ShowsAScreen(),
                      "a slow switch shows the loading screen");
                r.screens.Close(r.loading);
                check(!r.screens.AnyOpen(), "only the loading screen is open during a slow switch");
                r.screens.Open(r.loading);
                r.ArriveInWorld();
                check(r.Playing(), "the player has control after the loading screen");
            }
            {
                WorldRig r(std::make_unique<java::GameSession>(java::Version::Release1201));
                (r.*open)();
                r.controller.WorldChanged(now());
                check(r.UpdateLoading() && r.loading.IsOpen(),
                      "a Java world shows the loading screen at once");
                r.ArriveInWorld();
                check(r.Playing(), "the player has control in the next Java world");
            }
        }
        {
            WorldRig r(bedrockWorld());
            r.OpenVideoSettings();
            r.options.vsync = !r.options.vsync;
            r.controller.WorldChanged(now());
            t.Check(Options::Load().vsync == r.options.vsync && r.texturePackCommits == 1,
                    "a world change saves the options like closing the settings");
        }
        {
            WorldRig r(bedrockWorld());
            r.OpenPause();
            r.pause.view = pause_view::kOptions;
            r.pause.optionsUi.bindCapture = 1;
            r.pause.optionsUi.touchEditing = true;
            r.input.SetPadCapture(true);
            r.controller.WorldChanged(now());
            t.Check(!r.input.PadCapture() && r.pause.optionsUi.bindCapture < 0 &&
                        !r.pause.optionsUi.touchEditing,
                    "a world change ends a key binding and a touch layout edit");
        }
        {
            WorldRig r(bedrockWorld());
            r.controller.WorldChanged(now());
            r.UpdateLoading();
            t.Check(r.Playing() && r.loading.transition.Active(),
                    "a world change without a screen only keeps the old picture");
        }
        {
            auto joined = std::make_unique<bedrock::GameSession>();
            joined->BeginReplayMode("window-after-a-world-change", 7, kBedrockProtocol);
            WorldRig r(std::move(joined));
            const net::context::ScopedSettings context({kBedrockProtocol, -1});
            proto::ContainerOpenPacket window;
            window.windowId = static_cast<proto::WindowID>(4);
            window.windowType = proto::WindowType::Container;
            window.runtimeEntityId = -1;
            r.session->InjectIncoming(window.kId, net::Encode(window));
            r.OpenInventory();
            r.ports.CloseGameplayScreens();
            t.Check(r.Playing() && r.session->Carried().window.open,
                    "a window that the next world just opened is not closed with the old screen");
            r.session->Carried().TakeChestOpened();
            r.OpenInventory();
            r.ports.CloseGameplayScreens();
            t.Check(r.Playing() && !r.session->Carried().window.open,
                    "leaving an open container closes it for the server too");
        }
    }
}

namespace perlin::selftest {
    int ConnectionControllers(bool preview) {
        Checker t(preview ? "connection_controllers_preview_test" : "connection_controllers_test");
        TempDataDir data;

        if (!preview) {
            {
                const auto pack = data.Path() / "form_pack";
                std::filesystem::create_directories(pack / "ui");
                std::ofstream(pack / "ui" / "_ui_defs.json") << R"({"ui_defs":["ui/server_form.json"]})";
                std::ofstream(pack / "ui" / "server_form.json") << R"json({
                    "namespace": "server_form",
                    "third_party_server_screen": {
                        "type": "panel",
                        "controls": [{"server_form_factory": {
                            "type": "factory",
                            "control_ids": {"long_form": "@server_form.simple", "custom_form": "@server_form.custom"}
                        }}]
                    },
                    "simple": {"type":"stack_panel", "controls":[
                        {"title@form_label":{"text":"#title_text",
                            "property_bag":{"#title_text":"uninitialized title"}}},
                        {"body@form_label":{"text":"#form_text",
                            "property_bag":{"#form_text":"uninitialized body"}}},
                        {"grid@grid":{}}
                    ]},
                    "custom": {"type":"stack_panel", "controls":[
                        {"title@form_label":{"text":"#title_text",
                            "property_bag":{"#title_text":"uninitialized title"}}},
                        {"submit@form_label":{"text":"#submit_text",
                            "property_bag":{"#submit_text":"default submit"}}}
                    ]},
                    "form_label": {"type":"label", "localize":false},
                    "grid": {"type":"grid", "size":[320,100], "collection_name":"form_buttons",
                        "grid_rescaling_type":"horizontal", "grid_item_template":"form_row",
                        "bindings":[{"binding_name":"(#form_button_length - 1)",
                            "binding_name_override":"#maximum_grid_items"}]},
                    "form_row": {"type":"label", "localize":false, "size":[100,12],
                        "text":"#form_button_text", "bindings":[{"binding_type":"collection",
                            "binding_collection_name":"form_buttons", "binding_name":"#form_button_text"}]}
                })json";

                ui::FormUi formUi;
                formUi.Warm({pack.string()}, 2);
                t.Check(formUi.WaitReady(2000), "server form pack compiles");

                t.Check(ui::TenFont::PagePrepared(2),
                        "form warmup prepares the title font at the active GUI scale");
                const auto revision = formUi.Revision();
                formUi.Warm({pack.string()}, 2);
                t.Check(formUi.Ready() && formUi.Revision() == revision,
                        "opening another form reuses the prepared pack");

                ui::FormModel model;
                model.title = "Server title";
                model.content = "Server body";
                model.buttons = {{.text = "Visible row", .kind = "label"},
                                 {.text = "Reserved row", .kind = "label"}};
                ui::SceneDoc scene;
                float contentHeight = 0, viewHeight = 0;
                t.Check(formUi.Build(model, 320, 240, 0, scene, contentHeight, viewHeight) &&
                            ui::SceneHasText(scene, "Visible row") &&
                            !ui::SceneHasText(scene, "Reserved row"),
                        "the integer button count lets a pack reserve entries outside the grid");
                t.Check(ui::SceneHasText(scene, "Server title") && ui::SceneHasText(scene, "Server body"),
                        "simple form factory passes title and body to the pack's labels");
                model.type = ui::FormModel::Type::Custom;
                model.submit = "Send report";
                formUi.BeginForm();
                t.Check(formUi.Build(model, 320, 240, 0, scene, contentHeight, viewHeight) &&
                            ui::SceneHasText(scene, "Server title") && ui::SceneHasText(scene, "Send report"),
                        "custom form factory passes title and submit text to the pack's labels");
            }
            {
                Rig r;
                using State = BedrockSamples::RefreshState;
                r.titleScreen.active = true;
                r.screens.Open(r.titleScreen);
                r.ports.samplesJob.stage = assets::Stage::Done;
                r.ports.clientJob.stage = assets::Stage::Done;
                for (const auto state : {State::Idle, State::Checking, State::Pending, State::Downloading,
                                         State::Staged, State::Failed, State::Done, State::CheckFailed}) {
                    r.ports.refreshState = state;
                    r.ports.refreshJob.stage =
                        state == State::Downloading ? assets::Stage::Downloading : assets::Stage::Idle;
                    t.Check(!r.assetController.Update(r.hud, 800, 600) && !r.asset.IsOpen() &&
                                r.titleScreen.IsOpen(),
                            "updates to installed resources run in the background without covering menus");
                }
            }
            {
                Rig r;
                r.titleScreen.active = true;
                r.ports.refreshState = BedrockSamples::RefreshState::Downloading;
                r.ports.samplesJob.stage = assets::Stage::Downloading;
                t.Check(r.assetController.Update(r.hud, 800, 600) &&
                            r.asset.signature.contains("Fonts and menu art"),
                        "the first install still shows its download screen");
            }
            {
                Rig r;
                r.titleScreen.active = true;
                t.Check(!r.loadingController.Update(r.hud, 800, 600), "loading yields to the title screen");
                t.Check(!r.screens.IsOpen(screen::Id::Loading),
                        "loading stays closed behind the title screen");
                t.Equal(r.ports.Count("CloseGameplayScreens"), 0,
                        "no gameplay screens closed while title is up");
            }
            {
                Rig r;
                r.titleScreen.active = false;
                t.Check(r.loadingController.Update(r.hud, 800, 600),
                        "loading takes the frame without a session");
                t.Check(r.screens.IsOpen(screen::Id::Loading), "loading screen opens");
                t.Check(r.loading.textMode && r.input.TextMode(), "loading enters text mode");
                t.Equal(r.ports.Count("CloseGameplayScreens"), 1, "gameplay screens closed once on open");
                t.Check(!r.loading.signature.empty(), "loading builds a signature");
                t.Check(r.loadingController.Update(r.hud, 800, 600), "second frame still loading");
                t.Equal(r.ports.Count("CloseGameplayScreens"), 1, "reopen does not repeat the close");
            }
            {
                Rig r;
                r.titleScreen.active = false;
                r.ports.hint = "hint-for-test";
                r.loadingController.Update(r.hud, 800, 600);
                t.Check(r.loading.signature.contains("hint-for-test"),
                        "status hint reaches the loading text");
                r.ports.hint.clear();
                const std::string before = r.loading.signature;
                r.loadingController.Update(r.hud, 800, 600);
                t.Check(r.loading.signature != before, "changed text changes the signature");
                t.Check(!r.loading.signature.contains("hint-for-test"), "cleared hint disappears");
            }
            {
                Rig r;
                r.titleScreen.active = false;
                r.ports.local = true;
                r.ports.online = true; // Cached account does not make loopback online.
                r.ports.hint = "local setup";
                bedrock::GameSession session;
                r.ports.session = &session;
                t.Check(r.loadingController.Update(r.hud, 800, 600), "local setup opens loading");
                t.Check(r.loading.signature.contains("local setup"), "local setup retains its status");
                t.Check(!r.loading.signature.contains("Logging in") &&
                            !r.loading.signature.contains("connect.authorizing"),
                        "local setup never advertises Microsoft login");
                session.Connection().Fail("sign-in failed: stale diagnostic");
                t.Check(r.disconnectController.Update(r.hud, 800, 600), "local failure opens disconnect");
                t.Check(!r.disconnect.signature.contains("Couldn't sign in") &&
                            !r.disconnect.signature.contains("Check your internet connection"),
                        "local failure has local recovery text");
            }
            {
                const auto messageFor = [](bool online) {
                    Rig r;
                    r.titleScreen.active = false;
                    r.ports.online = online;
                    r.ports.hint = "waiting";
                    bedrock::GameSession session;
                    r.ports.session = &session;
                    r.loadingController.Update(r.hud, 800, 600);
                    return r.loading.signature;
                };
                const std::string signingIn = messageFor(true), joining = messageFor(false);
                t.Check(signingIn.contains("Logging in") || signingIn.contains("connect.authorizing"),
                        "a connection with an account says that it is logging in");
                t.Check(!joining.contains("Logging in") && !joining.contains("connect.authorizing"),
                        "a connection without an account never says that it is logging in");
            }
            {
                Rig r;
                r.titleScreen.active = false;
                r.ports.modHides = true;
                t.Check(r.loadingController.Update(r.hud, 800, 600),
                        "mod-hidden loading still owns the frame");
                t.Check(r.loading.modHidden, "mod hiding is recorded");
                t.Check(r.loading.signature.empty(), "mod-hidden loading keeps no signature");
                r.ports.modHides = false;
                r.loadingController.Update(r.hud, 800, 600);
                t.Check(!r.loading.modHidden && !r.loading.signature.empty(),
                        "loading returns when the mod stops hiding it");
            }
            {
                using namespace std::chrono_literals;
                using Transition = screen::WorldTransition;
                bedrock::GameSession session;
                Rig r;
                r.titleScreen.active = false;
                r.ports.session = &session;
                r.ports.ready = true;
                const auto now = std::chrono::steady_clock::now();
                r.loading.transition.Begin(now);
                t.Check(!r.loadingController.Update(r.hud, 800, 600) && !r.loading.IsOpen() &&
                            !r.input.TextMode(),
                        "a world change keeps the old picture instead of opening the loading screen");
                t.Check(r.loading.transition.Active(), "the change goes on until the next world is ready");
                r.loading.transition.End();
                r.loading.transition.Begin(now - Transition::kHoldLimit - 1ms);
                t.Check(r.loadingController.Update(r.hud, 800, 600) && r.loading.IsOpen(),
                        "a slow world change opens the loading screen");
                t.Check(r.loading.transition.Active(), "a slow change still waits for the next world");
                r.loading.done = true;
                t.Check(!r.loadingController.Update(r.hud, 800, 600) && !r.loading.IsOpen() &&
                            !r.loading.transition.Active(),
                        "the next world ends the change");
            }
            CheckWorldChanges(t);
            {
                using namespace std::chrono_literals;
                bedrock::GameSession session;
                Rig r;
                r.titleScreen.active = false;
                r.ports.session = &session;
                r.loading.transition.Begin(std::chrono::steady_clock::now());
                t.Check(r.loadingController.Update(r.hud, 800, 600) && r.loading.IsOpen(),
                        "a new connection shows its loading steps even during a world change");
            }
            {
                bedrock::GameSession session;
                Rig r;
                r.titleScreen.active = false;
                r.ports.session = &session;
                r.ports.hint = "enter the sign-in code";
                t.Check(r.loadingController.Update(r.hud, 800, 600), "sign-in opens the loading screen");
                session.Connection().Fail(
                    "sign-in failed: cannot reach Microsoft sign-in (Could not establish connection)");
                t.Check(!r.loadingController.Update(r.hud, 800, 600), "failed sign-in ends loading");
                t.Check(r.disconnectController.Update(r.hud, 800, 600),
                        "failed sign-in opens the disconnect screen");
                t.Check(r.disconnect.signature.contains("Check your internet connection"),
                        "disconnect shows recovery steps");
                t.Check(!r.disconnect.signature.contains("Could not establish connection"),
                        "disconnect hides the raw diagnostic");
            }
            {
                Rig r;
                t.Check(!r.disconnectController.Update(r.hud, 800, 600),
                        "no failure means no disconnect screen");
                t.Check(!r.screens.IsOpen(screen::Id::Disconnect), "disconnect stays closed");
                t.Check(!r.disconnect.textMode, "disconnect leaves text mode alone");
                t.Equal(r.ports.Count("CloseGameplayScreens"), 0,
                        "no gameplay screens closed without a failure");
            }
        } else {
            {
                Rig r;
                r.titleScreen.active = false;
                t.Check(r.loadingController.Update(r.hud, 800, 600), "preview loading takes the frame");
                t.Check(r.screens.IsOpen(screen::Id::Loading), "preview loading opens");
                t.Check(r.loading.signature.contains("40%"), "preview progress is in the loading text");
                t.Check(r.loading.signature.contains("Downloading packs 3/25"),
                        "preview pack count is in the loading text");
            }
            {
                Rig r;
                t.Check(r.disconnectController.Update(r.hud, 800, 600), "preview disconnect takes the frame");
                t.Check(r.screens.IsOpen(screen::Id::Disconnect), "preview disconnect opens");
                t.Check(r.disconnect.textMode && r.input.TextMode(), "disconnect enters text mode");
                t.Equal(r.ports.Count("CloseGameplayScreens"), 1,
                        "gameplay screens closed once on disconnect");
                t.Check(r.disconnect.signature.contains("banned") ||
                            r.disconnect.signature.contains("Banned") ||
                            r.disconnect.signature.contains("You are banned"),
                        "ban message selects the banned presentation");
                t.Check(r.disconnect.signature.contains("55") ||
                            r.disconnect.signature.contains("disconnect.code"),
                        "disconnect reason code is shown");
                t.Equal(r.ports.Count("Connect"), 0, "preview never reconnects");
                t.Check(r.disconnectController.Update(r.hud, 800, 600), "second preview frame");
                t.Equal(r.ports.Count("CloseGameplayScreens"), 1,
                        "second frame does not close screens again");
            }
        }
        return t.Finish();
    }
}
