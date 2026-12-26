#include "MobStage.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <functional>
#include <glm/gtc/matrix_transform.hpp>
#include <regex>

using namespace perlin;
using namespace perlin::entity;
using namespace perlin::test;

TEST(MobFlags, EveryFlagReachesItsQuery) {
    const std::map<std::string, int> bits{
        {"is_sneaking", 1},
        {"is_sprinting", 3},
        {"is_invisible", 5},
        {"is_saddled", 8},
        {"is_powered", 9},
        {"is_ignited", 10},
        {"is_baby", 11},
        {"is_critical", 13},
        {"is_wall_climbing", 18},
        {"can_climb", 19},
        {"can_swim", 20},
        {"can_fly", 21},
        {"can_walk", 22},
        {"is_resting", 23},
        {"is_sitting", 24},
        {"is_angry", 25},
        {"is_interested", 26},
        {"is_charged", 27},
        {"is_tamed", 28},
        {"is_orphaned", 29},
        {"is_leashed", 30},
        {"is_sheared", 31},
        {"is_gliding", 32},
        {"is_elder", 33},
        {"is_chested", 36},
        {"is_stackable", 37},
        {"is_shaking", 40},
        {"is_idling", 41},
        {"is_casting", 42},
        {"is_charging", 43},
        {"is_lingering", 47},
        {"has_collision", 48},
        {"has_gravity", 49},
        {"is_fire_immune", 50},
        {"is_dancing", 51},
        {"is_enchanted", 52},
        {"is_transforming", 55},
        {"can_damage_nearby_mobs", 56},
        {"is_swimming", 57},
        {"is_bribed", 58},
        {"is_pregnant", 59},
        {"is_laying_egg", 60},
        {"is_eating", 63},
        {"is_laying_down", 64},
        {"is_sneezing", 65},
        {"is_rolling", 67},
        {"is_scared", 68},
        {"is_illager_captain", 82},
        {"is_stunned", 83},
        {"is_roaring", 84},
        {"is_delayed_attacking", 85},
        {"is_avoiding_mobs", 86},
        {"is_avoiding_block", 87},
        {"facing_target_to_range_attack", 88},
        {"is_stalking", 91},
        {"is_emoting", 92},
        {"is_celebrating", 93},
        {"is_admiring", 94},
        {"is_celebrating_special", 95},
        {"out_of_control", 96},
        {"is_ram_attacking", 97},
        {"is_playing_dead", 98},
        {"is_croaking", 101},
        {"is_eating_mob", 102},
        {"is_jump_goal_jumping", 103},
        {"is_emerging", 104},
        {"is_sniffing", 105},
        {"is_digging", 106},
        {"is_sonic_boom", 107},
        {"has_dash_cooldown", 108},
        {"is_searching", 113},
        {"is_scenting", 115},
        {"timer_flag_1", 115},
        {"is_feeling_happy", 116},
        {"is_rising", 116},
        {"timer_flag_2", 116},
        {"timer_flag_3", 117},
    };
    for (const auto& [query, bit] : bits) {
        Entity actor;
        QueryContext context;
        context.e = &actor;
        const auto ask = [&] {
            molang::Value out;
            EXPECT_TRUE(EvalEntityQuery(context, query, {}, out)) << query;
            return out.n;
        };
        actor.flags = bit < 64 ? ~(1ull << bit) : ~0ull;
        actor.flagsExtended = bit < 64 ? ~0ull : ~(1ull << (bit - 64));
        EXPECT_EQ(ask(), 0.0) << query;
        actor.flags = ~actor.flags;
        actor.flagsExtended = ~actor.flagsExtended;
        EXPECT_EQ(ask(), 1.0) << query;
    }
}

