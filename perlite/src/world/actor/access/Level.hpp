#pragma once
#include "network/session/Session.hpp"
#include "server/level/ActorSurroundings.hpp"
#include "world/actor/access/Body.hpp"
#include "world/actor/component/Position.hpp"
#include "world/inventory/Inventory.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace perlin::server::actor {
    constexpr double kEyeHeight = 1.62;

    struct Block {
        int x = 0, y = 0, z = 0;
        bool operator==(const Block&) const = default;
    };
    Block blockAt(double x, double y, double z);
    inline Block blockAt(const Position& at) {
        return blockAt(at.x, at.y, at.z);
    }

    // The dimension around the actors: its blocks, its players and the rules of the world.
    class Level {
    public:
        Level(ActorSurroundings& server, int dimension) : server(server), dimension(dimension) {}

        ActorSurroundings& server;
        const int dimension;

        // Takes the players once for all turns of a tick.
        void beginTurns();
        void endTurns();

        std::vector<Session*> players() const;
        // The player with this id while it is in the dimension, or null.
        Session* player(uint64_t id) const;
        // The same players as players(), without a list of its own.
        template <class Visit> void eachPlayer(Visit&& visit) const {
            if (playersThisTick) {
                std::ranges::for_each(*playersThisTick, visit);
            } else {
                std::ranges::for_each(server.players.In(dimension), visit);
            }
        }
        // The nearest player within range that accept allows.
        template <class Accept> Session* nearest(const Position& from, double range, Accept&& accept) const {
            Session* best = nullptr;
            double bestDistance = range * range;
            eachPlayer([&](Session* player) {
                const double dx = player->X() - from.x, dy = (player->Y() - kEyeHeight) - from.y,
                             dz = player->Z() - from.z;
                const double distance = dx * dx + dy * dy + dz * dz;
                if (distance < bestDistance && accept(*player)) {
                    bestDistance = distance;
                    best = player;
                }
            });
            return best;
        }
        Session* nearest(const Position& from, double range) const;
        // One that a mob may attack.
        Session* nearestPrey(const Position& from, double range) const;

        ChunkManager& blocks() const {
            return server.dimensions.World(dimension);
        }
        bool loaded(double x, double z) const;
        uint16_t block(int x, int y, int z) const {
            return blocks().GetBlock(x, y, z);
        }
        uint16_t block(const Block& at) const {
            return block(at.x, at.y, at.z);
        }
        void setBlock(int x, int y, int z, uint16_t block) const {
            server.blocks.Write({dimension, x, y, z}, block);
        }
        // A full block, or one that is not there to know.
        bool solid(double x, double y, double z) const;
        // A full block; what is not loaded lets projectiles and falling things through.
        bool solidBlock(double x, double y, double z) const;
        bool collides(const Body& body, double x, double y, double z) const;
        // Whether something with its feet here sees a point.
        bool sees(const Position& from, float height, double x, double y, double z) const;
        int surfaceY(int x, int z) const;
        bool dark(int x, int y, int z) const;
        bool day() const;

        int difficulty() const {
            return server.config.difficulty;
        }
        bool rule(const char* name) const {
            return server.rules.Value(name) != 0;
        }
        void sound(const char* sound, double x, double y, double z) const;
        void dropItem(const ItemStack& stack, double x, double y, double z, double vx, double vy, double vz,
                      int pickupDelay = 10, bool fromFishing = false) const {
            server.items.Spawn(stack, {dimension, x, y, z, vx, vy, vz}, pickupDelay, fromFishing);
        }

    private:
        std::optional<std::vector<Session*>> playersThisTick;
    };

    bool attackable(const Session& player);
}
