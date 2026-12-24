#include "client/systems/multiplayer/bedrock/ReplayPackets.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/renderer/JavaBiomeNames.hpp"
#include "client/systems/replay/JavaSessionCache.hpp"
#include "client/ui/GuiViewport.hpp"
#include "util/Version.hpp"
#include "client/features/replay/PlaybackControls.hpp"
#include "client/features/replay/Studio.hpp"

#include "client/systems/i18n/Lang.hpp"
#include "client/systems/bindings/Keys.hpp"
#include "client/systems/replay/ReplayController.hpp"
#include "client/systems/resources/ServerPacks.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "client/ui/ReplayControls.hpp"
#include "client/ui/TextEdit.hpp"
#include "util/Paths.hpp"
#include "util/SimClock.hpp"
#include "network/bedrock/PlayerEyeHeight.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include "util/Log.hpp"

namespace perlin::replay {
    namespace fs = std::filesystem;

    namespace {
        using Clock = std::chrono::steady_clock;
    }

    Studio::Studio(Deps d)
        : options(d.options), uiAssets(d.uiAssets), serverPacks(d.serverPacks), input(d.input),
          inputManager(d.inputManager), camera(d.camera), player(d.player), chat(d.chat),
          hudTicks(d.hudTicks), entityRenderer(d.entityRenderer), sounds(d.sounds),
          levelRenderer(d.levelRenderer), renderer(d.renderer), hud(d.hud), particleLevel(d.particleLevel),
          session(d.session), retiredSessions(d.retiredSessions), sessionReady(d.sessionReady),
          connectGeneration(d.connectGeneration), replayCtl(d.controller), host(d.host) {}

    void Studio::Finalize() {
        if (exportJob.active)
            ExportFinish(true, "");
        if (replayCtl.Playing()) {
            SaveTimeline();
            if (replayUi.dirty) {
                std::string saveError;
                replayCtl.SaveMarkers(saveError);
            }
        }
    }

    void Studio::SetStatus(const std::string& text) {
        replayUi.status = text;
        replayUi.statusUntil = Clock::now() + std::chrono::seconds(3);
        replayUi.signature.clear();
    }

    void Studio::MakeSession() {
        const replay::Metadata& meta = replayCtl.Meta();
        const std::string& name = meta.playerName.empty() ? options.playerName : meta.playerName;
        javaBiomesNamed = false;
        if (meta.Java()) {
            auto replayed = std::make_unique<java::GameSession>(static_cast<java::Version>(meta.protocol));
            replayed->BeginReplay(name, meta.playerUuid, meta.localRuntimeId);
            if (!replayJavaPack.empty())
                replayed->javaScreens.ProvidePack(replayJavaPack);
            session = std::move(replayed);
        } else {
            auto replayed = std::make_unique<bedrock::GameSession>();
            replayed->BeginReplayMode(name, meta.localRuntimeId, meta.protocol);
            replayed->SetReplayBlobs(replayBlobs);
            replayed->SetPackDirectory(paths::DataDir() + "/server_packs");
            session = std::move(replayed);
        }
        session->Loading().SetChunkRadius(options.renderDistance);
        if (meta.Java())
            session->RequestChunkRadiusNow();
        session->Loading().maxViewDistance = std::max(32, options.renderDistance);
        sessionReady = true;
    }

    // Unpacks the terrain a recording stored next to its packets. The copy goes away with the last session
    // that reads it.
    void Studio::OpenReplayBlobs() {
        constexpr std::string_view prefix = "replay_blobs_";
        replayBlobs.reset();
        const fs::path dir = fs::path(paths::DataDir()) / "cache";
        std::error_code ec;
        fs::create_directories(dir, ec);
        // A crash leaves its copy behind. A recent one may belong to another running Perlin.
        const auto yesterday = fs::file_time_type::clock::now() - std::chrono::days(1);
        for (const auto& old : fs::directory_iterator(dir, ec))
            if (old.path().filename().string().starts_with(prefix) && old.last_write_time(ec) < yesterday)
                fs::remove(old.path(), ec);

        const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
        const fs::path path = dir / (std::string(prefix) + std::to_string(stamp) + ".bin");
        const auto discard = [path](BlobCache* blobs) {
            delete blobs;
            std::error_code ignored;
            fs::remove(path, ignored);
        };
        if (replayCtl.GetReader()->ExtractFile(kBlobFile, path.string()))
            replayBlobs = {new BlobCache(path.string(), BlobCache::WhenFull::Grow), discard};
        else
            fs::remove(path, ec);
    }

