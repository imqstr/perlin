#pragma once
#include "client/features/mods/ModHost.hpp"
#include "client/features/worldview/ViewClock.hpp"
#include "client/platform/Application.hpp"
#include "client/screen/ScreenHost.hpp"
#include "client/systems/audio/SoundSystem.hpp"
#include "client/systems/camera/Camera.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/gfx/Lightmap.hpp"
#include "client/systems/player/AmmoRules.hpp"
#include "client/systems/player/LocalPlayer.hpp"
#include "client/systems/renderer/FrameContext.hpp"
#include "client/systems/renderer/FrameLoop.hpp"

namespace perlin::worldview {
    class GameTick {
    public:
        struct Deps {
            ModHost& modHost;
            Input& input;
            InputManager& inputManager;
            HandRenderer& handRenderer;
            audio::SoundSystem& sounds;
            Camera& camera;
            LocalPlayer& player;
            BlockLightFlicker& blockLight;
            float& rainLevel;
            float& previousRainLevel;
            float& thunderLevel;
            float& previousThunderLevel;
            std::function<void()> tickHud;
            std::function<int()> heldItemTicks;
        };

        explicit GameTick(Deps deps);
        GameTick(const GameTick&) = delete;
        GameTick& operator=(const GameTick&) = delete;

        void TickGame(FrameContext& f, FrameLoop& loop);

    private:
        void TickHand(GameSession* live);

        ModHost& modHost;
        Input& input;
        InputManager& inputManager;
        HandRenderer& handRenderer;
        audio::SoundSystem& sounds;
        Camera& camera;
        LocalPlayer& player;
        BlockLightFlicker& blockLight;
        ViewClock clock;
        float& rainLevel;
        float& previousRainLevel;
        float& thunderLevel;
        float& previousThunderLevel;
        std::function<void()> tickHud;
        std::function<int()> heldItemTicks;
    };
}
