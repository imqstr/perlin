#pragma once
#include "client/systems/player/component/bedrock/Body.hpp"
#include "client/systems/player/component/bedrock/BreathBlock.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/JumpStarted.hpp"
#include "client/systems/player/component/bedrock/Orders.hpp"
#include "client/systems/player/component/bedrock/Restitution.hpp"
#include "client/systems/player/component/shared/SetFlag.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"
#include "world/movement/VerticalMotion.hpp"

#include <optional>
#include <vector>

// Runs the movement systems of one tick on plain values.
namespace walk {
    namespace physics = perlin::physics;

    struct Controls {
        float forward = 0, strafe = 0;
        bool jump = false, sneak = false, sprint = false, immobile = false;
        bool flying = false, flyToggled = false, flyUp = false, flyDown = false;
        bool noClip = false, creativeFlight = false;
        bool swimming = false, headInWater = false, crawl = false, forceCrouch = false;
        bool gliding = false, glideLift = false;
        float lookY = 0, pitch = 0;
        int riptideLevel = 0;
        std::vector<physics::Box> mobBoxes;
        bool overDescendableBlock = false, inAscendableBlock = false;
        bool canStandOnPowderSnow = false, canClimb = true, wallClimbing = false;
        bool pushTowardsClosestSpace = false, tempted = false;
        physics::bds::GravityFlags gravity;
        std::vector<physics::bds::MovementEffect> movementEffects;
    };

    struct Traits : physics::Attributes {
        float flySpeed = 0.05f, verticalFlySpeed = 1.0f;
        int jumpBoost = 0, levitation = 0;
        bool slowFalling = false, weaving = false;
    };

    struct Walker : physics::State {
        float swimAmount = 0;
        perlin::EyeLevel eyes;
        int jumpDelay = 0;
        float stuckX = 0, stuckY = 0, stuckZ = 0;
        bool hasTeleported = false;
        std::optional<int> spinTicks;
        physics::bds::MovementEffects movementEffects;
        physics::bds::Rotation previousRotation;
        physics::bds::RecoveryState recovery;
        perlin::movement::MoveAttempt attempt;
        std::optional<physics::bds::Float3> restitution;
    };

    inline perlin::movement::Orders ordersOf(const Controls& in, const Traits& traits) {
        using namespace perlin::movement;
        Orders out;
        out.set<Simulated>(true);
        out.set<Immobile>(in.immobile);
        out.edit<physics::MoveVector>() = {in.forward, in.strafe};
        out.edit<physics::Attributes>() = traits;
        out.edit<StatusEffects>() = {.levitation = traits.levitation,
                                     .jumpBoost = traits.jumpBoost,
                                     .slowFalling = traits.slowFalling,
                                     .weaving = traits.weaving};
        out.edit<FlySpeed>() = {traits.flySpeed, traits.verticalFlySpeed};
        out.edit<ClimbAbility>() = {in.canClimb, in.wallClimbing, in.canStandOnPowderSnow};
        out.edit<JumpInput>().held = in.jump || in.flyUp;
        out.edit<SneakInput>().held = in.sneak || in.flyDown;
        out.edit<Look>().pitch = -in.pitch;
        out.edit<LookHeight>().y = in.lookY;
        out.edit<StartingEffects>().effects = in.movementEffects;
        const ScaffoldingContact scaffolding{
            .inside = in.gravity.inScaffolding,
            .over = in.gravity.overScaffolding,
            .ascendable = in.inAscendableBlock,
            .descendable = in.overDescendableBlock,
            .descending = in.overDescendableBlock ? in.sneak : in.gravity.descendThroughBlock};
        if (scaffolding.inside || scaffolding.over || scaffolding.ascendable || scaffolding.descendable ||
            scaffolding.descending) {
            out.edit<ScaffoldingContact>() = scaffolding;
        }
        if (in.riptideLevel > 0) {
            out.edit<RiptideRequest>().level = in.riptideLevel;
        }
        out.edit<SpinTargets>().boxes = in.mobBoxes;
        if (in.gliding) {
            out.edit<Gliding>().lifting = in.glideLift;
        }
        out.set<Sprinting>(in.sprint);
        out.set<Swimming>(in.swimming);
        out.set<Crawling>(in.crawl);
        out.set<ForcedSneak>(in.forceCrouch);
        out.set<Flying>(in.flying);
        out.set<WasFlying>(in.flying != in.flyToggled);
        out.set<NoClip>(in.noClip);
        out.set<Creative>(in.creativeFlight);
        out.set<Weightless>(!in.gravity.hasGravity);
        out.set<Tempted>(in.tempted);
        out.set<SeeksSpace>(in.pushTowardsClosestSpace);
        return out;
    }

