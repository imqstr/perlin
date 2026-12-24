#include "world/actor/access/Level.hpp"

#include "network/session/Session.hpp"
#include "world/actor/BlockShape.hpp"
#include "world/actor/access/Body.hpp"
#include "world/actor/component/Position.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/chunk/Chunk.hpp"

#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace perlin::server::actor {
    Block blockAt(double x, double y, double z) {
        return {static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)),
                static_cast<int>(std::floor(z))};
    }

    bool attackable(const Session& player) {
        return player.GameMode() != 1 && !player.Spectator() && !player.Dead();
    }

    void Level::beginTurns() {
        playersThisTick = server.PlayersIn(dimension);
    }

    void Level::endTurns() {
        playersThisTick.reset();
    }

    std::vector<Session*> Level::players() const {
        return playersThisTick ? *playersThisTick : server.PlayersIn(dimension);
    }

    Session* Level::player(uint64_t id) const {
        Session* player = id ? server.FindSession(id) : nullptr;
        return player && player->InGame() && player->DimensionId() == dimension ? player : nullptr;
    }

    Session* Level::nearest(const Position& from, double range) const {
        return nearest(from, range, [](const Session&) {
            return true;
        });
    }

    Session* Level::nearestPrey(const Position& from, double range) const {
        return nearest(from, range, attackable);
    }

    bool Level::loaded(double x, double z) const {
        const auto at = blockAt(x, 0, z);
        return blocks().Column(at.x >> 4, at.z >> 4) != nullptr;
    }

    bool Level::solid(double x, double y, double z) const {
        const auto at = blockAt(x, y, z);
        return at.y < kMinY || !loaded(x, z) || BlockSolid(block(at));
    }

    bool Level::solidBlock(double x, double y, double z) const {
        return BlockSolid(block(blockAt(x, y, z)));
    }

    bool Level::collides(const Body& body, double x, double y, double z) const {
        const double half = body.width * 0.5 - 0.001, height = body.height - 0.001;
        const auto lowest = blockAt(x - half, y, z - half), highest = blockAt(x + half, y + height, z + half);
        for (int bx = lowest.x; bx <= highest.x; ++bx) {
            for (int bz = lowest.z; bz <= highest.z; ++bz) {
                for (int by = lowest.y; by <= highest.y; ++by) {
                    if (solid(bx + 0.5, by + 0.5, bz + 0.5)) {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    bool Level::sees(const Position& from, float height, double x, double y, double z) const {
        const double eye = from.y + height * 0.85;
        const double dx = x - from.x, dy = y - eye, dz = z - from.z;
        const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (length > 128.0) {
            return false;
        }
        const int steps = static_cast<int>(length / 0.25) + 1;
        std::optional<Block> last;
        for (int i = 1; i < steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const auto at = blockAt(from.x + dx * t, eye + dy * t, from.z + dz * t);
            if (at == last) {
                continue;
            }
            last = at;
            if (!blocks().Column(at.x >> 4, at.z >> 4)) {
                return false;
            }
            const uint16_t id = block(at);
            if (!BlockSolid(id)) {
                continue;
            }
            const std::string name = BlockRegistry::Instance().Name(id);
            if (!name.contains("glass") && !name.contains("leaves") && !name.contains("fence") &&
                !name.contains("bars") && !name.contains("slab") && !name.contains("stairs")) {
                return false;
            }
        }
        return true;
    }

    int Level::surfaceY(int x, int z) const {
        const ChunkColumn* column = blocks().Column(x >> 4, z >> 4);
        if (!column) {
            return kMinY - 1;
        }
        const auto covers = [](uint16_t id) {
            return BlockSolid(id) || BlockLiquid(id);
        };
        for (int index = kSections - 1; index >= 0; --index) {
            const auto& section = column->SectionAt(index);
            const int base = kMinY + index * 16;
            if (!section.cells) {
                if (covers(section.uniform)) {
                    return base + 16;
                }
                continue;
            }
            for (int y = base + 15; y >= base; --y) {
                if (y <= kMinY) {
                    return kMinY - 1;
                }
                if (covers((*section.cells)[static_cast<size_t>(CellIndex(x & 15, y - kMinY, z & 15))])) {
                    return y + 1;
                }
            }
        }
        return kMinY - 1;
    }

    bool Level::day() const {
        const int64_t time = server.DayTime() % 24000;
        return time < 12500 || time > 23500;
    }

    bool Level::dark(int x, int y, int z) const {
        const int surface = surfaceY(x, z);
        return surface <= y ? !day() || server.Thundering() : y < surface - 4;
    }

    void Level::sound(const char* sound, double x, double y, double z) const {
        for (Session* player : players()) {
            player->PlaySound(sound, x, y, z);
        }
    }
}
