#pragma once
#include <cstdint>
#include <memory>

namespace perlin::server {
    // What a block does to a player who stands in, on or behind it.
    namespace touch {
        enum Flag : uint32_t {
            Water = 1 << 0,
            Bubbles = 1 << 1,
            Lava = 1 << 2,
            Fire = 1 << 3,
            Campfire = 1 << 4,
            SoulCampfire = 1 << 5,
            Cactus = 1 << 6,
            BerryBush = 1 << 7,
            Magma = 1 << 8,
            Suffocates = 1 << 9,
            HoldsUp = 1 << 10, // ladders, webs and the like stop a fall
            Cushion = 1 << 11, // takes a fifth of a fall
            Bouncy = 1 << 12,
            Bed = 1 << 13,
            BreaksFall = 1 << 14,
            Spikes = 1 << 15
        };
    }

    // The flags of every block, found by its name once.
    class BlockTouches {
    public:
        uint32_t operator[](uint16_t block) const {
            if ((flags[block] & kKnown) == 0)
                flags[block] = Resolve(block) | kKnown;
            return flags[block];
        }

    private:
        static constexpr uint32_t kKnown = 1u << 31;
        static uint32_t Resolve(uint16_t block);

        std::unique_ptr<uint32_t[]> flags = std::make_unique<uint32_t[]>(0x10000);
    };
}
