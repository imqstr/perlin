#pragma once
#include "world/level/block/Blocks.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::server::structure {
    struct Box {
        int x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0; // inclusive
        bool Intersects(const Box& o) const {
            return x0 <= o.x1 && x1 >= o.x0 && y0 <= o.y1 && y1 >= o.y0 && z0 <= o.z1 && z1 >= o.z0;
        }
        void Encapsulate(const Box& o);
    };

    // A piece of a structure drawn block by block. A state is a Bedrock block, with at most the one
    // property that gives its direction: "oak_planks", "chest[minecraft:cardinal_direction=east]".
    class Blueprint {
    public:
        Blueprint(std::string_view name, int sizeX, int sizeY, int sizeZ);

        void Set(int x, int y, int z, std::string_view state);
        void Fill(int x0, int y0, int z0, int x1, int y1, int z1, std::string_view state);
        // The walls, floor and ceiling of a box, and what is inside; empty keeps the inside.
        void Hollow(int x0, int y0, int z0, int x1, int y1, int z1, std::string_view wall,
                    std::string_view inside = "air");
        void Chest(int x, int y, int z, std::string_view facing, std::string_view lootTable);
        void Mob(int x, int y, int z, std::string_view id);
        // A column of nether brick goes from here down to the ground.
        void Support(int x, int z);

        struct Extra {
            int x, y, z;
            std::string_view text;
        };
        // 0 where nothing is drawn, else one above the index of a state.
        uint8_t At(int x, int y, int z) const {
            return cells[Index(x, y, z)];
        }
        // The blocks of the states once turned clockwise by quarters, after a reflection along z.
        std::vector<uint16_t> Blocks(int turns, bool mirrorZ) const;
        // Chests from the lowest up, x before z.
        std::vector<Extra> Chests() const;
        const std::vector<Extra>& Mobs() const {
            return mobs;
        }
        const std::vector<std::pair<int, int>>& Supports() const {
            return supports;
        }

        const std::string_view name;
        const int sizeX, sizeY, sizeZ;

    private:
        bool Contains(int x, int y, int z) const {
            return x >= 0 && y >= 0 && z >= 0 && x < sizeX && y < sizeY && z < sizeZ;
        }
        size_t Index(int x, int y, int z) const {
            return static_cast<size_t>((y * sizeX + x) * sizeZ + z);
        }
        std::vector<uint8_t> cells;
        std::vector<std::string> states;
        std::vector<Extra> chests, mobs;
        std::vector<std::pair<int, int>> supports;
    };

    // Turns a position clockwise by quarters around the origin.
    std::pair<int, int> Turned(int turns, int x, int z);
}
