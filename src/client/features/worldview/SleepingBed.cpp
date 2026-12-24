#include "client/features/worldview/SleepingBed.hpp"

#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "world/level/Level.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <limits>

namespace perlin::worldview {
    namespace {
        constexpr glm::ivec3 bedSteps[] = {{0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}};
    }

    std::optional<SleepingBed> FindSleepingBed(BlockPalette& pal, const Level& level, glm::dvec3 feet,
                                               std::optional<glm::ivec3> reported, bool native) {
        const auto bedAt = [&](glm::ivec3 pos) -> std::optional<SleepingBed> {
            bool loaded = false;
            const uint16_t id = level.GetBlock(pos.x, pos.y, pos.z, loaded);
            if (!loaded || id == 0)
                return std::nullopt;
            const auto name = pal.Name(id);
            const bool straw = native && name == "minecraft:straw_bed";
            if (!straw && name != "minecraft:bed")
                return std::nullopt;
            int dir = pal.StateInt(id, "direction", 0) & 3;
            if (straw) {
                const auto facing = pal.StateString(id, "minecraft:cardinal_direction", "south");
                dir = facing == "west" ? 1 : facing == "north" ? 2 : facing == "east" ? 3 : 0;
            }
            if (pal.StateInt(id, "head_piece_bit", 0) == 0)
                pos += bedSteps[dir];
            return SleepingBed{pos, dir, straw};
        };
        if (native && reported)
            return bedAt(*reported);

        std::optional<SleepingBed> bed;
        const auto base = glm::ivec3(glm::floor(feet + glm::dvec3(0, 0.3, 0)));
        double nearest = std::numeric_limits<double>::max();
        for (int y = native ? 1 : 0; y >= -1; --y)
            for (int z = -2; z <= 2; ++z)
                for (int x = -2; x <= 2; ++x) {
                    const auto candidate = bedAt(base + glm::ivec3(x, y, z));
                    if (!candidate)
                        continue;
                    auto delta = glm::dvec3(candidate->head) + glm::dvec3(0.5, 0.5625, 0.5) - feet;
                    if (!native)
                        delta.y = 0;
                    const double distance = glm::dot(delta, delta);
                    if (distance < nearest) {
                        nearest = distance;
                        bed = candidate;
                    }
                }
        return bed;
    }

    void layInBed(BlockPalette& palette, const Level& level, entity::Entity& sleeper,
                  bool bedrockAnimations) {
        const bool native =
            !sleeper.javaEdition && entity::bedrock::UsePlayerPose(false, false, bedrockAnimations);
        if (native) {
            sleeper.bedDirection = 1; // Bedrock's sleep rotation is zero when it cannot read the bed.
        }
        const auto bed = FindSleepingBed(palette, level, sleeper.pos, sleeper.bedPosition, native);
        if (!bed) {
            return;
        }
        if (native) {
            sleeper.bedDirection = bed->direction;
            sleeper.pos = sleeper.prevPos = entity::bedrock::SleepingAnchor(bed->head, bed->straw);
            return;
        }
        sleeper.pos =
            glm::dvec3(bed->head) + glm::dvec3(0.5, 0.5625, 0.5) - glm::dvec3(bedSteps[bed->direction]) * 1.3;
        sleeper.yaw = sleeper.headYaw = static_cast<float>(bed->direction * 90 + 180);
        sleeper.pitch = 0.0f;
    }
}
