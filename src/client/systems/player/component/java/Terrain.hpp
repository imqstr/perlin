#pragma once
#include "client/systems/player/component/java/BorderSide.hpp"
#include "world/movement/LidWorld.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"

#include <span>
#include <vector>

namespace perlin::movement {
    struct JavaTerrain {
        const physics::World* blocks;
        java::BorderBounds border;
        std::vector<physics::Box> obstacles;
        int bottomY = 0;
        bool ultraWarm = false;
        // Remembers what it read, so it lives for one tick.
        physics::java189::TickBlocks cells{blocks};

        // An open lid also stops a body that only touches the cells next to the box.
        void addLids(std::span<const physics::ShulkerLid> lids) {
            for (const auto& lid : lids) {
                obstacles.push_back(physics::InWorld(lid, physics::OpenBox(lid)));
            }
        }

        // The blocks, the entities and the world border that stop a body.
        physics::java189::BorderedWorld around(double x, double z, BorderSide& side) const {
            return {cells, border, x, z, side.outside, obstacles};
        }
        physics::java189::BorderedWorld around(const physics::State& body, BorderSide& side) const {
            return around(body.x, body.z, side);
        }
        physics::BlockShape blockAt(double x, double y, double z) const {
            using physics::java189::Floor;
            return cells.Query(Floor(x), Floor(y), Floor(z));
        }
    };
}