    // Closes the file by letting go of every reference to it.
    void Studio::FinishRecordingBlobs() {
        if (session)
            session->StopRecordingBlobs();
        if (blobCopy.valid())
            blobCopy.wait();
        blobCopy = {};
    }

    // The login packet needs them, and the renderer may still be starting.
    bool Studio::PrepareJavaBiomes() {
        if (replayCtl.Meta().protocol != static_cast<int>(java::Version::Release1201))
            return true;
        if (!javaBiomesNamed)
            javaBiomesNamed = !levelRenderer || NameJavaBiomes(java::Of(*session), levelRenderer.get());
        return javaBiomesNamed;
    }

    void Studio::MountPacks() {
        const auto stored = replayCtl.StoredPacks();
        replayJavaPack.clear();
        const bool had = !serverPacks.Directories().empty();
        if (stored.empty() && !had)
            return;
        serverPacks.Clear();
        serverPacks.SetRoot(paths::DataDir() + "/server_packs_extracted");
        namespace fs = std::filesystem;
        const fs::path dir = fs::path(paths::DataDir()) / "server_packs" / "replay";
        std::error_code ec;
        fs::create_directories(dir, ec);
        size_t mounted = 0;
        for (const auto& sp : stored) {
            const std::string bytes = replayCtl.ReadArchiveFile(sp.file);
            if (bytes.empty())
                continue;
            const fs::path out = dir / replay::SafeFileName(fs::path(sp.file).filename().string());
            if (!fs::exists(out, ec) || fs::file_size(out, ec) != bytes.size()) {
                std::ofstream f(out, std::ios::binary | std::ios::trunc);
                f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                if (!f)
                    continue;
            }
            if (replayCtl.Meta().Java())
                replayJavaPack = out.string();
            else if (serverPacks.Mount(out.string(), sp.uuid, sp.key))
                mounted++;
        }
        Log("replay", "mounted {} of {} stored resource packs", mounted, stored.size());
        if (levelRenderer)
            levelRenderer->ReloadResources();
        entityRenderer.ClearCaches();
        uiAssets.ClearItemCache();
        i18n::Lang::Get().Invalidate();
        sounds.Reload();
        if (hud)
            hud->Reload();
    }

    void Studio::StartPlayback(const std::string& path) {
        std::string error;
        if (!replayCtl.Open(path, error)) {
            host.ReportOpenFailure("Could not open the replay: " + error);
            return;
        }
        FinishRecording("a replay was opened");
        chat.Clear();
        replayCtl.DetachSession();
        Log("replay", "opening {} ({} chunks, {}s)", path, replayCtl.Meta().chunks.size(),
            replayCtl.DurationMs() / 1000);
        connectGeneration++;
        particleLevel = nullptr;
        sessionReady = false;
        if (session) {
            if (!session->Connection().transferring)
                session->Disconnect();
            retiredSessions.push_back(std::move(session));
        }
        replayUi = ReplayUi{};
        ReleaseCameraInput();
        MountPacks();
        OpenReplayBlobs();
        entityRenderer.ResetReplayViews();
        SimClock::EnterVirtual();
        replayTickClock.Reset(0);
        replayActorDelta = 0.0f;
        replayWorldFromMs = 0;
        MakeSession();
        host.DeactivateTitle();
        host.ResetLoading();
        replayCtl.cameraMode = replay::CameraMode::Free;
        exportUi.open = false;
        keyframeDefaults = KeyframeDefaults{};
        editorUi = EditorUi{};
        LoadTimeline();
        editorUi.inspectorTab = timeline.camera.empty() && timeline.media.empty() ? ui::ReplayInspector::Help
                                                                                  : ui::ReplayInspector::Keys;
        editorUi.open = true;
        editorUi.openedAt = Clock::now();
        replayUi.menuOpen = false;
        replayCtl.Seek(0);
        replayCtl.SetPaused(true);
    }

