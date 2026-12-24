#include "world/actor/combat/BlastTrace.hpp"

#include "world/actor/BlockShape.hpp"
#include "world/actor/access/Level.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/chunk/Chunk.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <climits>
#include <cmath>
#include <random>
#include <string>
#include <vector>

namespace perlin::server::actor {
    namespace {
        // The ray directions of a vanilla explosion: the surface of a cube of grid points, 0.3 long.
        std::vector<std::array<float, 3>> makeRays(int grid) {
            std::vector<std::array<float, 3>> out;
            const double last = grid - 1;
            for (int i = 0; i < grid; i++)
                for (int j = 0; j < grid; j++)
                    for (int k = 0; k < grid; k++) {
                        if (i != 0 && i != grid - 1 && j != 0 && j != grid - 1 && k != 0 && k != grid - 1)
                            continue;
                        double dx = i / last * 2.0 - 1.0, dy = j / last * 2.0 - 1.0,
                               dz = k / last * 2.0 - 1.0;
                        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
                        out.push_back({static_cast<float>(dx / len * 0.3), static_cast<float>(dy / len * 0.3),
                                       static_cast<float>(dz / len * 0.3)});
                    }
            return out;
        }

        const std::vector<std::array<float, 3>>& rays() {
            static const std::vector<std::array<float, 3>> directions = makeRays(16);
            return directions;
        }

        // Hundreds of overlapping blasts make the crater anyway.
        const std::vector<std::array<float, 3>>& coarseRays() {
            static const std::vector<std::array<float, 3>> directions = makeRays(9);
            return directions;
        }

        float resistanceByName(uint16_t id) {
            float v = 1.0f;
            const std::string n = BlockRegistry::Instance().Name(id);
            const auto has = [&](const char* t) {
                return n.contains(t);
            };
            if (has("bedrock") || has("barrier") || has("command_block") || has("end_portal") ||
                has("end_gateway") || has("structure_block") || has("jigsaw") ||
                has("reinforced_deepslate") || n == "minecraft:light_block" || has("border_block") ||
                has("allow") || has("deny"))
                v = 3600000.0f;
            else if (has("obsidian") || has("ancient_debris") || has("netherite_block") ||
                     has("respawn_anchor") || has("enchanting_table") || has("ender_chest"))
                v = 1200.0f;
            else if (has("anvil"))
                v = 1200.0f;
            else if (has("water") || has("lava"))
                v = 100.0f;
            else if (has("deepslate") || has("iron_block") || has("iron_door") || has("iron_bars") ||
                     has("copper") || has("diamond_block") || has("emerald_block") || has("gold_block") ||
                     has("bell") || has("hopper") || has("cauldron") || has("lodestone") || has("crafter"))
                v = 6.0f;
            else if (has("stone") || has("cobble") || has("brick") || has("andesite") || has("diorite") ||
                     has("granite") || has("tuff") || has("basalt") || has("blackstone") ||
                     has("prismarine") || has("purpur") || has("calcite") || has("_ore") ||
                     (has("concrete") && !has("powder")) || has("terracotta") || has("quartz") ||
                     has("dripstone"))
                v = 6.0f;
            else if (has("planks") || has("_log") || has("_wood") || has("stem") || has("hyphae") ||
                     has("fence") || has("door") || has("chest") || has("barrel") || has("crafting_table") ||
                     has("bookshelf") || has("slab") || has("stairs"))
                v = 3.0f;
            else if (has("glass"))
                v = 0.3f;
            else if (has("leaves") || has("wool") || has("carpet") || has("snow") || has("cactus") ||
                     has("sponge"))
                v = 0.8f;
            else if (has("dirt") || has("grass_block") || has("sand") || has("gravel") || has("clay") ||
                     has("farmland") || has("mud") || has("podzol") || has("mycelium") || has("soul_soil") ||
                     has("netherrack"))
                v = 0.5f;
            else if (has("tnt"))
                v = 0.0f;
            else
                v = 1.0f;
            return v;
        }

        // Per block id, worked out once; read without a lock by the threads that trace.
        float blastResistance(uint16_t id) {
            const auto& catalog = BlockCatalog::Instance();
            if (const auto* item = catalog.ItemByBlockHash(BlockRegistry::Instance().Hash(id));
                item && item->custom)
                return item->custom->resistance >= 0
                           ? item->custom->resistance
                           : resistanceByName(catalog.DefaultBlock(item->custom->base));
            static std::atomic<uint8_t> known[0x10000] = {};
            static float values[0x10000];
            if (known[id].load(std::memory_order_acquire))
                return values[id];
            values[id] = resistanceByName(id);
            known[id].store(1, std::memory_order_release);
            return values[id];
        }
    }