TEST_F(VanillaMobs, ScriptsOnlyUseWhatTheGameGives) {
    // Misspelt or forgotten in the pack itself, or read with a fallback; or a colour, a texture and
    // the height of a rail, which are not poses.
    static const std::set<std::string> absent{
        "leftarmswim_amount", "rightarmswim_amount", "riding_y_offset", "last_dash_cooldown",
        "glow_alpha",         "decortextureindex",   "rail_offset"};
    static const std::regex name(R"(\b(query|q|variable|v)\.([a-z_][a-z0-9_]*))");
    static const std::regex assigned(R"(\b(?:variable|v)\.([a-z_][a-z0-9_]*)(?:\.[a-z_]+)*\s*=(?!=))");
    for (const auto& type : everyMob()) {
        SCOPED_TRACE(type);
        const auto& def = Pack::instance().mob(type);
        Stage stage(type);
        stage.run(0.1);
        std::set<std::string> queries, reads, writes;
        for (const auto& script : Scripts::instance().of(def)) {
            for (std::sregex_iterator it(script.begin(), script.end(), name), end; it != end; ++it)
                ((*it)[1].str().starts_with('q') ? queries : reads).insert((*it)[2]);
            for (std::sregex_iterator it(script.begin(), script.end(), assigned), end; it != end; ++it)
                writes.insert((*it)[1]);
        }
        Entity actor;
        ASSERT_TRUE(stage.tracker.Find(Stage::id, actor));
        QueryContext context;
        context.e = &actor;
        for (const auto& query : queries) {
            molang::Value out;
            EXPECT_TRUE(EvalEntityQuery(context, query, {}, out)) << "query." << query;
        }
        for (const auto& variable : reads)
            if (!writes.contains(variable) && !absent.contains(variable))
                EXPECT_TRUE(stage.view.scope.variables.contains(variable)) << "variable." << variable;
    }
}

TEST_F(VanillaMobs, EveryStateOfEveryControllerIsFinite) {
    for (const auto& type : everyMob()) {
        SCOPED_TRACE(type);
        auto& assets = Pack::instance().assets();
        const auto& def = Pack::instance().mob(type);
        Stage stage(type);
        stage.speed = 0.1f;
        ASSERT_TRUE(finite(stage.run(0.5))) << "standing still";
        ASSERT_TRUE(stage.built);
        std::set<std::string> clips;
        for (const auto& [name, id] : def.animations)
            clips.insert(id);
        for (const auto& ids : {def.animations, def.controllers})
            for (const auto& [name, id] : ids)
                if (const auto* controller = assets.animations.FindController(id))
                    for (const auto& [state, content] : controller->states)
                        for (const auto& [clip, weight] : content.animations)
                            EXPECT_TRUE(def.animations.contains(clip)) << id << " plays an unknown " << clip;
        Entity actor;
        ASSERT_TRUE(stage.tracker.Find(Stage::id, actor));
        EntityHost host;
        host.e = &actor;
        host.dt = 1.0f / 240.0f;
        auto& scope = stage.view.scope;
        scope.host = &host;
        for (const auto& id : clips)
            if (const auto* clip = assets.animations.Find(id)) {
                const float length = clip->length > 0.0f ? clip->length : 1.0f;
                for (int i = 0; i <= static_cast<int>(length * 240.0f); ++i) {
                    host.animTime = i / 240.0;
                    attachable::Pose pose;
                    attachable::Apply(*clip, scope, i / 240.0f, 1.0f, pose);
                    for (const auto& [bone, transform] : pose) {
                        const auto sum = transform.position + transform.rotation + transform.scale;
                        ASSERT_TRUE(std::isfinite(sum.x + sum.y + sum.z)) << id << " " << bone << " at " << i;
                    }
                }
            }
        scope.host = nullptr;
    }
}

TEST_F(VanillaMobs, PartsOfTheScriptsAreRead) {
    static const std::set<std::string> known{"initialize",
                                             "pre_animation",
                                             "animate",
                                             "scale",
                                             "scalex",
                                             "scaley",
                                             "scalez",
                                             "variables",
                                             "hide_held_items",
                                             "should_update_bones_and_effects_offscreen",
                                             "should_update_effects_offscreen"};
    for (const auto& type : everyMob()) {
        SCOPED_TRACE(type);
        const auto& def = Pack::instance().mob(type);
        std::set<std::string> keys;
        for (const auto& [key, value] : Scripts::instance().entity(def).ObjectOrEmpty()) {
            keys.insert(str::Lower(key));
            EXPECT_TRUE(known.contains(str::Lower(key))) << key;
        }
        EXPECT_EQ(keys.contains("initialize"), !def.initialize.empty());
        EXPECT_EQ(keys.contains("pre_animation"), !def.preAnimation.empty());
        EXPECT_EQ(keys.contains("scale"), def.scale != nullptr);
        EXPECT_EQ(keys.contains("scalex"), def.scaleAxis[0] != nullptr);
        EXPECT_EQ(keys.contains("scaley"), def.scaleAxis[1] != nullptr);
        EXPECT_EQ(keys.contains("scalez"), def.scaleAxis[2] != nullptr);
        for (const auto& script : def.preAnimation)
            EXPECT_TRUE(script->Ok()) << script->Error();
    }
}

