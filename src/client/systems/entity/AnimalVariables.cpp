#include "client/systems/entity/AnimalVariables.hpp"

#include "util/SimClock.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <unordered_map>

namespace perlin::entity {
    using namespace std::string_view_literals;

    namespace {
        constexpr float kPi = std::numbers::pi_v<float>;

        float blend(const QueryContext& c, float before, float now) {
            return std::lerp(before, now, std::clamp(c.partial, 0.0f, 1.0f));
        }

        // Counts from the tick before, so that a turn made of ticks is as smooth as the frames.
        float counted(const QueryContext& c, int ticks) {
            return ticks > 0 ? static_cast<float>(ticks - 1) + std::clamp(c.partial, 0.0f, 1.0f) : 0.0f;
        }

        void setWings(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kWingFlap = molang::Intern("wing_flap");
            const float position = blend(c, c.e->prevWingPosition, c.e->wingPosition);
            const float speed = blend(c, c.e->prevWingSpeed, c.e->wingSpeed);
            vars.SetNumber(kWingFlap, (std::sin(position) + 1.0f) * speed * 180.0f / kPi);
        }

        int catState(const Entity& e) {
            if (e.Has(flag::Sneaking))
                return 0;
            if (e.Has(flag::Sprinting))
                return 1;
            return e.Has(flag::Sitting) ? 2 : 3;
        }

        void setOcelot(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kState = molang::Intern("state");
            vars.SetNumber(kState, catState(*c.e));
        }

        void setCat(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kState = molang::Intern("state"),
                                        kLieDown = molang::Intern("liedownamount"),
                                        kLieDownTail = molang::Intern("liedownamounttail"),
                                        kLieOnPlayer = molang::Intern("lieonplayer");
            const Entity& e = *c.e;
            const int state = catState(e);
            vars.SetNumber(kState, state == 3 && e.Has(flag::Resting) ? 4 : state);
            vars.SetNumber(kLieDown, blend(c, e.prevLieDown, e.lieDown));
            vars.SetNumber(kLieDownTail, blend(c, e.prevTailLieDown, e.tailLieDown));
            vars.SetNumber(kLieOnPlayer, e.besideSleeper);
        }

        void setFish(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kNow = molang::Intern("animationamount"),
                                        kBefore = molang::Intern("animationamountprev");
            vars.SetNumber(kNow, c.e->swimPhase);
            vars.SetNumber(kBefore, c.e->prevSwimPhase);
        }

        void setTropicalFish(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kFish = molang::Intern("tropicalfish"),
                                        kBase = molang::Intern("base"), kPattern = molang::Intern("pattern");
            setFish(c, vars);
            const bool large = c.e->variant != 0;
            const int pattern = c.e->markVariant < 6 ? c.e->markVariant : 0;
            auto& fish = vars.Ref(kFish);
            fish.MemberRef(kBase).n = large;
            fish.MemberRef(kPattern).n = pattern + (large ? 6 : 0);
        }

        void setSquid(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kSquid = molang::Intern("squid"),
                                        kTentacles = molang::Intern("tentacle_angle"),
                                        kRoll = molang::Intern("swim_rotation");
            auto& squid = vars.Ref(kSquid);
            squid.MemberRef(kTentacles).n = blend(c, c.e->prevTentacles, c.e->tentacles) * 57.3f;
            squid.MemberRef(kRoll).n = blend(c, c.e->prevSwimRoll, c.e->swimRoll);
        }

        void setGoat(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kBowHead = molang::Intern("should_bow_head"),
                                        kRightHorn = molang::Intern("goat_has_right_horn"),
                                        kLeftHorn = molang::Intern("goat_has_left_horn");
            vars.SetNumber(kBowHead, c.e->Has(flag::RamAttack));
            vars.SetNumber(kRightHorn, c.e->hornCount >= 2);
            vars.SetNumber(kLeftHorn, c.e->hornCount >= 1);
        }

        void setHorse(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kTail = molang::Intern("shake_tail"),
                                        kStand = molang::Intern("stand_anim");
            vars.SetNumber(kTail, c.e->tailTicks > 0);
            vars.SetNumber(kStand, blend(c, c.e->prevStanding, c.e->standing));
        }

        void setVillager(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kArms = molang::Intern("raise_arms");
            vars.SetNumber(kArms, blend(c, c.e->prevRaisedArms, c.e->raisedArms));
        }

        void setArmorStand(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kStand = molang::Intern("armor_stand"),
                                        kPose = molang::Intern("pose_index"),
                                        kHurt = molang::Intern("hurt_time");
            auto& stand = vars.Ref(kStand);
            stand.MemberRef(kPose).n = c.e->standPose;
            stand.MemberRef(kHurt).n = c.e->hitTicks;
        }

        void setMinecart(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kRotation = molang::Intern("rail_rotation"), kZ = molang::Intern("z");
            vars.Ref(kRotation).MemberRef(kZ).n = blend(c, c.e->prevRailTilt, c.e->railTilt);
        }

        double wolfTail(const QueryContext& c) {
            const Entity& e = *c.e;
            if (e.Has(flag::Angry))
                return 1.5393804;
            if (!e.Has(flag::Tamed))
                return 0.2 * kPi;
            const auto health = e.attributes.find("minecraft:health");
            const bool known = health != e.attributes.end() && health->second.max > 0.0f;
            return ((known ? health->second.value / health->second.max : 1.0f) * 0.4 + 0.15) * kPi;
        }
    }

