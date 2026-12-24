#include "client/application/ClientApplication.hpp"
#include "client/application/CreateApplication.hpp"
#include "client/application/LaunchOverrides.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/platform/web/WebLoop.hpp"
#include "client/services/update/Updater.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/systems/mods/NativeCode.hpp"
#include "client/systems/renderer/FrameLoop.hpp"
#include "client/systems/resources/AssetJobs.hpp"
#include "client/systems/resources/BedrockSamples.hpp"
#include "client/systems/resources/MojangFonts.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/resources/ThemeFontCache.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "client/systems/storage/CacheStorage.hpp"
#include "client/ui/TextEdit.hpp"
#include "network/xbox/Featured.hpp"
#include "network/http/Http.hpp"
#include "network/nethernet/NetherNet.hpp"
#include "util/AndroidPerformance.hpp"
#include "util/Clock.hpp"
#include "util/Env.hpp"
#include "util/FileIo.hpp"
#include "util/Log.hpp"
#include "util/Paths.hpp"
#include "client/systems/config/UiExperiments.hpp"
#include <filesystem>
#include "util/Platform.hpp"
#include "util/RenderWorkerBudget.hpp"
#include "util/ResourcePaths.hpp"
#include "util/Resources.hpp"
#include "util/ServerAddress.hpp"
#include "util/Strings.hpp"
#include "util/ThreadPool.hpp"
#include "world/level/block/BlockData.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <ctime>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#ifdef __EMSCRIPTEN__
#include <cstdlib>
// clang-format off
EM_JS(char*, perlin_js_auth_relay, (), {
    var relay = Module["perlinAuthRelay"] || "";
    var size = lengthBytesUTF8(relay) + 1;
    var ptr = _malloc(size);
    stringToUTF8(relay, ptr, size);
    return ptr;
});
// clang-format on
// clang-format off
EM_JS(char*, perlin_js_signaling_relay, (), {
    var relay = Module["perlinSignalingRelay"] || "";
    var size = lengthBytesUTF8(relay) + 1;
    var ptr = _malloc(size);
    stringToUTF8(relay, ptr, size);
    return ptr;
});
// clang-format on
#endif

namespace perlin {
    std::unique_ptr<Application> CreateApplication(const LaunchArgs& args) {
        return std::make_unique<ClientApplication>(args);
    }

    LocalBreakState ClientApplication::localBreak() const {
        return {interaction.localCrack.active, interaction.localCrack.x, interaction.localCrack.y,
                interaction.localCrack.z, interaction.localCrack.progress};
    }

    bool ClientApplication::acceptEula() {
        if (options.eulaAccepted)
            return true;
        if (args.acceptEula) {
            options.eulaAccepted = true;
            options.Save();
            return true;
        }
        if (args.headless) {
            Log("headless", "Accept the EULA explicitly with --accept-eula before running unattended");
            return false;
        }
        if (!platform->ConfirmDialog("Minecraft EULA",
                                     "This software uses Minecraft assets under the Mojang EULA.\n\n"
                                     "Do you accept the Minecraft EULA?"))
            return false;
        options.eulaAccepted = true;
        options.Save();
        return true;
    }

    void ClientApplication::platformFramebufferSize(int& w, int& h) {
        platform->GetFramebufferSize(w, h);
    }

    void ClientApplication::platformSetClipboard(const std::string& text) {
        if (platform)
            platform->SetClipboard(text);
    }

    void ClientApplication::notifyResourcesReloaded() {
        mods::ModManager::Instance().Queue(abi::Event::ResourcesReloaded, {});
    }

    void ClientApplication::bindClipboard() {
        ui::TextEdit::SetClipboard(
            [this] {
                return platform ? platform->GetClipboard() : std::string();
            },
            [this](const std::string& text) {
                if (platform)
                    platform->SetClipboard(text);
            });
    }

    void ClientApplication::loadConfiguration() {
        options = Options::Load();
#ifdef __ANDROID__
        if (platform::LowMemoryAndroid()) {
            options.ApplyLowMemoryAndroidDefaults();
            Log("android", "Low-memory profile: {} chunks, {}% resolution, fancy graphics {}, clouds {}",
                options.renderDistance, options.renderResolution, options.fancyGraphics, options.clouds);
        }
#endif
        runningRenderer = notifiedRenderer = options.renderer;
        update::Start(options.autoUpdate && !std::getenv("PERLIN_NO_UPDATE") && !args.hidden);
#ifdef __EMSCRIPTEN__
        if (char* relay = perlin_js_auth_relay()) {
            http::SetWebRelay(relay);
            Log("web", "Microsoft sign-in relay {}",
                *relay ? "available" : "unavailable (direct requests only)");
            std::free(relay);
        }
        if (char* relay = perlin_js_signaling_relay()) {
            http::SetWebSignalingRelay(relay);
            Log("web", "NetherNet signaling relay {}",
                *relay ? "available" : "unavailable (direct requests only)");
            std::free(relay);
        }
#endif
        i18n::Lang::Get().Configure(std::string(), paths::DataDir(), options.language);
        if (const char* test = PERLIN_ENV("PERLIN_TEST_SERVER_PACKS")) {
            auto& packs = ServerPacks::Instance();
            packs.SetRoot(paths::DataDir() + "/server_packs_extracted");
            std::stringstream list(test);
            for (std::string dir; std::getline(list, dir, ':');)
                if (!dir.empty())
                    packs.AddDirectory(dir);
        }
    }

