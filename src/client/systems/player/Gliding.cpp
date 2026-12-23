#include "client/systems/player/Gliding.hpp"

#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    namespace {
        void requestStart(entt::registry& actors) {
            const auto ready = actors.view<const physics::State, const JumpInput, const ArmorFlyEnabled>(
                entt::exclude<Gliding, Climbing, Flying, Passenger>);
            for (const auto [actor, state, jump] : ready.each()) {
                if (jump.pressed && !state.onGround && !state.inWater) {
                    actors.emplace<GlideRequest>(actor, GlideRequest::Start);
                }
            }
        }

        void requestStop(entt::registry& actors) {
            const auto gliders = actors.view<const Gliding, const physics::State, const JumpInput>();
            for (const auto [actor, gliding, state, jump] : gliders.each()) {
                const bool cancelled =
                    jump.pressed && gliding.hearsJump() && !actors.all_of<Instabuild>(actor);
                const bool blocked =
                    state.onGround || state.inWater || actors.any_of<Climbing, Flying, Passenger>(actor);
                if (cancelled || blocked || !actors.all_of<ArmorFlyEnabled>(actor)) {
                    actors.emplace<GlideRequest>(actor, GlideRequest::Stop);
                }
            }
        }
    }

    void requestGliding(entt::registry& actors) {
        actors.clear<GlideRequest>();
        requestStart(actors);
        requestStop(actors);
    }

    void applyGlideRequests(entt::registry& actors) {
        for (const auto [actor, request] : actors.view<const GlideRequest>().each()) {
            setFlag<Gliding>(actors, actor, request == GlideRequest::Start);
        }
    }

    void steerGliding(entt::registry& actors) {
        for (const auto [actor, gliding, jump] : actors.view<Gliding, const JumpInput>().each()) {
            gliding.lifting = jump.held && gliding.hearsJump() && actors.all_of<Instabuild>(actor);
            ++gliding.ticks;
        }
    }
}
