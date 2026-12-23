#include "client/systems/model/system/SquishSystem.hpp"

#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/Squish.hpp"

namespace perlin::entity {
    void squish(entt::registry& world) {
        for (const auto [handle, e, squish] : world.view<Actor, Squish>().each()) {
            e.prevSquish = e.squish;
            e.squish += (squish.target - e.squish) * 0.5f;
            if (e.onGround && !squish.wasOnGround) {
                squish.target = -0.5f;
            } else if (!e.onGround && squish.wasOnGround) {
                squish.target = 1.0f;
            }
            squish.wasOnGround = e.onGround;
            squish.target *= 0.6f;
        }
    }
}
