#pragma once
#include "client/features/worldview/Stage.hpp"
#include "client/systems/camera/Camera.hpp"
#include "client/systems/input/Input.hpp"
#include "client/systems/input/TouchControls.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/player/Equipment.hpp"
#include "client/systems/particle/ParticleSystem.hpp"
#include "client/systems/player/Interaction.hpp"
#include "client/systems/renderer/FrameContext.hpp"
#include "client/systems/renderer/FrameLoop.hpp"
#include "client/systems/renderer/LevelRenderer.hpp"
#include "client/systems/sprites/UiAssets.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <chrono>
#include <cstdint>
#include <optional>
#include <unordered_map>

namespace perlin::interaction {
    struct LocalCrack;
}

namespace perlin::worldview {
    // The offline demo world of PERLIN_PREVIEW. It fills the inputs that a game would fill.
    class PreviewScene {
    public:
        struct Deps {
            BlockPalette& blockPalette;
            ui::UiAssets& uiAssets;
            AimHit& aimHit;
            interaction::LocalCrack& localCrack;
            entity::EntityTracker& entities;
            particle::ParticleSystem& particles;
            const Camera& camera;
        };

        explicit PreviewScene(Deps deps);

        void fillItems(Equipment& equipment) const;
        void update(FrameContext& f, const Stage& stage);
        // True when the requested screenshot is written and the program may close.
        bool capture(const FrameContext& f, const Stage& stage);
        bool showsTouch(const FrameLoop& loop) const;
        void drawTouch(TouchState state, int width, int height, RenderContext& renderer);

    private:
        using TimePoint = std::chrono::steady_clock::time_point;

        void buildLevel(const FrameContext& f, FrameLoop& loop, LevelRenderer& levelRenderer);
        void editBlocks(Level& level);
        void spawnEntities();
        void poseEntities(const FrameContext& f, std::vector<entity::Entity>& frameEntities);
        void aim(const Level& level, const LevelRenderer& levelRenderer);
        void crackBlock();
        void breakBlock(float dt, const Level& level);

        Deps deps;
        TimePoint lastNote{}, readyAt{};
        bool edited = false, spawned = false;
        std::unordered_map<uint64_t, std::optional<glm::dvec3>> posed;
        double sinceBreak = 0;
        size_t meshedChunks = 0;
        int framesSinceShot = -1;
        TouchControls touch;
        Input touchInput;
        bool touchPressed = false;
    };
}
