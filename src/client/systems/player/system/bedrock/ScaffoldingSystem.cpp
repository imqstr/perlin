#include "client/systems/player/system/bedrock/ScaffoldingSystem.hpp"
#include "world/movement/Scaffolding.hpp"

namespace perlin::movement {
    void senseScaffolding(
        Query<Read<physics::State>, Read<SneakInput>, ReadWrite<physics::Input>, Maybe<Sneaking>> actors,
        Shared<Terrain> terrain) {
        for (const auto [actor, state, sneak, input] : actors.each()) {
            const auto box = physics::BoundingBox(state, actors.has<Sneaking>(actor));
            const auto contacts = physics::bds::SenseScaffolding(
                physics::bds::CollisionBox{static_cast<float>(box.x0), static_cast<float>(box.y0),
                                           static_cast<float>(box.z0), static_cast<float>(box.x1),
                                           static_cast<float>(box.y1), static_cast<float>(box.z1)},
                [&](int32_t x, int32_t y, int32_t z) {
                    return terrain->blocks->ClimberCell(x, y, z);
                },
                input.canStandOnPowderSnow);
            input.gravity.inScaffolding = contacts.inside;
            input.gravity.overScaffolding = contacts.over;
            input.gravity.descendThroughBlock = sneak.held && contacts.descendable;
            input.inAscendableBlock = contacts.ascendable;
            input.overDescendableBlock = contacts.descendable;
        }
    }
}
