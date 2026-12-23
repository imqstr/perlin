#include "client/systems/player/component/ArmorFlyEnabled.hpp"
#include "client/systems/player/component/ArmorPerks.hpp"
#include "client/systems/player/component/Asleep.hpp"
#include "client/systems/player/component/AttachedRockets.hpp"
#include "client/systems/player/component/BoatPassenger.hpp"
#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/FlightToggleEnabled.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/ForwardPush.hpp"
#include "client/systems/player/component/GlideRequest.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/HorseJump.hpp"
#include "client/systems/player/component/Immobile.hpp"
#include "client/systems/player/component/JavaSprint.hpp"
#include "client/systems/player/component/JavaTerrain.hpp"
#include "client/systems/player/component/JavaVehicle.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "client/systems/player/component/Landed.hpp"
#include "client/systems/player/component/LookPitch.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/ServerGliding.hpp"
#include "client/systems/player/component/SneakInput.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "client/systems/player/component/Spectator.hpp"
#include "client/systems/player/component/SprintInput.hpp"
#include "client/systems/player/component/Sprinting.hpp"
#include "client/systems/player/component/StatusEffects.hpp"
#include "client/systems/player/component/VehicleMove.hpp"
#include "client/systems/player/system/JavaMovementTick.hpp"
#include "network/java/JavaMovement.hpp"

#include <cmath>
#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin::movement;
namespace java = perlin::java;
namespace physics = perlin::physics;
using java::Version;

