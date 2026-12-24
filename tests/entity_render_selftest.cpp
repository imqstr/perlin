#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/entity/EntityQuery.hpp"
#include "client/systems/entity/PersonaAnimation.hpp"
#include "client/systems/entity/EntityRenderer.hpp"
#include "client/systems/actor/EntityScale.hpp"
#include "client/systems/entity/JavaAnimation.hpp"
#include "client/systems/particle/ParticleSystem.hpp"
#include "client/systems/entity/BlockEntityView.hpp"
#include "world/level/block/BlockPalette.hpp"
#include <algorithm>
#include <chrono>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <tuple>
using namespace perlin;
static void Check(bool ok, const char* why) {
    if (!ok) {
        std::cerr << why << '\n';
        std::exit(1);
    }
}

static void TestParticleDensity() {
    using namespace particle;
    ParticleSystem particles;
    auto rates = NormalRates();
    rates[size_t(Kind::Smoke)] = 50;
    rates[size_t(Kind::Heart)] = 0;
    const auto hidden = particles.SetDensity(100, rates);
    Check((hidden & (1u << unsigned(Kind::Heart))) != 0, "hide zero-density particles");
    for (int i = 0; i < 100; ++i) {
        particles.Spawn(Kind::Smoke, {});
        particles.Spawn(Kind::Heart, {});
    }
    Check(particles.Count() == 50, "per-effect particle density");
    particles.Clear();
    particles.SetDensity(200, NormalRates());
    particles.Spawn(Kind::Smoke, {});
    Check(particles.Count() == 2, "double particle rate");
    particles.SetDensity(0, NormalRates());
    particles.Spawn(Kind::Smoke, {});
    Check(particles.Count() == 2, "zero particle rate");
}

static void TestBlockDebris() {
    using namespace particle;
    ParticleSystem particles;
    WorldAccess world;
    bool bedrock = true;
    particles.tileFor = [&](uint16_t, int, int, int, int, TileChoice& choice) {
        choice.tile = 7;
        choice.bedrock = bedrock;
        choice.hi.y = 0.5;
        return true;
    };
    particles.Destroy(-2, 64, 3, 1);
    std::vector<Quad> quads;
    particles.Collect(0, world, quads);
    Check(quads.size() == 100, "Bedrock default destruction count");
    for (const auto& q : quads) {
        Check(q.centre.x >= -2 && q.centre.x <= -1 && q.centre.y >= 64 && q.centre.y <= 65 &&
                  q.centre.z >= 3 && q.centre.z <= 4,
              "debris starts within the destroyed block");
        Check(q.lookAtCamera && q.terrainTile == 7 && q.abgr == 0xffffffffu,
              "debris keeps the lit tile colour");
        Check(q.half >= 0.0375f && q.half <= 0.075f && std::abs(q.half - (0.0375f + q.u0 * 0.05f)) < 1e-6f &&
                  std::abs(q.u1 - q.u0 - 0.25f) < 1e-6f && q.v0 >= 0 && q.v1 <= 1,
              "Bedrock size and continuous quarter-tile crop share the first random value");
    }
    const auto start = quads.front().centre;
    particles.UpdateDebris(0.01f, world);
    quads.clear();
    particles.Collect(0, world, quads, 1u << static_cast<unsigned>(Kind::Terrain));
    Check(quads.empty(), "terrain particle visibility applies to Bedrock");
    particles.Collect(0, world, quads);
    Check(quads.front().centre != start, "debris moves between ticks");
    for (int i = 0; i < 21; ++i)
        particles.UpdateDebris(0.1f, world);
    Check(particles.Count() == 0, "debris expires");
    particles.Crack(1, 2, 3, 1, 1);
    quads.clear();
    particles.Collect(0, world, quads);
    Check(quads.size() == 1 && std::abs(quads.front().centre.y - 2.6) < 1e-6,
          "one hit particle just above a slab");
    particles.Clear();
    bedrock = false;
    particles.Destroy(0, 0, 0, 1);
    Check(particles.Count() == 64, "Java style retains its existing grid");
}

