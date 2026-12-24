#include "client/application/ClientApplication.hpp"
#include "client/features/worldview/ParticleTiles.hpp"
#include "client/platform/AppPlatform.hpp"

namespace perlin {
    worldview::ViewEnvironment ClientApplication::CreateViewEnvironment() {
        return worldview::ViewEnvironment{
            worldview::ViewEnvironment::Deps{modHost, blockPalette.Registry(), lightCache, replayStudio,
                                             camera, debugOverlay, replayCtl, [this] {
                                                 loadingController.WorldChanged(Clock::now());
                                             }}};
    }

    worldview::GameTick ClientApplication::CreateGameTick() {
        return worldview::GameTick{worldview::GameTick::Deps{
            modHost, input, inputManager, handRenderer, sounds, camera, player, blockLight, rainLevel,
            previousRainLevel, thunderLevel, previousThunderLevel,
            [this] {
                hudScreen.TickHud();
                if (GameSession* live = OwnedSession())
                    live->ServerUi().guiData.Tick();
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
                                                         player,
                                                         chat,
                                                         form,
                                                         inventory,
                                                         pause,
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

    worldview::PreviewScene ClientApplication::CreatePreviewScene() {
        return worldview::PreviewScene{
            worldview::PreviewScene::Deps{blockPalette.Registry(), uiAssets, interaction.aimHit,
                                          interaction.localCrack, previewEntities, particles, camera}};
    }

    worldview::LocalPlayerView ClientApplication::CreateLocalPlayerView() {
        return worldview::LocalPlayerView{worldview::LocalPlayerView::Deps{
            blockPalette.Registry(), modHost, options, camera, player, handRenderer, replayCtl}};
    }

    worldview::EntityPass ClientApplication::CreateEntityPass() {
        particles.tileFor = [this](uint16_t id, int x, int y, int z, int face, particle::TileChoice& out) {
            return levelRenderer &&
                   worldview::particleTile(*levelRenderer, blockPalette.Registry(), particleLevel,
                                           options.BedrockRendering(), id, {x, y, z}, face, out);
        };
        return worldview::EntityPass{worldview::EntityPass::Deps{
            blockPalette, uiAssets, serverPacks, debugOverlay, interaction, lightCache, modHost, replayStudio,
            options, handRenderer, entityRenderer, weather, particles, dataParticles, particleLevel, sounds,
            camera, player, replayCtl}};
    }

    worldview::LevelPass ClientApplication::CreateLevelPass() {
        return worldview::LevelPass{worldview::LevelPass::Deps{
            uiAssets, blockPalette.Registry(), lightRegistry, modHost, replayStudio, options, handRenderer,
            entityRenderer, camera, player, replayCtl, args.headless}};
    }

    worldview::FrameParamsBuilder ClientApplication::CreateFrameParams() {
        return worldview::FrameParamsBuilder{worldview::FrameParamsBuilder::Deps{
            serverPacks, debugOverlay, modHost, replayStudio, view, options, fogDefs, camera, player,
            blockLight, rainLevel, previousRainLevel, thunderLevel, previousThunderLevel, shaderPackCache,
            replayCtl}};
    }
}