    inline perlin::movement::Body bodyOf(const Walker& walker) {
        using namespace perlin::movement;
        Body out;
        out.edit<physics::State>() = walker;
        out.edit<physics::bds::MovementEffects>() = walker.movementEffects;
        out.edit<physics::bds::RecoveryState>() = walker.recovery;
        out.edit<SwimAmount>().value = walker.swimAmount;
        out.edit<perlin::EyeLevel>() = walker.eyes;
        out.edit<LastRotation>().rotation = walker.previousRotation;
        out.edit<MoveAttempt>() = walker.attempt;
        out.set<HeldByTeleport>(walker.hasTeleported);
        if (walker.jumpDelay > 0) {
            out.edit<JumpDelay>().ticks = walker.jumpDelay;
        }
        if (walker.stuckX != 0 || walker.stuckY != 0 || walker.stuckZ != 0) {
            out.edit<StuckInBlock>().multiplier = {walker.stuckX, walker.stuckY, walker.stuckZ};
        }
        if (walker.spinTicks) {
            out.edit<SpinAttack>().ticks = *walker.spinTicks;
        }
        return out;
    }

    inline void store(const perlin::movement::Body& body, Walker& walker) {
        using namespace perlin::movement;
        static_cast<physics::State&>(walker) = body.get<physics::State>();
        walker.movementEffects = body.get<physics::bds::MovementEffects>();
        walker.recovery = body.get<physics::bds::RecoveryState>();
        walker.swimAmount = body.get<SwimAmount>().value;
        walker.eyes = body.get<perlin::EyeLevel>();
        walker.previousRotation = body.get<LastRotation>().rotation;
        walker.attempt = body.has<MoveAttempt>() ? body.get<MoveAttempt>() : MoveAttempt{};
        walker.hasTeleported = body.has<HeldByTeleport>();
        walker.jumpDelay = body.has<JumpDelay>() ? body.get<JumpDelay>().ticks : 0;
        const auto stuck =
            body.has<StuckInBlock>() ? body.get<StuckInBlock>().multiplier : physics::bds::Float3{};
        walker.stuckX = stuck.x;
        walker.stuckY = stuck.y;
        walker.stuckZ = stuck.z;
        walker.spinTicks =
            body.has<SpinAttack>() ? std::optional(body.get<SpinAttack>().ticks) : std::nullopt;
    }

    // Returns whether a jump started.
    inline bool Step(Walker& walker, const Controls& controls, const Traits& traits,
                     const physics::World& world) {
        using namespace perlin::movement;
        entt::registry actors;
        const entt::entity actor = actors.create();
        actors.ctx().insert_or_assign(Terrain{&world});
        ordersOf(controls, traits).restore(actors, actor);
        bodyOf(walker).restore(actors, actor);
        setFlag<HeadInWater>(actors, actor, controls.headInWater);
        actors.emplace<BreathBlock>(actor, controls.headInWater ? BreathBlock::Liquid : BreathBlock::Air);
        if (walker.restitution) {
            actors.emplace<Restitution>(actor, *walker.restitution);
        }
        perlin::ecs::run(bedrockMovement.travel, actors);
        store(Body(actors, actor), walker);
        const auto* restitution = actors.try_get<Restitution>(actor);
        walker.restitution = restitution ? std::optional(restitution->velocity) : std::nullopt;
        return actors.all_of<JumpStarted>(actor);
    }
}