    void Studio::ExitPlayback(ui::Hud& hud) {
        input.SetFreeCursor(false);
        input.SetTextMode(false);
        if (input.Captured())
            host.SetCursorCaptured(false);
        SaveTimeline();
        timeline = replay::Timeline{};
        exportUi.open = false;
        keyframeDefaults = KeyframeDefaults{};
        if (replayUi.dirty) {
            std::string error;
            if (!replayCtl.SaveMarkers(error))
                Log("replay", "could not save changes: {}", error);
            replayUi.dirty = false;
        }
        replayCtl.Close();
        replayBlobs.reset();
        SimClock::ExitVirtual();
        replayUi = ReplayUi{};
        editorUi = EditorUi{};
        host.ClosePause();
        host.ReturnToReplayList(hud);
    }

    void Studio::TogglePlayback() {
        // Keep unsigned subtraction so zero-duration replays only restart at AtEnd().
        constexpr uint32_t restartWindowMs = 1;
        if (replayCtl.AtEnd() || replayCtl.TimeMs() >= replayCtl.DurationMs() - restartWindowMs) {
            replayCtl.Seek(0);
            replayCtl.SetPaused(false);
        } else {
            replayCtl.SetPaused(!replayCtl.Paused());
        }
    }

    CameraMode Studio::NextCameraMode(CameraMode mode) {
        constexpr int modeCount = static_cast<int>(CameraMode::Keyframes) + 1;
        return static_cast<CameraMode>((static_cast<int>(mode) + 1) % modeCount);
    }

    void Studio::ReleaseCameraInput() {
        replayUi.grab = false;
        replayUi.cameraInput.Cancel();
        replayUi.cameraActive = false;
        replayUi.flyVel = glm::vec3(0.0f);
        host.SetCursorCaptured(false);
    }

    void Studio::PrepareCameraInput(bool focused) {
        auto& u = replayUi;
        u.focused = focused;
        const bool panel = MenuOpen();
        const bool blocked = panel || host.PauseOpen() || exportJob.active || !focused ||
                             !host.LoadingDone() || editorUi.drag != ui::ReplayDrag::Idle ||
                             editorUi.sideDrag.active || editorUi.panning || input.TextMode();
        if (!host.PauseOpen() && host.LoadingDone())
            input.SetTextMode(panel);
        input.SetFreeCursor(true);
        if (blocked || input.IsMouseDown(Mouse::Left))
            u.grab = false;
        // Calculate the viewport from the current dimensions, not the last drawn frame.
        bool inView = !editorUi.open && !u.menuOpen;
        if (editorUi.open) {
            int w = 0, h = 0;
            host.FramebufferSize(w, h);
            if (w > 0 && h > 0) {
                if (editorUi.cleanPreview)
                    inView = true;
                else {
                    const int scale = ui::ReplayEditorScale(w, h);
                    const auto lay =
                        ui::ComputeEditorLayout(w / scale, h / scale, editorUi.layout, EditorTracks());
                    const float x = input.MouseX() / scale, y = input.MouseY() / scale;
                    inView = x >= lay.previewX && x < lay.previewX + lay.previewW && y >= lay.previewY &&
                             y < lay.previewY + lay.previewH;
                }
            }
        }
        const bool wasCaptured = input.Captured();
        const bool wasRequested = u.cameraInput.requested;
        const auto decision =
            u.cameraInput.Update(input.IsMouseDown(Mouse::Right), input.IsMouseDown(Mouse::Left), inView,
                                 blocked, u.grab, wasCaptured);
        if (decision.capture != wasRequested || decision.capture != wasCaptured)
            host.SetCursorCaptured(decision.capture);
        if ((wasRequested && !decision.capture) || (blocked && editorUi.drag == ui::ReplayDrag::Idle))
            editorUi.leftDown =
                input.IsMouseDown(Mouse::Left); // Consume presses originating in another surface.
        u.cameraActive = decision.look;
        if (decision.capture && replayCtl.cameraMode != CameraMode::Free)
            replayCtl.cameraMode = CameraMode::Free;
        if (decision.look && u.camInit && replayCtl.cameraMode == CameraMode::Free) {
            const auto look = inputManager.Look();
            camera.Rotate(look.yaw, look.pitch);
        }
        if (!decision.look)
            u.flyVel = glm::vec3(0.0f);
    }