TEST_F(VanillaMobs, AnimationsMoveBonesOfTheirModel) {
    // Clips of the pack for bodies without these bones.
    static const std::map<std::string, std::set<std::string>> absent{
        {"armadillo", {"cube"}},
        {"rabbit", {"earleft", "earright", "nose"}},
        {"zombie_pigman", {"waist"}},
        {"vex", {"leftleg", "rightleg"}},
        {"warden", {"waist", "leftarm", "rightarm", "leftleg", "rightleg"}}};
    for (const auto& type : everyMob()) {
        SCOPED_TRACE(type);
        auto& assets = Pack::instance().assets();
        const auto& def = Pack::instance().mob(type);
        std::set<std::string> bones;
        if (const auto known = absent.find(type); known != absent.end())
            bones = known->second;
        for (const auto& [name, id] : def.geometries)
            if (const auto* geometry = assets.geometries.Find(id))
                for (const auto& bone : geometry->bones)
                    bones.insert(bone.name);
            else
                ADD_FAILURE() << "no model " << id;
        for (const auto& [name, id] : def.animations)
            if (const auto* clip = assets.animations.Find(id))
                for (const auto& [bone, channels] : clip->bones)
                    EXPECT_TRUE(bones.contains(bone)) << id << " turns " << bone;
    }
}

