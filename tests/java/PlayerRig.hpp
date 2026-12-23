#pragma once
// A Java player without a session: runs the movement systems on one body.
#include "client/systems/player/component/shared/Blind.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/Hungry.hpp"
#include "client/systems/player/component/shared/SetFlag.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/shared/SprintTap.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/java/DolphinsGrace.hpp"
#include "client/systems/player/component/java/FlewAtTickStart.hpp"
#include "client/systems/player/component/java/JumpBoost.hpp"
#include "client/systems/player/component/java/JumpCooldown.hpp"
#include "client/systems/player/component/java/Levitation.hpp"
#include "client/systems/player/component/java/Player.hpp"
#include "client/systems/player/component/java/SlowFalling.hpp"
#include "client/systems/player/component/java/SlowedByItem.hpp"
#include "client/systems/player/component/java/SprintTimer.hpp"
#include "client/systems/player/component/java/StuckInBlock.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/system/java/AccelerationSystem.hpp"
#include "client/systems/player/system/java/BlockContactSystem.hpp"
#include "client/systems/player/system/java/BlockEscapeSystem.hpp"
#include "client/systems/player/system/java/BoatSystem.hpp"
#include "client/systems/player/system/java/CollisionSystem.hpp"
#include "client/systems/player/system/java/GlideTravelSystem.hpp"
#include "client/systems/player/system/java/LandingSystem.hpp"
#include "client/systems/player/system/java/LavaSystem.hpp"
#include "client/systems/player/system/java/MoveInputSystem.hpp"
#include "client/systems/player/system/java/MovementTick.hpp"
#include "client/systems/player/system/java/SprintSystem.hpp"
#include "client/systems/player/system/java/StrideSystem.hpp"
#include "client/systems/player/system/java/WaterSystem.hpp"

#include <entt/entity/registry.hpp>
#include <optional>

namespace rig {
    using namespace perlin;
    using namespace perlin::movement;
    using ecs::System;
    using ecs::system;

    struct Controls {
        float forward = 0, strafe = 0;
        float speed = 0.1f, flySpeed = 0.05f;
        int jumpBoost = 0, depthStrider = 0;
        bool jump = false, sneak = false, sprint = false, flying = false, noClip = false, usingItem = false;
    };

    struct Travel {
        float pitch = 0;
        bool glide = false, slowFalling = false, dolphinsGrace = false, ultraWarm = false;
        bool leatherBoots = false, soulSpeed = false;
        int swiftSneak = 0, minimumY = -64, levitation = 0;
    };

    struct Air : physics::World {
        physics::BlockShape Query(int, int, int) const override {
            return {};
        }
    };

    // The physics state and the components that outlive a tick.
    struct Walker : physics::State {
        bool glides = false, swims = false, crawls = false;
        AirSpeed airSpeed;
        BorderSide side;
        WalkDistance walked;
        std::optional<JumpCooldown> cooldown;
        std::optional<JavaStuckInBlock> stuck;
    };

    class Player {
    public:
        Player(Walker& body, const physics::World& world, java::BorderBounds border = {}) : body(body) {
            resetComponents(actors, self, JavaPlayer{});
            put<physics::State>(body);
            put(body.airSpeed);
            put(body.side);
            put(body.walked);
            if (body.cooldown) {
                put(*body.cooldown);
            }
            if (body.stuck) {
                put(*body.stuck);
            }
            flag<Gliding>(body.glides);
            flag<Swimming>(body.swims);
            flag<Crawling>(body.crawls);
            JavaTerrain terrain{.blocks = &world, .border = border};
            if (const auto* entities = world.CollisionEntityBoxes()) {
                terrain.obstacles = *entities;
            }
            actors.ctx().emplace<JavaTerrain>(std::move(terrain));
        }

        template <class T> void put(const T& component) {
            actors.emplace_or_replace<T>(self, component);
        }
        template <class T> void flag(bool on) {
            setFlag<T>(actors, self, on);
        }
        template <class T> bool has() const {
            return actors.all_of<T>(self);
        }
        template <class T> std::optional<T> find() const {
            const auto* component = actors.try_get<T>(self);
            return component ? std::optional(*component) : std::nullopt;
        }

