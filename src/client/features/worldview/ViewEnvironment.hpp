#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include "client/systems/renderer/LightBandCache.hpp"
#include "client/features/debug/DebugOverlay.hpp"
#include "client/features/mods/ModHost.hpp"
#include "client/features/replay/Studio.hpp"
#include "client/features/worldview/Stage.hpp"
#include "client/systems/camera/Camera.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/renderer/FrameContext.hpp"
#include "client/systems/renderer/FrameLoop.hpp"
#include "client/systems/renderer/LevelRenderer.hpp"
#include "client/systems/replay/ReplayController.hpp"

namespace perlin::worldview {
    class ViewEnvironment {
    public:
        struct Deps {
            ModHost& modHost;
            BlockPalette& blockPalette;
            LightBandCache& lightCache;
            replay::Studio& replayStudio;
            Camera& camera;
            debug::Overlay& debugOverlay;
            replay::ReplayController& replayCtl;
            std::function<void()> dimensionChanged;
        };

        explicit ViewEnvironment(Deps deps);
        ViewEnvironment(const ViewEnvironment&) = delete;
        ViewEnvironment& operator=(const ViewEnvironment&) = delete;

        void UpdateWorldTime(FrameContext& f, const FrameLoop& loop);
        void UpdateThirdPersonDistance(GameSession* live, const LevelRenderer& levelRenderer, float dt);
        void SampleEyeEnvironment(FrameContext& f, const Stage& stage, bool samplePreview);
        void ResetForConnect() {
            lastDimId = -1;
            lastWorldSerial = 0;
            portalTime = 0.0f;
        }

        bool headUnderwater = false;
        bool headInLava = false;
        float waterSurfaceAbove = 0.0f;
        float portalTime = 0.0f;

    private:
        ModHost& modHost;
        BlockPalette& blockPalette;
        LightBandCache& lightCache;
        replay::Studio& replayStudio;
        Camera& camera;
        debug::Overlay& debugOverlay;
        replay::ReplayController& replayCtl;
        std::function<void()> dimensionChanged;

        int lastDimId = -1;
        uint64_t lastWorldSerial = 0;
        std::chrono::steady_clock::time_point lastPortalAt{};
    };
}
