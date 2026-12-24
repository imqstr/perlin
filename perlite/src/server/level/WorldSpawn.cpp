#include "server/level/WorldSpawn.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "server/level/Dimensions.hpp"
#include "server/player/PlayerList.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace perlin::server {
    namespace {
        // Players start on the ground, not on a tree or in water.
        bool Ground(const std::string& name) {
            static constexpr const char* kBad[] = {"leaves", "_log",   "_wood",  "water",         "lava",
                                                   "vine",   "bamboo", "cactus", "mushroom_block"};
            return std::ranges::none_of(kBad, [&](const char* bad) {
                return name.contains(bad);
            });
        }
    }

    void WorldSpawn::Set(int newX, int newY, int newZ) {
        x = newX;
        y = newY;
        z = newZ;
        for (Session* s : players.InGame())
            s->SendSpawnPosition(x, y, z, true);
    }

    int WorldSpawn::TopOf(int columnX, int columnZ) const {
        int top = kMinY + kHeight - 1;
        while (top >= kMinY && dimensions.BlockAt({kOverworld, columnX, top, columnZ}) == BlockRegistry::kAir)
            top--;
        return top;
    }

    bool WorldSpawn::Settle() {
        const int oldX = x, oldY = y, oldZ = z;
        const ChunkPos chunk = Chunk();
        int nearest = 1 << 30;
        for (int cx = chunk.x * 16; cx < chunk.x * 16 + 16; cx++)
            for (int cz = chunk.z * 16; cz < chunk.z * 16 + 16; cz++) {
                const int top = TopOf(cx, cz);
                const int distance = (cx - oldX) * (cx - oldX) + (cz - oldZ) * (cz - oldZ);
                if (top < kMinY || distance >= nearest ||
                    !Ground(BlockRegistry::Instance().Name(dimensions.BlockAt({kOverworld, cx, top, cz}))))
                    continue;
                nearest = distance;
                x = cx;
                y = top + 1;
                z = cz;
            }
        if (nearest == 1 << 30)
            if (const int top = TopOf(x, z); top >= kMinY)
                y = top + 1;
        if (x == oldX && y == oldY && z == oldZ)
            return false;
        Log("perlite", "World spawn settled at {}, {}, {}", x, y, z);
        for (Session* s : players.In(kOverworld))
            if (std::abs(s->X() - (oldX + 0.5)) < 2.0 && std::abs(s->Z() - (oldZ + 0.5)) < 2.0 &&
                std::abs(s->Y() - 1.62 - oldY) < 4.0)
                s->Teleport(x + 0.5, y + 1.62, z + 0.5);
        return true;
    }
}