    void ClientApplication::startMods() {
        modHost.SetupMods();
        auto& manager = mods::ModManager::Instance();
        manager.SetApproved(options.approvedMods);
        manager.SetDisabled(options.disabledMods);
        mods::SetNativeCodeFolder(paths::DataDir() + "/mods/.compiled");
        manager.Start(paths::DataDir() + "/mods");
    }

    bool ClientApplication::startControl() {
        if (!args.controlPort)
            return true;
        if (!controlBridge.Start(static_cast<uint16_t>(args.controlPort), replayStudio)) {
            std::cerr << "[control] could not bind localhost port " << args.controlPort << std::endl;
            return false;
        }
        if (args.hidden) {
            inputManager.SetControlActions({}, std::numeric_limits<uint64_t>::max());
            input.SetCaptured(true);
        }
        player.ObserveTicks([this](const LocalPlayer::TickTrace& tick) {
            controlBridge.Trace(tick);
        });
        Log("control", "http://127.0.0.1:{}/?token={} (send X-Perlin-Token: {} with API requests)",
            args.controlPort, controlBridge.Token(), controlBridge.Token());
        return true;
    }

    bool ClientApplication::linkLaunchWorld() {
        if (args.worldPath.empty())
            return true;
        launchWorld = storage::LinkWorldFolder(args.worldPath, paths::DataDir() + "/linked-worlds");
        if (!launchWorld.error.empty()) {
            Log("world", "cannot open {}: {}", args.worldPath, launchWorld.error);
            return false;
        }
        return true;
    }

    void ClientApplication::startInitialScreen() {
        if (!args.replayPath.empty())
            return;
        if (!args.preview) {
            if (!launchWorld.root.empty()) {
                Log("world", "opening {} in singleplayer", args.worldPath);
                joinWorld({.folder = launchWorld.folder, .name = launchWorld.name}, launchWorld.root);
            } else if (args.server.empty())
                titleScreen.active = true;
            else if (args.server.starts_with("lan:") || !featured::ParseExperienceTarget(args.server).empty())
                serverBrowser.JoinServer(args.server);
            else
                connect();
        }
        if (PERLIN_ENV("PERLIN_PREVIEW_TITLE"))
            titleScreen.active = true;
    }

    bool ClientApplication::Initialize(AppPlatform* p) {
        platform = p;
        bindClipboard();
        const auto cleanup = storage::ApplyPending(paths::DataDir());
        if (cleanup.removed || cleanup.failed || !cleanup.journalSaved)
            Log("storage", "startup cleanup: {} removed, {} failed, journal saved={}", cleanup.removed,
                cleanup.failed, cleanup.journalSaved);
#ifdef __EMSCRIPTEN__
        if (cleanup.removed || cleanup.failed)
            // clang-format off
            EM_ASM({
                if (Module.perlinSaveState)
                    Module.perlinSaveState();
            });
        // clang-format on
#endif
        platform->StartupProgress(ui::StartupStage::Storage);
        loadConfiguration();
        startReports();
        applyRenderSettings();
        platform->StartupProgress(ui::StartupStage::Configuration);
        BedrockSamples::PrepareStartup(options.bedrockSamplesDir);
        platform->StartupProgress(ui::StartupStage::Samples);
        startMods();
        platform->StartupProgress(ui::StartupStage::Mods);
        loadAccounts();
        platform->StartupProgress(ui::StartupStage::Accounts);

        const bool firstSetup = !options.eulaAccepted;
        if (!acceptEula())
            return false;
        if (firstSetup && !args.headless && !args.offline && !args.preview) {
            options.onlineLogin = true;
            onlineThisRun = true;
            options.Save();
        }
        if (args.replayPath.empty() && (!args.headless || args.login || !args.server.empty()))
            prewarmSignIn();

        platform->StartupProgress(ui::StartupStage::SignIn);
        renderer = platform->CreateRenderContext();
        if (!renderer)
            return false;
        platform->StartupProgress(ui::StartupStage::Context);
        if (!startControl() || !linkLaunchWorld())
            return false;

        workers = std::make_unique<ThreadPool>(
            WorkerOverride(std::getenv("PERLIN_FRAME_THREADS"), DefaultRenderWorkers().general, 0, 64), false,
            "perlin-work");
        const unsigned meshThreads = LevelRenderer::MeshThreads();
        const unsigned terrainThreads = generationThreads();
        worldWorkers = std::make_unique<ThreadPool>(meshThreads + terrainThreads, true, "perlin-world", false,
                                                    meshThreads * 2 + 3 + terrainThreads * 2);
        Log("performance", "logical_cpus={} frame_workers={} vsync={} foreground_cap={}", HardwareThreads(),
            workers->Size(), options.vsync, options.EffectiveFpsCap());
        if (!args.stun.empty())
            NetherNet::SetIceServers(args.stun);
        connectionWorker = std::make_unique<ThreadPool>(1, false, "perlin-connect");
        if (!args.headless && args.replayPath.empty() && args.server.empty() && args.worldPath.empty() &&
            !args.preview) {
            Accounts().BackfillGamertags(Clock::now());
            serverBrowser.RefreshFeatured(false);
        }
        platform->StartupProgress(ui::StartupStage::Workers);
        startAssetDownloads();
        if (!args.headless)
            buildDiscordService();
        platform->StartupProgress(ui::StartupStage::Services);
        registerScreens();
        startInitialScreen();
        platform->StartupProgress(ui::StartupStage::Screens);
        platform->ReleaseStartupSurface();
        renderRunning = true;
#ifdef __EMSCRIPTEN__
        renderThreadMain();
#else
        renderThread = std::thread(&ClientApplication::renderThreadMain, this);
#endif
        return true;
    }

