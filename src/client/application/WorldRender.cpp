#include "client/application/ClientApplication.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/screen/screens/ScreenSupport.hpp"
#include "client/systems/bindings/TouchState.hpp"
#include "client/systems/config/UiExperiments.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/input/TouchControls.hpp"
#include "client/systems/model/PauseNavigation.hpp"
#include "client/systems/player/InteractionRules.hpp"
#include "client/systems/renderer/CustomSky.hpp"
#include "client/systems/renderer/FrameContext.hpp"
#include "client/systems/renderer/FrameLoop.hpp"
#include "client/systems/resources/AssetJobs.hpp"
#include "client/systems/sprites/ItemData.hpp"
#include "client/systems/text/McFont.hpp"
#include "client/ui/GuiViewport.hpp"
#include "client/ui/ServerLayer.hpp"
#include "util/Clock.hpp"
#include "util/Env.hpp"
#include "util/FileIo.hpp"
#include "util/Log.hpp"
#include "util/Platform.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>
#include <unordered_set>

namespace perlin {
    void ClientApplication::updateHudAndScreens(FrameContext& f) {
        auto& live = f.live;
        if (f.bedrockSleepTime) {
            const float opacity = entity::bedrock::SleepingFade(*f.bedrockSleepTime);
            const auto alpha = static_cast<uint32_t>(std::lround(255.0f * opacity));
            if (alpha != 0) {
                const auto color = (alpha << 24) | 0x201010u;
                int fbW = 0, fbH = 0;
                renderer->FramebufferSize(fbW, fbH);
                const float w = static_cast<float>(fbW), h = static_cast<float>(fbH);
                const UiVertex vertices[] = {{0, 0, 0, color, 0, 0},
                                             {w, 0, 0, color, 0, 0},
                                             {w, h, 0, color, 0, 0},
                                             {0, h, 0, color, 0, 0}};
                UiDraw draw;
                draw.mesh = renderer->UiCreateFrameQuadMesh(vertices, 4);
                draw.premultiplied = false;
                draw.blend = 1;
                renderer->UiSubmit(UiLayer::Gui, draw);
            }
        }
        notifications.dismiss = {};
        hudScreen.EnsureUi(f);
        if (hud) {
            int fbW = 0, fbH = 0;
            renderer->FramebufferSize(fbW, fbH);
            frame::ProfileScope hudScope(frame::Profiler::Hud);
            const bool pointerUi = !input.Captured() || input.TextMode() || input.FreeCursor() || !live ||
                                   screens.AnyCoveringOpen();
            hud->Overlay().SetPrimaryDown(pointerUi && input.MenuPrimaryDown());
            if (ui::UiExperiments()) {
                const auto& prefs = options.hudPreferences;
                uiFont.PreferUnicode(options.forceUnicode);
                hudState.fpsCounter =
                    prefs.showFps && live && !debugOverlay.state.on ? debugOverlay.state.fps : 0;
                hudState.hudOpacity = prefs.opacity;
                hudState.hudTextBackground = prefs.textBackground ? prefs.backgroundOpacity : 0;
                hudState.hudContrast = prefs.highContrast;
            }
            hud->Update(hudState, fbW, fbH, replayStudio.GuiScaleOption(fbW, fbH));
            if (pause.optionsUi.touchEditing) {
                if (!pause.optionsUi.touchEditHidden) {
                    pause.optionsUi.touchEditHidden = true;
                    hud->Overlay().ClearOverlay();
                }
            } else {
                pause.optionsUi.touchEditHidden = false;
                bool replaced = false;
                updateServerLayer(*hud, live, fbW, fbH);
                screen::Frame frame{*hud, live, fbW, fbH};
                const auto canReplace = [this](screen::Id id) {
                    return id != screen::Id::Emotes &&
                           modHost.hasScreenReplacement(static_cast<abi::ScreenRoute>(id));
                };
                screens.Update(frame, canReplace, [&](screen::Id id) {
                    if (!modHost.ReplaceScreen(static_cast<abi::ScreenRoute>(id),
                                               static_cast<int>(hud->GuiWidth()),
                                               static_cast<int>(hud->GuiHeight())))
                        return false;
                    if (hud->Overlay().HasOverlay())
                        hud->Overlay().ClearOverlay();
                    replaced = true;
                    return true;
                });
                if (emoteScreen.IsOpen() && !screens.TookFrame(screen::Id::Emotes))
                    screens.Close(emoteScreen);
                modHost.UpdateModLayer(*hud, replaced);
            }
            const bool titleUp =
                !pause.optionsUi.touchEditing && !asset.IsOpen() && screens.TookFrame(screen::Id::Title);
            {
                {
                    bool keyboard = chat.IsOpen() || emoteScreen.WantsKeyboard() ||
                                    (form.IsOpen() && form.WantsBookKeyboard());
                    if (titleUp) {
                        using Page = ui::TitlePage;
                        const bool server = title.page == Page::Edit || title.page == Page::Direct;
                        const bool serverText =
                            !perlin::platform::kMobile || (!title.protocolOpen && title.focus != 2);
                        keyboard = keyboard || (server && serverText) || title.page == Page::AddRealm ||
                                   title.page == Page::AccountName || title.page == Page::ReplayRename;
#ifdef PERLIN_MOBILE
                        const bool creating = title.page == Page::CreateWorld &&
                                              (title.createTab == ui::world_creation::kGameTab ||
                                               title.createTab == ui::world_creation::kWorldTab) &&
                                              title.createFocus == title.createTab;
                        keyboard = keyboard || creating ||
                                   (title.page == Page::Worlds && title.worldSearchFocus) ||
                                   title.page == Page::EditWorld || title.page == Page::SuperflatWorld;
#endif
                    }
                    if (form.IsOpen() && form.model.focus >= 0 &&
                        static_cast<size_t>(form.model.focus) < form.model.elements.size())
                        keyboard =
                            keyboard || form.model.elements[static_cast<size_t>(form.model.focus)].kind ==
                                            ui::FormElement::Kind::Input;
#ifdef PERLIN_MOBILE
                    if (inventory.IsOpen() && inventory.wantsKeyboard)
                        keyboard = true;
                    if (pause.IsOpen() && pause.optionsUi.bindCapture < 0 &&
                        (pause.optionsUi.typingRow >= 0 ||
                         (pause.view == pause_view::kOptions && pause.optionsUi.page == options_page::kMain &&
                          pause.panel.focused)))
                        keyboard = true;
#else
                    if (inventory.IsOpen() && inventory.creative.tab == ui::kCreativeSearchTab)
                        keyboard = true;
#endif
                    this->input.SetKeyboard(keyboard);
                }
                const bool pressed = this->input.IsMouseDown(0);
                std::string clickName;
                float clickVolume = 1.0f, clickPitch = 1.0f;
                if (pressed && !uiClickWasDown && !chat.IsOpen() &&
                    hud->Overlay().OverlayHoverClickSound(clickName, clickVolume, clickPitch))
                    sounds.PlayNamed(clickName, {camera.x, camera.y, camera.z}, clickVolume, clickPitch,
                                     false);
                uiClickWasDown = pressed;
            }
            hudScreen.Present(f, fbW, fbH);
            if (ui::UiExperiments()) {
                ui::NoticeScope scope{};
                if (!notifications.Empty()) {
                    using screen::Id;
                    scope.screenId = screens.notificationTarget();
                    if (scope.screenId == Id::Title) {
                        scope.page = static_cast<int>(title.page);
                        if (title.page == ui::TitlePage::Servers)
                            scope.detail = static_cast<uint32_t>(title.tab);
                    } else if (scope.screenId == Id::Pause) {
                        scope.page = pause.view;
                        if (pause.view == pause_view::kOptions)
                            scope.detail = pause.optionsUi.page == options_page::kMain
                                               ? 100u + static_cast<uint32_t>(pause.panel.page)
                                               : pause.optionsUi.page;
                    } else if (scope.screenId == Id::Form)
                        scope.detail = form.model.id;
                    scope.inWorld = live && !scope.Hud() && !titleScreen.active;
                }
                const bool visible =
                    !pause.optionsUi.touchEditing && !replayStudio.Exporting() &&
                    (!scope.Hud() || (live && options.showHud && hudState.visible && !worldCovered()));
                auto card = notifications.Tick(ui::Notifications::Clock::now(), scope, visible,
                                               options.hudPreferences.notificationSeconds * 1000);
                if (options.hudPreferences.reduceMotion)
                    card.offset = 0;
                notifications.dismiss = hud->Overlay().RenderNotification(
                    card, !scope.Hud(), pointerUi ? input.MouseX() : -1.f, pointerUi ? input.MouseY() : -1.f,
                    titleUp && title.page == ui::TitlePage::Main);
            }
            if (emoteScreen.IsOpen() && dollSelf)
                emoteScreen.DrawPreview(entityRenderer, *dollSelf,
                                        std::chrono::duration<double>(f.frameStart - loop->startedAt).count(),
                                        f.dt);
        }
        if (!replayCtl.Playing() && !replayStudio.EditorVisible() && !replayStudio.Exporting()) {
            const bool gameplay = live && !worldCovered() && !screens.AnyCoveringOpen() && !chat.IsOpen() &&
                                  !screens.IsOpen(screen::Id::Bed) && !input.TextMode() &&
                                  !input.FreeCursor();
            if (!gameplay)
                input.TakeFocusPause();
            captureCursor(gameplay);
        }
    }

