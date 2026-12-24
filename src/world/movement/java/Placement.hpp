#pragma once
#include "world/movement/java/InteractionRules.hpp"

#include <functional>
#include <vector>

namespace perlin::physics::interact {
    struct Cell {
        int x = 0, y = 0, z = 0;

        bool operator==(const Cell&) const = default;
        Cell Beside(int face) const {
            return {x + kFaceOffset[face][0], y + kFaceOffset[face][1], z + kFaceOffset[face][2]};
        }
    };

    struct Obstacle {
        Box box;
        bool stopsBlocks; // items, projectiles and the like do not
    };

    struct PlacementWorld {
        std::function<uint16_t(Cell)> state;
        std::function<int(Cell)> light;
        // Whether the player may change something attached to this block.
        std::function<bool(Cell)> mayEditOn;
        Box player;
        std::vector<Obstacle> actors;
        int bottomY = 0, topY = 255;
    };

    struct HeldStack {
        int id = -1, count = 0, damage = 0;
    };

    struct BlockClick {
        Cell at;
        int face = 1;
        float hitY = 0; // inside the block
        float yaw = 0;
    };

    // What using an item on a block does before the server answers.
    struct PlacementResult {
        struct Change {
            Cell at;
            uint16_t state;
        };
        bool succeeded = false;
        bool usesItem = false;
        bool sounds = false; // the first change is heard
        std::vector<Change> changes;
    };

    bool Obstructed(const PlacementWorld& world, Cell cell, const Box& box, bool byAnything = false);

    // Without this, the click on a block sends nothing.
    bool CanPlaceItemBlock(const InteractionRules& rules, const PlacementWorld& world, const HeldStack& held,
                           const BlockClick& click);

    // What a click on a block that reacts to it changes before the server answers.
    std::vector<PlacementResult::Change> ActivatedBlocks(const PlacementWorld& world, Cell at, int heldItem,
                                                         float yaw, bool hungry);

    PlacementResult UseItemOnBlock(const InteractionRules& rules, const PlacementWorld& world,
                                   const HeldStack& held, const BlockClick& click);
}