static void TestJavaParticles() {
    using namespace particle;
    using java::ParticleSprite;
    const auto pixels = JavaParticlePixels();
    Check(pixels.size() == javaSheetWidth * javaSheetHeight * 4, "Java particle sheet dimensions");
    for (int row = 1; row < 8; ++row) {
        size_t visible = 0;
        for (int y = row * 32; y < (row + 1) * 32; ++y) {
            for (int x = 0; x < 32; ++x)
                visible += pixels[4 * (y * javaSheetWidth + x) + 3] != 0;
        }

        Check(visible > 0 && visible < 1024, "particle mask has detail and transparency");
    }

    java::ParticleBurst burst;
    burst.sprite = ParticleSprite::Shriek;
    burst.delay = 2;
    ParticleSystem particles;
    WorldAccess world;
    std::vector<Quad> quads;
    Check(particles.SpawnJavaBurst(burst, 0, {}, 1) == 1, "spawn delayed shriek");
    particles.Tick(world, {});
    particles.Collect(0.5f, world, quads);
    Check(quads.empty(), "hidden during shriek delay");
    particles.Tick(world, {});
    particles.Tick(world, {});
    particles.Collect(1, world, quads);
    Check(quads.size() == 2 && quads[0].shriekFace == 1 && quads[1].shriekFace == -1 &&
              quads[0].terrainTile == javaParticleSheet && quads[0].centre.y == 0.1 &&
              quads[0].half == 0.85f * (2.f / 30.f * 0.75f),
          "shriek faces, rise and growth");
    for (int i = 0; i < 30; ++i)
        particles.Tick(world, {});

    Check(!particles.Count(), "shriek expires after delay and lifetime");

    burst = {};
    burst.sprite = ParticleSprite::SonicBoom;
    burst.offset[0] = 1;
    burst.speed = 1;
    particles.SpawnJavaBurst(burst, 0, {}, 1);
    for (int i = 0; i < 8; ++i)
        particles.Tick(world, {});

    quads.clear();
    particles.Collect(0, world, quads);
    Check(quads.size() == 1 && quads[0].centre.x == 0 && quads[0].half == 1.5f &&
              quads[0].u0 == (7 * 32 + 0.5f) / javaSheetWidth,
          "stationary sonic boom advances frames");

    particles.Clear();
    burst.sprite = ParticleSprite::SculkCharge;
    burst.roll = -0.75f;
    particles.SpawnJavaBurst(burst, 0, {}, 1);
    particles.Tick(world, {});
    quads.clear();
    particles.Collect(1, world, quads);
    Check(quads.size() == 1 && quads[0].roll == burst.roll && quads[0].centre.x == 1,
          "charge retains velocity and rotation");

    particles.Clear();
    burst.sprite = ParticleSprite::Sweep;
    particles.SpawnJavaBurst(burst, 0, {}, 1);
    quads.clear();
    particles.Collect(0, world, quads);
    Check(quads.size() == 1 && quads[0].half == 0.5f, "sweep scale");
    for (int i = 0; i < 5; ++i)
        particles.Tick(world, {});

    Check(!particles.Count(), "sweep expires");
    particles.AddJavaCrit(1, {}, 0.6f, 1.8f, true);
    Check(particles.Count() > 0 && particles.Count() <= 16, "critical emitter starts immediately");
    particles.Clear();
    particles.Tick(world, {});
    Check(!particles.Count(), "reset clears pending emissions");
}

static void TestJavaImpulsePrediction() {
    entity::EntityTracker tracker;
    tracker.AddPlayer(2, 22, "uuid", "Remote", {}, 0, 0, 0, 0, "", true);
    tracker.SetJavaKnockbackResistance(2, 0.3123456789);
    entity::Entity target;
    Check(tracker.Find(2, target) && target.javaKnockbackResistance == 0.3123456789,
          "preserve double knockback resistance");
    const glm::dvec3 impulse{0, 0.4, 0.5};
    Check(tracker.PredictJavaImpulse(target, impulse), "predict living target velocity");
    Check(tracker.Find(2, target) && target.vel == impulse, "predicted velocity is visible");

    tracker.SetMotion(2, impulse);
    Check(!tracker.PredictJavaImpulse(target, {}), "server motion wins even when numerically unchanged");
    Check(tracker.Find(2, target), "find target after motion");
    tracker.SetJavaKnockbackResistance(2, 1.5);
    Check(!tracker.PredictJavaImpulse(target, {}), "resistance update invalidates an old hit");
    Check(tracker.Find(2, target) && target.javaKnockbackResistance == 1, "resistance upper limit");

    tracker.RemoveRuntime(2);
    tracker.AddPlayer(2, 23, "other", "Other", {}, 0, 0, 0, 0, "", true);
    Check(!tracker.PredictJavaImpulse(target, {}), "discard impulse after runtime ID reuse");
}

