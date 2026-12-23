#include "client/application/ClientApplication.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/ui/JsonScreen.hpp"
#include "util/Paths.hpp"

namespace perlin {
    ReplayHostAdapter ClientApplication::CreateReplayHost() {
        return ReplayHostAdapter{ReplayHostAdapter::Deps{platform, screens, pause, loading, titleScreen,
                                                         title,
                                                         [this](const std::string& text) {
                                                             setStatusHint(text);
                                                         },
                                                         [this](ui::Hud& h) {
                                                             leaveToServerList(h);
                                                         }}};
    }

    replay::Studio ClientApplication::CreateReplayStudio() {
        return replay::Studio{replay::Studio::Deps{options,
                                                   uiAssets,
                                                   serverPacks,
                                                   input,
                                                   inputManager,
                                                   camera,
                                                   player,
                                                   chat,
                                                   hudAnim.ticks,
                                                   entityRenderer,
                                                   sounds,
                                                   levelRenderer,
                                                   renderer,
                                                   hud,
                                                   particleLevel,
                                                   session,
                                                   retiredSessions,
                                                   sessionReady,
                                                   connectGeneration,
                                                   replayCtl,
                                                   replayHost}};
    }

    servers::ServerBrowser ClientApplication::CreateServerBrowser() {
        return servers::ServerBrowser{servers::ServerBrowser::Deps{options, uiAssets, tasks,
                                                                   [this] {
                                                                       return Accounts().HasBedrockAccount();
                                                                   },
                                                                   [this] {
                                                                       return Accounts().BedrockAuthPath();
                                                                   },
                                                                   [this](const std::string& text) {
                                                                       setStatusHint(text);
                                                                   },
                                                                   [this] {
                                                                       titleScreen.active = false;
                                                                   },
                                                                   [this] {
                                                                       connect();
                                                                   },
                                                                   [this](bool javaEdition) {
                                                                       return Accounts().EditionError(
                                                                           javaEdition);
                                                                   }}};
    }

    screen::ReplayLibrary ClientApplication::CreateReplayLibrary() {
        return screen::ReplayLibrary{screen::ReplayLibrary::Deps{title,
                                                                 [this] {
                                                                     titleScreen.signature.clear();
                                                                 },
                                                                 [this](const std::string& url) {
                                                                     openUrl(url);
                                                                 },
                                                                 [this](const std::string& file) {
                                                                     replayStudio.StartPlayback(file);
                                                                 },
                                                                 [this](const std::string& text) {
                                                                     chat.AddMessage(text, hudAnim.ticks);
                                                                 }}};
    }

    screen::WorldLibrary ClientApplication::CreateWorldLibrary() {
        return screen::WorldLibrary{screen::WorldLibrary::Deps{title,
                                                               [this] {
                                                                   titleScreen.signature.clear();
                                                               },
                                                               [this](const std::string& url) {
                                                                   openUrl(url);
                                                               },
                                                               [this](const screen::WorldLaunch& world) {
                                                                   joinWorld(world);
                                                               },
                                                               [] {
                                                                   return paths::DataDir() +
                                                                          "/singleplayer/worlds";
                                                               },
                                                               [] {
                                                                   return paths::DataDir() + "/backups";
                                                               }}};
    }

    TitlePortsImpl ClientApplication::CreateTitlePorts() {
        return TitlePortsImpl{TitlePortsImpl::Deps{serverBrowser, appServices, packManager, connectsInFlight,
                                                   serverPacks,
                                                   [this] {
                                                       applyActiveAccount();
                                                   },
                                                   [this] {
                                                       joinSingleplayer();
                                                   },
                                                   [this](ui::Hud& hud, int fbW, int fbH) {
                                                       return assetController.Update(hud, fbW, fbH);
                                                   },
                                                   [this] {
                                                       platform->isRunning = false;
                                                   }}};
    }

    screen::AssetDownloadController ClientApplication::CreateAssetController() {
        return screen::AssetDownloadController{screen::AssetDownloadController::Deps{
            asset, titleScreen, screens, input, options, connectionPorts}};
    }

    screen::LoadingController ClientApplication::CreateLoadingController() {
        return screen::LoadingController{screen::LoadingController::Deps{
            loading, titleScreen, screens, input, options, chat, panorama, connectionPorts}};
    }

    screen::DisconnectController ClientApplication::CreateDisconnectController() {
        return screen::DisconnectController{screen::DisconnectController::Deps{
            disconnect, screens, input, options, chat, panorama, connectionPorts}};
    }

    screen::TitleController ClientApplication::CreateTitleController() {
        return screen::TitleController{screen::TitleController::Deps{
            titleScreen, title, options, input, inputManager, panorama, screens, chat, replayLibrary,
            worldLibrary, uiAssets, ui::JsonScreens::Instance(), titlePorts}};
    }
}
