#include "client/application/ClientApplication.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/screen/screens/ScreenSupport.hpp"
#include "client/systems/config/UiExperiments.hpp"
#include "client/systems/renderer/FrameLoop.hpp"
#include "client/ui/GuiViewport.hpp"
#include "client/ui/ServerLayer.hpp"
#include "util/Clock.hpp"
#include "util/Env.hpp"
#include "util/FileIo.hpp"
#include "util/Log.hpp"
#include "util/Strings.hpp"

#include <chrono>
#include <glm/glm.hpp>
#include <string>
#include <utility>

namespace perlin {
    void ClientApplication::registerScreens() {
        using screen::Claim;
        using screen::Frame;
        const auto claim = [](bool took) {
            return took ? Claim::Frame : Claim::None;
        };
        const auto inGame = [](auto update) {
            return [update](Frame& f) {
                update(f);
                return Claim::None;
            };
        };

        titleScreen.update = [this, claim](Frame& f) {
            if (!titleScreen.active || titleScreen.options)
                assetController.Dismiss(f.hud);
            return claim(titleController.Update(f.hud, f.fbW, f.fbH));
        };
        disconnect.update = [this, claim](Frame& f) {
            return claim(disconnectController.Update(f.hud, f.fbW, f.fbH));
        };
        loading.update = [this, claim](Frame& f) {
            return claim(loadingController.Update(f.hud, f.fbW, f.fbH));
        };
        replayScreen.update = [this](Frame& f) {
            if (!replayCtl.Playing() || !f.live || !f.live->IsReplay())
                return Claim::None;
            if (replayStudio.Exporting())
                replayStudio.ExportOverlay(f.hud, f.fbW, f.fbH);
            else
                replayStudio.UpdateScreen(f.hud, f.live, f.fbW, f.fbH);
            return Claim::Frame;
        };
        replayScreen.isOpen = [this] {
            return replayCtl.Playing();
        };
        chatScreen.update = inGame([this](Frame& f) {
            updateChatClicks(f.hud, f.live, f.fbW, f.fbH);
        });
        chatScreen.isOpen = [this] {
            return chat.IsOpen();
        };
    }

    void ClientApplication::updateServerLayer(ui::Hud& hud, GameSession* live, int fbW, int fbH) {
        if (ui::UiExperiments()) {
            const auto generation = connectGeneration.load();
            if (!live || generation != notificationGeneration)
                notifications.ResetServer();
            notificationGeneration = generation;
        }
        const auto hide = [&] {
            if (!serverLayer.shown)
                return;
            hud.Overlay().ClearServerLayer();
            serverLayer.shown = false;
            serverLayer.signature.clear();
        };
        if (!live || !options.showHud || !hudState.visible || death.IsOpen() || worldCovered())
            return hide();

        const auto now = Clock::now();
        if (!toast.text.empty() && now - toast.at > std::chrono::seconds(4))
            toast.text.clear();
        ui::ServerLayerData data;
        if (ui::UiExperiments()) {
            GameSession::ServerToast t;
            if (!notifications.Full() && live->TakeToast(t) && !modHost.DispatchModToast(t.title, t.message))
                notifications.Push(std::move(t.title), std::move(t.message),
                                   t.warning ? ui::NoticeKind::Warning : ui::NoticeKind::Info);
        } else if (toast.text.empty()) {
            GameSession::ServerToast t;
            if (live->TakeToast(t) && !modHost.DispatchModToast(t.title, t.message)) {
                toast.text = t.title + "\n" + t.message;
                toast.at = now;
                toast.title = t.title;
                toast.message = t.message;
            }
        }
        if (!toast.text.empty()) {
            data.toast = true;
            data.toastTitle = toast.title;
            data.toastMessage = toast.message;
        }
        // Java: this layer is the only boss bar (the Bedrock HUD would draw a second copy in
        // Bedrock metrics, which split apart on bold names).
        data.java = live->gameEdition() == SessionEdition::Java;
        if (data.java || !(hud.Ready() && hud.Overrides("hud")))
            for (const auto& b : live->BossBars())
                data.bars.push_back({b.title, b.progress, b.color, b.overlay});

        if (data.bars.size() > 8)
            data.bars.resize(8);
        if (live->gameEdition() == SessionEdition::Bedrock && !pause.IsOpen() &&
            !(hud.Ready() && hud.Overrides("scoreboard"))) {
            const auto snapshot = live->ScoreboardSnapshot();
            if (snapshot->visible) {
                data.scoreboard = true;
                data.scoreboardTitle = snapshot->title;
                for (const auto& r : snapshot->rows)
                    data.rows.emplace_back(r.name, r.score);
            }
        }
        if (data.Empty())
            return hide();

        const int w = static_cast<int>(hud.GuiWidth()), h = static_cast<int>(hud.GuiHeight());
        std::string signature = ui::ServerLayerSignature(data, w, h);
        if (serverLayer.shown && signature == serverLayer.signature)
            return;
        serverLayer.signature = std::move(signature);
        std::string error;
        serverLayer.shown = hud.Overlay().SetServerLayer(ui::BuildServerLayer(data, w, h), error);
        if (!serverLayer.shown)
            Log("ui", "{}", error);
    }

