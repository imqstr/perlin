#include "client/systems/player/system/bedrock/travel/FreezingSystem.hpp"
#include "world/movement/PowderSnow.hpp"

namespace perlin::movement {
    void freezeInPowderSnow(Query<Read<physics::State>, ReadWrite<Freezing>, Maybe<FreezeImmune>> actors,
                            Shared<Terrain> terrain) {
        for (const auto [actor, state, freezing] : actors.each()) {
            const bool low = state.collisionHeight == static_cast<float>(physics::kSneakHeight);
            const auto box = physics::BoundingBox(state, low);
            freezing.rising =
                !actors.has<FreezeImmune>(actor) &&
                physics::bds::TouchesPowderSnow(static_cast<float>(box.x0), static_cast<float>(box.y0),
                                                static_cast<float>(box.z0), static_cast<float>(box.x1),
                                                static_cast<float>(box.y1), static_cast<float>(box.z1),
                                                [&](int x, int y, int z) {
                                                    return terrain->blocks->Query(x, y, z).powderSnow;
                                                });
            freezing.strength = physics::bds::FreezeStep(freezing.strength, freezing.rising);
        }
    }
}