    void ClientApplication::updateTouch(FrameContext& f) {
        auto& width = f.width;
        auto& height = f.height;
        auto& live = f.live;
        auto& preview = loop->preview;
        TouchState touchState{.bindings = options.keys};
        touchState.flying = player.Flying();
        touchState.inWater = player.InWater() && !player.State().onGround;
        touchState.riding = live && live->Movement().RidingUid() != 0;
        touchState.editing =
            pause.optionsUi.touchEditing || PERLIN_ENV("PERLIN_PREVIEW_TOUCH_EDIT") != nullptr;
        touchState.hudScale = hud ? hud->Scale() : 0;
        touchState.scale = options.touchScale;
        touchState.opacity = options.touchOpacity;
        touchState.dpad = PERLIN_ENV("PERLIN_PREVIEW_JOYSTICK") ? false : options.touchDpad;
        touchState.interaction = options.touchInteraction;
        if (const char* m = PERLIN_ENV("PERLIN_PREVIEW_INTERACTION"))
            touchState.interaction = std::clamp(std::atoi(m), 0, 1);
        touchState.circleSize = options.touchCircleSize;
        touchState.holdDelay = options.touchHoldDelay;
        touchState.dpadGap = options.touchDpadGap;
        touchState.debugButtons = options.touchDebugButtons;
        touchState.leftHanded = options.touchLeftHanded;
        touchState.invertY = options.touchInvertY;
        touchState.circle = options.touchCircle;
        touchState.sensitivity = options.touchSensitivity;
        touchState.layout = options.touchLayout;
        platform->SetTouchState(touchState);
        std::map<std::string, TouchPlace> edited;
        if (platform->TakeTouchLayout(edited)) {
            options.touchLayout = edited;
            options.Save();
            pause.optionsUi.touchEditing = false;
            pause.optionsUi.touchEditSeen = false;
            pause.optionsUi.signature.clear();
        } else if (pause.optionsUi.touchEditing) {
            if (platform->TouchEditing()) {
                pause.optionsUi.touchEditSeen = true;
            } else if (pause.optionsUi.touchEditSeen) {
                pause.optionsUi.touchEditing = false;
                pause.optionsUi.touchEditSeen = false;
                pause.optionsUi.signature.clear();
            }
        }
        const bool previewTouch = preview && PERLIN_ENV("PERLIN_PREVIEW_TOUCH");
        if (previewTouch) {
            static TouchControls previewControls;
            previewControls.SetViewport(width, height);
            previewControls.SetState(touchState);
            if (PERLIN_ENV("PERLIN_PREVIEW_CIRCLE")) {
                static Input previewInput;
                static bool pressed = false;
                if (!pressed) {
                    pressed = true;
                    previewInput.SetCaptured(true);
                    previewControls.Update(previewInput);
                    previewControls.FingerDown(previewInput, 1, static_cast<float>(width) * 0.62f,
                                               static_cast<float>(height) * 0.45f);
                }
                previewControls.Update(previewInput);
            }
            previewControls.Draw(*renderer, true);
        } else if (pause.optionsUi.touchEditing ||
                   (live && hud && !asset.IsOpen() && !death.IsOpen() && !pause.IsOpen() &&
                    !inventory.IsOpen() && !emoteScreen.IsOpen() && !worldCovered())) {
            platform->DrawTouchOverlay(*renderer);
        }
        platform->DrawPointerOverlay(*renderer);
    }
}
