#pragma once

#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/ShulkerLid.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <utility>

namespace perlin::physics {
    // The axis along which a lid moves, and in which direction.
    struct LidWay {
        int axis = 1, step = 1;
    };
    inline LidWay WayOf(const ShulkerLid& lid) {
        constexpr std::array axes{1, 1, 2, 2, 0, 0};
        return {axes[static_cast<size_t>(lid.face)], lid.face % 2 ? 1 : -1};
    }

    // The part of the way of the lid between two distances from the closed box, inside its cell.
    inline Box LidStrip(const ShulkerLid& lid, double from, double to) {
        const auto [axis, step] = WayOf(lid);
        std::array low{0.0, 0.0, 0.0}, high{1.0, 1.0, 1.0};
        if (step > 0) {
            high[axis] += to;
            low[axis] += 1.0 + from;
        } else {
            low[axis] -= to;
            high[axis] -= 1.0 + from;
        }
        return {low[0], low[1], low[2], high[0], high[1], high[2]};
    }
    inline Box OpenBox(const ShulkerLid& lid) {
        return LidStrip(lid, -1.0, lid.reach);
    }
    inline Box InWorld(const ShulkerLid& lid, const Box& box) {
        return box.Offset(lid.cell[0], lid.cell[1], lid.cell[2]);
    }

    inline const ShulkerLid* FindLid(std::span<const ShulkerLid> lids, int x, int y, int z) {
        const auto lid = std::ranges::find(lids, std::array{x, y, z}, &ShulkerLid::cell);
        return lid == lids.end() ? nullptr : &*lid;
    }

    // The same blocks, with the shulker boxes as far open as in one certain tick.
    class LidWorld final : public World {
    public:
        LidWorld(const World& blocks, std::span<const ShulkerLid> lids) : blocks(blocks), lids(lids) {}

        BlockShape Query(int x, int y, int z) const override {
            return Open(blocks.Query(x, y, z), x, y, z);
        }
        BlockShape CollisionQuery(int x, int y, int z) const override {
            return Open(blocks.CollisionQuery(x, y, z), x, y, z);
        }
        bds::ScaffoldingCell ClimberCell(int x, int y, int z) const override {
            return blocks.ClimberCell(x, y, z);
        }
        bool CollisionChunkReady(int x, int z) const override {
            return blocks.CollisionChunkReady(x, z);
        }
        bool CollisionColumnPresent(int x, int z) const override {
            return blocks.CollisionColumnPresent(x, z);
        }
        bds::TerrainHeightLimits CollisionHeightLimits() const override {
            return blocks.CollisionHeightLimits();
        }
        bool InsideRegionReady(const bds::CollisionBox& bounds) const override {
            return blocks.InsideRegionReady(bounds);
        }
        const std::vector<Box>* CollisionEntityBoxes() const override {
            return blocks.CollisionEntityBoxes();
        }

    private:
        BlockShape Open(BlockShape shape, int x, int y, int z) const {
            if (const auto* lid = shape.Empty() ? nullptr : FindLid(lids, x, y, z))
                shape.boxes.front() = OpenBox(*lid);
            return shape;
        }

        const World& blocks;
        std::span<const ShulkerLid> lids;
    };
}