static void TestJavaVehiclePrediction() {
    entity::EntityTracker tracker;
    tracker.UseJavaSystems(java::Version::Release1201);
    tracker.AddEntity(1, 21, "minecraft:boat", {}, 0, 0, 0, 0, 1, 0, 0, 0, true);
    tracker.AddPlayer(2, 22, "uuid", "Passenger", {}, 0, 0, 0, 0, "");
    tracker.SetVehicle(22, 21, entity::JavaPassengerSeat{false, true});

    entity::Entity passenger;
    Check(tracker.Find(2, passenger) && passenger.vehicleUid == 21 && passenger.javaSeat &&
              passenger.javaSeat->multiple && !passenger.javaSeat->first,
          "remote player occupies the second boat seat");
    tracker.SetVehicle(22, 0);
    Check(tracker.Find(2, passenger) && !passenger.javaSeat && !passenger.vehicleUid,
          "dismount clears the passenger seat");

    entity::Entity mount;
    Check(tracker.Find(1, mount), "missing boat");
    const std::array<bool, 2> paddles{true, false};
    Check(tracker.PredictJavaVehicle(mount, {1, 2, 3}, {0, 0, 1}, 10, 0, false, paddles),
          "driver prediction rejected");
    entity::Entity predicted;
    Check(tracker.Find(1, predicted) && predicted.pos == glm::dvec3(1, 2, 3) && predicted.yaw == 10 &&
              predicted.props.at("java_left_paddle") == 1 && predicted.props.at("java_right_paddle") == 0,
          "predicted hull and paddle state must be visible immediately");

    tracker.TickInterpolation();
    Check(tracker.Find(1, predicted) && predicted.javaRowing[0] == 0.3926991f && predicted.javaRowing[1] == 0,
          "only active paddles progress");
    tracker.SetProperty(1, "java_left_paddle", 0);
    tracker.TickInterpolation();
    Check(tracker.Find(1, predicted) && predicted.javaRowing[0] == 0, "inactive paddles reset");

    tracker.CorrectJavaVehicle(1, {4, 5, 6}, 20, 0);
    Check(!tracker.PredictJavaVehicle(predicted, {}, {}, 0, 0, false), "stale prediction after correction");
    entity::Entity corrected;
    Check(tracker.Find(1, corrected) && corrected.pos == glm::dvec3(4, 5, 6) &&
              corrected.prevPos == corrected.pos && corrected.yaw == 20,
          "vehicle correction must skip ordinary interpolation");

    tracker.RemoveRuntime(1);
    tracker.AddEntity(1, 21, "minecraft:boat", {}, 0, 0, 0, 0, 1, 0, 0, 0, true);
    Check(!tracker.PredictJavaVehicle(mount, {}, {}, 0, 0, false), "stale prediction after runtime ID reuse");
}

static void TestLocalProperties() {
    entity::EntityTracker tracker;
    entity::Entity local;
    tracker.SetSelf(42, "first");
    tracker.SetProperty(42, "test:word", 16777215);
    tracker.SetPropertyText(42, "test:mode", "green");
    tracker.SetProperty(43, "test:word", 0);
    tracker.CopyLocalPresentation(local);
    Check(local.props.contains("test:word") && local.props.find("test:word")->second == 16777215 &&
              local.propText.contains("test:mode") && local.propText.find("test:mode")->second == "green",
          "local properties should survive without a tracked actor");
    tracker.SetSelf(44, "second");
    tracker.CopyLocalPresentation(local);
    Check(!local.props.contains("test:word") && !local.propText.contains("test:mode"),
          "properties should not transfer to a different player");
    tracker.SetProperty(44, "test:word", 1);
    tracker.Clear();
    tracker.CopyLocalPresentation(local);
    Check(!local.props.contains("test:word"), "world clear should discard the local properties");
}