namespace {
    struct Change {
        std::string type, what;
        std::function<void(Stage&)> start;
    };
    std::function<void(Stage&)> flags(uint64_t bits) {
        return [bits](Stage& s) {
            s.tracker.SetFlags(Stage::id, bits);
        };
    }
    std::function<void(Stage&)> flags(flag::Extended extended) {
        return [extended](Stage& s) {
            s.tracker.SetFlagsExtended(Stage::id, extended.bit);
        };
    }
    std::function<void(Stage&)> holds(const std::string& item, bool target = false) {
        return [item, target](Stage& s) {
            s.tracker.SetHeld(Stage::id, item);
            s.tracker.SetTarget(Stage::id, target ? 99 : 0);
        };
    }
    std::function<void(Stage&)> charge(int amount) {
        return [amount](Stage& s) {
            s.tracker.SetHeld(Stage::id, "minecraft:crossbow");
            s.tracker.SetChargeAmount(Stage::id, amount);
        };
    }
    void swing(Stage& s) {
        s.tracker.Swing(Stage::id);
    }
    void swims(Stage& s) {
        motion::Terrain sea;
        sea.query = [](int, int, int) {
            physics::BlockShape water;
            water.fluid = 1;
            water.fluidDepth = 0;
            water.fluidLevel = 1.0f;
            return water;
        };
        s.tracker.SetPredictionTerrain(std::move(sea));
        s.tracker.SetBoundingBox(Stage::id, 0.5f, 0.5f);
    }
    void baby(Stage& s) {
        s.tracker.SetFlags(Stage::id, flag::Baby);
    }
    const std::vector<Change> kChanges{
        {"evocation_illager", "casts", flags(flag::Casting)},
        {"evocation_illager", "celebrates", flags(flag::Celebrating)},
        {"vindicator", "is angry", flags(flag::Angry)},
        {"vindicator", "celebrates", flags(flag::Celebrating)},
        {"ravager", "is stunned", flags(flag::Stunned)},
        {"ravager", "roars", flags(flag::Roaring)},
        {"ravager", "bites", flags(flag::DelayedAttacking)},
        {"warden", "rises out of the ground", flags(flag::Emerging)},
        {"warden", "digs into the ground", flags(flag::Digging)},
        {"warden", "roars", flags(flag::Roaring)},
        {"warden", "sniffs", flags(flag::Sniffing)},
        {"warden", "charges its boom", flags(flag::SonicBoom)},
        {"warden", "hits", swing},
        {"warden", "hears",
         [](Stage& s) {
             s.tracker.DetectVibration(Stage::id);
         }},
        {"piglin", "celebrates", flags(flag::Celebrating)},
        {"piglin", "dances", flags(flag::CelebratingSpecial)},
        {"piglin", "admires gold", flags(flag::Admiring)},
        {"piglin", "draws its crossbow", charge(60)},
        {"pillager", "draws its crossbow", charge(60)},
        {"pillager", "holds its loaded crossbow", flags(flag::Charged)},
        {"zombie", "hits", swing},
        {"drowned", "raises its trident", holds("minecraft:trident", true)},
        {"drowned", "swims", flags(flag::Swimming)},
        {"skeleton", "aims", holds("minecraft:bow", true)},
        {"wither_skeleton", "holds a sword", holds("minecraft:stone_sword")},
        {"vex", "charges", flags(flag::Charging)},
        {"witch", "drinks", holds("minecraft:potion")},
        {"creeper", "swells", flags(flag::Ignited)},
        {"shulker", "opens",
         [](Stage& s) {
             s.tracker.SetShulkerPeek(Stage::id, 100);
         }},
        {"shulker", "hangs on a wall",
         [](Stage& s) {
             s.tracker.SetShulkerFace(Stage::id, 3);
         }},
        {"iron_golem", "hits", swing},
        {"iron_golem", "offers a flower",
         [](Stage& s) {
             s.tracker.SetOfferFlower(Stage::id, true);
         }},
        {"enderman", "carries a block", holds("minecraft:grass_block")},
        {"enderman", "screams", flags(flag::Angry)},
        {"breeze", "jumps", flags(flag::JumpGoalJump)},
        {"breeze", "shoots", flags(flag::Extended{flag::FacingTargetToRangeAttack})},
        {"hoglin", "hits",
         [](Stage& s) {
             s.tracker.SetTarget(Stage::id, 99);
             s.tracker.Swing(Stage::id);
         }},
        {"creaking", "hits", swing},
        {"camel_husk", "sits", flags(flag::Sitting)},
        {"camel_husk", "dashes", flags(flag::DashCooldown)},
        {"evocation_fang", "bites",
         [](Stage& s) {
             s.tracker.SetLimitedLife(Stage::id, 60);
         }},
        {"cat", "sits", flags(flag::Sitting)},
        {"cat", "lies down", flags(flag::Resting)},
        {"cat", "sneaks", flags(flag::Sneaking)},
        {"ocelot", "sits", flags(flag::Sitting)},
        {"wolf", "sits", flags(flag::Sitting)},
        {"wolf", "begs", flags(flag::Interested)},
        {"wolf", "is angry", flags(flag::Angry)},
        {"wolf", "shakes off water",
         [](Stage& s) {
             s.tracker.ShakeWetness(Stage::id, true);
         }},
        {"horse", "rears", flags(flag::Rearing)},
        {"donkey", "rears", flags(flag::Rearing)},
        {"horse", "eats",
         [](Stage& s) {
             s.tracker.SetNumber(Stage::id, &Actor::horseFlags, 0x20);
         }},
        {"sheep", "eats grass",
         [](Stage& s) {
             s.tracker.EatGrass(Stage::id);
         }},
        {"polar_bear", "stands up", flags(flag::Rearing)},
        {"panda", "sits", flags(flag::TransitionSitting)},
        {"panda", "lies", flags(flag::LayingDown)},
        {"panda", "rolls", flags(flag::Rolling)},
        {"panda", "sneezes", flags(flag::Sneezing)},
        {"goat", "rams", flags(flag::RamAttack)},
        {"villager_v2", "wants to trade", flags(flag::TradeInterest)},
        {"camel", "sits", flags(flag::Sitting)},
        {"bat", "hangs", flags(flag::Resting)},
        {"fox", "sits", flags(flag::Sitting)},
        {"fox", "stalks", flags(flag::Stalking)},
        {"parrot", "dances", flags(flag::Dancing)},
        {"allay", "dances", flags(flag::Dancing)},
        {"frog", "croaks", flags(flag::Croaking)},
        {"frog", "jumps", flags(flag::JumpGoalJump)},
        {"axolotl", "plays dead", flags(flag::PlayingDead)},
        {"sniffer", "digs", flags(flag::Digging)},
        {"sniffer", "searches", flags(flag::Searching)},
        {"cod", "swims", swims},
        {"salmon", "swims", swims},
        {"tropicalfish", "swims", swims},
        {"axolotl", "floats", swims},
        {"squid", "swims", swims},
        {"minecart", "is hit",
         [](Stage& s) {
             s.tracker.SetVehicleHit(Stage::id, 10, 1, 20);
         }},
        {"armor_stand", "takes a pose",
         [](Stage& s) {
             s.tracker.SetNumber(Stage::id, &Actor::standPose, 9);
         }},
        {"armor_stand", "is hit",
         [](Stage& s) {
             s.tracker.SetVehicleHit(Stage::id, 5, 1, {});
         }},
        {"sheep", "is young", baby},
        {"horse", "is young", baby},
        {"wolf", "is young", baby},
    };
}