    void SetAnimalVariables(const QueryContext& c, molang::VariableTable& vars) {
        using Setter = void (*)(const QueryContext&, molang::VariableTable&);
        static const std::unordered_map<std::string_view, Setter> setters{
            {"minecraft:chicken", setWings},
            {"minecraft:cat", setCat},
            {"minecraft:ocelot", setOcelot},
            {"minecraft:cod", setFish},
            {"minecraft:salmon", setFish},
            {"minecraft:pufferfish", setFish},
            {"minecraft:tropicalfish", setTropicalFish},
            {"minecraft:squid", setSquid},
            {"minecraft:glow_squid", setSquid},
            {"minecraft:goat", setGoat},
            {"minecraft:horse", setHorse},
            {"minecraft:donkey", setHorse},
            {"minecraft:mule", setHorse},
            {"minecraft:skeleton_horse", setHorse},
            {"minecraft:zombie_horse", setHorse},
            {"minecraft:villager", setVillager},
            {"minecraft:villager_v2", setVillager},
            {"minecraft:wandering_trader", setVillager},
            {"minecraft:armor_stand", setArmorStand},
            {"minecraft:minecart", setMinecart},
            {"minecraft:chest_minecart", setMinecart},
            {"minecraft:hopper_minecart", setMinecart},
            {"minecraft:tnt_minecart", setMinecart},
            {"minecraft:command_block_minecart", setMinecart},
        };
        if (const auto setter = setters.find(c.e->type); setter != setters.end())
            setter->second(c, vars);
    }

    std::array<float, 2> BoatPaddleAngles(const Entity& boat, int side, float partial) {
        const auto pose = [side](float rowTime) {
            const float stroke = rowTime * -20.0f;
            const float yaw = std::lerp(-0.25f * kPi, 0.25f * kPi, (std::sin(stroke + 1.0f) + 1.0f) * 0.5f);
            return std::array{std::lerp(-kPi / 3.0f, -kPi / 12.0f, (std::sin(stroke) + 1.0f) * 0.5f),
                              side == 1 ? kPi - yaw : yaw};
        };
        const float before = boat.prevRowTime[static_cast<size_t>(side)];
        const float now = boat.rowTime[static_cast<size_t>(side)];
        if (now >= before)
            return pose(std::lerp(before, now, partial));
        // The count starts again at zero: go to the resting pose without unwinding every stroke.
        const auto from = pose(before), to = pose(now);
        return {std::lerp(from[0], to[0], partial), std::lerp(from[1], to[1], partial)};
    }

    std::optional<double> AnimalQuery(const QueryContext& c, std::string_view name) {
        using Read = double (*)(const QueryContext&);
        static const std::unordered_map<std::string_view, Read> reads{
            {"is_in_water"sv,
             [](auto& c) -> double {
                 return c.e->inWater;
             }},
            {"is_in_contact_with_water"sv,
             [](auto& c) -> double {
                 return c.e->inWater;
             }},
            {"is_in_water_or_rain"sv,
             [](auto& c) -> double {
                 return c.e->inWater;
             }},
            {"is_in_lava"sv,
             [](auto& c) -> double {
                 return c.e->inLava;
             }},
            {"is_shaking_wetness"sv,
             [](auto& c) -> double {
                 return c.e->shake > 0.0f;
             }},
            {"shake_angle"sv,
             [](auto& c) -> double {
                 return c.e->prevShake;
             }},
            {"head_roll_angle"sv,
             [](auto& c) -> double {
                 return blend(c, c.e->prevHeadRoll, c.e->headRoll) * 0.15 * kPi;
             }},
            {"tail_angle"sv, wolfTail},
            {"wing_flap_position"sv,
             [](auto& c) -> double {
                 return blend(c, c.e->prevWingPosition, c.e->wingPosition);
             }},
            {"wing_flap_speed"sv,
             [](auto& c) -> double {
                 return blend(c, c.e->prevWingSpeed, c.e->wingSpeed);
             }},
            {"roll_counter"sv,
             [](auto& c) -> double {
                 return counted(c, c.e->rollTicks);
             }},
            {"sneeze_counter"sv,
             [](auto& c) -> double {
                 return counted(c, c.e->sneezeTicks);
             }},
            {"is_grazing"sv,
             [](auto& c) -> double {
                 return c.e->grazeTicks > 0 || (c.e->horseFlags & 0x20) != 0;
             }},
            {"is_standing"sv,
             [](auto& c) -> double {
                 return c.e->Has(flag::Rearing);
             }},
            {"has_rider"sv,
             [](auto& c) -> double {
                 return c.e->ridden;
             }},
            {"has_player_rider"sv,
             [](auto& c) -> double {
                 return c.e->riddenByPlayer;
             }},
            {"show_bottom"sv,
             [](auto& c) -> double {
                 return c.e->Has(flag::ShowBase);
             }},
            {"is_attached_to_entity"sv,
             [](auto& c) -> double {
                 return c.e->rocketAttached;
             }},
            {"hurt_direction"sv,
             [](auto& c) -> double {
                 return c.e->hitDirection;
             }},
            {"structural_integrity"sv,
             [](auto& c) -> double {
                 return c.e->integrity;
             }},
            {"skin_id"sv,
             [](auto& c) -> double {
                 return c.e->skinId;
             }},
            {"trade_tier"sv,
             [](auto& c) -> double {
                 return c.e->tradeTier;
             }},
            {"texture_frame_index"sv,
             [](auto& c) -> double {
                 return c.e->variant;
             }},
        };
        const auto read = reads.find(name);
        if (read == reads.end())
            return std::nullopt;
        return c.classic ? 0.0 : read->second(c);
    }
}