    void Studio::Pump(float dt) {
        replayActorDelta = 0.0f;
        replayActorTicks = 0;
        if (!replayCtl.Playing() || !session || !session->Observers().replayMode)
            return;
        if (replayCtl.NeedsRestart()) {
            replayCtl.ClearRestart();
            const int64_t epoch = static_cast<int64_t>(replayCtl.SeekTargetMs()) / 1000;
            bool keepWorld = host.LoadingDone() && session->NetLevel().CanRewindTo(epoch) &&
                             session->ReplayRewindWorld(epoch);
            std::unique_ptr<GameSession> previousSession = std::move(session);
            particleLevel = nullptr;
            MakeSession();
            if (keepWorld) {
                session->AdoptWorld(*previousSession);
                if (levelRenderer)
                    levelRenderer->RebindLevel(&session->NetLevel());
                replayWorldFromMs = static_cast<double>(epoch) * 1000.0;
            } else {
                replayWorldFromMs = 0;
                host.ResetLoading();
            }
            if (!previousSession->Connection().transferring)
                previousSession->Disconnect();
            retiredSessions.push_back(std::move(previousSession));
            replayTickClock.Reset(replayCtl.TimeMs());
            // New session actors must not inherit timestamps or visual state from
            // the abandoned future, even when chunk meshes can be retained.
            entityRenderer.ResetReplayViews();
            SimClock::EnterVirtual();
        }
        if (replayCtl.Meta().Java() && !PrepareJavaBiomes())
            return;
        GameSession* s = session.get();
        const double before = replayCtl.TimeMs();
        double dtMs = host.LoadingDone() ? static_cast<double>(dt) * 1000.0 : 0.0;
        if (exportJob.active)
            dtMs = host.LoadingDone() && !replayCtl.SeekPending()
                       ? std::max(0.0, exportJob.targetMs - replayCtl.TimeMs())
                       : 0.0;
        else if (!timeline.speed.empty())
            replayCtl.SetSpeed(replayUi.baseSpeed * timeline.SpeedAt(replayCtl.TimeMs()));
        const double worldFrom = replayWorldFromMs;
        const bool java = replayCtl.Meta().Java();
        const auto version = static_cast<java::Version>(replayCtl.Meta().protocol);
        replayCtl.SetClientSink([s, java](const replay::Record& r) {
            if (java || bedrock::IsReplayClientPacket(r.id))
                s->InjectClientPacket(r.id, r.body);
        });
        replaySeeking = replayCtl.CatchingUp();
        replayCtl.Advance(
            dtMs,
            [s, worldFrom, java, version](const replay::Record& r) {
                const bool retained = static_cast<double>(r.timeMs) < worldFrom;
                s->Observers().worldRetained = retained;
                if (java ? IsJavaWorldPacket(version, r.id) : bedrock::IsReplayWorldPacket(r.id)) {
                    if (retained)
                        return;
                    s->ReplayEpoch(
                        std::max<int64_t>(r.timeMs / 1000, static_cast<int64_t>(worldFrom / 1000.0)));
                }
                s->InjectIncoming(r.id, r.body);
            },
            exportJob.active ? 0.0 : (replayCtl.CatchingUp() ? 20.0 : 6.0),
            [this, s](double atMs) {
                replayTickClock.AdvanceTo(
                    atMs,
                    [](double ms) {
                        SimClock::Advance(ms);
                    },
                    [this, s] {
                        replayActorTicks++;
                        s->Entities().TickInterpolation();
                        s->TickLids();
                    });
            });
        replayActorDelta = static_cast<float>(std::clamp((replayCtl.TimeMs() - before) / 1000.0, 0.0, 0.25));

        const replay::Pose rec = replayCtl.InterpolatedPose();
        const bool follow = replayCtl.cameraMode == replay::CameraMode::Follow;
        if ((!replayUi.camInit || follow) && rec.known && !replayCtl.SeekPending()) {
            camera.x = rec.x;
            camera.y = rec.y;
            camera.z = rec.z;
            camera.yaw = rec.yaw + 90.0f;
            camera.pitch = std::clamp(-rec.pitch, -89.0f, 89.0f);
            replayUi.camInit = true;
        } else if ((!replayUi.camInit || follow) && !rec.known && !replayCtl.SeekPending()) {
            const auto pose = s->Movement().Pose();
            if (pose.known) {
                camera.x = pose.x;
                camera.y = pose.y + kPlayerEyeHeight;
                camera.z = pose.z;
                camera.yaw = pose.yaw + 90.0f;
                camera.pitch = std::clamp(-pose.pitch, -89.0f, 89.0f);
                replayUi.camInit = true;
            }
        }
        replayUi.roll = 0.0f;
        replayUi.fovOverride = -1.0f;
        if (replayCtl.cameraMode == replay::CameraMode::Keyframes) {
            replay::CamPose kp;
            if (timeline.EvaluateCamera(replayCtl.TimeMs(), kp)) {
                camera.x = static_cast<float>(kp.x);
                camera.y = static_cast<float>(kp.y);
                camera.z = static_cast<float>(kp.z);
                camera.yaw = kp.yaw;
                camera.pitch = std::clamp(kp.pitch, -89.9f, 89.9f);
                replayUi.roll = kp.roll;
                replayUi.fovOverride = kp.fov;
                replayUi.camInit = true;
            }
        }
        const bool flyEnabled =
            replayCtl.cameraMode == replay::CameraMode::Free ||
            (replayCtl.cameraMode == replay::CameraMode::Keyframes && timeline.camera.empty());
        const bool cameraInput = replayUi.cameraActive;
        if (flyEnabled && cameraInput && replayUi.camInit && !host.PauseOpen() && !exportJob.active) {
            const float wheel = inputManager.Scroll();
            if (wheel != 0.0f)
                replayUi.flySpeed =
                    std::clamp(replayUi.flySpeed * std::pow(1.15, static_cast<double>(wheel)), 1.0, 200.0);
            const glm::vec3 dir = camera.Direction();
            const glm::vec3 right = glm::normalize(glm::cross(dir, glm::vec3(0, 1, 0)));
            glm::vec3 move(0.0f);
            if (inputManager.IsDown(Action::Forward))
                move += dir;
            if (inputManager.IsDown(Action::Back))
                move -= dir;
            if (inputManager.IsDown(Action::Right))
                move += right;
            if (inputManager.IsDown(Action::Left))
                move -= right;
            if (inputManager.IsDown(Action::Jump))
                move.y += 1.0f;
            if (inputManager.IsDown(Action::Sneak))
                move.y -= 1.0f;
            glm::vec3 wanted(0.0f);
            if (glm::length(move) > 0.001f)
                wanted =
                    glm::normalize(move) *
                    static_cast<float>(replayUi.flySpeed * (inputManager.IsDown(Action::Sprint) ? 3.0 : 1.0));
            const float k = 1.0f - std::exp(-12.0f * dt);
            replayUi.flyVel += (wanted - replayUi.flyVel) * k;
            camera.x += replayUi.flyVel.x * dt;
            camera.y += replayUi.flyVel.y * dt;
            camera.z += replayUi.flyVel.z * dt;
            if (!input.TextMode()) {
                const float turn = 110.0f * dt;
                if (input.IsKeyDown(Key::Left))
                    camera.yaw -= turn;
                if (input.IsKeyDown(Key::Right))
                    camera.yaw += turn;
                if (input.IsKeyDown(Key::Up))
                    camera.pitch = std::clamp(camera.pitch + turn, -89.0f, 89.0f);
                if (input.IsKeyDown(Key::Down))
                    camera.pitch = std::clamp(camera.pitch - turn, -89.0f, 89.0f);
            }
        } else {
            replayUi.flyVel = glm::vec3(0.0f);
        }
        if (replayUi.camInit)
            player.ReplayPlace(camera.x, camera.y - kPlayerEyeHeight, camera.z);
    }