static void TestBlockEntityDraws() {
    using entity::BlockEntityDraw;
    using entity::BlockEntityModel;
    using State = BlockPalette::StateValue;
    auto& palette = BlockPalette::Instance();
    const auto block = [&](const std::string& name, std::vector<std::pair<std::string, State>> states = {}) {
        const auto hash = BlockPalette::HashState(name, states);
        palette.LearnState(hash, name, states);
        return palette.Intern(hash);
    };
    const auto put = [](BlockEntityStore& store, int x, const char* text) {
        json::Value nbt;
        std::string error;
        Check(json::Value::Parse(text, nbt, error), "invalid block entity fixture");
        store.Set(x, 60, 0, nbt);
    };
    const auto draw = [&](const BlockEntityStore& store, const std::vector<SpecialBlock>& blocks) {
        std::vector<BlockEntityDraw> draws;
        entity::BuildBlockEntityDraws(blocks, store, palette, physics::bedrockShulkerLid, 0.5f, draws);
        return draws;
    };
    const std::vector<std::pair<std::string, State>> south{
        {"minecraft:cardinal_direction", {State::String, 0, "south"}}};

    for (const auto& [name, single, doubled] :
         {std::tuple{"minecraft:chest", BlockEntityModel::Chest, BlockEntityModel::DoubleChest},
          std::tuple{"minecraft:trapped_chest", BlockEntityModel::TrappedChest,
                     BlockEntityModel::DoubleTrappedChest},
          std::tuple{"minecraft:waxed_weathered_copper_chest", BlockEntityModel::WeatheredCopperChest,
                     BlockEntityModel::DoubleWeatheredCopperChest}}) {
        const auto id = block(name, south);
        const std::vector<SpecialBlock> pair{{0, 60, 0, id}, {1, 60, 0, id}};
        BlockEntityStore store;
        const auto apart = draw(store, pair);
        Check(apart.size() == 2 && apart[0].model == single && apart[1].model == single,
              "adjacent chests stay single until the server pairs them");
        put(store, 1, R"({"id":"Chest","pairx":0,"pairz":0})");
        const auto joined = draw(store, pair);
        Check(joined.size() == 1 && joined[0].model == doubled && joined[0].origin.x == 0,
              "one half draws a paired chest");
    }

    BlockEntityStore store;
    const auto skull = block("minecraft:skeleton_skull"), sign = block("minecraft:oak_hanging_sign"),
               banner = block("minecraft:standing_banner"),
               statue = block("minecraft:waxed_oxidized_copper_golem_statue", south);
    Check(draw(store, {{0, 60, 0, sign}}).empty(), "a sign without text needs no mesh");
    put(store, 0, R"({"id":"Sign","FrontText":{"Text":"front"}})");
    put(store, 1, R"({"id":"Skull","SkullType":5})");
    put(store, 2,
        R"({"id":"Banner","Base":1,"Patterns":[{"Pattern":"bs","Color":3},{"Pattern":"?","Color":4}]})");
    const auto draws =
        draw(store, {{0, 60, 0, sign}, {1, 60, 0, skull}, {2, 60, 0, banner}, {3, 60, 0, statue}});
    Check(draws.size() == 4 && draws[0].kind == BlockEntityDraw::Kind::Sign && draws[0].hanging &&
              draws[0].front == "front",
          "hanging sign text");
    Check(draws[1].model == BlockEntityModel::DragonHead, "the server's skull type wins over the block");
    Check(draws[2].model == BlockEntityModel::StandingBanner && draws[2].color == 14 &&
              draws[2].patterns.size() == 1 &&
              draws[2].patterns[0] ==
                  std::pair{std::string("textures/entity/banner/banner_stripe_bottom"), 12},
          "banner base and known patterns");
    Check(draws[3].model == BlockEntityModel::OxidizedCopperGolem, "waxed statues keep their oxidation");

    put(store, 4, R"({"id":"ShulkerBox","facing":4})");
    store.SetLidOpen(4, 60, 0, true);
    store.TickLid({4, 60, 0}, 1.0f);
    const auto boxes = draw(store, {{4, 60, 0, block("minecraft:light_gray_shulker_box")},
                                    {5, 60, 0, block("minecraft:undyed_shulker_box")},
                                    {6, 60, 0, palette.ShulkerBox("minecraft:black_shulker_box", 3)}});
    Check(boxes.size() == 3 && boxes[0].model == BlockEntityModel::ShulkerBox && boxes[0].face == 4 &&
              boxes[0].color == 8,
          "a Bedrock shulker box takes its direction from the block entity");
    Check(boxes[0].lid == 0.875f, "a Bedrock lid slows down between two ticks");
    Check(boxes[1].face == 1 && boxes[1].color == -1 && boxes[1].lid == 0,
          "a shulker box without data points up");
    Check(boxes[2].face == 3 && boxes[2].color == 15,
          "a Java shulker box takes its direction from the block");
}

