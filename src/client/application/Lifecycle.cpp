#include "client/application/ClientApplication.hpp"
#include "client/screen/screens/ScreenSupport.hpp"
#include "client/services/update/Updater.hpp"
#include "client/systems/renderer/FrameLoop.hpp"
#include "client/ui/GuiViewport.hpp"
#include "util/Clock.hpp"
#include "util/Log.hpp"

#include <utility>

namespace perlin {

    void ClientApplication::leaveToServerList(ui::Hud& hud) {
        Log("perlin", "left {}, back to the server list", options.server);
        replayStudio.FinishRecording("you left the server");
        replayCtl.DetachSession();
        connectGeneration++;
        Accounts().CancelConnect();
        setStatusHint({});
        sessionReady = false;
        if (session) {
            session->CancelConnect();
            if (connectsInFlight.load() == 0 && !session->Transferring()) {
                session->Disconnect();
                session->SetFriendLease(nullptr);
            }
            retiredSessions.push_back(std::move(session));
        }
        serverBrowser.ReleaseFriendLease();
        particleLevel = nullptr;
        hud.Overlay().ClearOverlay();
        hud.Overlay().ClearExitOverlay();
        form.closing = false;
        screens.Close(disconnect);
        disconnect.textMode = disconnect.leftDown = false;
        disconnect.signature.clear();
        screens.Close(loading);
        loading.textMode = loading.leftDown = false;
        loading.signature.clear();
        loading.startAt = {};
        loading.transition.End();
        screens.CloseAll({&pause, &inventory, &death, &form, &emoteScreen});
        death.textMode = false;
        pause.signature.clear();
        death.signature.clear();
        if (chat.IsOpen())
            chat.Close();
        packManager.RequestLevelUnload();
        titleScreen.active = true;
        titleScreen.returnToServers = !inSingleplayer;
        titleScreen.returnToWorlds = inSingleplayer;
        worldIcon.Cancel(options.showHud);
#ifdef PERLIN_SINGLEPLAYER
        // Saves and closes the world in the background; the next world starts once it is done.
        if (inSingleplayer && singleplayerServer)
            singleplayerServer->Stop();
#endif
        inSingleplayer = false;
    }

    bool ClientApplication::worldCovered() const {

        return titleScreen.active || titleScreen.IsOpen() || loading.IsOpen() || disconnect.IsOpen() ||
               (session && !loading.done && !loading.modHidden && !holdsPicture());
    }

    void ClientApplication::onDimensionChanged() {
        // Loading stops the clock of a replay, and with it the packets the loading waits for.
        if (session->IsReplay())
            return;
        // Only a world the player was looking at leaves a picture to keep. The first world of a
        // connection and Java servers go straight to the loading screen.
        if (loading.done && session->gameEdition() == SessionEdition::Bedrock) {
            loading.transition.Begin(Clock::now());
            connectionPorts.CloseGameplayScreens();
        }
        loading.done = false;
        loading.startAt = {};
        loading.chunkBase = session->Loading().ChunksReceived();
    }

    bool ClientApplication::holdsPicture() const {
        return session && session->GetState() == GameSession::State::InGame && !session->Transferring() &&
               !disconnect.IsOpen() && !replayStudio.Exporting() &&
               loading.transition.HoldsPicture(Clock::now());
    }
}