    void ClientApplication::updateChatClicks(ui::Hud& hud, GameSession* live, int fbW, int fbH) {
        if (!chat.IsOpen() || (!live && !PERLIN_ENV("PERLIN_PREVIEW_MOUSE"))) {
            chatLeftDown = false;
            chat.CancelHistoryDrag();
            return;
        }
        const ui::GuiViewport gui = ui::OverlayViewport(hud, fbW, fbH);
        const glm::vec2 pointer = screen::PointerOrPreview(input);
        hud.Overlay().MouseMove(gui.ToGui(pointer.x), gui.ToGui(pointer.y));
        hud.UpdateOverlay(fbW, fbH, options.guiScale);
        const bool down = input.IsMouseDown(0);
        const bool scrollConsumed = chat.DragHistory(static_cast<float>(gui.h), gui.ToGui(pointer.x),
                                                     gui.ToGui(pointer.y), down && !chatLeftDown, down);
        const auto* hovered = input.IsKeyDown(Key::Shift) ? chat.HoveredAction() : nullptr;
        if (!scrollConsumed && down && !chatLeftDown && hovered && !hovered->insertion.empty()) {
            chat.Insert(hovered->insertion);
        } else if (!scrollConsumed && down && !chatLeftDown) {
            const std::string link = hud.Overlay().HoverLink();
            if (link.starts_with("link:suggest:") && link.size() == 14 && link.back() >= '0' &&
                link.back() <= '9') {
                chat.ChooseVisibleSuggestion(static_cast<size_t>(link.back() - '0'));
            } else if (link.starts_with("link:url:")) {
                const std::string url = link.substr(9);
                if (url.starts_with("https://") && platform)
                    platform->OpenUrl(url);
                else if (url.starts_with("http://") && platform)
                    platform->OpenUrl(url);
            } else if (link.starts_with("link:java:suggest:") && live &&
                       live->gameEdition() == SessionEdition::Java) {
                chat.Open(link.substr(18), detail::MsNow());
            } else if (link.starts_with("link:java:copy:") && platform) {
                platform->SetClipboard(link.substr(15));
            } else if (link.starts_with("link:java:run:") && live &&
                       live->gameEdition() == SessionEdition::Java) {
                // GuiChat stays open after a RUN_COMMAND click.
                live->javaScreens.RunChatCommand(link.substr(14));
            } else if (link.size() > 6 && link[5] == '/' && live) {
                live->SendCommand(link.substr(6));
                chat.Close();
                input.SetTextMode(false);
            }
        }
        chatLeftDown = down;
    }
}
