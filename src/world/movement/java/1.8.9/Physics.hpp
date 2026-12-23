#pragma once
#include <unordered_map>
#include "world/movement/PlayerPhysics.hpp"
#include "util/JavaBorderBounds.hpp"
#include <algorithm>
#include <array>
#include <numbers>
#include <cmath>
#include <vector>
#include <optional>
#include <string_view>

namespace perlin::physics::java189 {
    constexpr double kEyeHeight = 1.62f;
    constexpr double kSneakEyeHeight = 1.62f - 0.08f; // EntityPlayer.getEyeHeight, in float
    constexpr double kHeight = 1.8f;
    constexpr double kHalfWidth = 0.6f / 2.0;
    constexpr double kStep = 0.6f;
    // Timer.updateTimer extracts every elapsed 20 Hz tick, retains the fractional
    // tick, and runs at most ten. Unlike Bedrock this is independent of frame rate.
    inline int AdvanceTickClock(double& remainder, double seconds) {
        if (!std::isfinite(seconds))
            return 0;
        remainder += std::clamp(seconds, 0.0, 1.0);
        const int elapsed = static_cast<int>(std::floor(remainder / kTickSeconds + 1e-9));
        remainder = std::max(0.0, remainder - elapsed * kTickSeconds);
        return std::min(elapsed, 10);
    }
    // The blocks around a player during one tick. Each lookup in the level takes a lock.
    class TickBlocks final : public World {
    public:
        explicit TickBlocks(const World* source) : source(source) {}
        BlockShape Query(int x, int y, int z) const override {
            if (y < -64 || y >= 320)
                return {};
            const uint64_t key = (uint64_t(uint32_t(x) & 0x3ffffffu) << 38) |
                                 (uint64_t(uint32_t(z) & 0x3ffffffu) << 12) | uint64_t(y & 4095);
            if (auto it = cells.find(key); it != cells.end())
                return it->second;
            return cells.emplace(key, source->CollisionQuery(x, y, z)).first->second;
        }
        bool CollisionChunkReady(int x, int z) const override {
            const uint64_t key = (uint64_t(uint32_t(x)) << 32) | uint32_t(z);
            if (auto it = columns.find(key); it != columns.end())
                return it->second;
            return columns.emplace(key, source->CollisionChunkReady(x, z)).first->second;
        }

    private:
        const World* source;
        mutable std::unordered_map<uint64_t, BlockShape> cells;
        mutable std::unordered_map<uint64_t, bool> columns;
    };
    // Cells outside the world border are solid for a body inside it. A body outside can move back in.
    class BorderedWorld final : public World {
    public:
        BorderedWorld(const World& blocks, java::BorderBounds border, double x, double z, bool& outside,
                      const std::vector<Box>& entities)
            : blocks(blocks), border(border), x(x), z(z), outside(outside), entities(entities) {}
        BlockShape Query(int cx, int cy, int cz) const override {
            return blocks.CollisionQuery(cx, cy, cz);
        }
        BlockShape CollisionQuery(int cx, int cy, int cz) const override {
            const bool inside = border.ContainsForCollision(x, z, outside);
            outside = !inside;
            if (inside && !border.ContainsCell(cx, cz)) {
                BlockShape s;
                s.isAir = false;
                s.javaNormalCube = s.javaMaterialSolid = true;
                s.boxes.push_back({0, 0, 0, 1, 1, 1});
                return s;
            }
            return Query(cx, cy, cz);
        }
        bool CollisionChunkReady(int cx, int cz) const override {
            return blocks.CollisionChunkReady(cx, cz);
        }
        const std::vector<Box>* CollisionEntityBoxes() const override {
            return &entities;
        }

