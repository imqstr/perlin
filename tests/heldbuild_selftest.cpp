#include "client/systems/player/HeldBuild.hpp"
#include "client/systems/blocks/BlockUse.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>

using namespace perlin;

static int checks = 0, failures = 0;
#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        ++checks;                                                                                            \
        if (!(condition)) {                                                                                  \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition);                                \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

constexpr physics::Box kCube{0, 0, 0, 1, 1, 1};
constexpr physics::Box kSlab{0, 0, 0, 1, 0.5, 1};

int main() {
    {
        CHECK(blockuse::VanillaUseTicks("minecraft:crossbow", false) == 25);
        CHECK(blockuse::VanillaUseTicks("minecraft:crossbow", false, -1) == 25);
        CHECK(blockuse::VanillaUseTicks("minecraft:crossbow", false, 1) == 20);
        CHECK(blockuse::VanillaUseTicks("minecraft:crossbow", false, 2) == 15);
        CHECK(blockuse::VanillaUseTicks("minecraft:crossbow", false, 3) == 10);
        CHECK(blockuse::VanillaUseTicks("minecraft:crossbow", false, 5) == 0);
        CHECK(blockuse::VanillaUseTicks("minecraft:crossbow", false, 6) == -5);
        CHECK(blockuse::VanillaUseTicks("minecraft:crossbow", false, std::numeric_limits<int32_t>::max()) ==
              -2147483618);
        CHECK(blockuse::VanillaUseTicks("minecraft:bow", false, 3) == 72000);
        CHECK(blockuse::VanillaUseTicks("minecraft:apple", true, 3) == 32);
        CHECK(blockuse::VanillaUseTicks("minecraft:dried_kelp", true) == 16);
        CHECK(blockuse::VanillaUseTicks("minecraft:honey_bottle", true) == 40);
    }
    {
        constexpr int64_t ms = 1000000;
        heldbuild::HeldBuild build;
        heldbuild::Hit hit{true, {{0, 0, 0}, 5}, {1, 0.5f, 0.5f}};
        const auto solid = [](glm::ivec3) {
            return false;
        };
        const glm::vec3 eye{0.5f, 2, 0.5f}, movement{0.2f, 0, 0};
        build.Start(20, true);
        build.Built({1, 0, 0}, true, false, 1000 * ms, false);

        // Without a line the delay is 300 ms. An early poll must not consume the tick.
        CHECK(!build.Next(hit, eye, movement, movement, false, 1300 * ms - 1, 26, solid));
        CHECK(!build.Next(hit, eye, movement, movement, false, 1300 * ms, 26, solid));
        const auto repeat = build.Next(hit, eye, movement, movement, false, 1300 * ms + 1, 26, solid);
        CHECK(repeat && repeat->support == glm::ivec3(1, 0, 0) && repeat->face == 5);
        if (repeat)
            build.Built({2, 0, 0}, true, false, 1300 * ms + 1, true);

        CHECK(!build.Next(hit, eye, movement, movement, false, 1310 * ms, 26, solid));

        hit.point = {3.5f, 0.5f, 0.5f};
        CHECK(!build.Next(hit, eye, movement, movement, false, 1480 * ms, 28, solid));
        const auto line = build.Next(hit, eye, movement, movement, false, 1481 * ms, 29, solid);
        CHECK(line && line->support == glm::ivec3(2, 0, 0) && line->face == 5);
        if (line)
            build.Built({3, 0, 0}, true, false, 1481 * ms, true);
        hit.point = {1, 0.5f, 0.5f};
        CHECK(!build.Next(hit, eye, movement, movement, false, 2050 * ms, 30, solid));
        build.Stop();

        build.Start(40, false);
        hit.target = {{10, 0, 0}, 1};
        hit.point = {10.5f, 1, 0.5f};
        CHECK(!build.Next(hit, eye, {}, {}, false, 2000 * ms, 40, solid));
        const auto retry = build.Next(hit, eye, {}, {}, false, 2000 * ms, 41, solid);
        CHECK(retry && retry->support == hit.target.support && retry->face == 1);
        if (retry)
            build.Built({10, 1, 0}, true, false, 2000 * ms, true);

        hit.target = {{20, 0, 0}, 1};
        CHECK(!build.Next(hit, eye, {}, {}, false, 2300 * ms, 42, solid));
        const auto apart = build.Next(hit, eye, {}, {}, false, 2300 * ms + 1, 43, solid);
        CHECK(apart && apart->support == glm::ivec3(20, 0, 0) && apart->face == 1);
        if (apart)
            build.Built({20, 1, 0}, false, false, 2300 * ms + 1, true);

        const auto grass = [](glm::ivec3 p) {
            return p == glm::ivec3(30, 0, 0);
        };
        hit.target = {{30, 0, 0}, 4};
        CHECK(!build.Next(hit, eye, {}, {}, false, 2500 * ms + 1, 44, grass));
        const auto over = build.Next(hit, eye, {}, {}, false, 2500 * ms + 2, 45, grass);
        CHECK(over && over->support == glm::ivec3(30, 0, 0) && over->face == 1);
        if (over)
            build.Built({30, 0, 0}, true, false, 2500 * ms + 2, true);

        hit.target = {{40, 0, 0}, 1};
        CHECK(!build.Next(hit, eye, {0, 0, 0.2f}, {}, true, 2800 * ms + 2, 46, solid));
        const auto sneak = build.Next(hit, eye, {0, 0, 0.2f}, {}, true, 2800 * ms + 3, 47, solid);
        CHECK(sneak && sneak->support == glm::ivec3(40, 0, 0) && sneak->face == 3);

        CHECK(heldbuild::FacingFromVec({0.2f, 0, 0.2f}) == 3);
        CHECK(heldbuild::FacingFromVec({-0.2f, 0.2f, 0}) == 2);
        CHECK(heldbuild::FacingFromVec({0, -0.3f, 0.2f}) == 0);
        CHECK(heldbuild::SegmentHitsCell({0.5f, 2, 0.5f}, {3.5f, 0.5f, 0.5f}, {3, 0, 0}));
        CHECK(!heldbuild::SegmentHitsCell({0.5f, 2, 0.5f}, {1, 0.5f, 0.5f}, {3, 0, 0}));
    }

    {
        constexpr int64_t ms = 1000000;
        CHECK(heldbuild::BridgeFace({0.5, -0.8, 0.1}) == 5);
        CHECK(heldbuild::BridgeFace({-0.5, -0.8, 0.1}) == 4);
        CHECK(heldbuild::BridgeFace({0.1, -0.8, -0.5}) == 2);
        CHECK(heldbuild::BridgeFace({0.1, -0.8, 0.5}) == 3);
        CHECK(heldbuild::BridgeFace({0, -1, 0}) == 3);
        CHECK(heldbuild::BridgeFace({-1e-8, -1, 0}) == 4);
        CHECK(heldbuild::BridgeFace({0.5, -0.8, -0.5}) == 2);
        CHECK(heldbuild::BridgeFace({0.500000001, -0.8, 0.5}) == 3);
        CHECK(!heldbuild::BridgeFace({0.5, -0.7f, 0}));
        CHECK(heldbuild::BridgeFace({0.5, std::nextafter(-0.7f, -1.0f), 0}) == 5);
        CHECK(!heldbuild::BridgeFace({0.9, -0.3, 0}));
        CHECK(heldbuild::FaceCenter({{-5, 14, 8}, 5}) == glm::dvec3(-4, 14.5, 8.5));
        CHECK(heldbuild::FaceCenter({{-5, 14, 8}, 2}) == glm::dvec3(-4.5, 14.5, 8));

        heldbuild::HeldBuild bridge;
        heldbuild::Hit edge{true, {{0, 0, 0}, 5}, {2, -1, 0.5f}, true};
        const auto solid = [](glm::ivec3) {
            return false;
        };
        const glm::vec3 step{0.25f, 0, 0};
        bridge.Start(20, true);
        bridge.Built({1, 0, 0}, true, false, 1000 * ms, false);
        const auto advance = [&](int tick) {
            return bridge.Next(edge, {1.5f, 2.62f, 0.5f}, step, step, false, tick * 50 * ms, tick, solid);
        };
        // Walking onto an assisted support cannot start a line, even after 300 ms.
        CHECK(!advance(23));
        edge.target.support.x = 1;
        CHECK(!advance(24));
        CHECK(!advance(27));
        edge.assist = false;
        auto second = advance(27);
        CHECK(second && second->support == edge.target.support && second->face == 5);
        if (second)
            bridge.Built({2, 0, 0}, true, false, 1350 * ms, true);
        CHECK(!advance(27));

        // An assisted hit must neither redirect nor clear a locked line.
        edge.assist = true;
        edge.target = {{1, 0, 0}, 3};
        edge.point = {1.5f, 1, 0.5f};
        CHECK(!advance(31));
        edge.point = {3.5f, 0.5f, 0.5f};
        const auto third = advance(31);
        CHECK(third && third->support == glm::ivec3(2, 0, 0) && third->face == 5);
        bridge.Stop();
        bridge.Start(36, false);
        edge.block = false;
        CHECK(!advance(37));
        edge.block = true;
        CHECK(!advance(45));
        edge.assist = false;
        CHECK(advance(45).has_value());
    }

    {
        constexpr int64_t ms = 1000000;
        heldbuild::HeldBuild build;
        const glm::vec3 eye{0.5f, 2, 0.5f}, step{0.2f, 0, 0};
        const auto grass = [](glm::ivec3 cell) {
            return cell == glm::ivec3(1, 0, 0);
        };
        heldbuild::Hit hit{true, {{1, 0, 0}, 5}, {1, 0.5f, 0.5f}};
        build.Start(1, false);
        const auto replacement = build.Next(hit, eye, {}, {}, false, 500 * ms, 10, grass);
        CHECK(replacement && replacement->face == 1);
        if (replacement)
            build.Built({1, 0, 0}, true, false, 500 * ms, true);

        // A replaced plant is the new support. The cell above it is still air.
        const auto solid = [](glm::ivec3) {
            return false;
        };
        const auto next = build.Next(hit, eye, step, step, false, 900 * ms, 18, solid);
        CHECK(next && next->support == glm::ivec3(1, 0, 0) && next->face == 5);

        // If placement is rejected (e.g. body collision), the proposed line must not
        // lock later attempts onto a block that was never placed.
        hit.target.face = 3;
        hit.point = {1.5f, 0.5f, 1};
        const auto retry = build.Next(hit, eye, {}, {}, false, 1000 * ms, 20, solid);
        CHECK(retry && retry->support == hit.target.support && retry->face == hit.target.face);
    }

    for (bool creative : {false, true}) {
        constexpr int64_t ms = 1000000;
        heldbuild::HeldBuild build;
        const heldbuild::Hit hit{true, {{1, 0, 0}, 5}, {2, 0.5f, 0.5f}};
        const glm::vec3 step{0.6f, 0, 0}; // 12 blocks/s
        const auto solid = [](glm::ivec3) { return false; };
        build.Start(20, true);
        build.Built({1, 0, 0}, false, false, 1000 * ms, false);
        const auto poll = [&](int64_t now) {
            return build.Next(hit, {1.5f, 2, 0.5f}, step, step, false, now, 22, solid, creative);
        };
        const auto deadline = (1000 + (creative ? 75 : 100)) * ms;
        CHECK(!poll(deadline - 1));
        CHECK(!poll(deadline));
        CHECK(poll(deadline + 1));
        CHECK(!poll(deadline + 2));
    }

    CHECK(blockuse::IsReplaceableCell(true, 0, ""));
    CHECK(blockuse::IsReplaceableCell(true, 1, "minecraft:air"));
    CHECK(blockuse::IsReplaceableCell(true, 2, "minecraft:water"));
    CHECK(blockuse::IsReplaceableCell(true, 3, "minecraft:short_grass"));
    CHECK(!blockuse::IsReplaceableCell(false, 0, "minecraft:air"));
    CHECK(!blockuse::IsReplaceableCell(false, 2, "minecraft:water"));
    CHECK(!blockuse::IsReplaceableCell(true, 4, ""));
    CHECK(!blockuse::IsReplaceableCell(true, 5, "minecraft:stone"));
    CHECK(blockuse::IsUpperSlabPlacement(0, 0));
    CHECK(!blockuse::IsUpperSlabPlacement(1, 1));
    for (int face = 2; face <= 5; ++face) {
        CHECK(!blockuse::IsUpperSlabPlacement(face, 0.499f));
        CHECK(!blockuse::IsUpperSlabPlacement(face, 0.5f));
        CHECK(blockuse::IsUpperSlabPlacement(face, 0.501f));
    }
    CHECK(blockuse::IsUpsideDownStairPlacement(0, 0, false));
    CHECK(!blockuse::IsUpsideDownStairPlacement(1, 0.9f, false));
    CHECK(blockuse::IsUpsideDownStairPlacement(1, 0.1f, true));
    CHECK(!blockuse::IsUpsideDownStairPlacement(2, 0.5f, false));
    CHECK(blockuse::IsUpsideDownStairPlacement(2, 0.501f, false));
    CHECK(blockuse::IsUpsideDownStairPlacement(5, 0.2f, true));
    CHECK(blockuse::StairDirection(0) == 2);
    CHECK(blockuse::StairDirection(44.9f) == 2);
    CHECK(blockuse::StairDirection(45) == 1);
    CHECK(blockuse::StairDirection(90) == 1);
    CHECK(blockuse::StairDirection(180) == 3);
    CHECK(blockuse::StairDirection(270) == 0);
    CHECK(blockuse::StairDirection(-45) == 2);
    CHECK(blockuse::StairDirection(-90) == 0);
    CHECK(blockuse::StairDirection(-180) == 3);
    for (int face = 0; face < 6; ++face)
        CHECK(blockuse::PillarAxis(face) == (face < 2 ? 0 : face < 4 ? 2 : 1));
    {

        physics::State standing;
        standing.x = 0.5;
        standing.y = 0.0;
        standing.z = 0.5;
        CHECK(heldbuild::OverlapsBody({0, 0, 0}, {kCube}, physics::BoundingBox(standing, false)));
        CHECK(heldbuild::OverlapsBody({0, 1, 0}, {kCube}, physics::BoundingBox(standing, false)));
        physics::State jumping = standing;
        jumping.y = 0.42;
        CHECK(heldbuild::OverlapsBody({0, 0, 0}, {kCube}, physics::BoundingBox(jumping, false)));

        jumping.y = 1.0;
        CHECK(!heldbuild::OverlapsBody({0, 0, 0}, {kCube}, physics::BoundingBox(jumping, false)));

        CHECK(!heldbuild::OverlapsBody({0, -1, 0}, {kCube}, physics::BoundingBox(standing, false)));
        CHECK(!heldbuild::OverlapsBody({1, 0, 0}, {kCube}, physics::BoundingBox(standing, false)));

        CHECK(heldbuild::OverlapsBody({0, 0, 0}, {kSlab}, physics::BoundingBox(standing, false)));
    }
    std::printf("HeldBuild: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