    bool Studio::UpdateScreen(ui::Hud& hud, GameSession* live, int fbW, int fbH) {
        const auto now = Clock::now();
        if (host.PauseOpen()) {
            ReleaseCameraInput();
            host.UpdatePause(hud, live, fbW, fbH);
            if (host.PauseOpen())
                return true;
            hud.Overlay().ClearOverlay();
            replayUi.signature.clear();
            replayUi.openedAt = now;
            replayUi.leftDown = true;
            editorUi.leftDown = true;
            editorUi.openedAt = now;
            editorUi.signature.clear();
            input.SetTextMode(false);
            // The same Escape or mouse click must not also activate the editor.
            return true;
        }
        if (exportUi.open)
            return UpdateExportMenu(hud, fbW, fbH);
        if (editorUi.open)
            return UpdateEditor(hud, fbW, fbH);
        const auto [scale, guiW, guiH] = ui::OverlayViewport(hud, fbW, fbH);
        const ui::ReplayBarLayout layout = ui::ComputeReplayBarLayout(guiW, guiH);

        bool escape = false;
        if (inputManager.Pressed(Action::Pause)) {
            if (replayUi.grab)
                replayUi.grab = false;
            else
                escape = true;
        }
        const auto keyEdge = [&](int code) {
            const bool down = input.IsKeyDown(code);
            const bool edge = down && !replayUi.keyPrev[code & 255];
            replayUi.keyPrev[code & 255] = down;
            return edge;
        };
        const bool kSpace = keyEdge(Key::Space), kLeft = keyEdge('J'), kRight = keyEdge('L'),
                   kM = keyEdge('M'), kC = keyEdge('C'), kK = keyEdge('K'), kI = keyEdge('I'),
                   kO = keyEdge('O'), kTab = keyEdge(Key::Tab), kComma = keyEdge(Key::Comma),
                   kPeriod = keyEdge(Key::Period);
        const auto openMenu = [&](bool open) {
            replayUi.menuOpen = open;
            replayUi.openedAt = now;
            replayUi.signature.clear();
            replayUi.leftDown = true;
            if (!open)
                hud.Overlay().ClearOverlay();
        };
        if (escape)
            openMenu(!replayUi.menuOpen);
        if (kTab) {
            replayUi.grab = !replayUi.grab;
            SetStatus(replayUi.grab ? "Mouse captured - Tab or Esc to release" : "Mouse released");
        }
        const auto togglePlay = [&] {
            TogglePlayback();
            replayUi.signature.clear();
        };
        const auto setSpeed = [&](int idx) {
            replayUi.speedIdx = std::clamp(idx, 0, kSpeedStepCount - 1);
            replayCtl.SetSpeed(replayUi.baseSpeed = kSpeedSteps[replayUi.speedIdx]);
            char speedText[32];
            std::snprintf(speedText, sizeof speedText, "Speed %gx", kSpeedSteps[replayUi.speedIdx]);
            SetStatus(speedText);
        };
        if (kSpace)
            togglePlay();
        if (kLeft)
            replayCtl.Seek(replayCtl.TimeMs() - (input.IsKeyDown(Key::Shift) ? kFineJumpMs : kJumpMs));
        if (kRight)
            replayCtl.Seek(replayCtl.TimeMs() + (input.IsKeyDown(Key::Shift) ? kFineJumpMs : kJumpMs));
        if (kComma)
            setSpeed(replayUi.speedIdx - 1);
        if (kPeriod)
            setSpeed(replayUi.speedIdx + 1);
        const auto cycleCamera = [&] {
            replayCtl.cameraMode = NextCameraMode(replayCtl.cameraMode);
            replayUi.signature.clear();
            static const char* const names[] = {"Camera: free", "Camera: recorded player",
                                                "Camera: keyframe path"};
            SetStatus(names[static_cast<int>(replayCtl.cameraMode)]);
        };
        if (kC)
            cycleCamera();
        if (kK) {
            if (input.IsKeyDown(Key::Shift)) {
                if (timeline.RemoveNear(kCameraTrack, replayCtl.TimeMs(), kRemoveKeyToleranceMs)) {
                    timelineDirty = true;
                    SetStatus("Camera keyframe removed");
                }
            } else {
                const CamKey ck = CurrentCameraKey();
                timeline.SetCamera(ck);
                timelineDirty = true;
                if (timeline.camera.size() >= 2 && replayCtl.cameraMode != replay::CameraMode::Keyframes)
                    replayCtl.cameraMode = replay::CameraMode::Keyframes;
                SetStatus("Camera keyframe " + std::to_string(timeline.camera.size()) + " set at " +
                          ui::FormatReplayTime(ck.tMs));
            }
        }
        if (kI) {
            replayUi.inMs = replayCtl.TimeMs();
            SetStatus("In point set");
        }
        if (kO) {
            replayUi.outMs = replayCtl.TimeMs();
            SetStatus("Out point set");
        }
        const auto addMarker = [&] {
            replayCtl.AddPlaybackMarker("Marker " + std::to_string(replayCtl.Markers().size() + 1),
                                        static_cast<uint32_t>(replayCtl.TimeMs()));
            replayUi.dirty = true;
            SetStatus("Marker added at " + ui::FormatReplayTime(replayCtl.TimeMs()));
        };
        if (kM)
            addMarker();

        if (!replayUi.status.empty() && now > replayUi.statusUntil) {
            replayUi.status.clear();
            replayUi.signature.clear();
        }
        ui::ReplayBarModel model;
        model.open = replayUi.menuOpen;
        model.paused = replayCtl.Paused();
        model.ended = replayCtl.AtEnd();
        model.catching = replayCtl.CatchingUp();
        model.hideHud = replayUi.hideHud;
        model.hudShown = !options.showHud;
        model.cameraMode = static_cast<int>(replayCtl.cameraMode);
        model.timeMs = replayCtl.TimeMs();
        model.durationMs = replayCtl.DurationMs();
        model.scrubMs = replayUi.scrubbing ? replayUi.scrubMs : -1.0;
        model.speed = replayCtl.Speed();
        model.inMs = replayUi.inMs;
        model.outMs = replayUi.outMs;
        model.title = replayCtl.Meta().name;
        model.status = replayUi.status;
        for (const replay::CamKey& ck : timeline.camera)
            model.keys.push_back({ck.tMs, kCameraTrack});
        for (const replay::ValueKey& vk : timeline.speed)
            model.keys.push_back({vk.tMs, kSpeedTrack});
        for (const replay::ValueKey& vk : timeline.timeOfDay)
            model.keys.push_back({vk.tMs, kTimeOfDayTrack});
        for (const replay::Marker& m : replayCtl.Markers())
            model.markers.push_back({static_cast<double>(m.timeMs), m.color, m.name});
        std::string signature =
            std::to_string(guiW) + "x" + std::to_string(guiH) + (model.open ? "O" : "c") +
            (model.paused ? "P" : "p") + (model.ended ? "E" : "e") + (model.catching ? "S" : "s") +
            (model.hideHud ? "H" : "h") + (model.hudShown ? "U" : "u") + std::to_string(model.cameraMode) +
            "|" + std::to_string(static_cast<long long>(model.timeMs / (model.open ? 100.0 : 1000.0))) + "|" +
            std::to_string(static_cast<long long>(model.scrubMs)) + "|" + std::to_string(model.speed) + "|" +
            std::to_string(model.inMs) + "|" + std::to_string(model.outMs) + "|" + model.status + "|" +
            std::to_string(model.markers.size()) + "k" + std::to_string(model.keys.size());
        if (signature != replayUi.signature || !hud.Overlay().HasOverlay()) {
            replayUi.signature = signature;
            std::string error;
            if (!hud.Overlay().SetOverlay(ui::BuildReplayBar(model, guiW, guiH), error))
                Log("ui", "replay bar: {}", error);
        }
        const float mx = input.MouseX() / static_cast<float>(scale),
                    my = input.MouseY() / static_cast<float>(scale);
        hud.Overlay().MouseMove(mx, my);
        hud.UpdateOverlay(fbW, fbH, options.guiScale);
        if (!replayUi.menuOpen) {
            replayUi.leftDown = false;
            return true;
        }

        const bool down = input.IsMouseDown(Mouse::Left);
        const std::string hover = hud.Overlay().OverlayHover();
        if (down && !replayUi.leftDown && hover == ui::kRbTrack) {
            replayUi.scrubbing = true;
        }
        if (replayUi.scrubbing) {
            const double frac = std::clamp(
                (static_cast<double>(mx) - layout.trackX) / std::max(1.0f, layout.trackW), 0.0, 1.0);
            replayUi.scrubMs = frac * replayCtl.DurationMs();
            if (!down) {
                replayUi.scrubbing = false;
                replayCtl.Seek(replayUi.scrubMs);
                replayUi.lastScrubSeekMs = -1e9;
                replayUi.signature.clear();
            } else {
                if (std::fabs(replayUi.scrubMs - replayUi.lastScrubSeekMs) > kSeekDragMinMs &&
                    now - replayUi.lastScrubAt > kSeekDragMinInterval) {
                    replayCtl.Seek(replayUi.scrubMs);
                    replayUi.lastScrubSeekMs = replayUi.scrubMs;
                    replayUi.lastScrubAt = now;
                }
                if (static_cast<long long>(replayUi.scrubMs) / 100 !=
                    static_cast<long long>(model.scrubMs) / 100)
                    replayUi.signature.clear();
            }
        } else if (!down && replayUi.leftDown && now - replayUi.openedAt > kClickGrace) {
            if (hover == ui::kRbPlay) {
                togglePlay();
            } else if (hover == ui::kRbBack) {
                replayCtl.Seek(replayCtl.TimeMs() - kJumpMs);
            } else if (hover == ui::kRbFwd) {
                replayCtl.Seek(replayCtl.TimeMs() + kJumpMs);
            } else if (hover == ui::kRbSlower) {
                setSpeed(replayUi.speedIdx - 1);
            } else if (hover == ui::kRbFaster) {
                setSpeed(replayUi.speedIdx + 1);
            } else if (hover == ui::kRbSpeed) {
                setSpeed(kNormalSpeedIndex);
            } else if (hover == ui::kRbCamera) {
                cycleCamera();
            } else if (hover == ui::kRbMarker) {
                addMarker();
            } else if (hover == ui::kRbHud) {
                replayUi.hideHud = !replayUi.hideHud;
                replayUi.signature.clear();
            } else if (hover == ui::kRbOptions) {
                host.OpenPauseOptions(now);
                hud.Overlay().ClearOverlay();
            } else if (hover == ui::kRbExit) {
                ExitPlayback(hud);
                return true;
            } else if (hover == ui::kRbExport) {
                ExportOpenMenu();
                return true;
            } else if (hover == ui::kRbKeyframes) {
                editorUi.open = true;
                editorUi.openedAt = now;
                editorUi.leftDown = true;
                editorUi.signature.clear();
                hud.Overlay().ClearOverlay();
                return true;
            }
        }
        replayUi.leftDown = down;
        return true;
    }

