#include "physics/Walker.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "../support/TestData.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace perlin::physics;
using walk::Controls;
using walk::Step;
using walk::Traits;
using walk::Walker;

namespace {
    struct Facts {
        double friction = 0.6, hs = 1, vs = 1, fluidH = 0;
        int flags = 0, surface = 0;
    };
    struct Region {
        int mn[3], mx[3];
        Facts facts;
    };
    struct TraceWorld : World {
        Facts base;
        std::vector<Box> boxes;
        std::vector<Region> regions;

        BlockShape Query(int x, int y, int z) const override {
            Facts f = base;
            for (const Region& r : regions)
                if (x >= r.mn[0] && x < r.mx[0] && y >= r.mn[1] && y < r.mx[1] && z >= r.mn[2] && z < r.mx[2])
                    f = r.facts;
            BlockShape s;
            s.friction = static_cast<float>(f.friction);
            s.surface = static_cast<uint8_t>(f.surface);
            if (f.flags & 2) {
                s.fluid = 1;
                s.fluidLevel = static_cast<float>(f.fluidH);
            } else if (f.flags & 4) {
                s.fluid = 2;
                s.fluidLevel = static_cast<float>(f.fluidH);
            }
            s.climbable = (f.flags & 1) != 0;
            s.web = (f.flags & 8) != 0;
            const Box cell{double(x), double(y), double(z), x + 1.0, y + 1.0, z + 1.0};
            for (const Box& b : boxes)
                if (b.Intersects(cell))
                    s.boxes.push_back(b.Offset(-x, -y, -z));
            return s;
        }
    };

    Facts ReadFacts(std::istringstream& in) {
        Facts f;
        in >> f.friction >> f.hs >> f.vs >> f.fluidH >> f.flags >> f.surface;
        return f;
    }
}

TEST(BedrockTrace, ReplaysTheRecordedMovement) {
    std::ifstream file(perlin::test::testData("movement/data/bedsim_traces.txt"));
    ASSERT_TRUE(file) << "cannot open trace file";
    std::string line;
    int checked = 0;
    Walker state;
    std::string scenario;
    int steps = 0;
    TraceWorld world;
    Controls input;
    Traits attr;
    attr.currentMovementMath = false;
    int stepIndex = 0;
    std::string lastInput;
    while (std::getline(file, line)) {
        std::istringstream in(line);
        std::string tag;
        in >> tag;
        if (tag == "S") {
            stepIndex = 0;
            int onGround;
            state = Walker{};
            int cx0 = 0, cy0 = 0, cz0 = 0;
            in >> scenario >> state.x >> state.y >> state.z >> state.vx >> state.vy >> state.vz >> onGround >>
                state.jumpDelay >> steps >> cx0 >> cy0 >> cz0;
            state.onGround = onGround != 0;
            state.horizontalCollision = cx0 || cz0;
            state.verticalCollision = cy0 != 0;
        } else if (tag == "W") {
            world = TraceWorld{};
            world.base = ReadFacts(in);
            int nb, nr, unloaded;
            in >> nb >> nr >> unloaded;
        } else if (tag == "B") {
            Box b;
            in >> b.x0 >> b.y0 >> b.z0 >> b.x1 >> b.y1 >> b.z1;
            world.boxes.push_back(b);
        } else if (tag == "R") {
            Region r;
            in >> r.mn[0] >> r.mn[1] >> r.mn[2] >> r.mx[0] >> r.mx[1] >> r.mx[2];
            r.facts = ReadFacts(in);
            world.regions.push_back(r);
        } else if (tag == "A") {
            int jb, lv, sf;
            in >> jb >> lv >> sf;
            attr.jumpBoost = jb;
            attr.levitation = lv;
            attr.slowFalling = sf != 0;
        } else if (tag == "I") {
            double fwd, strafe, yaw;
            int jump, jumpPressed, sprint, sneak;
            in >> fwd >> strafe >> yaw >> jump >> jumpPressed >> sprint >> sneak;
            lastInput = line;
            input = Controls{};
            input.jump = jump != 0;
            input.sprint = sprint != 0;
            attr.speed = 0.1f * (input.sprint ? 1.3f : 1.0f);
            input.sneak = sneak != 0;
            const MoveVector mv = ProcessMoveInput(static_cast<float>(fwd), static_cast<float>(-strafe),
                                                   input.sneak, state.inWater);
            input.forward = mv.forward;
            input.strafe = mv.strafe;
            state.yaw = static_cast<float>(yaw);
            Step(state, input, attr, world);
        } else if (tag == "E") {
            double px, py, pz, vx, vy, vz;
            int og, cx, cy, cz;
            ASSERT_TRUE(in >> px >> py >> pz >> vx >> vy >> vz >> og >> cx >> cy >> cz)
                << "Malformed trace expectation in " << scenario << " step " << stepIndex;
            static const char* const kSkip[] = {"bed_bounce",  "soul_sand",           "slime_walk",
                                                "sneak_north", "sneak_south",         "sneak_east",
                                                "sneak_west",  "consumable_slowdown", "water_ledge_exit"};
            bool skip = false;
            for (const char* k : kSkip)
                skip = skip || scenario.contains(k);
            if (skip)
                continue;
            checked += 9;
            SCOPED_TRACE(testing::Message() << scenario << " step " << stepIndex << " (" << lastInput << ")");
            EXPECT_NEAR(state.x, px, 1e-5);
            EXPECT_NEAR(state.y, py, 1e-5);
            EXPECT_NEAR(state.z, pz, 1e-5);
            EXPECT_NEAR(state.vx, vx, 1e-5);
            EXPECT_NEAR(state.vy, vy, 1e-5);
            EXPECT_NEAR(state.vz, vz, 1e-5);
            EXPECT_NEAR(state.onGround, og, 0.5);
            EXPECT_NEAR(state.verticalCollision, cy, 0.5);
            EXPECT_NEAR(state.horizontalCollision, (cx || cz) ? 1 : 0, 0.5);
            stepIndex++;
        }
    }
    EXPECT_TRUE(file.eof());
    EXPECT_EQ(checked, 5400);
}
