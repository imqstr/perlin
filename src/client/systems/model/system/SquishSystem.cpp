#include "client/systems/model/system/SquishSystem.hpp"

namespace perlin::entity {
    void squish(Query<ReadWrite<Actor>, ReadWrite<Squish>, Maybe<OnGround>> slimes) {
        for (const auto [actor, e, squish] : slimes.each()) {
            const bool onGround = slimes.has<OnGround>(actor);
            e.prevSquish = e.squish;
            e.squish += (squish.target - e.squish) * 0.5f;
            if (onGround && !squish.wasOnGround) {
                squish.target = -0.5f;
            } else if (!onGround && squish.wasOnGround) {
                squish.target = 1.0f;
            }
            squish.wasOnGround = onGround;
            squish.target *= 0.6f;
        }
    }
}
