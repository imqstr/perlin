#include "client/systems/model/system/SquishSystem.hpp"

namespace perlin::entity {
    void squish(Query<ReadWrite<Actor>, ReadWrite<Squish>> slimes) {
        for (const auto [handle, e, squish] : slimes.each()) {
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
