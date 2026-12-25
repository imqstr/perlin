#include "client/services/reports/Reports.hpp"
#include "client/application/ClientApplication.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/screen/screens/ScreenSupport.hpp"

#include <utility>

namespace perlin {
    screen::Host ClientApplication::CreateScreenHost() {
        return screen::Host{screens,
                            input,
                            inputManager,
                            options,
                            [this](bool captured) {
                                captureCursor(captured);
                            },
                            [this] {
                                return serverPacks.Directories();
                            },
                            chat,
                            hudState,
                            [this](int slot, bool right, bool shift) {
                                return modHost.DispatchModSlotClick(slot, right, shift);
                            },
                            debugOverlay.state.advancedTooltips,
                            [this](const std::string& url) {
                                openUrl(url);
                            },
                            &uiAssets,
                            &uiFont,
                            &texturePack,
                            &serverPacks};
    }

    screen::PauseHost ClientApplication::CreatePauseHost() {
        return screen::PauseHost{
            options,
            renderer,
            runningRenderer,
            packManager.JavaPackPending(),
            replayCtl,
            titleScreen,
            uiAssets,
            mods::ModManager::Instance(),
            modUi,
            [this](const std::string& name) {
                modHost.ToggleMod(name);
            },
#ifdef PERLIN_SINGLEPLAYER
            [this] {
                return benchmark != nullptr;
            },
            [this](const bench::Settings& settings) {
                startBenchmark(settings);
            },
            [this](bool noAsk) {
                versionOverride.dontAsk = noAsk;
            },
#else
            [] {
                return false;
            },
            [](const bench::Settings&) {},
            [](bool) {},
#endif
            [this](bool start) {
                replayStudio.ToggleRecording(start);
            },
            [this](ui::Hud& hud) {
                leaveToServerList(hud);
            },
            [this] {
                if (!pause.packUi.pendingInit)
                    return;
                pause.packUi.pendingInit = false;
                packManager.CommitTexturePacks(pause.packUi.pending);
            },
            [this] {
                packManager.ApplyTexturePacks();
            },
            [this] {
                packManager.ApplyShaderPack();
            },
            [] {
                return discord::Supported();
            },
            [] {
                return update::Supported();
            },
            [this](const std::string& url) {
                openUrl(url);
            },
            [this](const char* kind) {
                return pickFile(kind);
            },
            shaderPackCache,
            [this] {
                return Accounts().ActiveId();
            },
            [this](const std::string& id, const std::string& skin, const std::string& cape) {
                Accounts().SetSkin(id, skin, cape);
            },
            reportSender,
            reportSetup,
            [this] {
                return inSingleplayer;
            },
            [this] {
                const auto* a = Accounts().ForEdition(services::AccountEdition::Java);
                return a && a->microsoft ? Accounts().AuthPath(*a) : std::string();
            },
            [this](auto wardrobe, auto path, auto dir) {
                loadJavaWardrobe(std::move(wardrobe), std::move(path), std::move(dir));
            },
            [this](auto wardrobe, auto path, auto change) {
                applyJavaWardrobe(std::move(wardrobe), std::move(path), std::move(change));
            },
            [this] {
                return platform->GetFullscreenModes();
            },
            update::Choices,
            update::Select,
            [this](std::function<void()> job) {
                return tasks.Run(std::move(job));
            },
            [this] {
                takeScreenshot();
            },
            &packManager.Choices(),
            [this](bool reopen) {
                packManager.PackSettingsChanged(reopen);
            },
            &reportHistory,
            [this] {
                services::SaveHistory(reportHistory, paths::DataDir());
            },
            [this](const std::string& id) {
                reportHistory.Delete(id);
                deletionFailed = false;
                services::SaveHistory(reportHistory, paths::DataDir());
            }};
    }

    ConnectionPortsImpl ClientApplication::CreateConnectionPorts() {
        return ConnectionPortsImpl{ConnectionPortsImpl::Deps{
            session, levelRenderer, sessionReady, statusMutex, statusHint, onlineThisRun, inSingleplayer,
            replayCtl, serverBrowser, versionOverride,
            [this] {
                std::lock_guard lock(modHost.modHooks.mutex);
                return !modHost.modHooks.loadingHidden.empty();
            },
            [this] {
                rejoinConnection();
            },
            [this](ui::Hud& hud) {
                leaveToServerList(hud);
            },
            [this] {
                startAssetDownloads();
            },
            [this] {
                if (hud)
                    screen::LeaveWorldScreens(screenHost, *hud, OwnedSession());
            },
            [this] {
                screen::ConnectionPorts::SingleplayerSetup out;
#ifdef PERLIN_SINGLEPLAYER
                const EmbeddedServer::SetupStatus s = singleplayerServer.Status();
                out.starting = s.starting;
                out.text = s.text;
                out.progress = s.progress;
#endif
                return out;
            }}};
    }
}