TEST_F(VanillaMobs, EveryActionIsSeen) {
    for (const auto& [type, what, start] : kChanges) {
        SCOPED_TRACE(type + " " + what);
        Stage still(type), acting(type);
        still.run(1.0);
        acting.run(1.0);
        start(acting);
        float most = 0.0f;
        for (int i = 0; i < 240; ++i) {
            const auto before = still.frame(1.0 / 240.0), now = acting.frame(1.0 / 240.0);
            ASSERT_TRUE(finite(now));
            most = std::max(most, distance(before, now));
        }
        EXPECT_GT(most, 1.0f);
    }
}

TEST_F(VanillaMobs, MovesWithoutJumps) {
    // The clips themselves jerk a head, flick the ears and beat the wings, spikes twitch at random on land, a
    // horse swings its tail from one picture to the next and a fish on land flops with the ticks.
    static const std::map<std::string, float> jerks{{"creaking", 25.0f},
                                                    {"camel_husk", 4.0f},
                                                    {"guardian", 20.0f},
                                                    {"elder_guardian", 20.0f},
                                                    {"ender_dragon", 8.6f},
                                                    {"bat", 3.3f},
                                                    {"bee", 11.2f},
                                                    {"camel", 3.2f},
                                                    {"rabbit", 2.6f},
                                                    {"turtle", 26.0f},
                                                    {"pufferfish", 6.3f},
                                                    {"horse", 15.5f},
                                                    {"donkey", 15.5f},
                                                    {"mule", 15.5f},
                                                    {"skeleton_horse", 15.5f},
                                                    {"zombie_horse", 15.5f}};
    for (const auto& type : everyMob()) {
        SCOPED_TRACE(type);
        for (const float speed : {0.0f, 0.12f}) {
            Stage stage(type);
            stage.speed = speed;
            auto last = stage.run(2.5); // longer than the longest start delay
            float most = 0.0f;
            for (int i = 0; i < 960; ++i) {
                auto now = stage.frame(1.0 / 240.0);
                ASSERT_TRUE(finite(now));
                most = std::max(most, distance(last, now));
                last = std::move(now);
            }
            EXPECT_LT(most, jerks.contains(type) ? jerks.at(type) : 1.5f) << "at speed " << speed;
        }
    }
}

TEST_F(VanillaMobs, DragonIsJoined) {
    const auto* dragon = Pack::instance().assets().geometries.Find("geometry.dragon");
    ASSERT_TRUE(dragon);
    std::map<std::string, const attachable::Bone*> bones;
    for (const auto& bone : dragon->bones)
        bones[bone.name] = &bone;
    EXPECT_FALSE(bones.contains("neck"));
    const auto parent = [&](const std::string& name) {
        const int index = bones.at(name)->parent;
        return index < 0 ? std::string() : dragon->bones[static_cast<size_t>(index)].name;
    };
    for (int i = 1; i <= 5; ++i)
        EXPECT_EQ(parent("neck" + std::to_string(i)), "root");
    for (int i = 1; i <= 12; ++i)
        EXPECT_EQ(parent("tail" + std::to_string(i)), "root");
    EXPECT_EQ(parent("head"), "root");
    EXPECT_EQ(parent("jaw"), "head");
    EXPECT_EQ(parent("wingtip1"), "wing1");
    EXPECT_EQ(parent("rearfoot"), "rearlegtip");
    // The tip starts where the wing's 56 pixels end.
    EXPECT_EQ(bones.at("wingtip")->pivot, glm::vec3(-68, 19, 2));
    EXPECT_EQ(bones.at("wing1")->rotation, glm::vec3(0, 14.3f, 180));
}

TEST_F(VanillaMobs, TurningDragonBendsSmoothly) {
    Stage straight("ender_dragon"), turning("ender_dragon");
    straight.speed = turning.speed = 0.5f;
    auto last = turning.run(1.0);
    straight.run(1.0);
    float bend = 0.0f, most = 0.0f;
    for (int i = 0; i < 720; ++i) {
        turning.yaw += 0.25f;
        auto now = turning.frame(1.0 / 240.0);
        ASSERT_TRUE(finite(now));
        most = std::max(most, distance(last, now));
        bend = std::max(bend, distance(straight.frame(1.0 / 240.0), now));
        last = std::move(now);
    }
    EXPECT_GT(bend, 20.0f);
    EXPECT_LT(most, 8.6f);
}

