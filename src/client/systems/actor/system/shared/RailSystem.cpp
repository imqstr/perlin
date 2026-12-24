#include "client/systems/actor/system/shared/RailSystem.hpp"

#include "util/Angles.hpp"

#include <array>
#include <cmath>
#include <optional>

namespace perlin::entity {
    namespace {
        // Both ends of every rail_direction, from the middle of the block.
        constexpr std::array<std::array<glm::ivec3, 2>, 10> kExits{{
            {{{0, 0, -1}, {0, 0, 1}}},
            {{{-1, 0, 0}, {1, 0, 0}}},
            {{{-1, -1, 0}, {1, 0, 0}}},
            {{{-1, 0, 0}, {1, -1, 0}}},
            {{{0, 0, -1}, {0, -1, 1}}},
            {{{0, -1, -1}, {0, 0, 1}}},
            {{{0, 0, 1}, {1, 0, 0}}},
            {{{0, 0, 1}, {-1, 0, 0}}},
            {{{0, 0, -1}, {-1, 0, 0}}},
            {{{0, 0, -1}, {1, 0, 0}}},
        }};

        struct Rail {
            glm::ivec3 block;
            int direction;
        };

        std::optional<Rail> railAt(const motion::Terrain& terrain, glm::dvec3 pos) {
            const glm::ivec3 block(glm::floor(pos));
            for (const glm::ivec3 place : {block - glm::ivec3(0, 1, 0), block}) {
                const auto direction = terrain.rail ? terrain.rail(place.x, place.y, place.z) : std::nullopt;
                if (direction && *direction >= 0 && *direction < static_cast<int>(kExits.size())) {
                    return Rail{place, *direction};
                }
            }
            return std::nullopt;
        }

        std::optional<glm::dvec3> onRail(const motion::Terrain& terrain, glm::dvec3 pos) {
            const auto rail = railAt(terrain, pos);
            if (!rail) {
                return std::nullopt;
            }
            const auto& exits = kExits[static_cast<size_t>(rail->direction)];
            const glm::dvec3 middle = glm::dvec3(rail->block) + 0.5;
            const glm::dvec3 from = middle + glm::dvec3(exits[0]) * 0.5;
            glm::dvec3 along = middle + glm::dvec3(exits[1]) * 0.5 - from;
            along.y *= 2.0;
            const double part = along.x == 0.0 ? pos.z - rail->block.z
                                : along.z == 0.0
                                    ? pos.x - rail->block.x
                                    : ((pos.x - from.x) * along.x + (pos.z - from.z) * along.z) * 2.0;
            glm::dvec3 out = from + along * part;
            out.y += along.y < 0.0 ? 1.0 : along.y > 0.0 ? 0.5 : 0.0;
            return out;
        }

        std::optional<glm::dvec3> alongRail(const motion::Terrain& terrain, glm::dvec3 pos, double offset) {
            const auto rail = railAt(terrain, pos);
            if (!rail) {
                return std::nullopt;
            }
            const auto& exits = kExits[static_cast<size_t>(rail->direction)];
            const bool slope = rail->direction >= 2 && rail->direction <= 5;
            const glm::dvec3 step(exits[1] - exits[0]);
            pos += glm::dvec3(step.x, 0.0, step.z) * (offset / std::hypot(step.x, step.z));
            pos.y = rail->block.y + (slope ? 1.0 : 0.0);
            const glm::ivec3 cell(glm::floor(pos));
            for (const auto& exit : exits) {
                if (exit.y != 0 && cell.x - rail->block.x == exit.x && cell.z - rail->block.z == exit.z) {
                    pos.y += exit.y;
                    break;
                }
            }
            return onRail(terrain, pos);
        }
    }

    void followRails(Query<Read<Transform>, ReadWrite<RailRide>> carts, Shared<BlockCollision> blocks) {
        for (const auto [actor, transform, ride] : carts.each()) {
            const bool rode = ride.onRail;
            ride.prevRailYaw = ride.railYaw;
            ride.prevRailTilt = ride.railTilt;
            const auto& terrain = blocks->terrain;
            const auto here = onRail(terrain, transform.pos);
            ride.onRail = here.has_value();
            if (!here) {
                ride.railTilt = 0.0f;
                continue;
            }
            const glm::dvec3 ahead = alongRail(terrain, transform.pos, 0.3).value_or(*here);
            const glm::dvec3 behind = alongRail(terrain, transform.pos, -0.3).value_or(*here);
            const glm::dvec3 slope = behind - ahead;
            const double length = glm::length(slope);
            if (length < 1e-4) {
                continue;
            }
            float yaw = static_cast<float>(glm::degrees(std::atan2(slope.z, slope.x)));
            float tilt = static_cast<float>(std::atan(slope.y / length) * 73.0);
            // A cart looks the same from both ends, so it never turns around where two rails meet.
            if (std::abs(math::WrapDegrees(yaw - (rode ? ride.railYaw : transform.yaw))) > 90.0f) {
                yaw = math::WrapDegrees(yaw + 180.0f);
                tilt = -tilt;
            }
            ride.railYaw = yaw;
            ride.railTilt = tilt;
            if (!rode) {
                ride.prevRailYaw = yaw;
                ride.prevRailTilt = tilt;
            }
        }
    }
}