static void TestPersonaFace() {
    entity::PersonaAnimation animation;
    entity::PersonaFace face;
    Check(animation.Offset(face, 42, 1) == 0, "static Persona face uses the first frame");
    face.frames = 4;
    Check(animation.Offset(face, 42, 0.5f) == 0.75f && animation.Offset(face, 42, 0.6f) == 0,
          "Persona face advances seven frames per second and wraps vertically");
    face.frames = 2;
    face.blinking = true;
    Check(animation.Offset(face, 42, 1) == 0 && animation.Offset(face, 42, 41) == 0.5f &&
              animation.Offset(face, 42, 41.25f) == 0,
          "blinking uses the lower half briefly instead of cycling continuously");
}

int main() {
    TestPersonaFace();
    TestBlockEntityDraws();
    TestLocalProperties();
    entity::EntityRenderer::FrameIn frame;
    constexpr float layerColor[4] = {0.5f, 0.25f, 0.125f, 0.6f};
    Check(frame.HurtColor(0.5f, layerColor) == layerColor && !entity::ArmHurtColor(false, true, true),
          "Java keeps the layer color and uncolored first-person arms");
    frame.bedrockAnimations = true;
    const auto* hurt = frame.HurtColor(0.5f, layerColor);
    Check(hurt && hurt[0] == 1.0f && hurt[1] == 0.0f && hurt[2] == 0.0f && hurt[3] == 0.25f &&
              frame.HurtColor(0.001f, layerColor) == hurt && entity::ArmHurtColor(true, true, true) == hurt,
          "Bedrock uses a constant native hurt color for the body and arms");
    Check(!frame.HurtColor(0.0f, layerColor) && !entity::ArmHurtColor(true, true, false),
          "the hurt overlay ends with the damage timer");
    frame.damageTint = false;
    Check(!frame.HurtColor(1.0f, layerColor) && !entity::ArmHurtColor(true, false, true),
          "disabling hurt tint also suppresses Bedrock arm color");

    TestBlockDebris();
    TestParticleDensity();
    TestJavaParticles();
    TestJavaImpulsePrediction();
    TestJavaVehiclePrediction();

    Check(anim::ClassicFirstPerson(false) && anim::ClassicThirdPerson(false),
          "Bedrock defaults to Java-style animations");
    Check(!anim::ClassicFirstPerson(true) && !anim::ClassicThirdPerson(true),
          "Bedrock pack animations are opt-in");
    anim::gThirdPersonStyle.store(1);
    Check(anim::ClassicThirdPerson(true), "a plugin can explicitly select classic animations");
    anim::gThirdPersonStyle.store(0);
    attachable::GeometryLibrary geometries;
    geometries.Load(R"({"format_version":"1.12.0","minecraft:geometry":[
      {"description":{"identifier":"geometry.test:rig","texture_width":64,"texture_height":32},"bones":[{"name":"head"},{"name":"hat"}]},
      {"description":{"identifier":"geometry.test.child:geometry.test:rig"},"bones":[{"name":"eye","parent":"head"}]}]})");
    const auto* modern = geometries.Find("geometry.test:rig");
    Check(modern && modern->bones.size() == 2 && modern->bones[1].parent == -1,
          "modern independent hat inherited head");
    const auto* child = geometries.Find("geometry.test.child:geometry.test:rig");
    Check(child && child->textureHeight == 32 && child->bones.size() == 3, "inherited atlas dimensions lost");
    geometries.Load(
        R"({"format_version":"1.8.0","geometry.test.legacy":{"bones":[{"name":"head"},{"name":"hat"}]}})");
    const auto* legacy = geometries.Find("geometry.test.legacy");
    Check(legacy && legacy->bones[1].parent == 0, "legacy implicit hat binding lost");
    Texture sprite;
    sprite.width = 3;
    sprite.height = 1;
    sprite.pixels = {255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 0};
    const auto mesh = attachable::ExtrudeSprite(sprite, 0, 0, 3, 1, 3, 1, 0.5f);
    Check(mesh.size() == 10, "sprite emitted transparent pixels or shared interior walls");
    bool front = false, back = false;
    for (const auto& q : mesh) {
        front |= q.n.z > 0;
        back |= q.n.z < 0;
        for (const auto& p : q.p)
            Check(std::abs(p.z) == 0.25f, "orb lost its depth");
    }
    Check(front && back, "orb is one-sided");

    entity::EntityTracker tracker;
    tracker.AddEntity(7, 9, "minecraft:skeleton", {}, 0, 0, 0, 0, 1, 0, 0, 0);
    tracker.SetHeld(7, "minecraft:bow");
    tracker.SetTarget(7, -9007199254740993ll);
    tracker.SetFlagsExtended(7, (1ull << 60) | entity::flag::FacingTargetToRangeAttack);
    entity::Entity actor;
    Check(tracker.Find(7, actor), "missing skeleton");
    entity::QueryContext context;
    context.e = &actor;
    const auto query = [&](const char* name) {
        molang::Value out;
        Check(entity::EvalEntityQuery(context, name, {}, out), "unknown skeleton query");
        return out.Truthy();
    };
    Check(query("has_target") && query("facing_target_to_range_attack") && actor.AimingBow(),
          "bow state discarded");
    Check(!query("is_charging"), "ranged aim confused with charge attack");
    tracker.SetFlagsExtended(7, 0);
    tracker.SetFlags(7, entity::flag::Charging);
    tracker.Find(7, actor);
    Check(!query("facing_target_to_range_attack") && query("is_charging"),
          "attack transitions remained latched");
    tracker.SetTarget(7, -1);
    tracker.Find(7, actor);
    Check(!query("has_target"), "invalid target still activates bow controller");

    // With the regular entity Z reflection, the arrow tip (-Z) and trident
    // prongs (+Y) must both lead their tails for ascending and descending shots.
    for (const float pitch : {-30.f, 0.f, 30.f}) {
        actor.type = "minecraft:arrow";
        context.pitch = pitch;
        molang::Value target;
        Check(entity::EvalEntityQuery(context, "target_x_rotation", {}, target), "missing arrow pitch");
        const auto mirror = glm::scale(glm::mat4(1), glm::vec3(1, 1, -1));
        const auto arrow = entity::motion::OrientModel(mirror, actor.type, pitch, 1, false);
        const auto body = attachable::EulerZYX({-static_cast<float>(target.n), 0, 0});
        const auto trident = entity::motion::OrientModel(mirror, "minecraft:thrown_trident", pitch, 1, false);
        const glm::vec4 expected(0, -std::sin(glm::radians(pitch)), std::cos(glm::radians(pitch)), 0);
        Check(glm::length(arrow * body * glm::vec4(0, 0, -1, 0) - expected) < 1e-5f, "arrow flew tail first");
        Check(glm::length(trident * glm::vec4(0, 1, 0, 0) - expected) < 1e-5f, "trident flew tail first");
    }
    actor.arrowShakeTicks = 7;
    Check(query("shake_time"), "Bedrock arrow animation lost its hit event");
    context.classic = true;
    Check(!query("shake_time"), "classic shake was applied twice");
    context = {};
    context.e = &actor;

    tracker.AddPlayer(8, 10, "uuid", "Giant", {}, 0, 0, 0, 0, "");
    entity::Entity remoteBow;
    remoteBow.isPlayer = true;
    remoteBow.mainHand = "minecraft:bow";
    remoteBow.flags = entity::flag::UsingItem;
    Check(remoteBow.AimingBow(), "Bedrock player bow use must not require a mob ranged attack flag");
    remoteBow.flags = 0;
    Check(!remoteBow.AimingBow(), "releasing the bow clears the remote player pose");
    remoteBow.flags = entity::flag::UsingItem;
    remoteBow.mainHand = "minecraft:diamond_sword";
    Check(!remoteBow.AimingBow(), "sword use must not activate the bow pose");
    entity::Entity self;
    self.isSelf = self.isPlayer = true;
    self.flags = entity::flag::Sneaking;
    self.flagsExtended = entity::flag::LayingDown.bit;
    self.SetFlag(entity::flag::Blocking);
    Check(self.Has(entity::flag::Blocking) && self.Has(entity::flag::LayingDown) &&
              self.flags == entity::flag::Sneaking && !self.Has(entity::flag::Saddled),
          "blocking must set the extended word without setting the lower saddle bit");
    self.SetFlag(entity::flag::UsingItem);
    Check(self.Has(entity::flag::UsingItem) && self.Has(entity::flag::Sneaking) &&
              self.flagsExtended == (entity::flag::LayingDown.bit | entity::flag::Blocking.bit),
          "setting a lower-word flag must preserve the extended word");
    self.flags = self.flagsExtended = 0;
    context.e = &self;
    Check(!query("is_spectator") && !query("is_sleeping"), "normal local player has the wrong render state");
    self.flags = entity::flag::Invisible | entity::flag::Gliding | entity::flag::Sneaking;
    self.sleeping = true;
    Check(query("is_invisible") && query("is_gliding") && query("is_sneaking") && query("is_sleeping"),
          "local actor state did not reach animation queries");
    Check(!query("is_spectator"), "ordinary invisibility selected the spectator model");
    self.spectator = true;
    Check(query("is_spectator") && query("is_invisible"),
          "an invisible spectator did not select the spectator model");
    self.spectator = self.sleeping = false;
    self.flags = 0;
    Check(!query("is_spectator") && !query("is_sleeping") && !query("is_invisible") && !query("is_gliding") &&
              !query("is_sneaking"),
          "local render state stayed active after it was cleared");

    using entity::java::PlayerBodyPitch;
    Check(PlayerBodyPitch(false, 0.0f, 15.0f) == 0.0f, "standing player was tilted");
    Check(PlayerBodyPitch(false, 0.25f, 0.0f) == -22.5f, "glide tilt did not ease in");
    Check(PlayerBodyPitch(false, 0.5f, 0.0f) == -90.0f, "level glide did not become horizontal");
    Check(PlayerBodyPitch(false, 2.0f, 15.0f) == -105.0f,
          "glide tilt did not follow pitch or cap its easing");
    Check(PlayerBodyPitch(true, 0.0f, 15.0f) == -90.0f, "sleeping player was upright");

    context.e = &actor;
    tracker.SetScale(8, 2.0f);
    entity::Entity giant;
    Check(tracker.Find(8, giant), "missing scaled player");
    Check(entity::ModelScale(giant, 0.9375f) == 1.875f, "player model ignores the metadata scale");
    Check(entity::PlayerBox(giant).second == 3.6f, "player name tag height ignores the metadata scale");
    tracker.SetScale(7, 0.5f);
    tracker.Find(7, actor);
    Check(entity::ModelScale(actor, 0.0f) == 0.5f, "mob model ignores the metadata scale");
    tracker.SetScale(7, 0.0f);
    tracker.Find(7, actor);
    Check(entity::ModelScale(actor, 1.0f) == 1.0f, "zero scale collapsed the model matrix");

    tracker.AddEntity(15, 16, "minecraft:cushion", {}, 0, 0, 0, 0, 1, 0, 0, 0);
    tracker.Die(15);
    Check(tracker.Find(15, actor) && !actor.dying, "cushion started a mob death animation");
    tracker.SetHealth(15, 0.0f);
    Check(tracker.Find(15, actor) && actor.health == 0.0f && !actor.dying,
          "zero health started a cushion death animation");
    tracker.Remove(16);
    Check(!tracker.Find(15, actor), "broken cushion was retained for a death poof");

    tracker.AddEntity(11, 12, "minecraft:zombie", {}, 0, 0, 0, 0, 1, 0, 0, 0);
    tracker.Remove(12);
    Check(!tracker.Find(11, actor), "living entity outlived its removal");
    tracker.AddEntity(11, 12, "minecraft:zombie", {}, 0, 0, 0, 0, 1, 0, 0, 0);
    tracker.Die(11);
    tracker.Remove(12);
    Check(tracker.Find(11, actor) && actor.dying, "dying entity vanished before its death animation");
    Check(!tracker.FindUnique(12, actor), "removed corpse still resolves by unique id");
    tracker.SetHealth(11, 20.0f);
    tracker.Find(11, actor);
    Check(actor.dying, "removed corpse stood back up");
    tracker.AddEntity(13, 14, "minecraft:cow", {}, 0, 0, 0, 0, 1, 0, 0, 0);
    tracker.SetHealth(13, 0.0f);
    tracker.AddEntity(13, 14, "minecraft:cow", {}, 0, 0, 0, 0, 1, 0, 0, 0);
    tracker.Find(13, actor);
    Check(!actor.dying, "respawned entity kept its death pose");
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    const auto alive = tracker.Snapshot();
    Check(std::ranges::none_of(alive,
                               [](const entity::Entity& e) {
                                   return e.runtimeId == 11;
                               }),
          "corpse was never removed");
    Check(std::ranges::any_of(alive,
                              [](const entity::Entity& e) {
                                  return e.runtimeId == 13;
                              }),
          "respawned entity was removed with the corpses");

    auto& palette = BlockPalette::Instance();
    using State = BlockPalette::StateValue;
    const std::vector<std::pair<std::string, State>> footStates = {{"direction", {State::Int, 0, ""}},
                                                                   {"head_piece_bit", {State::Bool, 0, ""}}};
    auto headStates = footStates;
    headStates[1].second.i = 1;
    const auto makeBed = [&](const auto& states) {
        const auto hash = BlockPalette::HashState("minecraft:bed", states);
        palette.LearnState(hash, "minecraft:bed", states);
        return palette.Intern(hash);
    };
    const auto foot = makeBed(footStates), head = makeBed(headStates);
    BlockEntityStore store;
    json::Value nbt;
    std::string error;
    Check(json::Value::Parse("{\"id\":\"Bed\",\"color\":3}", nbt, error), "invalid bed fixture");
    store.Set(0, 61, 1, nbt);
    Check(json::Value::Parse(R"({"id":"Chest","CustomName":"§a§r§b§rShop"})", nbt, error),
          "invalid named chest fixture");
    store.Set(1, 61, 1, nbt);
    BlockEntity chest;
    Check(store.Get(1, 61, 1, chest) && chest.customName == "§a§r§b§rShop",
          "chest title formatting was lost");
    Check(json::Value::Parse(R"({"id":"Chest"})", nbt, error), "invalid unnamed chest fixture");
    store.Set(1, 61, 1, nbt);
    Check(store.Get(1, 61, 1, chest) && chest.customName.empty(), "replacement chest kept a stale name");
    std::vector<SpecialBlock> specials = {{0, 61, 0, foot}, {0, 61, 1, head}, {0, 317, 1, foot}};
    std::vector<entity::BlockEntityDraw> draws;
    entity::BuildBlockEntityDraws(specials, store, palette, {}, 1.0f, draws);
    Check(draws.size() == 2, "bed halves duplicated or different beds collided");
    Check(draws.front().color == 3, "bed head colour was lost");
    std::cout << "entity render regressions passed\n";
}