    void Studio::ToggleRecording(bool start) {
        if (start) {
            if (!session || session->Observers().replayMode || !session->Connection().InGame() ||
                session->Connection().transferring || replayCtl.Recording()) {
                recordingError = "A live in-game session is required, and must not already be recording";
                return;
            }
            recordingError.clear();
            lastRecordingPath.clear();
            replay::ReplayController::LiveInfo info;
            info.server = session->Connection().serverAddress;
            info.gameVersion = session->Connection().gameVersion;
            info.playerName = session->Connection().playerName;
            info.protocol = session->Connection().Protocol();
            info.java = session->gameEdition() == SessionEdition::Java;
            if (info.java)
                info.playerUuid = session->Connection().playerUuid;
            info.runtimeId = session->Movement().RuntimeId();
            const auto pose = session->Movement().Pose();
            info.pose = {pose.x, pose.y, pose.z, pose.yaw, pose.pitch, pose.known};
            for (const auto& pf : session->ServerPackFiles())
                info.packs.push_back({pf.path, pf.fileName, pf.uuid, pf.key});
            std::string error;
            if (replayCtl.StartRecording(info, kVersion, error)) {
                if (!info.java)
                    blobCopy = bedrock::Of(*session).StartRecordingBlobs(std::make_shared<BlobCache>(
                        ReplayController::RecordingBlobPath(), BlobCache::WhenFull::Grow));
                chat.AddMessage("\xC2\xA7"
                                "aReplay recording started",
                                hudTicks);
                Log("replay", "recording started");
            } else {
                recordingError = error.empty() ? "Could not start recording" : error;
                chat.AddMessage("\xC2\xA7"
                                "cCould not start the replay: " +
                                    error,
                                hudTicks);
                Log("replay", "start failed: {}", error);
            }
        } else {
            FinishRecording("you stopped it");
        }
    }

    void Studio::FinishRecording(const char* why) {
        if (!replayCtl.Recording())
            return;
        const uint32_t ms = replayCtl.RecordingMs();
        if (session && session->gameEdition() == SessionEdition::Java) {
            if (const std::string pack = java::Of(*session).javaScreens.PackPath(); !pack.empty())
                replayCtl.AddRecordingPack({pack, std::filesystem::path(pack).filename().string(), {}, {}});
        }
        FinishRecordingBlobs();
        std::string path, error;
        if (replayCtl.StopRecording(path, error)) {
            lastRecordingPath = path;
            recordingError.clear();
            Log("replay", "saved {} ({}s) because {}", path, ms / 1000, why);
            chat.AddMessage("\xC2\xA7"
                            "aReplay saved: " +
                                std::filesystem::path(path).filename().string() + " (" +
                                std::to_string(ms / 1000) + "s)",
                            hudTicks);
        } else {
            recordingError = error.empty() ? "Could not save recording" : error;
            Log("replay", "save failed: {}", error);
            chat.AddMessage("\xC2\xA7"
                            "cReplay could not be saved: " +
                                error,
                            hudTicks);
        }
    }
}
