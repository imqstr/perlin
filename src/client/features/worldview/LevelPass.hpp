#pragma once
#include "client/features/mods/ModHost.hpp"
#include "client/features/worldview/SoftwareRayScene.hpp"
#include "client/features/worldview/Stage.hpp"
#include "client/features/replay/Studio.hpp"
#include "client/platform/AppPlatform.hpp"
#include "client/screen/ScreenHost.hpp"
#include "client/systems/camera/Camera.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/player/LocalPlayer.hpp"
#include "client/systems/renderer/FrameContext.hpp"
#include "client/systems/renderer/FrameLoop.hpp"
#include "client/systems/renderer/LevelRenderer.hpp"
#include "client/systems/replay/ReplayController.hpp"
#include "client/systems/sprites/UiAssets.hpp"

#include <optional>

namespace perlin::worldview {
    class LevelPass {
    public:
        struct Deps {
            ui::UiAssets& uiAssets;
            BlockRegistry& palette;
            LightRegistry& lights;
            ModHost& modHost;
            replay::Studio& replayStudio;
            Options& options;
            HandRenderer& handRenderer;
            entity::EntityRenderer& entityRenderer;
            Camera& camera;
            LocalPlayer& player;
            replay::ReplayController& replayCtl;
            bool unattended;
        };

        explicit LevelPass(Deps deps);
        LevelPass(const LevelPass&) = delete;
        LevelPass& operator=(const LevelPass&) = delete;

        void RenderLevel(FrameContext& f, const Stage& stage);
        void RenderHand(FrameContext& f, const Stage& stage, bool deathOpen);
        void RenderFire(const FrameContext& f, const Stage& stage);

    private:
        // Whether the picture is seen through the player's own eyes.
        bool OwnEyes(const FrameContext& f) const;

        ui::UiAssets& uiAssets;
        ModHost& modHost;
        replay::Studio& replayStudio;
        Options& options;
        HandRenderer& handRenderer;
        entity::EntityRenderer& entityRenderer;
        Camera& camera;
        LocalPlayer& player;
        replay::ReplayController& replayCtl;
        bool unattended;

        SoftwareRayScene rayScene;
        LoadedSkin liveHandSkin;
        LoadedSkin replayHandSkin;
        uint64_t replayHandSerial = 0;
        std::optional<LoadedSkin> serverHandSkin; // empty while the server skin has no stock arms
        uint64_t serverHandSerial = 0;
    };
}