    void ClientApplication::startAssetDownloads() {
        // Required assets and menu-only refreshes use separate jobs.
        const bool warmSamples = BedrockSamples::Available(options.bedrockSamplesDir);
        if (!warmSamples)
            assets::Samples().stage = assets::Stage::Checking;
        else
            assets::Samples().stage = assets::Stage::Done;
        if (!MojangFonts::Available(paths::DataDir()))
            assets::Client().stage = assets::Stage::Checking;
#ifndef __EMSCRIPTEN__
        // Optional network and disk work has its own low-priority lane. It
        // cannot occupy the game, entity, or chunk workers during a session.
        if (warmSamples && !args.headless && !args.offline)
            samplesWorker = std::make_unique<ThreadPool>(1, true, "perlin-samples");
#endif
        workers->Submit(
            [this] {
                LoadBlockData();
                if (!BedrockSamples::Ensure(options.bedrockSamplesDir))
                    return;
                BlockPalette::Instance().LoadVanillaDefinitions(
                    options.bedrockSamplesDir + "/repo/metadata/vanilladata_modules/mojang-blocks.json");
            },
            true);
        if (samplesWorker)
            samplesWorker->TrySubmit([dir = options.bedrockSamplesDir] {
                BedrockSamples::CheckForRefresh(dir);
            });
        workers->Submit([this] {
            if (MojangFonts::Ensure(paths::DataDir()))
                fontsDownloaded = true;
        });
        workers->Submit([this] {
            themefonts::Ensure(paths::DataDir(), [this] {
                themeFontsDownloaded = true;
            });
        });
    }

    void ClientApplication::captureCursor(bool captured) {
        platform->SetCursorCaptured(captured);
    }

    void ClientApplication::openUrl(const std::string& url) {
        if (platform)
            platform->OpenUrl(url);
    }

    bool ClientApplication::pickFile(const char* kind) {
        return platform && platform->PickFile(kind);
    }

    void ClientApplication::setStatusHint(const std::string& text) {
        std::lock_guard lock(statusMutex);
        statusHint = text;
    }

    void ClientApplication::vibrateBlockBroken() {
        if (options.padVibration && platform && input.PadConnected())
            platform->Vibrate(24);
    }

    void ClientApplication::stopRenderThread() {
        replayStudio.FinishRecording("the game closed");
        renderRunning = false;
        if (renderThread.joinable())
            renderThread.join();
        modHost.modLive = nullptr;
        modHost.modLevel = nullptr;
        modHost.modHud = nullptr;
    }

    void ClientApplication::stopServices() {
        appServices.Stop();
        mods::ModManager::Instance().Stop();
        tasks.Shutdown();
    }

    void ClientApplication::OnBackground() {
        BedrockSamples::CancelRefresh();
        options.Save();
    }

    void ClientApplication::Shutdown() {
        controlBridge.Stop();
        stopRenderThread();
        BedrockSamples::CancelRefresh();
        if (session)
            session->Connection().Cancel();
        for (auto& old : retiredSessions)
            old->Connection().Cancel();
        stopServices();
        if (samplesWorker)
            samplesWorker->Stop();
        if (connectionWorker)
            connectionWorker->Stop();
        if (workers)
            workers->Stop();
        if (session)
            session->Retire();
        for (auto& old : retiredSessions)
            old->Retire();
        if (!args.headless)
            options.Save();
    }

    void ClientApplication::takeScreenshot() {
        const std::string dir = paths::DataDir() + "/screenshots";
        paths::EnsureDir(dir);
        const std::time_t now = std::time(nullptr);
        char stamp[32];
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H.%M.%S", std::localtime(&now));
        std::string path = dir + "/" + stamp;
        if (ui::UiExperiments()) {
            // GPU readback can finish after a second request for the same timestamp.
            static thread_local std::string last;
            static thread_local unsigned sequence = 0;
            if (last != path) {
                last = path;
                sequence = 0;
            }
            std::error_code ec;
            do {
                path = last;
                if (sequence)
                    path += "_" + std::to_string(sequence);
                ++sequence;
            } while (std::filesystem::exists(path + ".bmp", ec) && !ec);
        }
        renderer->RequestScreenshot(path + ".bmp");
    }
}
