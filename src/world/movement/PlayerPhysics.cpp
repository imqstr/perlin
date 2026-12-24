#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/PhysicsNumerics.hpp"
#include "world/movement/PlayerCollision.hpp"
#include "world/movement/FluidState.hpp"

#include <cmath>
#include <vector>

namespace perlin::physics {
    MoveVector ProcessMoveInput(float forward, float strafe, bool sneaking, bool inWater,
                                float itemUseModifier, float sneakScale) {
        const float lengthSq = forward * forward + strafe * strafe;
        if (lengthSq > 1.0f) {
            const float length = std::sqrt(lengthSq);
            forward /= length;
            strafe /= length;
        }
        if (sneaking && !inWater) {
            forward *= sneakScale;
            strafe *= sneakScale;
        }
        const float useScale = itemUseModifier * itemUseModifier;
        return {forward * useScale, strafe * useScale};
    }

    float ClampAttribute(float value, float min, float max,
                         const std::vector<AttributeModifierValue>& modifiers) {
        float cap = max;
        for (const auto& m : modifiers)
            if (m.operation == 3)
                cap = std::fmin(m.amount, cap);
        return cap < value ? cap : std::fmax(value, min);
    }

    float RecalculateAttribute(const std::array<float, 3>& base,
                               const std::vector<AttributeModifierValue>& modifiers, float current,
                               std::array<float, 2>& limits) {

        std::array<float, 3> added = base;
        for (const auto& m : modifiers)
            if (m.operation == 0 && m.operand >= 0 && m.operand < 3)
                added[m.operand] = m.amount + added[m.operand];
        std::array<float, 3> total = added;
        for (const auto& m : modifiers)
            if (m.operation == 1 && m.operand >= 0 && m.operand < 3) {
                const float scaled = added[m.operand] * m.amount;
                total[m.operand] = scaled + total[m.operand];
            }
        for (const auto& m : modifiers)
            if (m.operation == 2 && m.operand >= 0 && m.operand < 3) {
                const float factor = m.amount + 1.0f;
                total[m.operand] = factor * total[m.operand];
            }
        limits = {total[0], total[1]};

        const float value = !modifiers.empty() && !(total[2] != base[2]) ? current : total[2];
        return ClampAttribute(value, limits[0], limits[1], modifiers);
    }

    namespace {
        double BoxCentre(double lo, double hi) {
            return (static_cast<float>(lo) + static_cast<float>(hi)) * 0.5f;
        }
    }

    Box BoundingBox(const State& s, bool sneaking) {
        const float half = (s.bodySize ? (*s.bodySize)[0] : static_cast<float>(kWidth)) * 0.5f;
        const float x = static_cast<float>(s.x), y = static_cast<float>(s.y), z = static_cast<float>(s.z);
        const float h = static_cast<float>(s.Height(sneaking));
        if (s.hasBox && BoxCentre(s.box.x0, s.box.x1) == static_cast<float>(s.x) &&
            BoxCentre(s.box.z0, s.box.z1) == static_cast<float>(s.z) && static_cast<float>(s.box.y0) == y) {
            Box b = s.box;
            b.y1 = static_cast<double>(y + h);
            return b;
        }
        return {static_cast<double>(x - half), static_cast<double>(y),     static_cast<double>(z - half),
                static_cast<double>(x + half), static_cast<double>(y + h), static_cast<double>(z + half)};
    }

    BlockShape FeetBlock(const State& state, const World& world) {
        return world.Query(static_cast<int>(std::floor(state.x)), static_cast<int>(std::floor(state.y)),
                           static_cast<int>(std::floor(state.z)));
    }

    bool TouchesFluid(const World& world, const Box& box, uint32_t material) {
        return bds::CollectLiquidCells(
            collision::CollisionBox(box), material, false,
            [&](bds::BlockPosition position) {
                return FluidMaterial(world.Query(position[0], position[1], position[2]));
            },
            [](bds::BlockPosition, uint8_t) {});
    }

    uint32_t FluidAround(const World& world, const Box& body) {
        const auto bounds = bds::MakeLiquidQueryBounds(collision::CollisionBox(body));
        struct Cell {
            bds::BlockPosition at;
            uint32_t material;
        };
        // Both boxes cover almost the same blocks, at most twelve around a player.
        std::array<Cell, 12> known;
        size_t count = 0;
        const auto read = [&](const bds::BlockPosition& at) {
            for (size_t i = 0; i < count; ++i) {
                if (known[i].at == at) {
                    return known[i].material;
                }
            }
            const uint32_t material = FluidMaterial(world.Query(at[0], at[1], at[2]));
            if (count < known.size()) {
                known[count++] = {at, material};
            }
            return material;
        };
        const auto touches = [&](const bds::CollisionBox& box, uint32_t material) {
            return bds::CollectLiquidCells(box, material, false, read, [](bds::BlockPosition, uint8_t) {});
        };
        const bool lava = touches(bounds.lava, kLavaMaterial);
        const bool water = touches(bounds.water, kWaterMaterial);
        return bds::SelectFluidMaterial(water, lava);
    }
}