        void press(const Controls& keys) {
            put(StickInput{keys.forward, keys.strafe});
            put(JumpInput{.held = keys.jump});
            put(SneakInput{.held = keys.sneak});
            put(java::MovementAttribute{.withoutSprint = keys.speed});
            put(JavaFlySpeed{keys.flySpeed});
            actors.get<ArmorPerks>(self).depthStrider = keys.depthStrider;
            if (keys.jumpBoost) {
                put(JumpBoost{keys.jumpBoost});
            }
            const bool flies = keys.flying || keys.noClip;
            flag<Sprinting>(keys.sprint);
            flag<Flying>(flies);
            flag<FlewAtTickStart>(flies);
            flag<Spectator>(keys.noClip);
            flag<SlowedByItem>(keys.usingItem);
        }
        void prepare(const Travel& travel) {
            put(LookPitch{travel.pitch});
            auto& armor = actors.get<ArmorPerks>(self);
            armor.swiftSneak = travel.swiftSneak;
            armor.soulSpeed = travel.soulSpeed;
            armor.leatherBoots = travel.leatherBoots;
            if (travel.levitation > 0) {
                put(Levitation{travel.levitation});
            }
            flag<Gliding>(travel.glide);
            flag<SlowFalling>(travel.slowFalling);
            flag<DolphinsGrace>(travel.dolphinsGrace);
            auto& terrain = actors.ctx().get<JavaTerrain>();
            terrain.bottomY = travel.minimumY;
            terrain.ultraWarm = travel.ultraWarm;
        }

        void run(std::span<const System> systems) {
            ecs::run(systems, actors);
            static_cast<physics::State&>(body) = actors.get<physics::State>(self);
            body.airSpeed = actors.get<AirSpeed>(self);
            body.side = actors.get<BorderSide>(self);
            body.walked = actors.get<WalkDistance>(self);
            body.cooldown = find<JumpCooldown>();
            body.stuck = find<JavaStuckInBlock>();
            body.glides = has<Gliding>();
            body.swims = has<Swimming>();
            body.crawls = has<Crawling>();
        }

    private:
        Walker& body;
        entt::registry actors;
        const entt::entity self = actors.create();
    };

    // These return whether the player jumped.
    inline bool tick(java::Version version, Walker& body, const Controls& keys, const Travel& travel,
                     const physics::World& world) {
        Player player(body, world);
        player.press(keys);
        player.prepare(travel);
        player.run(javaMovement(version).travel);
        return body.cooldown && body.cooldown->ticks == JumpCooldown{}.ticks;
    }
    inline bool tick189(Walker& body, const Controls& keys, const physics::World& world) {
        return tick(java::Version::Release189, body, keys, {}, world);
    }
    inline bool tick1122(Walker& body, const Controls& keys, const physics::World& world, float pitch,
                         bool gliding, int levitation) {
        return tick(java::Version::Release1122, body, keys,
                    {.pitch = pitch, .glide = gliding, .levitation = levitation}, world);
    }
    inline bool tick1201(Walker& body, const Controls& keys, const Travel& travel,
                         const physics::World& world) {
        return tick(java::Version::Release1201, body, keys, travel, world);
    }

    // Moves by the given distance without gravity, drag or keys.
    inline void move189(Walker& body, const physics::World& world, double x, double y, double z,
                        bool sneak = false, bool noClip = false, bool flying = false,
                        java::BorderBounds border = {}) {
        static constexpr System systems[]{
            system<pullOutOfJavaBlock>,   system<stopAtJava189Edge>, system<collideJava189>,
            system<moveJava189Spectator>, system<enterJava189Water>, system<countJavaFall>,
            system<stopAtJavaWalls>,      system<landJava189>,       system<slowOnJava189Slime>,
            system<touchJava189Blocks>,
        };
        Player player(body, world, border);
        player.press({.sneak = sneak, .flying = flying, .noClip = noClip});
        player.put(Stride{.from = {body.x, body.y, body.z}, .wanted = {x, y, z}});
        player.run(systems);
    }

    inline void escape189(Walker& body, const physics::World& world) {
        static constexpr System systems[]{system<escapeJava189Blocks>};
        Player(body, world).run(systems);
    }

    struct Fluids {
        bool water = false, lava = false;
        double pushX = 0;
    };
    inline Fluids sense189(Walker body, const physics::World& world) {
        static constexpr System systems[]{system<senseJava189Water>, system<senseJava189Lava>};
        const double before = body.vx;
        Player(body, world).run(systems);
        return {body.inWater, body.inLava, body.vx - before};
    }

    // Turns a move into speed as in a flight, which has no friction in the air.
    inline void accelerate1122(Walker& body, const physics::World& world, float forward, float strafe,
                               float speed) {
        static constexpr System systems[]{system<faceJava1122>, system<accelerateJava189Flight>};
        Player player(body, world);
        player.press({.flySpeed = speed, .flying = true});
        player.put(physics::MoveVector{forward, strafe});
        player.run(systems);
    }

    inline void boost(Walker& body, const physics::World& world, float pitch, size_t rockets) {
        static constexpr System systems[]{system<boostJavaGliders>};
        Player player(body, world);
        player.put(LookPitch{pitch});
        player.put(AttachedRockets{rockets});
        player.run(systems);
    }