namespace {
    constexpr Version versions[]{Version::Release189, Version::Release1122, Version::Release1201};
    constexpr Version laterVersions[]{Version::Release1122, Version::Release1201};

    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }

    // Stone below y = 0 and air above.
    struct Plain : physics::World {
        physics::BlockShape Query(int, int y, int) const override {
            physics::BlockShape block;
            if (y < 0) {
                block.isAir = false;
                block.javaNormalCube = block.javaMaterialSolid = true;
                block.boxes.push_back({0, 0, 0, 1, 1, 1});
            }
            return block;
        }
    };

    struct Keys {
        float forward = 0;
        bool jump = false, sneak = false, sprint = false;
    };

    struct Player {
        Plain plain;
        entt::registry actors;
        entt::entity self = actors.create();
        physics::State& state = actors.emplace<physics::State>(self);
        const MovementSystems& systems;

        explicit Player(Version version) : systems(javaMovement(version)) {
            state.x = state.z = 0.5;
            state.onGround = true;
            actors.emplace<JumpInput>(self);
            actors.emplace<SneakInput>(self);
            actors.emplace<SprintInput>(self);
            actors.emplace<ForwardPush>(self);
            actors.emplace<JavaSprint>(self);
            actors.emplace<HorseJump>(self);
            actors.emplace<StatusEffects>(self);
            actors.emplace<LookPitch>(self);
            actors.emplace<ArmorPerks>(self);
            actors.emplace<AttachedRockets>(self);
            actors.emplace<java::MovementAttribute>(self);
            actors.ctx().insert_or_assign(JavaTerrain{&plain});
        }

        void tick(Keys keys = {}, int times = 1) {
            for (int i = 0; i < times; ++i) {
                actors.remove<FlightRequest, GlideRequest, HorseJumpRequest, Landed, VehicleMove>(self);
                actors.get<JumpInput>(self).update(keys.jump);
                actors.get<SneakInput>(self).update(keys.sneak);
                actors.get<SprintInput>(self).update(keys.sprint);
                physics::java189::Controls controls;
                controls.forward = keys.forward;
                controls.jump = keys.jump;
                controls.sneak = keys.sneak;
                controls.noClip = has<Spectator>();
                actors.emplace_or_replace<physics::java189::Controls>(self, controls);
                perlin::ecs::run(systems.tick, actors);
            }
        }
        template <class T> bool has() const {
            return actors.all_of<T>(self);
        }
        void board(JavaVehicle::Kind kind) {
            JavaVehicle vehicle;
            vehicle.kind = kind;
            vehicle.driven = true;
            vehicle.steering.forward = true;
            vehicle.runtime = vehicle.spawn = 1;
            vehicle.position = {8.5, 0.0, 8.5};
            vehicle.onGround = true;
            vehicle.passengers = 1;
            actors.emplace_or_replace<JavaVehicle>(self, vehicle);
        }
        void fall() {
            state.y = 40;
            state.vy = -0.5;
            state.onGround = false;
        }
    };

    void checkSprint(Version version) {
        Player player(version);
        player.tick({.forward = 1, .sprint = true});
        check(player.has<Sprinting>(), "the sprint key starts a sprint");
        const auto& speed = player.actors.get<java::MovementAttribute>(player.self);
        check(speed.sprintMultiplier > 1.0, "a sprint raises the speed in the same tick");
        player.tick({.forward = 1}, 598);
        check(player.has<Sprinting>(), "letting go of the key keeps the sprint");
        player.tick({.forward = 1}, 10);
        check(player.has<Sprinting>() == (version != Version::Release189),
              "only 1.8.9 ends a sprint after thirty seconds");
        player.tick();
        check(!player.has<Sprinting>() && speed.sprintMultiplier == 1.0, "standing still ends the sprint");
    }

    void checkFlight(Version version) {
        Player player(version);
        player.state.onGround = false;
        player.state.y = 0.2;
        player.actors.emplace<Flying>(player.self);
        player.tick({.sneak = true}, 6);
        check(!player.has<Flying>(), "touching the ground ends the flight");

        Player spectator(version);
        spectator.actors.emplace<Flying>(spectator.self);
        spectator.actors.emplace<Spectator>(spectator.self);
        spectator.tick({.sneak = true}, 6);
        check(spectator.has<Flying>() && spectator.state.y < 0, "a spectator flies through the ground");
    }

    void checkHorse(Version version) {
        Player player(version);
        player.board(JavaVehicle::Kind::Horse);
        player.tick({.jump = true}, 6);
        check(!player.has<HorseJumpRequest>(), "holding the key only charges the jump");
        player.tick();
        const auto* jump = player.actors.try_get<HorseJumpRequest>(player.self);
        check(jump && jump->power == 50, "five ticks charge half a jump");
        player.tick();
        check(!player.has<HorseJumpRequest>(), "a jump is sent once");
    }

    void checkSeats(Version version) {
        Player player(version);
        player.board(JavaVehicle::Kind::Other);
        player.actors.emplace<Passenger>(player.self, glm::dvec3{3, 5, 7});
        player.tick({.forward = 1});
        check(player.state.x == 3 && player.state.y == 5 && player.state.z == 7,
              "a passenger stays on the seat");

        player.board(JavaVehicle::Kind::Boat);
        player.tick({.forward = 1});
        if (version == Version::Release189) {
            check(!player.has<VehicleMove>() && player.state.x == 3, "1.8.9 leaves its boats to the server");
            return;
        }
        check(player.has<BoatPassenger>() && player.has<VehicleMove>(), "the driver moves the boat");
        check(std::abs(player.state.x - 8.5) < 1 && std::abs(player.state.z - 8.5) < 1,
              "the driver sits in the boat");

        player.actors.emplace<Immobile>(player.self);
        player.tick({.forward = 1});
        check(!player.has<VehicleMove>(), "a driver who watches another entity does not row");
    }

    void checkRest(Version version) {
        Player player(version);
        player.tick({.forward = 1, .sprint = true}, 5);
        player.actors.emplace<Immobile>(player.self);
        player.actors.emplace<Asleep>(player.self);
        const double z = player.state.z;
        player.tick({.forward = 1, .sprint = true});
        check(player.state.z == z && player.state.vz == 0 && !player.has<Sprinting>(),
              "a sleeping player does not move");
        if (version == Version::Release1122) {
            check(player.state.collisionHeight == 0.2f, "1.12.2 lies down in the bed");
        }
    }

    void checkElytra() {
        {
            Player player(Version::Release189);
            player.actors.emplace<ArmorFlyEnabled>(player.self);
            player.fall();
            player.tick({.jump = true});
            check(!player.has<GlideRequest>() && !player.has<Gliding>(), "1.8.9 has no elytra");
        }
        {
            Player player(Version::Release1122);
            player.fall();
            player.tick({.jump = true});
            check(!player.has<GlideRequest>(), "a start needs an elytra");
            player.actors.emplace<ArmorFlyEnabled>(player.self);
            player.tick({.jump = true});
            check(!player.has<GlideRequest>(), "a held key does not start to glide");
            player.tick();
            player.tick({.jump = true});
            check(player.has<GlideRequest>() && !player.has<Gliding>(), "1.12.2 waits for the server");
            player.actors.emplace<ServerGliding>(player.self);
            player.tick();
            check(player.has<Gliding>() && player.state.gliding, "1.12.2 glides when the server says so");
        }
        {
            Player player(Version::Release1122);
            player.actors.emplace<ArmorFlyEnabled>(player.self);
            player.fall();
            player.state.vy = 0.1;
            player.tick({.jump = true});
            check(!player.has<GlideRequest>(), "1.12.2 does not start to glide on the way up");
        }
        {
            Player player(Version::Release1201);
            player.actors.emplace<ArmorFlyEnabled>(player.self);
            player.fall();
            player.tick({.jump = true});
            check(player.has<GlideRequest>() && player.has<Gliding>(), "1.20.1 glides at once");
            player.tick();
            check(!player.has<GlideRequest>() && player.has<Gliding>(), "the start is sent once");
            player.actors.remove<ArmorFlyEnabled>(player.self);
            player.tick();
            check(!player.has<Gliding>(), "taking the elytra off ends the glide");
        }
        {
            Player player(Version::Release1201);
            player.actors.emplace<ArmorFlyEnabled>(player.self);
            player.fall();
            player.state.onClimbable = true;
            player.tick({.jump = true});
            check(!player.has<GlideRequest>() && !player.has<Gliding>(),
                  "1.20.1 does not start to glide on a ladder");
        }
        {
            Player player(Version::Release1201);
            player.actors.emplace<ArmorFlyEnabled>(player.self);
            player.actors.emplace<FlightToggleEnabled>(player.self);
            player.actors.emplace<Flying>(player.self);
            player.fall();
            player.tick({.jump = true});
            player.tick();
            player.tick({.jump = true});
            check(!player.has<Flying>() && !player.has<GlideRequest>() && !player.has<Gliding>(),
                  "the jump that ends a 1.20.1 flight does not start to glide");
        }
        {
            Player player(Version::Release1201);
            player.actors.emplace<ArmorFlyEnabled>(player.self);
            player.fall();
            player.tick({.jump = true});
            player.board(JavaVehicle::Kind::Other);
            player.actors.emplace<Passenger>(player.self, glm::dvec3{0.5, 40, 0.5});
            player.tick();
            player.actors.remove<JavaVehicle, Passenger>(player.self);
            player.tick();
            check(!player.has<Gliding>(), "a player who leaves a vehicle in the air does not glide on");
        }
    }
}

int main() {
    for (const Version version : versions) {
        checkSprint(version);
        checkFlight(version);
        checkHorse(version);
        checkSeats(version);
        checkRest(version);
    }
    checkElytra();
    for (const Version version : laterVersions) {
        Player player(version);
        player.tick({.sneak = true});
        check(player.state.collisionHeight < 1.7f, "sneaking lowers the body since 1.9");
    }
    check(javaMovement(Version::Release1122).afterMove.empty() &&
              !javaMovement(Version::Release1201).afterMove.empty(),
          "only 1.20.1 is pushed by its own pistons");

    std::puts(failures ? "java movement selftest FAILED" : "java movement selftest ok");
    return failures ? 1 : 0;
}