    void BrickTable::reset(const std::vector<Blast>& blasts) {
        clear();
        bool any = false;
        int x0 = 0, x1 = 0, y0 = 0, y1 = 0, z0 = 0, z1 = 0;
        for (const Blast& b : blasts) {
            if (!b.breakBlocks)
                continue;
            const int r = static_cast<int>(std::ceil(b.power * 1.3f / 0.225f * 0.3f)) + 1;
            const int bx = static_cast<int>(std::floor(b.x)), by = static_cast<int>(std::floor(b.y)),
                      bz = static_cast<int>(std::floor(b.z));
            if (!any) {
                x0 = bx - r, x1 = bx + r, y0 = by - r, y1 = by + r, z0 = bz - r, z1 = bz + r;
                any = true;
            } else {
                x0 = std::min(x0, bx - r), x1 = std::max(x1, bx + r);
                y0 = std::min(y0, by - r), y1 = std::max(y1, by + r);
                z0 = std::min(z0, bz - r), z1 = std::max(z1, bz + r);
            }
        }
        if (!any)
            return;
        y0 = std::max(y0, kMinY);
        y1 = std::min(y1, kMinY + kHeight - 1);
        ox = x0 >> 2, oy = y0 >> 2, oz = z0 >> 2;
        sx = (x1 >> 2) - ox + 1, sy = (y1 >> 2) - oy + 1, sz = (z1 >> 2) - oz + 1;
        const size_t cells = static_cast<size_t>(sx) * static_cast<size_t>(sy) * static_cast<size_t>(sz);
        if (cells > (8u << 20)) { // blasts spread too far apart: no shared table this tick
            sx = sy = sz = 0;
            return;
        }
        if (cells > capacity) {
            states = std::make_unique<std::atomic<int8_t>[]>(cells);
            capacity = cells;
        }
        for (size_t i = 0; i < cells; i++)
            states[i].store(0, std::memory_order_relaxed);
    }