    private:
        const World& blocks;
        java::BorderBounds border;
        double x, z;
        bool& outside;
        const std::vector<Box>& entities;
    };
    inline Box Body(const State& s) {
        if (s.hasBox)
            return s.box;
        return {s.x - kHalfWidth, s.y, s.z - kHalfWidth, s.x + kHalfWidth, s.y + s.collisionHeight,
                s.z + kHalfWidth};
    }
    inline bool Intersects(const Box& a, const Box& b) {
        return a.x1 > b.x0 && a.x0 < b.x1 && a.y1 > b.y0 && a.y0 < b.y1 && a.z1 > b.z0 && a.z0 < b.z1;
    }
    inline Box Offset(const Box& b, double x, double y, double z) {
        return {b.x0 + x, b.y0 + y, b.z0 + z, b.x1 + x, b.y1 + y, b.z1 + z};
    }
    inline Box Expand(Box b, double x, double y, double z) {
        (x < 0 ? b.x0 : b.x1) += x;
        (y < 0 ? b.y0 : b.y1) += y;
        (z < 0 ? b.z0 : b.z1) += z;
        return b;
    }
    // MathHelper 1.8 uses a 65536-entry table built from double-precision sine.
    inline const std::array<float, 65536>& JavaSineTable() {
        static const auto table = [] {
            std::array<float, 65536> a{};
            for (size_t i = 0; i < a.size(); ++i)
                a[i] = static_cast<float>(std::sin(double(i) * std::numbers::pi * 2.0 / 65536.0));
            return a;
        }();
        return table;
    }
    inline uint16_t TrigIndex(float n) {
        if (std::isnan(n))
            return 0;
        if (n >= 2147483648.f)
            return static_cast<uint16_t>(INT32_MAX);
        if (n <= -2147483648.f)
            return static_cast<uint16_t>(INT32_MIN);
        return static_cast<uint16_t>(static_cast<int32_t>(n));
    }
    inline float JavaSin(float rad) {
        return JavaSineTable()[TrigIndex(rad * 10430.378f)];
    }
    inline float JavaCos(float rad) {
        return JavaSineTable()[TrigIndex(rad * 10430.378f + 16384.f)];
    }
    inline int Floor(double x) {
        return static_cast<int>(std::floor(x));
    }
    template <class W, class Visit>
    inline bool VisitCollision(const W& w, const Box& region, Visit visit, bool ignoreLilyPads = false) {
        for (int x = Floor(region.x0); x <= Floor(region.x1); ++x)
            for (int z = Floor(region.z0); z <= Floor(region.z1); ++z) {
                if (!w.CollisionColumnPresent(x, z))
                    continue;
                for (int y = std::max(0, Floor(region.y0) - 1); y <= std::min(255, Floor(region.y1)); ++y) {
                    const auto& shape = w.CollisionQuery(x, y, z);
                    if (shape.Empty() || (ignoreLilyPads && shape.javaLilyPad))
                        continue;
                    auto shift = shape.OffsetAt(x, y, z);
                    for (const auto& box : shape.boxes) {
                        auto b = Offset(box, x + shift.x, y + shift.y, z + shift.z);
                        if (Intersects(region, b) && visit(b))
                            return true;
                    }
                }
            }
        if (const auto* entities = w.CollisionEntityBoxes())
            for (const auto& b : *entities)
                if (Intersects(region, b) && visit(b))
                    return true;
        return false;
    }
    template <class W>
    inline std::vector<Box> Collision(const W& w, const Box& region, bool ignoreLilyPads = false) {
        std::vector<Box> boxes;
        VisitCollision(
            w, region,
            [&](const Box& b) {
                boxes.push_back(b);
                return false;
            },
            ignoreLilyPads);
        return boxes;
    }
    template <class W> inline bool AnyCollision(const W& w, const Box& region) {
        return VisitCollision(w, region, [](const Box&) {
            return true;
        });
    }
    // Protocol 47 Entity.getCollisionBoundingBox is null for living entities and
    // minecarts. Boats return their own AABB; EntityLivingBase's push loop runs
    // only on the logical server. Do not predict mob pushes on the client.
    inline std::optional<Box> SolidEntityBox(std::string_view type, double x, double y, double z,
                                             bool modern = false) {
        if (type != "minecraft:boat")
            return std::nullopt;
        const double halfWidth = modern ? 1.375f / 2.0f : 1.5f / 2.0f;
        const double height = modern ? .5625f : .6f;
        return Box{x - halfWidth, y, z - halfWidth, x + halfWidth, y + height, z + halfWidth};
    }
    inline double Clip(const Box& obstacle, const Box& moving, double delta, int axis) {
        const double lo[3] = {moving.x0, moving.y0, moving.z0}, hi[3] = {moving.x1, moving.y1, moving.z1};
        const double a[3] = {obstacle.x0, obstacle.y0, obstacle.z0},
                     b[3] = {obstacle.x1, obstacle.y1, obstacle.z1};
        for (int i = 0; i < 3; i++)
            if (i != axis && (hi[i] <= a[i] || lo[i] >= b[i]))
                return delta;
        if (delta > 0 && hi[axis] <= a[axis])
            delta = std::min(delta, a[axis] - hi[axis]);
        if (delta < 0 && lo[axis] >= b[axis])
            delta = std::max(delta, b[axis] - lo[axis]);
        return delta;
    }
    struct Travel {
        Box box;
        double x = 0, y = 0, z = 0;
    };
    inline Travel Slide(Box box, double x, double y, double z, const std::vector<Box>& boxes) {
        for (const auto& b : boxes)
            y = Clip(b, box, y, 1);
        box = Offset(box, 0, y, 0);
        for (const auto& b : boxes)
            x = Clip(b, box, x, 0);
        box = Offset(box, x, 0, 0);
        for (const auto& b : boxes)
            z = Clip(b, box, z, 2);
        box = Offset(box, 0, 0, z);
        return {box, x, y, z};
    }
    inline double TowardsZero(double v, double step) {
        return std::abs(v) < step ? 0.0 : v > 0 ? v - step : v + step;
    }
    struct Flow {
        double x = 0, y = 0, z = 0;
    };
    // Vec3.normalize uses MathHelper.sqrt_double, which returns a float.
    inline Flow Normalize(Flow f) {
        const double n = static_cast<float>(std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z));
        return n < 1e-4 ? Flow{} : Flow{f.x / n, f.y / n, f.z / n};
    }
    inline int WaterDecay(const BlockShape& b) {
        return b.fluid == 1 ? (b.fluidDepth >= 8 ? 0 : b.fluidDepth) : -1;
    }
    template <class W> inline Flow WaterFlow(const W& w, int x, int y, int z, uint8_t depth) {
        Flow result;
        constexpr int dirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        const int decay = depth >= 8 ? 0 : depth;
        bool fallingWall = false;
        for (const auto& d : dirs) {
            const auto& neighbor = w.Query(x + d[0], y, z + d[1]);
            int n = WaterDecay(neighbor), delta = 0;
            const bool solid = neighbor.javaMaterialSolid;
            if (n < 0 && !solid) {
                const auto& below = w.Query(x + d[0], y - 1, z + d[1]);
                n = WaterDecay(below);
                if (n >= 0)
                    delta = n - (decay - 8);
            } else if (n >= 0)
                delta = n - decay;
            result.x += d[0] * delta;
            result.z += d[1] * delta;
            if (depth >= 8) {
                const auto above = w.Query(x + d[0], y + 1, z + d[1]);
                const auto wall = [](const BlockShape& b) {
                    return b.fluid != 1 && b.javaMaterialSolid && !b.javaIceMaterial;
                };
                fallingWall |= wall(neighbor) || wall(above);
            }
        }
        if (fallingWall) {
            result = Normalize(result);
            result.y -= 6;
        }
        return Normalize(result);
    }
    // S12 replaces motion; S27 explosion motion is additive. Neither changes
    // contact flags, the collision box or the jump timer.
    inline void ApplyVelocity(State& s, const std::array<double, 3>& velocity, bool additive) {
        s.vx = (additive ? s.vx : 0.0) + velocity[0];
        s.vy = (additive ? s.vy : 0.0) + velocity[1];
        s.vz = (additive ? s.vz : 0.0) + velocity[2];
    }
    inline void ApplyPositionCorrection(State& s, double x, double y, double z, uint8_t relativeAxes) {
        s.x = x;
        s.y = y;
        s.z = z;
        s.hasBox = false;
        if (!(relativeAxes & 1))
            s.vx = 0;
        if (!(relativeAxes & 2))
            s.vy = 0;
        if (!(relativeAxes & 4))
            s.vz = 0;
        // S08 changes the position, box, and selected motion components only.
        // onGround, collision flags, jump delay, web state and fallDistance survive.
    }
}
