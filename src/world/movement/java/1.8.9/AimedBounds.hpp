#pragma once
#include "world/movement/PlayerPhysics.hpp"

#include <atomic>
#include <cstdint>
#include <optional>

namespace perlin::physics::java189 {
    // Chests and anvils of 1.8.9 collide with one box for all blocks of their kind. The client updates it
    // when a ray tests one of them, so the last one that was aimed through decides for the others.
    class AimedBounds {
    public:
        // `get` gives the state at an offset from the block.
        template <class Get> void remember(uint16_t raw, const Get& get) {
            const int id = raw >> 4;
            if (id == anvilId) {
                anvil.store((raw & 1) != 0 ? AnvilAlongX : AnvilAlongZ, std::memory_order_relaxed);
                return;
            }
            if (id != chestId && id != trappedChestId) {
                return;
            }
            const auto paired = [&](int dx, int dz) {
                return get(dx, dz) >> 4 == id;
            };
            const Bounds found = paired(0, -1)   ? ChestNorth
                                 : paired(0, 1)  ? ChestSouth
                                 : paired(-1, 0) ? ChestWest
                                 : paired(1, 0)  ? ChestEast
                                                 : ChestAlone;
            (id == chestId ? chest : trappedChest).store(found, std::memory_order_relaxed);
        }

        std::optional<Box> of(int id) const {
            switch (id) {
            case chestId:
                return box(chest.load(std::memory_order_relaxed));
            case trappedChestId:
                return box(trappedChest.load(std::memory_order_relaxed));
            case anvilId:
                return box(anvil.load(std::memory_order_relaxed));
            default:
                return std::nullopt;
            }
        }

    private:
        enum Bounds : uint8_t {
            ChestAlone,
            ChestNorth,
            ChestSouth,
            ChestWest,
            ChestEast,
            AnvilUnseen,
            AnvilAlongX,
            AnvilAlongZ
        };
        static constexpr int chestId = 54, trappedChestId = 146, anvilId = 145;

        static Box box(Bounds bounds) {
            constexpr double lo = 0.0625, hi = 0.9375, lid = 0.875, side = 0.125;
            switch (bounds) {
            case ChestNorth:
                return {lo, 0, 0, hi, lid, hi};
            case ChestSouth:
                return {lo, 0, lo, hi, lid, 1};
            case ChestWest:
                return {0, 0, lo, hi, lid, hi};
            case ChestEast:
                return {lo, 0, lo, 1, lid, hi};
            case AnvilUnseen:
                return {0, 0, 0, 1, 1, 1};
            case AnvilAlongX:
                return {0, 0, side, 1, 1, 1 - side};
            case AnvilAlongZ:
                return {side, 0, 0, 1 - side, 1, 1};
            case ChestAlone:
                break;
            }
            return {lo, 0, lo, hi, lid, hi};
        }

        std::atomic<Bounds> chest{ChestAlone}, trappedChest{ChestAlone}, anvil{AnvilUnseen};
    };
}
