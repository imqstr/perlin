#include "server/blocks/PressurePlates.hpp"

#include "network/session/Session.hpp"
#include "server/blocks/Redstone.hpp"
#include "server/level/ActorWorlds.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/player/PlayerList.hpp"
#include "world/actor/mob/MobRegistry.hpp"

#include <algorithm>

namespace perlin::server {
    void PressurePlates::Touch(int dimension, double x, double y, double z, double width, bool living) {
        const double r = std::clamp(width * 0.5, 0.0, 2.0);
        const auto low = BlockPos::Containing(dimension, x - r, y + 0.02, z - r);
        const auto high = BlockPos::Containing(dimension, x + r, y, z + r);
        if (y - low.y > 0.30)
            return;
        for (int bx = low.x; bx <= high.x; ++bx)
            for (int bz = low.z; bz <= high.z; ++bz)
                if (x + r > bx + 0.0625 && x - r < bx + 0.9375 && z + r > bz + 0.0625 && z - r < bz + 0.9375)
                    redstone.PlateContact({dimension, bx, low.y, bz}, living);
    }

    void PressurePlates::Tick() {
        if (!redstone.HasPlates())
            return;
        for (const Session* p : players.InGame())
            if (!p->Dead() && !p->Spectator())
                Touch(p->DimensionId(), p->X(), p->Y() - 1.62, p->Z(), 0.6, true);
        for (int dimension = 0; dimension < kDimensionCount; ++dimension)
            for (const Mob& m : actors.In(dimension).All())
                if (!m.deathTime && m.health > 0 && !m.projectile && m.def)
                    Touch(dimension, m.x, m.y, m.z, MobRegistry::Instance().BodyOf(m).width, true);
        for (const ItemEntity& item : items.All())
            if (!item.stack.Empty())
                Touch(item.dimension, item.x, item.y, item.z, 0.25, false);
    }
}