    std::vector<Block> tracedBlocks(const ChunkManager& world, const BrickTable& bricks, const Blast& blast) {
        std::vector<Block> broken;
        if (!blast.breakBlocks)
            return broken;
        const double x = blast.x, y = blast.y, z = blast.z;
        const float power = blast.power;
        const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y)),
                  cz = static_cast<int>(std::floor(z));
        const int reachBlocks = static_cast<int>(std::ceil(power * 1.3f / 0.225f * 0.3f)) + 1;
        const int chunkSpan = ((reachBlocks + 15) >> 4) * 2 + 1;
        const int baseCx = (cx >> 4) - chunkSpan / 2, baseCz = (cz >> 4) - chunkSpan / 2;
        std::vector<const ChunkColumn*> columns(static_cast<size_t>(chunkSpan * chunkSpan), nullptr);
        std::vector<uint8_t> looked(columns.size(), 0);
        const auto columnAt = [&](int bx, int bz) -> const ChunkColumn* {
            const int ix = (bx >> 4) - baseCx, iz = (bz >> 4) - baseCz;
            if (ix < 0 || iz < 0 || ix >= chunkSpan || iz >= chunkSpan)
                return world.Column(bx >> 4, bz >> 4);
            const size_t slot = static_cast<size_t>(iz * chunkSpan + ix);
            if (!looked[slot]) {
                looked[slot] = 1;
                columns[slot] = world.Column(bx >> 4, bz >> 4);
            }
            return columns[slot];
        };
        const ChunkColumn* here = columnAt(cx, cz);
        if (!here || BlockLiquid(here->Get(cx & 15, cy, cz & 15)))
            return broken; // under water the blast breaks nothing
        std::mt19937 local(blast.seed);
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        const int side = reachBlocks * 2 + 1;
        std::vector<uint8_t> seen(static_cast<size_t>(side * side * side), 0);
        // Positions are kept relative to the blast's block (small floats floor fast), and a ray
        // remembers the block of its last step: it takes about three 0.3-block steps per block.
        const float ox = static_cast<float>(x - cx), oy = static_cast<float>(y - cy),
                    oz = static_cast<float>(z - cz);
        const auto fastFloor = [](float v) {
            const int i = static_cast<int>(v);
            return v < static_cast<float>(i) ? i - 1 : i;
        };
        const auto blockAt = [&](int bx, int by, int bz, bool& outside) -> uint16_t {
            outside = false;
            if (by < kMinY || by >= kMinY + kHeight) {
                outside = true;
                return 0;
            }
            const ChunkColumn* column = columnAt(bx, bz);
            if (!column) {
                outside = true;
                return 0;
            }
            const ChunkColumn::Section& sec = column->SectionAt((by - kMinY) >> 4);
            return sec.cells
                       ? (*sec.cells)[static_cast<size_t>(CellIndex(bx & 15, (by - kMinY) & 15, bz & 15))]
                       : sec.uniform;
        };
        // 4x4x4 bricks (in world coordinates) that hold nothing but air: a ray crosses such a brick
        // in one go instead of step by step (late in a chain reaction most of what the rays cross is
        // the air earlier blasts left). The bricks of all of a tick's blasts are worked out once.
        constexpr int kBrick = 4;
        const auto emptyBrick = [&](int bx, int by, int bz) -> bool { // world block coords
            std::atomic<int8_t>* state = bricks.at(bx >> 2, by >> 2, bz >> 2);
            if (!state)
                return false;
            int8_t v = state->load(std::memory_order_relaxed);
            if (v == 0) {
                v = 1;
                const int x0 = bx & ~3, y0 = by & ~3, z0 = bz & ~3;
                for (int dy = 0; dy < 4 && v == 1; dy++)
                    for (int dz = 0; dz < 4 && v == 1; dz++)
                        for (int dx = 0; dx < 4 && v == 1; dx++) {
                            bool outside = false;
                            if (blockAt(x0 + dx, y0 + dy, z0 + dz, outside) != 0 || outside)
                                v = 2;
                        }
                state->store(v, std::memory_order_relaxed);
            }
            return v == 1;
        };
        for (const auto& ray : blast.coarse ? coarseRays() : rays()) {
            float intensity = power * (0.7f + unit(local) * 0.6f);
            float px = ox, py = oy, pz = oz;
            int lastX = INT32_MIN, lastY = 0, lastZ = 0;
            uint16_t b = 0;
            float cost = 0.0f;
            bool stop = false;
            while (intensity > 0.0f) {
                const int rx = fastFloor(px), ry = fastFloor(py), rz = fastFloor(pz);
                if (rx != lastX || ry != lastY || rz != lastZ) {
                    lastX = rx;
                    lastY = ry;
                    lastZ = rz;
                    if (emptyBrick(cx + rx, cy + ry, cz + rz)) {
                        // Steps that stay inside this brick: all air, only the distance costs.
                        const int ix = ((cx + rx) & ~(kBrick - 1)) - cx,
                                  iy = ((cy + ry) & ~(kBrick - 1)) - cy,
                                  iz = ((cz + rz) & ~(kBrick - 1)) - cz;
                        int steps = 1 << 20;
                        const auto inside = [&](float p, float d, int lo) {
                            if (d > 0.0f)
                                return static_cast<int>((static_cast<float>(lo + kBrick) - 1e-4f - p) / d);
                            if (d < 0.0f)
                                return static_cast<int>((static_cast<float>(lo) - p) / d);
                            return 1 << 20;
                        };
                        steps = std::min(
                            {steps, inside(px, ray[0], ix), inside(py, ray[1], iy), inside(pz, ray[2], iz)});
                        if (steps > 0) {
                            const int afford = static_cast<int>(intensity / 0.22500001f);
                            if (afford < steps)
                                break; // the ray dies in this brick of air
                            px += ray[0] * static_cast<float>(steps);
                            py += ray[1] * static_cast<float>(steps);
                            pz += ray[2] * static_cast<float>(steps);
                            intensity -= 0.22500001f * static_cast<float>(steps);
                            lastX = INT32_MIN;
                            continue;
                        }
                    }
                    bool outside = false;
                    b = blockAt(cx + rx, cy + ry, cz + rz, outside);
                    stop = outside;
                    cost = b != 0 ? (blastResistance(b) + 0.3f) * 0.3f : 0.0f;
                }
                if (stop)
                    break;
                if (b != 0) {
                    intensity -= cost;
                    if (intensity > 0.0f && !BlockLiquid(b)) {
                        const int lx = rx + reachBlocks, ly = ry + reachBlocks, lz = rz + reachBlocks;
                        if (lx >= 0 && ly >= 0 && lz >= 0 && lx < side && ly < side && lz < side) {
                            uint8_t& bit = seen[static_cast<size_t>((ly * side + lz) * side + lx)];
                            if (!bit) {
                                bit = 1;
                                broken.push_back({cx + rx, cy + ry, cz + rz});
                            }
                        }
                    }
                }
                px += ray[0];
                py += ray[1];
                pz += ray[2];
                intensity -= 0.22500001f;
            }
        }
        return broken;
    }
}
