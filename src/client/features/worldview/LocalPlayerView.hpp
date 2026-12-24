#pragma once
#include "client/features/mods/ModHost.hpp"
#include "client/systems/camera/Camera.hpp"
#include "client/systems/hand/HandRenderer.hpp"
#include "client/systems/player/LocalPlayer.hpp"
#include "client/systems/renderer/FrameContext.hpp"
#include "client/systems/replay/ReplayController.hpp"
#include "world/level/block/Blocks.hpp"

#include <memory>
#include <optional>
#include <string>

namespace perlin::worldview {
    bool localPlayerBurns(const FrameContext& f);

    // Shows the local player as an actor, the way the other actors of the frame are given to the renderer.
    class LocalPlayerView {
    public:
        struct Deps {
            BlockRegistry& blockRegistry;
            ModHost& modHost;
            const Options& options;
            const Camera& camera;
            const LocalPlayer& player;
            const HandRenderer& handRenderer;
            const replay::ReplayController& replayCtl;
        };

        explicit LocalPlayerView(Deps deps) : deps(deps) {}

        // Fills f.self, f.fpSelf and the doll of the HUD.
        void update(FrameContext& f, uint32_t swings, std::optional<entity::Entity>& doll);

    private:
        void build(entity::Entity& self, const FrameContext& f);
        void place(entity::Entity& self, const FrameContext& f) const;
        void dress(entity::Entity& self, GameSession* live) const;
        void move(entity::Entity& self) const;
        void mount(entity::Entity& self, GameSession& live) const;
        std::shared_ptr<const entity::SkinData> skin(const GameSession& live);

        Deps deps;
        // Kept between frames for the memory of their strings.
        entity::Entity shown, firstPerson;
        std::shared_ptr<const entity::SkinData> ownSkin;
        std::string ownSkinKey;
    };
}
