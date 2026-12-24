#include "client/screen/PauseNavigation.hpp"
#include "ScreenFixture.hpp"
#include "client/screen/screens/ScreenSupport.hpp"
#include "client/screen/screens/DeathScreen.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/screen/screens/connection/AssetDownloadController.hpp"
#include "../support/SavedEnvironment.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/screen/screens/connection/DisconnectController.hpp"
#include "client/screen/screens/connection/LoadingController.hpp"
#include "client/screen/screens/forms/FormScreen.hpp"
#include "client/ui/TenFont.hpp"
#include "HandlerChecks.hpp"
#include "SelfTestGlobals.hpp"
#include "TestEnvironment.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/TexturePack.hpp"

#include <gtest/gtest.h>
#include <functional>
#include <algorithm>
#include <fstream>
#include <memory>
#include <thread>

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

        std::function<void()> closeGameplayScreens;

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
        void CloseGameplayScreens() override {
            calls.push_back("CloseGameplayScreens");
            if (closeGameplayScreens) {
                closeGameplayScreens();
            }
        }
    };

    struct Rig {
        perlin::Options options;
        perlin::Input input;
        std::unique_ptr<RenderContext> noRenderer;
        ui::PanoramaBackdrop panorama{options, noRenderer, test::G().uiAssets, test::G().texturePack,
                                      test::G().serverPacks};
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
    struct WorldRig : test::WorldScreens {
        ui::PanoramaBackdrop panorama{options, renderer, test::G().uiAssets, test::G().texturePack,
                                      test::G().serverPacks};
        screen::LoadingScreen& loading =
            screens.Emplace<screen::LoadingScreen>(screen::Id::Loading, screen::Traits{true});
        screen::DeathScreen& death =
            screens.Emplace<screen::DeathScreen>(screen::Id::Death, screen::Traits{true}, host);
        screen::CallbackScreen& chatScreen =
            screens.Emplace<screen::CallbackScreen>(screen::Id::Chat, screen::Traits{false});
        FakeConnection ports;
        screen::LoadingController controller{screen::LoadingController::Deps{
            loading, titleScreen, screens, input, options, chat, panorama, ports}};
        test::UiRenderer overlayRenderer;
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
}

namespace perlin::test {
    TEST(ConnectionControllers, FormPackBuildsForms) {
        TempDataDir data;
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
        EXPECT_TRUE(formUi.WaitReady(2000)) << "server form pack compiles";

        EXPECT_TRUE(ui::TenFont::PagePrepared(2))
            << "form warmup prepares the title font at the active GUI scale";
        const auto revision = formUi.Revision();
        formUi.Warm({pack.string()}, 2);
        EXPECT_TRUE(formUi.Ready()) << "opening another form reuses the prepared pack";
        EXPECT_EQ(formUi.Revision(), revision);

        ui::FormModel model;
        model.title = "Server title";
        model.content = "Server body";
        model.buttons = {{.text = "Visible row", .kind = "label"}, {.text = "Reserved row", .kind = "label"}};
        ui::SceneDoc scene;
        float contentHeight = 0, viewHeight = 0;
        EXPECT_TRUE(formUi.Build(model, 320, 240, 0, scene, contentHeight, viewHeight))
            << "the integer button count lets a pack reserve entries outside the grid";
        EXPECT_TRUE(ui::SceneHasText(scene, "Visible row"));
        EXPECT_FALSE(ui::SceneHasText(scene, "Reserved row"));
        EXPECT_TRUE(ui::SceneHasText(scene, "Server title"))
            << "simple form factory passes title and body to the pack's labels";
        EXPECT_TRUE(ui::SceneHasText(scene, "Server body"));
        model.type = ui::FormModel::Type::Custom;
        model.submit = "Send report";
        formUi.BeginForm();
        EXPECT_TRUE(formUi.Build(model, 320, 240, 0, scene, contentHeight, viewHeight))
            << "custom form factory passes title and submit text to the pack's labels";
        EXPECT_TRUE(ui::SceneHasText(scene, "Server title"));
        EXPECT_TRUE(ui::SceneHasText(scene, "Send report"));
    }

    TEST(ConnectionControllers, AnsweredFormStaysInViewUntilTheNextOne) {
        auto bedrock = std::make_unique<bedrock::GameSession>();
        bedrock->BeginReplayMode("forms", 7, kBedrockProtocol);
        WorldRig r(std::move(bedrock));
        const auto update = [&] {
            screen::Frame frame{r.hud, r.session.get(), 640, 480};
            r.form.Update(frame);
        };
        const auto ask = [&](uint32_t id, const std::string& title) {
            proto::ModalFormRequestPacket packet;
            packet.formId = id;
            packet.data =
                R"({"type":"form","title":")" + title + R"(","content":"","buttons":[{"text":"Go"}]})";
            handler::Inject(*r.session, packet);
            update();
        };
        const auto wait = [](int ms) {
            std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        };
        const auto answer = [&] {
            wait(210); // a form ignores the click that opened it
            for (int y = 0; y < 480; y += 4) {
                r.input.OnMouseMove(320, static_cast<float>(y));
                update();
                if (r.hud.Overlay().OverlayHover().starts_with("b:"))
                    break;
            }
            r.input.OnMouseDown(Mouse::Left);
            update();
            r.input.OnMouseUp(Mouse::Left);
            update();
        };

        ask(1, "One");
        ASSERT_TRUE(r.form.IsOpen());
        answer();
        EXPECT_TRUE(r.ShowsAScreen()) << "no frame of the game between two forms";
        ask(2, "Two");
        EXPECT_TRUE(r.ShowsAScreen());
        EXPECT_EQ(r.form.model.title, "Two");

        answer();
        EXPECT_TRUE(r.form.IsOpen());
        wait(120);
        update();
        EXPECT_FALSE(r.form.IsOpen()) << "the server had nothing more to ask";
        EXPECT_FALSE(r.input.TextMode());

        ask(3, "Three");
        answer();
        r.OpenInventory();
        update();
        EXPECT_FALSE(r.form.IsOpen());
        EXPECT_TRUE(r.ShowsAScreen()) << "a container that follows a form keeps the screen and the pointer";
    }

    TEST(ConnectionControllers, InstalledUpdatesStayInTheBackground) {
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
            EXPECT_FALSE(r.assetController.Update(r.hud, 800, 600))
                << "updates to installed resources run in the background without covering menus";
            EXPECT_FALSE(r.asset.IsOpen());
            EXPECT_TRUE(r.titleScreen.IsOpen());
        }
    }

    TEST(ConnectionControllers, FirstInstallShowsTheDownload) {
        Rig r;
        r.titleScreen.active = true;
        r.ports.refreshState = BedrockSamples::RefreshState::Downloading;
        r.ports.samplesJob.stage = assets::Stage::Downloading;
        EXPECT_TRUE(r.assetController.Update(r.hud, 800, 600))
            << "the first install still shows its download screen";
        EXPECT_TRUE(r.asset.signature.contains("Fonts and menu art"));
    }

    TEST(ConnectionControllers, LoadingYieldsToTheTitle) {
        Rig r;
        r.titleScreen.active = true;
        EXPECT_FALSE(r.loadingController.Update(r.hud, 800, 600)) << "loading yields to the title screen";
        EXPECT_FALSE(r.screens.IsOpen(screen::Id::Loading)) << "loading stays closed behind the title screen";
        EXPECT_EQ(r.ports.Count("CloseGameplayScreens"), 0) << "no gameplay screens closed while title is up";
    }

    TEST(ConnectionControllers, LoadingWithoutASession) {
        Rig r;
        r.titleScreen.active = false;
        EXPECT_TRUE(r.loadingController.Update(r.hud, 800, 600))
            << "loading takes the frame without a session";
        EXPECT_TRUE(r.screens.IsOpen(screen::Id::Loading)) << "loading screen opens";
        EXPECT_TRUE(r.loading.textMode) << "loading enters text mode";
        EXPECT_TRUE(r.input.TextMode());
        EXPECT_EQ(r.ports.Count("CloseGameplayScreens"), 1) << "gameplay screens closed once on open";
        EXPECT_FALSE(r.loading.signature.empty()) << "loading builds a signature";
        EXPECT_TRUE(r.loadingController.Update(r.hud, 800, 600)) << "second frame still loading";
        EXPECT_EQ(r.ports.Count("CloseGameplayScreens"), 1) << "reopen does not repeat the close";
    }

    TEST(ConnectionControllers, StatusHint) {
        Rig r;
        r.titleScreen.active = false;
        r.ports.hint = "hint-for-test";
        r.loadingController.Update(r.hud, 800, 600);
        EXPECT_TRUE(r.loading.signature.contains("hint-for-test")) << "status hint reaches the loading text";
        r.ports.hint.clear();
        const std::string before = r.loading.signature;
        r.loadingController.Update(r.hud, 800, 600);
        EXPECT_NE(r.loading.signature, before) << "changed text changes the signature";
        EXPECT_FALSE(r.loading.signature.contains("hint-for-test")) << "cleared hint disappears";
    }

    TEST(ConnectionControllers, LocalSetup) {
        Rig r;
        r.titleScreen.active = false;
        r.ports.local = true;
        r.ports.online = true; // Cached account does not make loopback online.
        r.ports.hint = "local setup";
        bedrock::GameSession session;
        r.ports.session = &session;
        EXPECT_TRUE(r.loadingController.Update(r.hud, 800, 600)) << "local setup opens loading";
        EXPECT_TRUE(r.loading.signature.contains("local setup")) << "local setup retains its status";
        EXPECT_FALSE(r.loading.signature.contains("Logging in"))
            << "local setup never advertises Microsoft login";
        EXPECT_FALSE(r.loading.signature.contains("connect.authorizing"));
        session.Connection().Fail("sign-in failed: stale diagnostic");
        EXPECT_TRUE(r.disconnectController.Update(r.hud, 800, 600)) << "local failure opens disconnect";
        EXPECT_FALSE(r.disconnect.signature.contains("Couldn't sign in"))
            << "local failure has local recovery text";
        EXPECT_FALSE(r.disconnect.signature.contains("Check your internet connection"));
    }

    TEST(ConnectionControllers, SignedInConnection) {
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
        EXPECT_TRUE(signingIn.contains("Logging in") || signingIn.contains("connect.authorizing"))
            << "a connection with an account says that it is logging in";
        EXPECT_FALSE(joining.contains("Logging in"))
            << "a connection without an account never says that it is logging in";
        EXPECT_FALSE(joining.contains("connect.authorizing"));
    }

    TEST(ConnectionControllers, ModsCanHideLoading) {
        Rig r;
        r.titleScreen.active = false;
        r.ports.modHides = true;
        EXPECT_TRUE(r.loadingController.Update(r.hud, 800, 600)) << "mod-hidden loading still owns the frame";
        EXPECT_TRUE(r.loading.modHidden) << "mod hiding is recorded";
        EXPECT_TRUE(r.loading.signature.empty()) << "mod-hidden loading keeps no signature";
        r.ports.modHides = false;
        r.loadingController.Update(r.hud, 800, 600);
        EXPECT_FALSE(r.loading.modHidden) << "loading returns when the mod stops hiding it";
        EXPECT_FALSE(r.loading.signature.empty());
    }

    TEST(ConnectionControllers, WorldChangeKeepsThePicture) {
        using namespace std::chrono_literals;
        using Transition = screen::WorldTransition;
        bedrock::GameSession session;
        Rig r;
        r.titleScreen.active = false;
        r.ports.session = &session;
        r.ports.ready = true;
        const auto now = std::chrono::steady_clock::now();
        r.loading.transition.Begin(now);
        EXPECT_FALSE(r.loadingController.Update(r.hud, 800, 600))
            << "a world change keeps the old picture instead of opening the loading screen";
        EXPECT_FALSE(r.loading.IsOpen());
        EXPECT_FALSE(r.input.TextMode());
        EXPECT_TRUE(r.loading.transition.Active()) << "the change goes on until the next world is ready";
        r.loading.transition.End();
        r.loading.transition.Begin(now - Transition::kHoldLimit - 1ms);
        EXPECT_TRUE(r.loadingController.Update(r.hud, 800, 600))
            << "a slow world change opens the loading screen";
        EXPECT_TRUE(r.loading.IsOpen());
        EXPECT_TRUE(r.loading.transition.Active()) << "a slow change still waits for the next world";
        r.loading.done = true;
        EXPECT_FALSE(r.loadingController.Update(r.hud, 800, 600)) << "the next world ends the change";
        EXPECT_FALSE(r.loading.IsOpen());
        EXPECT_FALSE(r.loading.transition.Active());
    }

    TEST(ConnectionControllers, NewConnectionDuringAWorldChange) {
        using namespace std::chrono_literals;
        bedrock::GameSession session;
        Rig r;
        r.titleScreen.active = false;
        r.ports.session = &session;
        r.loading.transition.Begin(std::chrono::steady_clock::now());
        EXPECT_TRUE(r.loadingController.Update(r.hud, 800, 600))
            << "a new connection shows its loading steps even during a world change";
        EXPECT_TRUE(r.loading.IsOpen());
    }

    TEST(ConnectionControllers, FailedSignIn) {
        bedrock::GameSession session;
        Rig r;
        r.titleScreen.active = false;
        r.ports.session = &session;
        r.ports.hint = "enter the sign-in code";
        EXPECT_TRUE(r.loadingController.Update(r.hud, 800, 600)) << "sign-in opens the loading screen";
        session.Connection().Fail(
            "sign-in failed: cannot reach Microsoft sign-in (Could not establish connection)");
        EXPECT_FALSE(r.loadingController.Update(r.hud, 800, 600)) << "failed sign-in ends loading";
        EXPECT_TRUE(r.disconnectController.Update(r.hud, 800, 600))
            << "failed sign-in opens the disconnect screen";
        EXPECT_TRUE(r.disconnect.signature.contains("Check your internet connection"))
            << "disconnect shows recovery steps";
        EXPECT_FALSE(r.disconnect.signature.contains("Could not establish connection"))
            << "disconnect hides the raw diagnostic";
    }

    TEST(ConnectionControllers, NoFailureNoScreen) {
        Rig r;
        EXPECT_FALSE(r.disconnectController.Update(r.hud, 800, 600))
            << "no failure means no disconnect screen";
        EXPECT_FALSE(r.screens.IsOpen(screen::Id::Disconnect)) << "disconnect stays closed";
        EXPECT_FALSE(r.disconnect.textMode) << "disconnect leaves text mode alone";
        EXPECT_EQ(r.ports.Count("CloseGameplayScreens"), 0) << "no gameplay screens closed without a failure";
    }

    class WorldChange : public testing::TestWithParam<OpenScreen> {
    protected:
        static auto Now() {
            return std::chrono::steady_clock::now();
        }
        static std::unique_ptr<GameSession> BedrockWorld() {
            return std::make_unique<bedrock::GameSession>();
        }
        void Open(WorldRig& r) const {
            (r.*GetParam().open)();
        }
    };
    INSTANTIATE_TEST_SUITE_P(Screens, WorldChange, testing::ValuesIn(openScreens), [](const auto& info) {
        std::string name = info.param.name;
        std::ranges::replace(name, ' ', '_');
        return name;
    });

    TEST_P(WorldChange, ClosesTheScreen) {
        WorldRig r(BedrockWorld());
        Open(r);
        EXPECT_TRUE(r.ShowsAScreen()) << "opens in the old world";
        r.controller.WorldChanged(Now());
        EXPECT_TRUE(r.Playing()) << "a world change gives control back at once";
        EXPECT_FALSE(r.UpdateLoading()) << "nothing opens while the old picture stays up";
        EXPECT_TRUE(r.Playing());
        Open(r);
        r.controller.WorldChanged(Now());
        EXPECT_TRUE(r.Playing()) << "the second half of the same move closes what was opened in between";
        r.ArriveInWorld();
        EXPECT_TRUE(r.Playing()) << "a switch too short for the loading screen leaves no screen behind";
        EXPECT_EQ(r.ports.Count("CloseGameplayScreens"), 2);
    }

    TEST_P(WorldChange, SlowSwitchShowsTheLoadingScreen) {
        WorldRig r(BedrockWorld());
        Open(r);
        r.controller.WorldChanged(Now() - screen::WorldTransition::kHoldLimit - std::chrono::milliseconds(1));
        Open(r);
        EXPECT_TRUE(r.UpdateLoading());
        EXPECT_TRUE(r.loading.IsOpen());
        EXPECT_TRUE(r.ShowsAScreen());
        r.screens.Close(r.loading);
        EXPECT_FALSE(r.screens.AnyOpen()) << "only the loading screen is open during a slow switch";
        r.screens.Open(r.loading);
        r.ArriveInWorld();
        EXPECT_TRUE(r.Playing()) << "the player has control after the loading screen";
    }

    TEST_P(WorldChange, JavaWorldsLoadAtOnce) {
        WorldRig r(std::make_unique<java::GameSession>(java::Version::Release1201));
        Open(r);
        r.controller.WorldChanged(Now());
        EXPECT_TRUE(r.UpdateLoading()) << "a Java world shows the loading screen at once";
        EXPECT_TRUE(r.loading.IsOpen());
        r.ArriveInWorld();
        EXPECT_TRUE(r.Playing()) << "the player has control in the next Java world";
    }

    TEST(ConnectionControllers, WorldChangeSavesTheOptions) {
        WorldRig r(std::make_unique<bedrock::GameSession>());
        r.OpenVideoSettings();
        r.options.vsync = !r.options.vsync;
        r.controller.WorldChanged(std::chrono::steady_clock::now());
        EXPECT_EQ(Options::Load().vsync, r.options.vsync);
        EXPECT_EQ(r.texturePackCommits, 1);
    }

    TEST(ConnectionControllers, WorldChangeEndsKeyBindingAndTouchEditing) {
        WorldRig r(std::make_unique<bedrock::GameSession>());
        r.OpenPause();
        r.pause.view = pause_view::kOptions;
        r.pause.optionsUi.bindCapture = 1;
        r.pause.optionsUi.touchEditing = true;
        r.input.SetPadCapture(true);
        r.controller.WorldChanged(std::chrono::steady_clock::now());
        EXPECT_FALSE(r.input.PadCapture());
        EXPECT_LT(r.pause.optionsUi.bindCapture, 0);
        EXPECT_FALSE(r.pause.optionsUi.touchEditing);
    }

    TEST(ConnectionControllers, WorldChangeWithoutAScreenKeepsThePicture) {
        WorldRig r(std::make_unique<bedrock::GameSession>());
        r.controller.WorldChanged(std::chrono::steady_clock::now());
        r.UpdateLoading();
        EXPECT_TRUE(r.Playing());
        EXPECT_TRUE(r.loading.transition.Active());
    }

    TEST(ConnectionControllers, WindowOfTheNextWorldStaysOpen) {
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
        EXPECT_TRUE(r.Playing());
        EXPECT_TRUE(r.session->Carried().window.open)
            << "a window that the next world just opened is not closed with the old screen";
        r.session->Carried().TakeChestOpened();
        r.OpenInventory();
        r.ports.CloseGameplayScreens();
        EXPECT_TRUE(r.Playing());
        EXPECT_FALSE(r.session->Carried().window.open)
            << "leaving an open container closes it for the server too";
    }

    class ConnectionControllersPreview : public testing::Test {
    protected:
        void SetUp() override {
            if (!std::getenv("PERLIN_PREVIEW"))
                GTEST_SKIP() << "Set PERLIN_PREVIEW to run the preview tests";
            env::Set("PERLIN_PREVIEW_DISCONNECT", "b");
            env::Set("PERLIN_PREVIEW_LOADING", "1");
        }

        const SavedEnvironment environment{"PERLIN_PREVIEW_DISCONNECT", "PERLIN_PREVIEW_LOADING"};
    };

    TEST_F(ConnectionControllersPreview, ShowsTheLoadingScreen) {
        Rig r;
        r.titleScreen.active = false;
        EXPECT_TRUE(r.loadingController.Update(r.hud, 800, 600)) << "preview loading takes the frame";
        EXPECT_TRUE(r.screens.IsOpen(screen::Id::Loading)) << "preview loading opens";
        EXPECT_TRUE(r.loading.signature.contains("40%")) << "preview progress is in the loading text";
        EXPECT_TRUE(r.loading.signature.contains("Downloading packs 3/25"))
            << "preview pack count is in the loading text";
    }

    TEST_F(ConnectionControllersPreview, ShowsABan) {
        Rig r;
        EXPECT_TRUE(r.disconnectController.Update(r.hud, 800, 600)) << "preview disconnect takes the frame";
        EXPECT_TRUE(r.screens.IsOpen(screen::Id::Disconnect)) << "preview disconnect opens";
        EXPECT_TRUE(r.disconnect.textMode) << "disconnect enters text mode";
        EXPECT_TRUE(r.input.TextMode());
        EXPECT_EQ(r.ports.Count("CloseGameplayScreens"), 1) << "gameplay screens closed once on disconnect";
        EXPECT_TRUE(r.disconnect.signature.contains("banned") || r.disconnect.signature.contains("Banned") ||
                    r.disconnect.signature.contains("You are banned"))
            << "ban message selects the banned presentation";
        EXPECT_TRUE(r.disconnect.signature.contains("55") ||
                    r.disconnect.signature.contains("disconnect.code"))
            << "disconnect reason code is shown";
        EXPECT_EQ(r.ports.Count("Connect"), 0) << "preview never reconnects";
        EXPECT_TRUE(r.disconnectController.Update(r.hud, 800, 600)) << "second preview frame";
        EXPECT_EQ(r.ports.Count("CloseGameplayScreens"), 1) << "second frame does not close screens again";
    }
}