TEST_F(VanillaMobs, ShulkerOpensAsSmoothlyAsItsLidMoves) {
    Stage shulker("shulker");
    auto last = shulker.run(1.0);
    for (const int peek : {100, 30, 0}) {
        shulker.tracker.SetShulkerPeek(Stage::id, peek);
        for (int i = 0; i < 300; ++i) {
            auto now = shulker.frame(1.0 / 240.0);
            EXPECT_LT(distance(last, now), 2.0f) << peek << " at " << i;
            last = std::move(now);
        }
    }
}

TEST_F(VanillaMobs, PhantomsDoNotFlapInStep) {
    // Each one waits up to 2.417 seconds before its first beat, without any pose until then.
    std::set<int> beats;
    for (int id = 1; id <= 8; ++id) {
        Stage phantom("phantom", id);
        const auto still = phantom.run(0.01);
        int frames = 0;
        while (distance(still, phantom.frame(1.0 / 240.0)) < 1.0f && frames < 700)
            ++frames;
        EXPECT_LT(frames, 600);
        beats.insert(frames / 24);
    }
    EXPECT_GE(beats.size(), 4);
}

TEST_F(VanillaMobs, WitherHasItsFullSize) {
    Stage wither("wither");
    wither.run(0.1);
    EXPECT_NEAR(wither.view.axisScale.x, 2.0f, 0.001f);
    EXPECT_NEAR(wither.view.axisScale.y, 2.0f, 0.001f);
    EXPECT_NEAR(wither.view.axisScale.z, 2.0f, 0.001f);
}

namespace {
    class MobStates : public testing::Test {
    protected:
        EntityTracker tracker;
        Entity actor;
        void spawn(const std::string& type) {
            tracker.AddEntity(7, 9, type, {}, 0, 0, 0, 0, 1, 0, 0, 0);
            tick(1);
        }
        void tick(int count) {
            for (int i = 0; i < count; ++i)
                tracker.TickInterpolation();
            ASSERT_TRUE(tracker.Find(7, actor));
        }
        double ask(const std::string& query, float partial = 0.0f) const {
            QueryContext context;
            context.e = &actor;
            context.partial = partial;
            molang::Value out;
            EXPECT_TRUE(EvalEntityQuery(context, query, {}, out)) << query;
            return out.n;
        }
    };
}

TEST_F(MobStates, ShulkerShellOpensOneTwentiethPerTick) {
    spawn("minecraft:shulker");
    tracker.SetShulkerPeek(7, 30);
    for (const float expected : {0.05f, 0.10f, 0.15f, 0.20f, 0.25f, 0.30f, 0.30f}) {
        tick(1);
        EXPECT_NEAR(actor.peek, expected, 1e-5f);
    }
    tracker.SetShulkerPeek(7, 0);
    tick(1);
    EXPECT_NEAR(actor.peek, 0.25f, 1e-5f);
    EXPECT_NEAR(actor.prevPeek, 0.30f, 1e-5f);
}

TEST_F(MobStates, WardenHeartBeatsAtTheIntervalOfTheServer) {
    spawn("minecraft:warden");
    tracker.SetHeartbeatInterval(7, 10);
    tick(1);
    double last = ask("heartbeat_phase");
    int beats = 0;
    for (int i = 0; i < 44; ++i) {
        tick(1);
        const double phase = ask("heartbeat_phase");
        EXPECT_GE(phase, 0.0);
        EXPECT_LE(ask("heartbeat_phase", 0.99f), 1.0);
        beats += phase < last;
        last = phase;
    }
    EXPECT_EQ(beats, 4);
}

TEST_F(MobStates, WardenCountsFromTheLastVibration) {
    spawn("minecraft:warden");
    EXPECT_LT(ask("time_since_last_vibration_detection"), 0.0);
    tracker.DetectVibration(7);
    tick(4);
    EXPECT_NEAR(ask("time_since_last_vibration_detection", 0.5f), 0.225, 1e-5);
}

TEST_F(MobStates, GolemHitsForTenTicks) {
    spawn("minecraft:iron_golem");
    tracker.Swing(7);
    tick(9);
    EXPECT_EQ(actor.attackTicks, 1);
    tick(2);
    EXPECT_EQ(actor.attackTicks, 0);
    tracker.SetOfferFlower(7, true);
    tick(1);
    EXPECT_EQ(actor.offerFlowerTicks, 399);
    tracker.SetOfferFlower(7, false);
    tick(1);
    EXPECT_EQ(actor.offerFlowerTicks, 0);
}

