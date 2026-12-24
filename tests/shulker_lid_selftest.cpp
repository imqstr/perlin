#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "client/systems/player/component/java/Player.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/correction/Replay.hpp"
#include "client/systems/player/system/java/LidPush.hpp"
#include "client/systems/player/system/java/MovementTick.hpp"
#include "world/movement/LidWorld.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <entt/entity/registry.hpp>
#include <span>
#include <vector>

using namespace perlin;
using namespace perlin::movement;
using java::Version;

namespace {
    constexpr int down = 0, up = 1;
    constexpr int sides[]{2, 3, 4, 5};
    constexpr Version laterVersions[]{Version::Release1122, Version::Release1201};

    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }
    bool nearly(double a, double b, double tolerance = 1e-4) {
        return std::abs(a - b) < tolerance;
    }

    // Stone below y = 64 and one shulker box.
    struct Room : physics::World {
        std::array<int, 3> box{0, 64, 0};
        int face = up;

        physics::BlockShape Query(int x, int y, int z) const override {
            physics::BlockShape block;
            if (y < 64 || box == std::array{x, y, z}) {
                block.isAir = false;
                block.boxes.push_back({0, 0, 0, 1, 1, 1});
            }
            return block;
        }
        physics::ShulkerLid open(const physics::Lid& lid, const physics::ShulkerLidRules& rules) const {
            return physics::OpenShulkerLid(box, face, lid, rules);
        }
        // Puts the player on the box, under it or in front of the side where it opens.
        void place(physics::State& state) {
            state.x = state.z = 0.5;
            state.y = 64;
            state.onGround = true;
            if (face == up) {
                state.y = 65;
            } else if (face == down) {
                box[1] = 66;
            } else {
                const auto [axis, step] = physics::WayOf(open({}, {}));
                (axis == 0 ? state.x : state.z) += step * 0.8;
            }
        }
        // The distance between the closed box and the player, on the side where it opens.
        double distance(const physics::State& state) const {
            const auto [axis, step] = physics::WayOf(open({}, {}));
            return axis == 1 ? state.y - 65 : ((axis == 0 ? state.x : state.z) - 0.5) * step - 0.8;
        }
    };

    struct JavaBox {
        Room room;
        physics::Lid lid;
        entt::registry actors;
        entt::entity self = actors.create();
        physics::State& state = actors.emplace<physics::State>(self);
        const MovementSystems& systems;

        JavaBox(Version version, int face) : systems(javaMovement(version)) {
            room.face = face;
            room.place(state);
            resetComponents(actors, self, JavaPlayer{});
        }
        std::vector<physics::ShulkerLid> lids() const {
            return {room.open(lid, {})};
        }
        void enter(const physics::World& world, std::span<const physics::ShulkerLid> open) {
            JavaTerrain terrain{&world};
            terrain.addLids(open);
            actors.ctx().insert_or_assign(std::move(terrain));
        }
        void tick(bool open, int times = 1) {
            for (int i = 0; i < times; ++i) {
                const auto before = lids();
                const physics::LidWorld still(room, before);
                enter(still, before);
                ecs::run(systems.tick, actors);
                ecs::run(systems.travel, actors);

                lid.open = open;
                lid.tick(physics::ShulkerLidRules{}.step);
                const auto after = lids();
                const physics::LidWorld moved(room, after);
                enter(moved, after);
                pushByLids(actors, self, systems, after);
            }
        }
    };

    void checkJavaOn(Version version) {
        JavaBox box(version, up);
        box.tick(false, 3);
        check(box.state.y == 65 && box.state.onGround, "a player stands on a closed box");
        box.tick(true);
        check(nearly(box.state.y, version == Version::Release1122 ? 65.06 : 65.11, 1e-6) &&
                  !box.state.onGround,
              "an opening lid throws the player up a little");
        for (int i = 0; i < 9; ++i) {
            box.tick(true);
            check(box.state.y > 65 + box.lids().front().reach, "the player stays above the lid");
        }
        box.tick(true, 3);
        check(nearly(box.state.y, 65.5, 1e-6) && box.state.onGround, "a player stands on an open lid");
        for (int i = 0; i < 10; ++i) {
            const float before = box.lids().front().reach;
            box.tick(false);
            check(nearly(box.state.y, 65 + before, 1e-6) && box.state.onGround,
                  "a player goes down with the lid");
        }
        box.tick(false, 2);
        check(box.state.y == 65 && box.state.onGround, "a player ends on the closed box");
    }

    void checkJavaBeside(Version version, int face) {
        JavaBox box(version, face);
        box.tick(false, 3);
        check(nearly(box.room.distance(box.state), 0), "a closed box pushes nobody");
        box.tick(true, 12);
        // 1.20.1 sweeps the whole way instead of half of it.
        const double pushed = version == Version::Release1122 ? 0.51 : 1.1;
        check(nearly(box.room.distance(box.state), pushed), "an opening lid pushes the player away");
        box.tick(false, 12);
        check(nearly(box.room.distance(box.state), pushed), "a closing lid leaves the player there");
        check(box.state.y == 64 && box.state.onGround, "a push to the side keeps the player on the ground");
    }

    void checkJavaUnder(Version version) {
        JavaBox box(version, down);
        box.tick(false, 3);
        for (const bool open : {true, false}) {
            for (int i = 0; i < 12; ++i) {
                box.tick(open);
                check(box.state.y == 64 && box.state.onGround,
                      "a lid does not push the player through the floor");
            }
        }
        check(box.state.x == 0.5 && box.state.z == 0.5, "a lid pushes only where it opens");
    }

    void checkJavaWall(Version version, int face) {
        JavaBox box(version, face);
        box.lid = {.open = true, .before = 1, .progress = 1};
        const auto [axis, step] = physics::WayOf(box.lids().front());
        auto& along = axis == 0 ? box.state.x : box.state.z;
        along += step;
        for (int i = 0; i < 20; ++i) {
            (axis == 0 ? box.state.vx : box.state.vz) = -0.2 * step;
            box.tick(true);
        }
        check(nearly(box.room.distance(box.state), 0.5), "an open lid stops a player in the next cell");
    }

    void checkJavaSpectator(Version version) {
        JavaBox box(version, up);
        box.actors.emplace<Spectator>(box.self);
        const double y = box.state.y;
        const std::vector lids{box.room.open({.open = true, .progress = 0.1f}, {})};
        pushByLids(box.actors, box.self, box.systems, lids);
        check(box.state.y == y, "a lid does not push a spectator");
    }

    // A Bedrock player next to a box. Only the server pushes; the client keeps the lid solid.
    struct BedrockBox {
        Room room;
        physics::Lid lid;
        PredictedTicks history;
        Orders orders;
        Body body;

        explicit BedrockBox(int face, bool open = false) {
            room.face = face;
            lid = {open, open ? 1.0f : 0.0f, open ? 1.0f : 0.0f};
            entt::registry actors;
            const entt::entity player = spawn(actors, MovingPlayer{});
            actors.emplace<Simulated>(player);
            room.place(actors.get<physics::State>(player));
            orders = Orders(actors, player);
            body = Body(actors, player);
        }
        physics::State& state() {
            return body.edit<physics::State>();
        }
        void tick(bool open) {
            PredictedTick next{.tick = history.ticks.size() + 1, .orders = orders};
            next.before = body;
            next.lids = {room.open(lid, physics::bedrockShulkerLid)};
            history.record(std::move(next));
            body = replay(history, history.ticks.size() - 1, body, room);
            lid.open = open;
            lid.tick(physics::bedrockShulkerLid.step);
        }
        // The top of the lid, with the rounding of the collision.
        float top() const {
            const auto open = physics::OpenBox(room.open(lid, physics::bedrockShulkerLid));
            return 64.0f + static_cast<float>(open.y1);
        }
    };

    void checkBedrockLid() {
        physics::Lid lid{.open = true};
        for (int i = 0; i < 19; ++i) {
            lid.tick(physics::bedrockShulkerLid.step);
        }
        check(lid.progress < 0.99f, "a Bedrock lid takes a second");
        lid.tick(physics::bedrockShulkerLid.step);
        lid.tick(physics::bedrockShulkerLid.step);
        check(lid.progress == 1, "a Bedrock lid is open after a second");

        const auto half =
            Room{}.open({.open = true, .before = 0.5f, .progress = 0.55f}, physics::bedrockShulkerLid);
        check(nearly(half.reach, 0.4375), "a Bedrock box follows one tick behind its slowing lid");
    }

    void checkBedrockOn() {
        BedrockBox box(up);
        for (int i = 0; i < 24; ++i) {
            // The server puts the player on the lid.
            const float top = box.top();
            box.state().y = top;
            box.state().hasBox = false;
            box.tick(true);
            check(nearly(box.state().y, top) && box.state().onGround, "a carried player stays on the lid");
        }
        check(nearly(box.state().y, 65.5), "a Bedrock player stands on an open lid");
        for (int i = 0; i < 24; ++i) {
            const float top = box.top();
            box.tick(false);
            check(nearly(box.state().y, top) && box.state().onGround,
                  "a Bedrock player goes down with the lid");
        }
        check(nearly(box.state().y, 65), "a Bedrock player ends on the closed box");
    }

    void checkBedrockBeside(int face) {
        BedrockBox box(face, true);
        const auto [axis, step] = physics::WayOf(box.room.open({}, {}));
        const auto walk = [&, axis = axis, step = step](bool open) {
            auto& state = box.state();
            (axis == 0 ? state.vx : state.vz) = -0.2 * step;
            box.tick(open);
        };
        (axis == 0 ? box.state().x : box.state().z) += step;
        for (int i = 0; i < 20; ++i) {
            walk(true);
        }
        check(nearly(box.room.distance(box.state()), 0.5), "an open lid stops a Bedrock player");
        for (int i = 0; i < 24; ++i) {
            walk(false);
        }
        check(nearly(box.room.distance(box.state()), 0), "a Bedrock player follows a closing lid");
        check(nearly(box.state().y, 64) && box.state().onGround, "a lid at the side is no step");
    }

    void checkBedrockUnder() {
        BedrockBox box(down);
        for (const bool open : {true, false}) {
            for (int i = 0; i < 24; ++i) {
                box.tick(open);
                check(nearly(box.state().y, 64) && box.state().onGround,
                      "a Bedrock lid does not push the player through the floor");
            }
        }
    }

    void checkBedrockReplay() {
        BedrockBox box(up, true);
        box.state().y = 65.5;
        for (int i = 0; i < 16; ++i) {
            box.tick(false);
        }
        auto& ticks = box.history.ticks;
        const auto live = box.state();
        const auto again = replay(box.history, 4, ticks[4].before, box.room).get<physics::State>();
        check(again.y == live.y && again.vy == live.vy && again.onGround == live.onGround,
              "a replayed tick sees the lid of its own time");

        auto& corrected = ticks[4].after;
        corrected.edit<physics::State>().y += 0.2;
        corrected.edit<physics::State>().vy = 0;
        corrected.edit<physics::State>().hasBox = false;
        replay(box.history, 5, corrected, box.room);
        for (size_t i = 12; i < ticks.size(); ++i) {
            const auto& after = ticks[i].after.get<physics::State>();
            check(nearly(after.y, 65 + ticks[i].lids.front().reach) && after.onGround,
                  "a corrected player lands on the lid as it was in each tick");
        }
    }
}

int main() {
    for (const Version version : laterVersions) {
        checkJavaOn(version);
        checkJavaUnder(version);
        checkJavaSpectator(version);
        for (const int side : sides) {
            checkJavaBeside(version, side);
            checkJavaWall(version, side);
        }
    }
    check(!javaMovement(Version::Release189).lidPush, "1.8.9 has no shulker boxes");

    checkBedrockLid();
    checkBedrockOn();
    checkBedrockUnder();
    for (const int side : sides) {
        checkBedrockBeside(side);
    }
    checkBedrockReplay();

    std::puts(failures ? "shulker lid selftest FAILED" : "shulker lid selftest ok");
    return failures ? 1 : 0;
}
