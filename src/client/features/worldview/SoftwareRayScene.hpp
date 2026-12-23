#pragma once

#include "world/level/Level.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "client/systems/renderer/SoftwareRayVolume.hpp"
#include "world/level/lighting/LightRegistry.hpp"
#include "world/level/block/Blocks.hpp"
#include "client/systems/blocks/BlockCollision.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>

namespace perlin::worldview {
    // A bounded, camera-centred snapshot of loaded block geometry. Never wait
    // for missing chunks, and never hold the world lock during material lookup.
    class SoftwareRayScene {
    public:
        SoftwareRayScene(BlockRegistry& palette, LightRegistry& lights) : palette(palette), lights(lights) {}

        void Reset() {
            if (!valid)
                return;
            valid = false;
            owner = nullptr;
            std::vector<uint16_t>().swap(raw);
            std::vector<rayvolume::Cell>().swap(pixels);
            std::vector<rayvolume::Cell>().swap(materials);
        }

        template <class Renderer>
        void Update(Renderer& renderer, const Level& level, const BlockLibrary& blocks, double x, double y,
                    double z) {
            using namespace rayvolume;
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || std::abs(x) > 1000000.0 ||
                std::abs(z) > 1000000.0 || std::abs(y) > 1000000000.0) {
                Reset();
                return;
            }
            // Keep at least 20 cells of coverage while avoiding constant
            // recentering when the camera oscillates over a section boundary.
            const auto aligned = [&](double v, int axis) {
                if (valid && v >= origin[axis] + 20 && v < origin[axis] + 44)
                    return origin[axis];
                return static_cast<int>(std::floor((v + 8.0) / 16.0)) * 16 - 32;
            };
            const std::array<int, 3> next{
                aligned(x, 0), std::clamp(aligned(y, 1), Chunk::MIN_Y, Chunk::MIN_Y + Chunk::HEIGHT - kSide),
                aligned(z, 2)};
            const uint64_t clear = level.clearCounter.load(std::memory_order_acquire);
            const uint64_t change = level.changeCounter.load(std::memory_order_acquire);
            const uint64_t material = blocks.CacheIdentity();
            const uint64_t light = lights.Generation();
            const auto now = std::chrono::steady_clock::now();
            const bool replace = !valid || owner != &level || clear != lastClear ||
                                 material != lastMaterial || light != lastLight;
            const bool shifted = next != origin;
            if (replace || shifted ||
                (change != lastChange && now - lastRefresh >= std::chrono::milliseconds(125))) {
                raw.resize(kVolumeCells);
                pixels.resize(kPixels);
                const int dx = next[0] - origin[0], dy = next[1] - origin[1], dz = next[2] - origin[2];
                struct Section {
                    bool dirty = false, present = false, uniform = false;
                    uint16_t id = 0;
                };
                std::array<Section, 64> sections{};
                const auto previousStamps = stamps;
                {
                    std::unique_lock lock(level.mutex, std::try_to_lock);
                    if (!lock || clear != level.clearCounter.load(std::memory_order_relaxed)) {
                        // Never stall rendering on a streaming writer. A prior
                        // snapshot is usable only with the same world and assets.
                        if (!replace && clear == level.clearCounter.load(std::memory_order_relaxed))
                            Publish(renderer);
                        return;
                    }
                    for (int cz = 0; cz < 4; ++cz) {
                        for (int cx = 0; cx < 4; ++cx) {
                            const auto it = level.chunks.find({next[0] / 16 + cx, next[2] / 16 + cz});
                            const bool ready =
                                it != level.chunks.end() && !it->second.streaming && !it->second.lodOnly;
                            const Stamp stamp{ready ? it->second.version : 0,
                                              ready ? it->second.incarnation : 0, ready};
                            const int px = cx + dx / 16, pz = cz + dz / 16;
                            const bool reuse = !replace && px >= 0 && px < 4 && pz >= 0 && pz < 4 &&
                                               previousStamps[pz * 4 + px] == stamp;
                            stamps[cz * 4 + cx] = stamp;
                            for (int sy = 0; sy < 4; ++sy) {
                                if (reuse && sy + dy / 16 >= 0 && sy + dy / 16 < 4)
                                    continue;
                                auto& section = sections[(sy * 4 + cz) * 4 + cx];
                                section.dirty = true;
                                if (!ready)
                                    continue;
                                section.present = true;
                                const auto& chunk = it->second;
                                const int baseY = next[1] + sy * 16;
                                section.uniform =
                                    chunk.SectionUniform((baseY - Chunk::MIN_Y) / 16, section.id);
                                if (!section.uniform)
                                    for (int yRow = 0; yRow < 16; ++yRow)
                                        chunk.CopyRows(baseY + yRow, 0, 16, 0, 16,
                                                       raw.data() + Index(cx * 16, sy * 16 + yRow, cz * 16),
                                                       kSide);
                            }
                        }
                    }
                    lastChange = level.changeCounter.load(std::memory_order_relaxed);
                }
                Changes pending;
                if (replace || shifted)
                    pending.geometry.Include(0, kVolumeCells);
                if (replace) {
                    sources = {};
                    materials.assign(kMaterials, Cell{0, 0, 0, 1});
                    pending.materials.Include(kVolumeCells, kLightStart - kVolumeCells);
                } else if (shifted)
                    MoveOverlap(pixels.data(), sources, dx, dy, dz);
                origin = next;
                const auto resolve = [&](uint16_t id) {
                    auto& cached = materials[id];
                    if (cached[3] == 1) {
                        const auto index = MaterialIndex(id);
                        cached = Classify(id, blocks, pixels.data() + index);
                        pending.materials.Include(index, kMaterialTexels);
                    }
                    return cached;
                };
                for (int i = 0; i < 64; ++i) {
                    const auto& section = sections[i];
                    if (!section.dirty)
                        continue;
                    const int x0 = (i % 4) * 16, z0 = (i / 4 % 4) * 16, y0 = (i / 16) * 16;
                    for (int by = y0 / 4; by < y0 / 4 + 4; ++by)
                        for (int bz = z0 / 4; bz < z0 / 4 + 4; ++bz)
                            std::fill_n(sources.data() + LightIndex(x0 / 4, by, bz), 4, Cell{});
                    const bool uniform = section.uniform || !section.present;
                    Cell fill = section.present ? resolve(section.id) : Encode(CellKind::Unknown);
                    if (ClearForRays(fill[3]))
                        fill = Encode(CellKind::EmptyBrick);
                    bool changed = replace || shifted;
                    for (int yRow = y0; yRow < y0 + 16; ++yRow) {
                        for (int zRow = z0; zRow < z0 + 16; ++zRow) {
                            const size_t row = Index(x0, yRow, zRow);
                            if (uniform && !fill[2]) {
                                auto* dst = pixels.data() + row;
                                if (!changed)
                                    changed = !std::all_of(dst, dst + 16, [&](Cell c) {
                                        return c == fill;
                                    });
                                std::fill_n(dst, 16, fill);
                                continue;
                            }
                            for (int xRow = 0; xRow < 16; ++xRow) {
                                const auto cell = uniform ? fill : resolve(raw[row + xRow]);
                                if (cell[2])
                                    ConsiderLight(sources, x0 + xRow, yRow, zRow, cell);
                                auto& old = pixels[row + xRow];
                                if (!changed && old != cell &&
                                    !(old[3] == static_cast<uint8_t>(CellKind::EmptyBrick) &&
                                      ClearForRays(cell[3])))
                                    changed = true;
                                old = cell;
                            }
                        }
                    }
                    if (!uniform)
                        MarkEmptyBricks(pixels.data(), x0, z0, y0, y0 + 16);
                    if (changed)
                        pending.geometry.Include(Index(0, y0, 0), 16 * kSide * kSide);
                }
                if (pending.geometry.Count()) {
                    LightGrid selected{};
                    BuildLightGrid(sources, selected.data());
                    if (replace ||
                        !std::equal(selected.begin(), selected.end(), pixels.data() + kLightStart)) {
                        std::copy(selected.begin(), selected.end(), pixels.data() + kLightStart);
                        pending.lights.Include(kLightStart, kLights);
                    }
                    changes = pending;
                    ++revision;
                }
                valid = true;
                owner = &level;
                lastClear = clear;
                lastMaterial = material;
                lastLight = light;
                lastRefresh = now;
            }
            Publish(renderer);
        }

