#include "client/systems/actor/EntityMotion.hpp"
#include "client/features/worldview/ViewClock.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/actor/MobTypes.hpp"
#include "util/Angles.hpp"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <optional>
#include <random>
#include <vector>

using namespace perlin;
using namespace perlin::entity;

namespace {
    using Kind = EntityTracker::MoveKind;

    struct Aim {
        glm::dvec3 pos{0.0};
        float pitch = 0, yaw = 0, headYaw = 0;
    };

    // The rules of the original client, one counter for each thing that moves.
    struct Reference {
        Aim now, target;
        glm::dvec3 previous{0.0};
        int moveSteps = 0, turnSteps = 0, headSteps = 0;
        float body = 0, previousBody = 0, watched = 0;
        int calm = 0;
        float distance = 0, speed = 0, previousSpeed = 0;

        static float towards(float angle, float to, int steps) {
            return steps == 1 ? to : angle + math::WrapDegrees(to - angle) * (1.0f / steps);
        }

        void receive(const Aim& next, int ticks) {
            target = next;
            moveSteps = ticks >= 4 ? ticks : 3;
            turnSteps = headSteps = 3;
        }

        void tick() {
            previous = now.pos;
            previousBody = body;
            if (moveSteps > 0) {
                now.pos = moveSteps == 1 ? target.pos : now.pos + (target.pos - now.pos) * (1.0 / moveSteps);
                --moveSteps;
            }
            if (turnSteps > 0) {
                now.pitch = towards(now.pitch, target.pitch, turnSteps);
                now.yaw = towards(now.yaw, target.yaw, turnSteps);
                --turnSteps;
            }
            if (headSteps > 0) {
                now.headYaw = towards(now.headYaw, target.headYaw, headSteps);
                --headSteps;
            }
            const glm::dvec3 step = now.pos - previous;
            previousSpeed = speed;
            speed = speed * 0.6f +
                    std::min(0.4f, static_cast<float>(std::sqrt(step.x * step.x + step.z * step.z)) * 1.6f);
            distance += speed;

            if (glm::dot(step, step) > 2.5e-7) {
                body += std::clamp(math::WrapDegrees(now.yaw - body), -25.0f, 25.0f);
                watched = now.headYaw;
                calm = 0;
                return;
            }
            float limit = 75.0f;
            if (std::abs(math::WrapDegrees(now.headYaw - watched)) > 15.0f) {
                watched = now.headYaw;
                calm = 0;
            } else if (++calm >= 11) {
                limit = 75.0f * std::max(0.0f, 1.0f - (calm - 10) / 10.0f);
            }
            body = now.headYaw + std::clamp(math::WrapDegrees(body - now.headYaw), -limit, limit);
        }
    };

    struct Packet {
        int tick = 0;
        Aim aim;
        int ticks = 0;
    };

    enum class Network { Steady, Uneven, Lossy, Slow, Batched };

    // Walks, runs, jumps, walks backwards, stops and looks around.
    std::vector<Packet> record(Network network, uint32_t seed) {
        std::mt19937 random(seed);
        const auto roll = [&](double limit) {
            return std::uniform_real_distribution<double>(0, limit)(random);
        };
        std::vector<Packet> packets;
        Aim aim;
        double speed = 0, rise = 0;
        float turn = 0;
        int last = 0;
        for (int tick = 0; tick < 1200; ++tick) {
            if (tick % 37 == 0) {
                const double gait = roll(5);
                speed = gait < 1.5 ? 0 : gait < 2.5 ? -0.1 : gait < 4 ? 0.12 : 0.35;
                turn = static_cast<float>(roll(30) - 15);
            }
            if (aim.pos.y == 0 && roll(20) < 1)
                rise = 0.42;
            aim.pos.y = std::max(0.0, aim.pos.y + rise);
            rise = aim.pos.y > 0 ? (rise - 0.08) * 0.98 : 0;
            if (speed != 0)
                aim.yaw = math::WrapDegrees(aim.yaw + turn);
            if (tick % 23 == 0)
                aim.headYaw = math::WrapDegrees(aim.yaw + static_cast<float>(roll(150) - 75));
            aim.pitch = static_cast<float>(roll(40) - 20);
            const double yaw = glm::radians(static_cast<double>(aim.yaw));
            aim.pos.x -= std::sin(yaw) * speed;
            aim.pos.z += std::cos(yaw) * speed;

            int arrival = tick;
            if (network == Network::Lossy && roll(10) < 3)
                continue;
            if (network == Network::Slow && tick % 2 != 0)
                continue;
            if (network == Network::Uneven)
                arrival += static_cast<int>(roll(4));
            if (network == Network::Batched)
                arrival += 6 - tick % 6;
            last = std::max(last, arrival);
            packets.push_back({last, aim, network == Network::Batched ? 6 : 0});
        }
        return packets;
    }

