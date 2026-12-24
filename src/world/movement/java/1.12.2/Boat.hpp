#pragma once

#include "world/movement/java/1.8.9/Physics.hpp"
#include <limits>

namespace perlin::physics::java1122 {
    constexpr double kBoatWidth = 1.375, kBoatHeight = .5625;

    enum class BoatMedium { Unknown, Air, Land, Water, Submerged, FlowingWater };

    struct BoatContact {
        BoatMedium medium = BoatMedium::Air;
        double surface = 0;
        float slipperiness = 0;
    };

    inline Box BoatHull(double x, double y, double z) {
        constexpr double half = kBoatWidth / 2;
        return {x - half, y, z - half, x + half, y + kBoatHeight, z + half};
    }
    template <class W>
    inline float BoatWaterHeight(const W& world, int x, int y, int z, const BlockShape& cell) {
        if ((cell.fluidDepth & 7) == 0 && world.Query(x, y + 1, z).fluid == 1)
            return 1.f;
        return cell.fluidLevel;
    }
    template <class W>
    inline double BoatWaterSurface(const W& world, int x, int y, int z, const BlockShape& cell) {
        return double(float(y) + BoatWaterHeight(world, x, y, z, cell));
    }
    template <class W> inline double BoatWaterLevelAbove(const Box& hull, double fallSpeed, const W& world) {
        const int end = static_cast<int>(std::ceil(hull.y1 - fallSpeed));
        // Legitimate boat motion crosses only a few layers; limit work on corrupt positions.
        const int start = java189::Floor(hull.y1);
        for (int y = start; y < end && y < start + 256; ++y) {
            float height = 0;
            for (int x = java189::Floor(hull.x0); x < std::ceil(hull.x1) && height < 1.f; ++x)
                for (int z = java189::Floor(hull.z0); z < std::ceil(hull.z1) && height < 1.f; ++z) {
                    const auto cell = world.Query(x, y, z);
                    if (cell.fluid == 1)
                        height = std::max(height, BoatWaterHeight(world, x, y, z, cell));
                }
            if (height < 1.f)
                return double(float(y) + height);
        }
        return double(end + 1);
    }
    template <class W> inline BoatContact SenseBoat(const Box& box, const W& world) {
        BoatContact out;
        const double top = box.y1 + .001;
        using java189::Floor;
        for (int x = Floor(box.x0); x < std::ceil(box.x1); ++x)
            for (int z = Floor(box.z0); z < std::ceil(box.z1); ++z)
                for (int y = Floor(box.y1); y < std::ceil(top); ++y) {
                    const auto cell = world.Query(x, y, z);
                    if (cell.fluid != 1 || BoatWaterSurface(world, x, y, z, cell) <= top)
                        continue;
                    out.medium = cell.fluidDepth == 0 ? BoatMedium::Submerged : BoatMedium::FlowingWater;
                    out.surface = box.y1;
                    if (out.medium == BoatMedium::FlowingWater)
                        return out;
                }
        if (out.medium == BoatMedium::Submerged)
            return out;
        out.surface = -std::numeric_limits<double>::infinity();
        for (int x = Floor(box.x0); x < std::ceil(box.x1); ++x)
            for (int z = Floor(box.z0); z < std::ceil(box.z1); ++z)
                for (int y = Floor(box.y0); y < std::ceil(box.y0 + .001); ++y) {
                    const auto cell = world.Query(x, y, z);
                    if (cell.fluid != 1)
                        continue;
                    const auto surface = BoatWaterSurface(world, x, y, z, cell);
                    out.surface = std::max(out.surface, surface);
                    if (surface > box.y0)
                        out.medium = BoatMedium::Water;
                }
        if (out.medium == BoatMedium::Water)
            return out;
        // Average slipperiness of blocks touching a thin slice immediately below the hull.
        const Box below{box.x0, box.y0 - .001, box.z0, box.x1, box.y0, box.z1};
        float total = 0;
        int count = 0;
        for (int x = Floor(below.x0); x <= Floor(below.x1); ++x)
            for (int z = Floor(below.z0); z <= Floor(below.z1); ++z)
                for (int y = Floor(below.y0) - 1; y <= Floor(below.y1); ++y) {
                    const auto cell = world.Query(x, y, z);
                    if (cell.javaLilyPad)
                        continue;
                    for (const auto& shape : cell.boxes)
                        if (java189::Intersects(below, shape.Offset(x, y, z))) {
                            total += cell.friction;
                            ++count;
                            break;
                        }
                }
        if (count) {
            out.medium = BoatMedium::Land;
            out.slipperiness = total / float(count);
        }
        return out;
    }
    inline std::array<double, 3> BoatSeat(const std::array<double, 3>& boat, float yaw, int index,
                                          int count) {
        const float offset = count > 1 ? (index == 0 ? .2f : -.6f) : 0.f;
        const float angle = -yaw * .017453292f - 1.5707964f;
        return {boat[0] + double(offset) * java189::JavaCos(angle), boat[1] + double(float(-.1 - .35)),
                boat[2] - double(offset) * java189::JavaSin(angle)};
    }
}
