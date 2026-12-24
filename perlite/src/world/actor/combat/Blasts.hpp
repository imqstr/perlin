#pragma once
#include "world/actor/access/Level.hpp"
#include "world/actor/combat/BlastTrace.hpp"

#include <vector>

namespace perlin::server::actor {
    struct PendingBlasts {
        std::vector<Blast> blasts;
        BrickTable bricks;
    };

    class Blasts {
    public:
        explicit Blasts(entt::registry& world) : world(&world) {}

        // Goes off now.
        void explode(double x, double y, double z, float power, uint64_t source, bool breakBlocks) const;
        // Goes off with the others at the end of the turns.
        void queue(double x, double y, double z, float power, uint64_t source, bool breakBlocks) const;
        // Traces the queued blasts side by side against the world as it is, then lets them happen in order.
        void run() const;

    private:
        Blast prepare(double x, double y, double z, float power, uint64_t source, bool breakBlocks) const;
        void breakBlocks(const Blast& blast, const std::vector<Block>& broken) const;
        void hitPlayers(const Blast& blast, double reach) const;
        void hitActors(const Blast& blast, double reach) const;
        void apply(const Blast& blast, const std::vector<Block>& broken) const;

        entt::registry* world;
    };
}