    constexpr uint64_t id = 7;

    void spawn(EntityTracker& tracker, const char* type = "minecraft:zombie", float yaw = 0) {
        tracker.AddEntity(id, id, type, {}, 0, yaw, yaw, 0, 1, 0, 0, 0);
        tracker.TickInterpolation();
    }

    void send(EntityTracker& tracker, const Aim& aim, int ticks = 0) {
        const float pitch = aim.pitch, yaw = aim.yaw, head = aim.headYaw;
        tracker.MoveDelta(id, &aim.pos.x, &aim.pos.y, &aim.pos.z, &pitch, &yaw, &head, true, false,
                          static_cast<uint64_t>(ticks));
    }

    Entity get(const EntityTracker& tracker) {
        Entity e;
        EXPECT_TRUE(tracker.Find(id, e));
        return e;
    }

    float gap(float a, float b) {
        return std::abs(math::WrapDegrees(a - b));
    }

    struct Frame {
        glm::dvec3 pos;
        float body, head, distance, speed;

        static Frame of(const Entity& e, float partial) {
            const float head = e.prevHeadYaw + math::WrapDegrees(e.headYaw - e.prevHeadYaw) * partial;
            return {e.InterpolatedPosition(partial), e.BodyYawAt(partial), head, e.WalkDistanceAt(partial),
                    e.WalkSpeedAt(partial)};
        }
    };
}

class ActorMotion : public testing::TestWithParam<Network> {};

TEST_P(ActorMotion, FollowsTheReferenceOnEveryTick) {
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        EntityTracker tracker;
        spawn(tracker);
        Reference reference;
        reference.tick();
        const auto packets = record(GetParam(), seed);
        size_t next = 0;
        for (int tick = 0; tick < 1230; ++tick) {
            for (; next < packets.size() && packets[next].tick == tick; ++next) {
                send(tracker, packets[next].aim, packets[next].ticks);
                reference.receive(packets[next].aim, packets[next].ticks);
            }
            tracker.TickInterpolation();
            reference.tick();
            const Entity e = get(tracker);
            ASSERT_LT(glm::distance(e.pos, reference.now.pos), 1e-6) << "tick " << tick;
            ASSERT_LT(glm::distance(e.prevPos, reference.previous), 1e-6) << "tick " << tick;
            ASSERT_LT(gap(e.yaw, reference.now.yaw), 0.01f) << "tick " << tick;
            ASSERT_LT(gap(e.headYaw, reference.now.headYaw), 0.01f) << "tick " << tick;
            ASSERT_LT(gap(e.pitch, reference.now.pitch), 0.01f) << "tick " << tick;
            ASSERT_LT(gap(e.bodyYaw, reference.body), 0.05f) << "tick " << tick;
            ASSERT_LT(gap(e.prevBodyYaw, reference.previousBody), 0.05f) << "tick " << tick;
            ASSERT_NEAR(e.walkSpeed, reference.speed, 1e-4f) << "tick " << tick;
            ASSERT_NEAR(e.prevWalkSpeed, reference.previousSpeed, 1e-4f) << "tick " << tick;
            ASSERT_NEAR(e.walkDistance, reference.distance, 0.02f) << "tick " << tick;
        }
    }
}