    private:
        rayvolume::Changes changes;
        template <class Renderer> void Publish(Renderer& renderer) const {
            static_assert(sizeof(rayvolume::Cell) == 4);
            renderer.SetRayVolume(origin, revision,
                                  {reinterpret_cast<const uint8_t*>(pixels.data()), rayvolume::kBytes},
                                  &changes);
        }

        BlockRegistry& palette;
        LightRegistry& lights;

        rayvolume::Cell Classify(uint16_t id, const BlockLibrary& blocks, rayvolume::Cell* material) {
            using namespace rayvolume;
            if (!id)
                return Encode(CellKind::Empty);
            const auto name = palette.Name(id);
            if (name == "minecraft:air" || name == "minecraft:cave_air" || name == "minecraft:void_air")
                return Encode(CellKind::Empty);
            // A reflected ray can originate in a water cell. Water is
            // transmissive for this opaque-geometry visibility approximation.
            if (name == "minecraft:water" || name == "minecraft:flowing_water")
                return Encode(CellKind::Transmissive);
            const auto& app = blocks.Look(id);
            const auto props = lights.Resolve(id);
            const bool leaves =
                app.shape == BlockAppearance::Shape::Cube &&
                (name.ends_with("_leaves") || name == "minecraft:leaves" || name == "minecraft:leaves2");
            if (name == "minecraft:glass" || name.ends_with("_stained_glass") ||
                name == "minecraft:stained_glass" || name.ends_with("_glass_pane") ||
                name == "minecraft:glass_pane")
                return Encode(CellKind::Transmissive);
            if (app.side < 0 || app.side >= 8192 || (app.cutout && !leaves))
                return Encode(CellKind::Unknown);
            const auto tile = [&](int value) -> unsigned {
                return static_cast<unsigned>(value >= 0 && value < 8192 ? value : app.side);
            };
            const auto byte = [](float v) -> uint8_t {
                return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
            };
            const auto t = tile(app.top), s = tile(app.side), b = tile(app.bottom);
            material[0] = {static_cast<uint8_t>(t), static_cast<uint8_t>(t >> 8), static_cast<uint8_t>(s),
                           static_cast<uint8_t>(s >> 8)};
            material[1] = {static_cast<uint8_t>(b), static_cast<uint8_t>(b >> 8), byte(app.tintR),
                           byte(app.tintG)};
            material[2] = {byte(app.tintB),
                           static_cast<uint8_t>((app.tintTop ? 1 : 0) | (app.tintSide ? 2 : 0) |
                                                (app.tintBottom ? 4 : 0)),
                           0, 0};
            const auto& maps = blocks.RayMaterials();
            const auto emission =
                std::max({unsigned(props.emission), maps.Emission(t), maps.Emission(s), maps.Emission(b)});
            if (leaves)
                return Encode(CellKind::Foliage, id, emission);
            // Encode only exact half-cell stair geometry. Other shapes keep the
            // unknown marker so a ray cannot turn them into invented full blocks.
            if (name.starts_with("minecraft:") && name.ends_with("_stairs")) {
                const auto& shape = LevelCollision::ShapeOf(id);
                unsigned mask = 0;
                if (shape.randomOffset || shape.fluid)
                    return Encode(CellKind::Unknown);
                for (const auto& b : shape.boxes) {
                    const auto half = [](double a) {
                        return a == 0 || a == 0.5 || a == 1;
                    };
                    if (!half(b.x0) || !half(b.y0) || !half(b.z0) || !half(b.x1) || !half(b.y1) ||
                        !half(b.z1))
                        return Encode(CellKind::Unknown);
                    for (int iy = int(2 * b.y0); iy < 2 * b.y1; ++iy)
                        for (int iz = int(2 * b.z0); iz < 2 * b.z1; ++iz)
                            for (int ix = int(2 * b.x0); ix < 2 * b.x1; ++ix)
                                mask |= 1u << (ix + 2 * iz + 4 * iy);
                }
                if (!mask || mask == 255)
                    return Encode(CellKind::Unknown);
                material[2][2] = static_cast<uint8_t>(mask);
                return Encode(CellKind::Steps, id, emission);
            }
            bool full = app.shape == BlockAppearance::Shape::Cube && props.opacity == 15;
            if (full)
                if (const auto* mask = lights.Occlusion(id))
                    for (int face = 0; face < 6; ++face)
                        full = full && mask->Full(face);
            if (name.starts_with("minecraft:") && name.ends_with("_slab")) {
                const auto& shape = LevelCollision::ShapeOf(id);
                if (shape.boxes.size() == 1 && !shape.randomOffset && !shape.fluid) {
                    const auto& b = shape.boxes.front();
                    if (b.x0 == 0 && b.z0 == 0 && b.x1 == 1 && b.z1 == 1) {
                        if (b.y0 == 0 && b.y1 == 0.5)
                            return Encode(CellKind::LowerSlab, id, emission);
                        if (b.y0 == 0.5 && b.y1 == 1)
                            return Encode(CellKind::UpperSlab, id, emission);
                        full = full && b.y0 == 0 && b.y1 == 1;
                    } else
                        full = false;
                } else
                    full = false;
            }
            if (full)
                return Encode(CellKind::Solid, id, emission);
            return Encode(CellKind::Unknown);
        }
        struct Stamp {
            uint64_t version = 0, incarnation = 0;
            bool ready = false;
            bool operator==(const Stamp&) const = default;
        };
        std::array<Stamp, 16> stamps{};
        bool valid = false;
        const Level* owner = nullptr;
        uint64_t lastClear = 0, lastChange = 0, lastMaterial = 0, lastLight = 0, revision = 0;
        std::array<int, 3> origin{};
        std::chrono::steady_clock::time_point lastRefresh{};
        rayvolume::LightGrid sources{};
        std::vector<uint16_t> raw;
        std::vector<rayvolume::Cell> pixels;
        std::vector<rayvolume::Cell> materials;
    };
}
