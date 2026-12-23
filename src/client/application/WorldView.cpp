#include "client/application/ClientApplication.hpp"
#include "client/platform/AppPlatform.hpp"

namespace perlin {
    worldview::ViewEnvironment ClientApplication::CreateViewEnvironment() {
        return worldview::ViewEnvironment{
            worldview::ViewEnvironment::Deps{modHost, blockPalette, lightCache, replayStudio, levelRenderer,
                                             camera, loop, debugOverlay, replayCtl, session, [this] {
                                                 onDimensionChanged();
                                             }}};
    }

    worldview::GameTick ClientApplication::CreateGameTick() {
        return worldview::GameTick{worldview::GameTick::Deps{
            modHost, input, inputManager, hudState, handRenderer, sounds, camera, player, blockLight,
            tickDebt, rainLevel, previousRainLevel, thunderLevel, previousThunderLevel, loop,
            [this] {
                hudScreen.TickHud();
            },
            [this] {
                return interaction.HeldItemUseTicks();
            }}};
    }

    screen::HudScreen ClientApplication::CreateHudScreen() {
        return screen::HudScreen{screen::HudScreen::Deps{uiAssets,
                                                         view.headUnderwater,
                                                         hudAnim,
                                                         options,
                                                         inputManager,
                                                         hud,
                                                         hudState,
                                                         camera,
                                                         loop,
                                                         hudPartial,
                                                         previewSlot,
                                                         chat,
                                                         form,
                                                         inventory,
                                                         pause,
                                                         session,
                                                         [this](ui::HudState& s) {
                                                             modHost.ApplyModSlotOverlays(s);
                                                         },
                                                         [this](ui::HudState& s) {
                                                             modHost.ApplyModHud(s);
                                                         },
                                                         [this] {
                                                             return worldCovered();
                                                         },
                                                         [this] {
                                                             return replayStudio.HidesHud();
                                                         },
                                                         renderer,
                                                         levelRenderer,
                                                         entityRenderer,
                                                         dollSelf,
                                                         screens,
                                                         replayCtl,
                                                         [this](int w, int h) {
                                                             modHost.DrawModTint(w, h);
                                                         },
                                                         [this](int w, int h, bool under) {
                                                             modHost.DrawModGfx(w, h, under);
                                                         },
                                                         &interaction.aimHit}};
    }

    worldview::EntityPass ClientApplication::CreateEntityPass() {
        return worldview::EntityPass{worldview::EntityPass::Deps{
            blockPalette,    uiAssets,       serverPacks, debugOverlay, interaction,    lightCache,
            modHost,         replayStudio,   options,     renderer,     levelRenderer,  hudState,
            handRenderer,    entityRenderer, weather,     particles,    dataParticles,  particleLevel,
            sounds,          fgActive,       camera,      player,       cameraDetached, loop,
            previewEntities, dollSelf,       replayCtl}};
    }

    worldview::LevelPass ClientApplication::CreateLevelPass() {
        return worldview::LevelPass{worldview::LevelPass::Deps{uiAssets,
                                                               blockPalette,
                                                               lightRegistry,
                                                               modHost,
                                                               replayStudio,
                                                               options,
                                                               renderer,
                                                               levelRenderer,
                                                               hudState,
                                                               handRenderer,
                                                               entityRenderer,
                                                               camera,
                                                               player,
                                                               cameraDetached,
                                                               loop,
                                                               entityPass.previewEntitiesSpawned,
                                                               replayCtl,
                                                               session,
                                                               [this] {
                                                                   return death.IsOpen();
                                                               },
                                                               [this] {
                                                                   platform->isRunning = false;
                                                               },
                                                               [this] {
                                                                   return args.headless;
                                                               }}};
    }

    worldview::FrameParamsBuilder ClientApplication::CreateFrameParams() {
        return worldview::FrameParamsBuilder{worldview::FrameParamsBuilder::Deps{serverPacks,
                                                                                 debugOverlay,
                                                                                 modHost,
                                                                                 replayStudio,
                                                                                 view,
                                                                                 options,
                                                                                 renderer,
                                                                                 levelRenderer,
                                                                                 hud,
                                                                                 hudState,
                                                                                 fogDefs,
                                                                                 fgActive,
                                                                                 camera,
                                                                                 player,
                                                                                 blockLight,
                                                                                 tickDebt,
                                                                                 rainLevel,
                                                                                 previousRainLevel,
                                                                                 thunderLevel,
                                                                                 previousThunderLevel,
                                                                                 loop,
                                                                                 hudPartial,
                                                                                 shaderPackCache,
                                                                                 replayCtl,
                                                                                 session,
                                                                                 sessionReady,
                                                                                 [this] {
                                                                                     return pause.IsOpen();
                                                                                 }}};
    }
}