TEST_F(MobStates, WitherOverlayFadesWhileItSpawns) {
    spawn("minecraft:wither");
    tracker.SetWitherInvulnerable(7, 200);
    tracker.SetWitherAerialAttack(7, true);
    tick(10);
    EXPECT_NEAR(ask("overlay_alpha"), 1.0 - 10 * 0.0075, 1e-5);
    EXPECT_EQ(ask("invulnerable_ticks"), 200.0);
    EXPECT_EQ(ask("is_shield_powered"), 0.0);
    tracker.SetWitherAerialAttack(7, false);
    tick(1);
    EXPECT_EQ(ask("is_shield_powered"), 1.0);
}

TEST_F(MobStates, DragonRemembersItsPath) {
    spawn("minecraft:ender_dragon");
    for (int i = 1; i <= 30; ++i) {
        tracker.Move(7, {0, i, 0}, 0, static_cast<float>(i), 0, true);
        tick(1);
    }
    ASSERT_TRUE(actor.flightFrames);
    const auto& frames = *actor.flightFrames;
    for (size_t i = 1; i < frames.size(); ++i) {
        EXPECT_LE(frames[i].y, frames[i - 1].y);
        EXPECT_LE(frames[i].yaw, frames[i - 1].yaw);
    }
    EXPECT_GT(frames.front().y, frames.back().y + 20.0f);
}

TEST(GuardianEye, FollowsItsTarget) {
    Entity guardian;
    guardian.targetEye = glm::dvec3(10, 5, 0);
    QueryContext context;
    context.e = &guardian;
    const auto ask = [&](const char* name) {
        molang::Value out;
        EXPECT_TRUE(EvalEntityQuery(context, name, {}, out));
        return out.n;
    };
    EXPECT_NEAR(ask("eye_target_x_rotation"), 2.0, 1e-4) << "looks south, the target is in the east";
    EXPECT_EQ(ask("eye_target_y_rotation"), 1.0);
    guardian.targetEye = glm::dvec3(-10, -5, 0);
    EXPECT_NEAR(ask("eye_target_x_rotation"), -2.0, 1e-4);
    EXPECT_EQ(ask("eye_target_y_rotation"), 0.0);
    guardian.targetEye = glm::dvec3(0, 0, 10);
    EXPECT_NEAR(ask("eye_target_x_rotation"), 0.0, 1e-3);
}

TEST_F(VanillaMobs, EveryBoatHasItsWoodAndItsShape) {
    const std::vector<std::string> woods{"oak",      "spruce", "birch",  "jungle",  "acacia", "darkoak",
                                         "mangrove", "bamboo", "cherry", "paleoak", "poplar"};
    for (const std::string type : {"boat", "chest_boat"}) {
        const auto& def = Pack::instance().mob(type);
        for (size_t wood = 0; wood < woods.size(); ++wood) {
            SCOPED_TRACE(type + " " + woods[wood]);
            Stage stage(type);
            stage.tracker.SetVariant(Stage::id, static_cast<int>(wood), {}, {});
            stage.run(0.1);
            ASSERT_EQ(stage.layers.size(), 1u);
            EXPECT_EQ(stage.layers[0].texture, def.textures.at(woods[wood]));
            // A root, the hull or the two layers of a raft, two paddles and the three parts of a chest.
            EXPECT_EQ(stage.layers[0].bones.size(),
                      1u + (woods[wood] == "bamboo" ? 2u : 5u) + 2u + (type == "chest_boat" ? 3u : 0u));
        }
    }
}

TEST_F(VanillaMobs, PaddlesReachIntoTheWater) {
    auto& geometries = Pack::instance().assets().geometries;
    for (const std::string id :
         {"geometry.boat", "geometry.chest_boat", "geometry.raft", "geometry.chest_raft"}) {
        const auto* boat = geometries.Find(id);
        ASSERT_TRUE(boat) << id;
        for (const auto& bone : boat->bones) {
            if (!bone.name.starts_with("paddle_"))
                continue;
            ASSERT_EQ(bone.cubes.size(), 2u);
            const auto &handle = bone.cubes[0], &blade = bone.cubes[1];
            EXPECT_EQ(blade.origin.z, handle.origin.z + 13.0f) << id << " " << bone.name;
        }
    }
}