    struct Sprint {
        float forward = 0;
        bool previousSneak = false, previousForward = false, key = false, enoughFood = true;
        bool usingItem = false, blind = false;
    };
    // Returns whether the sprint started or ended.
    inline bool sprint(std::span<const System> systems, Walker body, const physics::World& world,
                       const Sprint& input, bool& sprinting, int& ticksLeft, int& tapTicks) {
        const bool before = sprinting;
        Player player(body, world);
        player.put(StickInput{.forward = input.forward});
        player.put(SprintInput{.held = input.key});
        player.put(SneakInput{.released = input.previousSneak});
        player.put(ForwardPush{.held = input.previousForward});
        player.flag<Sprinting>(sprinting);
        player.flag<Hungry>(!input.enoughFood);
        player.flag<Blind>(input.blind);
        player.flag<SlowedByItem>(input.usingItem);
        if (ticksLeft > 0) {
            player.put(SprintTimer{ticksLeft});
        }
        if (tapTicks > 0) {
            player.put(SprintTap{tapTicks});
        }
        player.run(systems);
        sprinting = player.has<Sprinting>();
        const auto timer = player.find<SprintTimer>();
        const auto tap = player.find<SprintTap>();
        ticksLeft = timer ? timer->ticks : 0;
        tapTicks = tap ? tap->ticks : 0;
        return before != sprinting;
    }

    inline void attack(Walker& body, bool& sprinting, int& ticksLeft) {
        static constexpr System systems[]{system<slowJavaAttacker>};
        Player player(body, Air{});
        player.flag<Sprinting>(sprinting);
        player.put(SprintTimer{ticksLeft});
        player.run(systems);
        const auto timer = player.find<SprintTimer>();
        sprinting = player.has<Sprinting>();
        ticksLeft = timer ? timer->ticks : 0;
    }

    inline bool sprintLegacy(std::span<const System> systems, bool& sprinting, int& ticksLeft, int& tapTicks,
                             bool previousSneak, bool previousForward, float forward, bool onGround,
                             bool collision, bool key, bool allowed, bool usingItem, bool blind) {
        Walker body;
        body.onGround = onGround;
        body.horizontalCollision = collision;
        return sprint(systems, body, Air{},
                      {forward, previousSneak, previousForward, key, allowed, usingItem, blind}, sprinting,
                      ticksLeft, tapTicks);
    }
    inline constexpr System sprint189Systems[]{system<endLongJava189Sprint>, system<ageJava189SprintTaps>,
                                               system<sprintJava189>};
    inline constexpr System sprint1122Systems[]{system<ageJava189SprintTaps>, system<sprintJava1122>};
    inline constexpr System sprint1201Systems[]{system<ageJava1201SprintTaps>, system<sprintJava1201>};

    inline bool sprint189(bool& sprinting, int& ticksLeft, int& tapTicks, bool previousSneak,
                          bool previousForward, float forward, bool onGround, bool collision, bool key,
                          bool allowed, bool usingItem, bool blind) {
        return sprintLegacy(sprint189Systems, sprinting, ticksLeft, tapTicks, previousSneak, previousForward,
                            forward, onGround, collision, key, allowed, usingItem, blind);
    }
    inline bool sprint1122(bool& sprinting, int& ticksLeft, int& tapTicks, bool previousSneak,
                           bool previousForward, float forward, bool onGround, bool collision, bool key,
                           bool allowed, bool usingItem, bool blind) {
        return sprintLegacy(sprint1122Systems, sprinting, ticksLeft, tapTicks, previousSneak, previousForward,
                            forward, onGround, collision, key, allowed, usingItem, blind);
    }
    inline bool sprint1201(const Walker& body, const Sprint& input, bool& sprinting, int& tapTicks) {
        int ticksLeft = 0;
        return sprint(sprint1201Systems, body, Air{}, input, sprinting, ticksLeft, tapTicks);
    }

    inline void rowBoat(std::span<const System> systems, RowedBoat& boat, const physics::World& world,
                        const JavaVehicle::Steering& keys, bool weightless) {
        Walker body;
        Player player(body, world);
        JavaVehicle vehicle;
        vehicle.steering = keys;
        vehicle.weightless = weightless;
        player.put(vehicle);
        player.put(boat);
        player.run(systems);
        boat = *player.find<RowedBoat>();
    }
    inline void row1122(RowedBoat& boat, const physics::World& world,
                        const JavaVehicle::Steering& keys = {}) {
        static constexpr System systems[]{system<floatJava1122Boats>, system<rowJavaBoats>,
                                          system<moveJava1122Boats>};
        rowBoat(systems, boat, world, keys, false);
    }
    inline void row1201(RowedBoat& boat, const physics::World& world, const JavaVehicle::Steering& keys = {},
                        bool weightless = false) {
        static constexpr System systems[]{system<pushJava1201Boats>, system<floatJava1201Boats>,
                                          system<rowJavaBoats>, system<moveJava1201Boats>};
        rowBoat(systems, boat, world, keys, weightless);
    }
}