TEST_P(ActorMotion, LooksTheSameAtEveryFrameRate) {
    const auto packets = record(GetParam(), 3);
    std::mt19937 random(5);
    const auto uneven = [&] {
        return std::uniform_real_distribution<float>(0.001f, 0.06f)(random);
    };
    for (const float rate : {30.0f, 60.0f, 144.0f, 240.0f, 0.0f}) {
        EntityTracker tracker;
        spawn(tracker);
        worldview::ViewClock clock;
        size_t next = 0;
        int tick = 0;
        std::optional<Frame> before;
        while (tick < 1230) {
            const float dt = rate > 0 ? 1.0f / rate : uneven();
            int due = clock.advance(dt);
            glm::dvec3 fastest{0.0};
            float widestBody = 0, widestHead = 0, longest = 0;
            const auto measure = [&] {
                const Entity e = get(tracker);
                fastest = glm::max(fastest, glm::abs(e.pos - e.prevPos));
                widestBody = std::max(widestBody, std::abs(e.BodyTurn()));
                widestHead = std::max(widestHead, gap(e.headYaw, e.prevHeadYaw));
                longest = std::max(longest, e.walkSpeed);
            };
            measure();
            for (; due > 0; --due, ++tick) {
                for (; next < packets.size() && packets[next].tick == tick; ++next)
                    send(tracker, packets[next].aim, packets[next].ticks);
                tracker.TickInterpolation();
                measure();
            }
            const Frame now = Frame::of(get(tracker), clock.partialTick());
            if (before) {
                const float share = dt * 20.0f + 1e-4f;
                ASSERT_LE(glm::distance(now.pos, before->pos), glm::length(fastest) * share + 1e-5);
                ASSERT_LE(gap(now.body, before->body), widestBody * share + 0.01f)
                    << rate << " fps, tick " << tick;
                ASSERT_LE(gap(now.head, before->head), widestHead * share + 0.01f);
                ASSERT_GE(now.distance - before->distance, -1e-3f) << "the legs never run backwards";
                ASSERT_LE(now.distance - before->distance, longest * share + 1e-3f);
                ASSERT_LE(std::abs(now.speed - before->speed), 0.4f * share + 1e-3f);
            }
            before = now;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(Networks, ActorMotion,
                         testing::Values(Network::Steady, Network::Uneven, Network::Lossy, Network::Slow,
                                         Network::Batched));

TEST(MobBody, WalkingBackwardsKeepsTheBodyAhead) {
    EntityTracker tracker;
    spawn(tracker);
    Aim aim;
    for (int tick = 0; tick < 40; ++tick) {
        aim.pos.z -= 0.1;
        send(tracker, aim);
        tracker.TickInterpolation();
        EXPECT_NEAR(get(tracker).bodyYaw, 0, 1e-4f);
    }
    EXPECT_NEAR(get(tracker).walkSpeed, 0.4f, 1e-3f);
}

TEST(MobBody, StoppingLetsTheLegsRunOut) {
    EntityTracker tracker;
    spawn(tracker);
    Aim aim;
    for (int tick = 0; tick < 40; ++tick) {
        aim.pos.z += 0.3;
        send(tracker, aim);
        tracker.TickInterpolation();
    }
    for (int tick = 0; tick < 3; ++tick)
        tracker.TickInterpolation();
    float speed = get(tracker).walkSpeed;
    for (int tick = 0; tick < 20; ++tick) {
        tracker.TickInterpolation();
        EXPECT_NEAR(get(tracker).walkSpeed, speed * 0.6f, 1e-6f);
        speed = get(tracker).walkSpeed;
    }
}

TEST(MobBody, FollowsTheHeadAfterHalfASecond) {
    EntityTracker tracker;
    spawn(tracker);
    Aim aim;
    aim.headYaw = 60;
    send(tracker, aim);
    for (int tick = 0; tick < 12; ++tick)
        tracker.TickInterpolation();
    EXPECT_NEAR(get(tracker).bodyYaw, 0, 1e-4f);
    float body = 0;
    for (int tick = 0; tick < 12; ++tick) {
        tracker.TickInterpolation();
        EXPECT_GE(get(tracker).bodyYaw, body);
        body = get(tracker).bodyYaw;
    }
    EXPECT_NEAR(body, 60, 1e-3f);
}

TEST(MobBody, StaysInReachOfAFastHead) {
    EntityTracker tracker;
    spawn(tracker);
    Aim aim;
    aim.headYaw = 120;
    send(tracker, aim);
    for (int tick = 0; tick < 3; ++tick) {
        tracker.TickInterpolation();
        EXPECT_LE(gap(get(tracker).bodyYaw, get(tracker).headYaw), 75.001f);
    }
    EXPECT_NEAR(get(tracker).bodyYaw, 45, 1e-3f);
}

TEST(MobBody, TurnsTheShortWayAtHalfATurn) {
    EntityTracker tracker;
    spawn(tracker, "minecraft:zombie", 170);
    Aim aim;
    aim.yaw = aim.headYaw = -170;
    for (int tick = 0; tick < 30; ++tick) {
        aim.pos.x += 0.2;
        send(tracker, aim);
        tracker.TickInterpolation();
        const Entity e = get(tracker);
        for (const float partial : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
            EXPECT_LE(gap(e.BodyYawAt(partial), 180), 10.01f);
    }
    EXPECT_NEAR(gap(get(tracker).bodyYaw, -170), 0, 0.01f);
}

TEST(MobBody, FlagsHoldOrAimIt) {
    EntityTracker tracker;
    spawn(tracker);
    tracker.SetFlagsExtended(id, flag::BodyRotationBlocked.bit);
    Aim aim;
    aim.yaw = aim.headYaw = 90;
    for (int tick = 0; tick < 30; ++tick) {
        aim.pos.x -= 0.1;
        send(tracker, aim);
        tracker.TickInterpolation();
    }
    EXPECT_EQ(get(tracker).bodyYaw, 0);
    for (int tick = 0; tick < 3; ++tick)
        tracker.TickInterpolation();
    tracker.SetFlagsExtended(id, flag::BodyRotationFollowsHead.bit);
    tracker.TickInterpolation();
    EXPECT_NEAR(get(tracker).bodyYaw, 65, 1e-3f);
    tracker.SetFlagsExtended(id, flag::FacingTargetToRangeAttack);
    tracker.TickInterpolation();
    EXPECT_NEAR(get(tracker).bodyYaw, 90, 1e-3f);
}

TEST(MobBody, HurtAndBurningMobsHurry) {
    const auto speedOf = [](const char* type, uint64_t flags, bool hurt) {
        EntityTracker tracker;
        spawn(tracker, type);
        tracker.SetFlags(id, flags);
        Aim aim;
        for (int tick = 0; tick < 60; ++tick) {
            aim.pos.x += 0.1;
            send(tracker, aim);
            if (hurt)
                tracker.Hurt(id);
            tracker.TickInterpolation();
        }
        return get(tracker).walkSpeed;
    };
    EXPECT_NEAR(speedOf("minecraft:zombie", 0, false), 0.4f, 1e-3f);
    EXPECT_NEAR(speedOf("minecraft:zombie", 0, true), 0.6f, 1e-3f);
    EXPECT_NEAR(speedOf("minecraft:zombie", flag::Onfire, false), 0.6f, 1e-3f);
    EXPECT_NEAR(speedOf("minecraft:blaze", flag::Onfire, false), 0.4f, 1e-3f);
    EXPECT_NEAR(speedOf("minecraft:blaze", flag::Charged, false), 0.6f, 1e-3f);
}

TEST(MobBody, RidersKeepTheirLegsStill) {
    EntityTracker tracker;
    spawn(tracker);
    Aim aim;
    for (int tick = 0; tick < 20; ++tick) {
        aim.pos.x += 0.2;
        send(tracker, aim);
        tracker.TickInterpolation();
    }
    const float distance = get(tracker).walkDistance;
    tracker.SetVehicle(id, 99);
    for (int tick = 0; tick < 20; ++tick) {
        aim.pos.x += 0.2;
        send(tracker, aim);
        tracker.TickInterpolation();
        EXPECT_EQ(get(tracker).WalkSpeedAt(0.5f), 0);
        EXPECT_EQ(get(tracker).WalkDistanceAt(0.5f), distance);
    }
}

TEST(MobBody, TeleportsAreNotWalked) {
    EntityTracker tracker;
    spawn(tracker);
    tracker.Move(id, {9, 0, 0}, 0, 0, 0, true, Kind::Teleport);
    tracker.TickInterpolation();
    EXPECT_EQ(get(tracker).pos.x, 9);
    EXPECT_EQ(get(tracker).prevPos.x, 9);
    EXPECT_EQ(get(tracker).walkSpeed, 0);
}

TEST(MobBody, SteeredMountsMoveBetweenTicks) {
    EntityTracker tracker;
    spawn(tracker, "minecraft:horse");
    for (int tick = 1; tick <= 40; ++tick) {
        tracker.TickInterpolation();
        tracker.Drive(id, {0, 0, 0.3 * tick}, 0, 40, true);
        const Entity e = get(tracker);
        EXPECT_NEAR(e.InterpolatedPosition(0.5).z, 0.3 * tick - 0.15, 1e-9);
        EXPECT_LE(std::abs(e.BodyTurn()), 25.001f);
    }
    EXPECT_NEAR(get(tracker).walkSpeed, 1.0f, 1e-3f);
    EXPECT_NEAR(get(tracker).bodyYaw, 40, 1e-3f);
    tracker.TickInterpolation();
    tracker.TickInterpolation();
    EXPECT_EQ(get(tracker).pos, get(tracker).prevPos);
}

TEST(MobBody, OnlyBedrockMobsHaveOne) {
    EXPECT_TRUE(TurnsItsBody("minecraft:creeper"));
    EXPECT_TRUE(TurnsItsBody("server:dragonling"));
    for (const char* type : {"minecraft:boat", "minecraft:chest_minecart", "minecraft:arrow",
                             "minecraft:player", "minecraft:shulker", "minecraft:tnt", "minecraft:xp_orb"})
        EXPECT_FALSE(TurnsItsBody(type)) << type;
    EntityTracker java;
    java.AddEntity(id, id, "minecraft:zombie", {}, 0, 0, 0, 0, 1, 0, 0, 0, true);
    EXPECT_FALSE(get(java).hasMobMotion);
}

TEST(MobBody, RidersSitTheWayTheirMobWalks) {
    const BedrockRiderRotation free;
    EXPECT_FLOAT_EQ(free.BodyYaw(10, 50, true), 10);
    EXPECT_FLOAT_EQ(free.BodyYaw(10, 50), 50) << "boats without a seat angle";
    EXPECT_FLOAT_EQ(free.BodyYaw(0, 70, true), 15);
    EXPECT_FLOAT_EQ(free.BodyYaw(170, -150, true), 170);
    float last = free.BodyYaw(0, 0, true);
    for (float head = 0; head <= 175; head += 0.25f) {
        const float body = free.BodyYaw(0, head, true);
        EXPECT_LE(gap(body, last), 0.26f);
        last = body;
    }
}

TEST(ActorMotionQueue, ANewOrderedMoveDropsTheWaitingOne) {
    EntityTracker tracker;
    spawn(tracker);
    const auto x = [&](double at, bool ordered) {
        tracker.MoveDelta(id, &at, nullptr, nullptr, nullptr, nullptr, nullptr, true, false, 0, ordered);
    };
    x(3, true);
    x(9, false);
    x(6, true);
    for (int tick = 0; tick < 12; ++tick)
        tracker.TickInterpolation();
    EXPECT_NEAR(get(tracker).pos.x, 6, 1e-9);
}

TEST(ActorMotion, VehicleModelsStandOnTheGround) {
    using namespace perlin::entity;
    const auto placed = [](const char* type, bool java) {
        Entity e;
        e.type = type;
        e.javaEdition = java;
        e.pos = {4, 64.375, 4};
        e.prevPos = {3, 65.375, 4};
        e.yaw = e.bodyYaw = 90;
        motion::PlaceVehicleModel(e);
        return e;
    };
    for (const char* boat : {"minecraft:boat", "minecraft:chest_boat"}) {
        const Entity e = placed(boat, false);
        EXPECT_DOUBLE_EQ(e.pos.y, 64) << boat;
        EXPECT_DOUBLE_EQ(e.prevPos.y, 65) << boat;
        EXPECT_FLOAT_EQ(e.yaw, 0) << "a Bedrock boat at yaw 90 heads along Z";
        EXPECT_FLOAT_EQ(e.BodyYaw(), 0);
    }
    for (const char* cart : {"minecraft:minecart", "minecraft:chest_minecart"}) {
        const Entity e = placed(cart, false);
        EXPECT_DOUBLE_EQ(e.pos.y, 64.375 - 0.35) << cart;
        EXPECT_FLOAT_EQ(e.yaw, 90) << cart;
    }
    for (const auto& [type, java] : {std::pair{"minecraft:boat", true}, std::pair{"minecraft:pig", false}}) {
        const Entity e = placed(type, java);
        EXPECT_DOUBLE_EQ(e.pos.y, 64.375) << type;
        EXPECT_FLOAT_EQ(e.yaw, 90) << type;
    }
}