// The boxes of a mob in model pixels, with the pose that it has on screen.
static void boxesOf(const Stage& stage, const std::string& geometry,
                    const std::function<void(const std::string&, glm::vec3 lo, glm::vec3 hi)>& each) {
    const auto* model = Pack::instance().assets().geometries.Find(geometry);
    ASSERT_TRUE(model) << geometry;
    ASSERT_FALSE(stage.layers.empty());
    const auto& bones = stage.layers[0].bones;
    ASSERT_EQ(bones.size(), model->bones.size()) << geometry;
    for (size_t i = 0; i < bones.size(); ++i)
        for (const auto& cube : model->bones[i].cubes) {
            glm::mat4 turn(1.0f);
            if (cube.hasRotation)
                turn = glm::translate(glm::mat4(1.0f), cube.pivot) * attachable::EulerZYX(cube.rotation) *
                       glm::translate(glm::mat4(1.0f), -cube.pivot);
            glm::vec3 lo(INFINITY), hi(-INFINITY);
            for (int corner = 0; corner < 8; ++corner) {
                const glm::vec3 side(corner & 1, corner >> 1 & 1, corner >> 2);
                const glm::vec3 at(bones[i] * turn * glm::vec4(cube.origin + cube.size * side, 1.0f));
                lo = glm::min(lo, at);
                hi = glm::max(hi, at);
            }
            each(model->bones[i].name, lo, hi);
        }
}

TEST_F(VanillaMobs, FourLeggedBodiesLieDown) {
    for (const auto& [type, geometry] :
         std::map<std::string, std::string>{{"llama", "geometry.llama.v1.8"},
                                            {"trader_llama", "geometry.llama.v1.8"},
                                            {"cat", "geometry.cat"},
                                            {"ocelot", "geometry.ocelot.v1.8"},
                                            {"fox", "geometry.fox"},
                                            {"polar_bear", "geometry.polarbear"}}) {
        SCOPED_TRACE(type);
        Stage stage(type);
        stage.run(0.5);
        glm::vec3 lo(INFINITY), hi(-INFINITY);
        boxesOf(stage, geometry, [&](const std::string& bone, glm::vec3 from, glm::vec3 to) {
            if (bone == "body") {
                lo = glm::min(lo, from);
                hi = glm::max(hi, to);
            }
        });
        EXPECT_GT(hi.z - lo.z, (hi.y - lo.y) * 1.3f);
    }
}

TEST_F(VanillaMobs, TheHeadOfAnEndermanIsOnItsBody) {
    Stage stage("enderman");
    stage.run(0.5);
    std::map<std::string, std::pair<glm::vec3, glm::vec3>> parts;
    boxesOf(stage, "geometry.enderman.v1.8", [&](const std::string& bone, glm::vec3 lo, glm::vec3 hi) {
        parts[bone] = {lo, hi};
    });
    EXPECT_NEAR(parts.at("head").first.y, parts.at("body").second.y, 0.1f);
    EXPECT_LT(parts.at("body").first.y, parts.at("leftleg").second.y);
    EXPECT_NEAR(parts.at("leftleg").first.y, 0.0f, 0.1f);
    EXPECT_NEAR(parts.at("hat").first.y, parts.at("head").first.y, 1.0f);
}

TEST_F(VanillaMobs, TheChestOfABoatIsInItsHull) {
    for (const std::string id : {"geometry.boat", "geometry.chest_boat", "geometry.chest_raft"}) {
        SCOPED_TRACE(id);
        const auto* model = Pack::instance().assets().geometries.Find(id);
        ASSERT_TRUE(model);
        for (const auto& bone : model->bones) {
            if (bone.name.starts_with("paddle"))
                continue;
            glm::vec3 lo(INFINITY), hi(-INFINITY);
            const auto turn = attachable::EulerZYX(bone.rotation);
            for (const auto& cube : bone.cubes)
                for (int corner = 0; corner < 8; ++corner) {
                    const glm::vec3 side(corner & 1, corner >> 1 & 1, corner >> 2);
                    const glm::vec3 at =
                        glm::vec3(turn * glm::vec4(cube.origin + cube.size * side - bone.pivot, 0.0f)) +
                        bone.pivot;
                    lo = glm::min(lo, at);
                    hi = glm::max(hi, at);
                }
            EXPECT_GE(lo.x, -16.1f) << bone.name;
            EXPECT_LE(hi.x, 16.1f) << bone.name;
            EXPECT_GE(lo.z, -16.1f) << bone.name;
            EXPECT_LE(hi.z, 16.1f) << bone.name;
        }
    }
}
