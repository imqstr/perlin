#include "client/systems/player/correction/Replay.hpp"

#include "client/systems/player/component/shared/SetFlag.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"
#include "world/movement/LidWorld.hpp"

#include <utility>

namespace perlin::movement {
    void applyMotion(physics::State& state, const std::optional<std::array<double, 3>>& motion) {
        if (!motion) {
            return;
        }
        state.vx = (*motion)[0];
        state.vy = (*motion)[1];
        state.vz = (*motion)[2];
    }

    void applyTeleport(entt::registry& actors, entt::entity actor,
                       const std::optional<session::ServerMotion>& teleport) {
        if (!teleport) {
            return;
        }
        auto& state = actors.get<physics::State>(actor);
        state.x = teleport->pos[0];
        state.y = teleport->pos[1];
        state.z = teleport->pos[2];
        state.vx = state.vy = state.vz = 0;
        state.onGround = teleport->onGround;
        state.hasBox = false;
        setFlag<HeldByTeleport>(actors, actor, teleport->filterTravel);
    }

    Body replay(PredictedTicks& history, size_t first, Body start, const physics::World& world) {
        // A copy of the player travels, so what the real one does now stays untouched.
        entt::registry actors;
        const entt::entity actor = actors.create();
        start.restore(actors, actor);
        auto& state = actors.get<physics::State>(actor);
        Body body = std::move(start);
        for (size_t i = first; i < history.ticks.size(); ++i) {
            PredictedTick& tick = history.ticks[i];
            tick.before = body;
            const physics::LidWorld lidded(world, tick.lids);
            actors.ctx().insert_or_assign(Terrain{tick.lids.empty() ? &world : &lidded});
            state.yaw = tick.yaw;
            applyTeleport(actors, actor, tick.teleport);
            applyMotion(state, tick.motion);
            tick.orders.restore(actors, actor);
            ecs::run(bedrockMovement.immerse, actors);
            ecs::run(bedrockMovement.travel, actors);
            body = Body(actors, actor);
            tick.after = body;
        }
        return body;
    }
}
