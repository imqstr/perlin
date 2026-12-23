#include "client/systems/model/system/shared/SquishSystem.hpp"

namespace perlin::entity {
    void squish(Query<ReadWrite<SquishView>, ReadWrite<Squish>, Maybe<OnGround>> slimes) {
        for (const auto [actor, view, squish] : slimes.each()) {
            const bool onGround = slimes.has<OnGround>(actor);
            view.prevSquish = view.squish;
            view.squish += (squish.target - view.squish) * 0.5f;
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
