#include "client/systems/player/system/bedrock/decision/ItemUseSlowdownSystem.hpp"

namespace perlin::movement {
    void slowItemUse(Query<Read<ItemUseSlowdown>, ReadWrite<physics::MoveVector>> users) {
        for (const auto [actor, slowdown, move] : users.each()) {
            const float scale = slowdown.modifier * slowdown.modifier;
            move.forward *= scale;
            move.strafe *= scale;
        }
    }
}
