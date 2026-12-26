#include "client/systems/entity/EntityHost.hpp"
#include "client/systems/entity/AnimalVariables.hpp"
#include "client/systems/actor/PackSettingQuery.hpp"
#include "client/systems/actor/PropertyQuery.hpp"
#include "client/systems/actor/ProjectileMotion.hpp"
#include "client/systems/actor/SpearTiming.hpp"
#include "client/systems/entity/HeldUse.hpp"
#include "client/systems/resources/ServerBlocks.hpp"
#include "world/item/Items.hpp"

#include "util/Angles.hpp"
#include "util/Env.hpp"
#include "util/Log.hpp"
#include "util/SimClock.hpp"
#include "util/Strings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace perlin::entity {
    using namespace std::string_view_literals;
    using molang::Args;
    using molang::Value;

    namespace {
        float ModifiedMoveSpeed(const QueryContext& c, const Entity& e) {
            return std::min(c.limbAmount, 1.0f) * (e.Has(flag::Baby) ? 1.5f : 1.0f);
        }

        // Java servers do not say that an actor moves.
        bool Moving(const QueryContext& c, const Entity& e) {
            return e.Has(flag::Moving) || (!c.bedrock && c.groundSpeed > 0.1f);
        }

        // Horses pass how far the neck may turn. Small numbers are the heads of a wither,
        // and the first head of anything else: the answer is then the yaw in the world.
        float HeadYaw(const QueryContext& c, const Args& args) {
            const float turn = math::WrapDegrees(c.headYaw - c.bodyYaw);
            const float limit = args.empty() ? 0.0f : static_cast<float>(args[0].n);
            if (!args.empty() && limit <= 2.0f)
                return math::WrapDegrees(c.headYaw);
            return limit > 2.0f && c.bedrock ? std::clamp(turn, -limit, limit) : turn;
        }

        int Axis(const Args& a, size_t i = 0) {
            return a.size() > i ? static_cast<int>(a[i].n) : 0;
        }

        // Where a guardian's eye sits on its body, in pixels, to look at its target.
        glm::vec2 WatchingEye(const QueryContext& c) {
            const double height = c.e->boxHeight > 0.0f ? c.e->boxHeight : 0.85;
            const glm::dvec3 away =
                c.pos + glm::dvec3(0.0, height * 0.5, 0.0) - c.e->targetEye.value_or(c.camera);
            const double flat = std::hypot(away.x, away.z);
            const float up = away.y < 0.0 ? 1.0f : 0.0f;
            if (flat < 1e-4)
                return {0.0f, up};
            const double yaw = glm::radians(static_cast<double>(c.headYaw));
            const double side = (-std::sin(yaw) * away.z - std::cos(yaw) * away.x) / flat *
                                std::cos(glm::radians(static_cast<double>(c.pitch)));
            return {static_cast<float>(std::copysign(2.0 * std::sqrt(std::abs(side)), side)), up};
        }

        const std::string& slotItem(const Entity& e, const Value& slot) {
            if (!slot.isString) {
                return e.mainHand;
            }
            const std::string& s = slot.s;
            if (s.contains("offhand") || s == "off_hand") {
                return e.offHand;
            }
            if (s.contains("armor.head")) {
                return e.armor[0];
            }
            if (s.contains("armor.chest")) {
                return e.armor[1];
            }
            if (s.contains("armor.legs")) {
                return e.armor[2];
            }
            if (s.contains("armor.feet")) {
                return e.armor[3];
            }
            return e.mainHand;
        }

        double zero(const QueryContext&, const Args&) {
            return 0.0;
        }

        template <uint64_t Bit> double has(const QueryContext& c, const Args&) {
            return c.e->Has(Bit);
        }

        template <uint64_t Bit> double hasExtended(const QueryContext& c, const Args&) {
            return c.e->Has(flag::Extended{Bit});
        }

        template <auto Ticks> double spear(const QueryContext& c, const Args&) {
            const auto* timing = perlin::bedrock::FindSpear(c.e->mainHand);
            return timing ? timing->*Ticks : 0;
        }

        double itemUse(std::string_view name, const QueryContext& c, const Args& args) {
            Value out;
            molang::ItemUseQuery(name, args, out, c.using_, c.useOffhand, c.usedTicks, c.maxUseTicks);
            return out.n;
        }

        double moonBrightness(const QueryContext& c, const Args&) {
            static constexpr double phases[8] = {1.0, 0.75, 0.5, 0.25, 0.0, 0.25, 0.5, 0.75};
            return phases[static_cast<int>(std::fmod(c.day, 8.0)) & 7];
        }

        double position(const QueryContext& c, const Args& args) {
            return Axis(args) == 0 ? c.pos.x : Axis(args) == 1 ? c.pos.y : c.pos.z;
        }

        double positionDelta(const QueryContext& c, const Args& args) {
            return Axis(args) == 0 ? c.dx : Axis(args) == 1 ? c.dy : c.dz;
        }

        double movementDirection(const QueryContext& c, const Args& args) {
            const double length = std::sqrt(c.dx * c.dx + c.dy * c.dy + c.dz * c.dz);
            return length < 1e-6 ? 0.0 : positionDelta(c, args) / length;
        }

        double rotationToCamera(const QueryContext& c, const Args& args) {
            const glm::dvec3 d = c.camera - (c.pos + glm::dvec3(0.0, 1.0, 0.0));
            if (Axis(args) == 0) {
                return -std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * 180.0 / 3.14159265358979;
            }
            return std::atan2(-d.x, d.z) * 180.0 / 3.14159265358979;
        }

        double cameraDistanceRange(const QueryContext& c, const Args& args) {
            const double d = glm::length(c.pos - c.camera);
            const double lo = !args.empty() ? args[0].n : 0, hi = args.size() > 1 ? args[1].n : 1;
            return hi == lo ? 0.0 : std::clamp((d - lo) / (hi - lo), 0.0, 1.0);
        }

        double targetYaw(const QueryContext& c, const Args&) {
            const float turn = math::WrapDegrees(c.headYaw - c.bodyYaw);
            return c.java ? turn : std::clamp(turn, -85.0f, 85.0f);
        }

        // A creeper reaches its full size two ticks before it has counted to 30.
        double swellAmount(const QueryContext& c, const Args&) {
            return c.bedrock ? c.swellAmount * 30.0 / 28.0 : c.swellAmount;
        }

        double equipmentCount(const QueryContext& c, const Args&) {
            return static_cast<double>(std::ranges::count_if(c.e->armor, [](const std::string& piece) {
                return !piece.empty();
            }));
        }

        double cardinalFacing(const QueryContext& c, const Args&) {
            const float yaw = math::WrapDegrees(c.bodyYaw);
            if (yaw >= -45 && yaw < 45) {
                return 3;
            }
            if (yaw >= 45 && yaw < 135) {
                return 4;
            }
            return yaw >= -135 && yaw < -45 ? 5 : 2;
        }

        double ridesAny(const QueryContext& c, const Args& args) {
            const std::string& vehicle = c.e->vehicleType;
            return !vehicle.empty() && std::ranges::any_of(args, [&](const Value& type) {
                return type.isString &&
                       str::StripNamespace(str::Lower(type.s)) == str::StripNamespace(vehicle);
            });
        }

        double heartbeatPhase(const QueryContext& c, const Args&) {
            const Entity& e = *c.e;
            return e.beatLength > 0
                       ? std::min((e.beatTicks + c.partial) / static_cast<float>(e.beatLength), 1.0f)
                       : 0.0f;
        }

        double itemEquipped(const QueryContext& c, const Args& args) {
            const bool off = !args.empty() && (args[0].isString ? args[0].s == "off_hand" : args[0].n == 1.0);
            return !EmptyHand(off ? c.e->offHand : c.e->mainHand);
        }

        Value equippedItemName(const QueryContext& c, const Args& args) {
            const bool off =
                !args.empty() && (args[0].isString ? args[0].s.contains("off") : args[0].n == 1.0);
            return Value::Str(
                std::string(str::StripNamespace(str::Lower(off ? c.e->offHand : c.e->mainHand))));
        }

        double itemNameAny(const QueryContext& c, const Args& args) {
            if (args.size() < 2 || !args.front().isString) {
                return 0.0;
            }
            const std::string item = str::Lower(slotItem(*c.e, args[0]));
            return std::any_of(args.begin() + (args[1].isString ? 1 : 2), args.end(), [&](const Value& name) {
                return name.isString && str::StripNamespace(str::Lower(name.s)) == str::StripNamespace(item);
            });
        }

        // The tags that the game itself gives to its tools.
        bool ownItemTag(const std::string& item, std::string_view tag) {
            if (!item.starts_with("minecraft:") || !tag.starts_with("minecraft:"))
                return false;
            using items::ToolKind;
            static constexpr std::array kinds{
                std::pair{"minecraft:is_sword"sv, ToolKind::Sword},
                std::pair{"minecraft:is_axe"sv, ToolKind::Axe},
                std::pair{"minecraft:is_pickaxe"sv, ToolKind::Pickaxe},
                std::pair{"minecraft:is_shovel"sv, ToolKind::Shovel},
                std::pair{"minecraft:is_hoe"sv, ToolKind::Hoe},
                std::pair{"minecraft:is_spear"sv, ToolKind::Spear},
                std::pair{"minecraft:is_mace"sv, ToolKind::Mace},
                std::pair{"minecraft:is_trident"sv, ToolKind::Trident},
            };
            const ToolKind held = items::find(item).tool;
            const auto kind = std::ranges::find(kinds, held, &std::pair<std::string_view, ToolKind>::second);
            if (kind == kinds.end())
                return false;
            const bool digs = held == ToolKind::Axe || held == ToolKind::Pickaxe ||
                              held == ToolKind::Shovel || held == ToolKind::Hoe;
            return tag == kind->first ||
                   (tag == "minecraft:is_tool"sv && (digs || held == ToolKind::Sword)) ||
                   (tag == "minecraft:digger"sv && digs);
        }

        double equippedItemAnyTag(const QueryContext& c, const Args& args) {
            if (args.size() < 2 || !args[0].isString) {
                return 0.0;
            }
            const std::string& item = slotItem(*c.e, args[0]);
            if (EmptyHand(item)) {
                return 0.0;
            }
            return std::any_of(args.begin() + 1, args.end(), [&](const Value& tag) {
                return tag.isString &&
                       (ownItemTag(item, tag.s) || ServerBlocks::Instance().ItemHasTag(item, tag.s));
            });
        }

        // Only the main hand of a player tells whether its crossbow is loaded.
        double itemIsCharged(const QueryContext& c, const Args&) {
            return c.e->isPlayer && c.e->mainHandCrossbow.projectile != CrossbowState::Projectile::None;
        }

        double nameAny(const QueryContext& c, const Args& args) {
            return std::ranges::any_of(args, [&](const Value& name) {
                return name.isString && name.s == c.e->name;
            });
        }

        double familyAny(const QueryContext& c, const Args& args) {
            const std::string type(str::StripNamespace(str::Lower(c.e->type)));
            return std::ranges::any_of(args, [&](const Value& arg) {
                if (!arg.isString) {
                    return false;
                }
                const std::string family(str::StripNamespace(str::Lower(arg.s)));
                return family == type || (c.e->isPlayer && family == "player");
            });
        }

        double approxEqual(const QueryContext&, const Args& args) {
            for (size_t i = 1; i < args.size(); ++i) {
                if (std::fabs(args[i].n - args[0].n) > 1e-5) {
                    return 0.0;
                }
            }
            return 1.0;
        }

        double allEqual(const QueryContext&, const Args& args) {
            for (size_t i = 1; i < args.size(); ++i) {
                if (args[i].isString ? args[i].s != args[0].s : args[i].n != args[0].n) {
                    return 0.0;
                }
            }
            return 1.0;
        }

        double anyEqual(const QueryContext&, const Args& args) {
            for (size_t i = 1; i < args.size(); ++i) {
                if (args[i].isString ? args[i].s == args[0].s : args[i].n == args[0].n) {
                    return 1.0;
                }
            }
            return 0.0;
        }

        double defaultBonePivot(const QueryContext& c, const Args& args) {
            double value = 0;
            const bool known = c.bonePivot && args.size() >= 2 && args[0].isString &&
                               c.bonePivot(args[0].s, static_cast<int>(args[1].n), value);
            return known ? value : 0.0;
        }

        // Exactly one of the readers is set.
        struct EntityQuery {
            double (*number)(const QueryContext&, const Args&) = nullptr;
            Value (*value)(const QueryContext&, const Args&) = nullptr;
            // Poses that the game moves itself. They are 0 in the Java look.
            double (*animal)(const QueryContext&) = nullptr;

            double Number(const QueryContext& c, const Args& args) const {
                return number ? number(c, args) : c.classic ? 0.0 : animal(c);
            }
            Value Read(const QueryContext& c, const Args& args) const {
                return value ? value(c, args) : Value::Num(Number(c, args));
            }
        };

        const std::unordered_map<std::string_view, EntityQuery>& queries() {
            static const auto all = [] {
                std::unordered_map<std::string_view, EntityQuery> out{
                    {"is_baby"sv, {has<flag::Baby>}},
                    {"is_sneaking"sv, {has<flag::Sneaking>}},
                    {"is_sprinting"sv, {has<flag::Sprinting>}},
                    {"is_swimming"sv, {has<flag::Swimming>}},
                    {"is_gliding"sv, {has<flag::Gliding>}},
                    {"is_riding"sv, {has<flag::Riding>}},
                    {"is_on_fire"sv, {has<flag::Onfire>}},
                    {"is_onfire"sv, {has<flag::Onfire>}},
                    {"is_invisible"sv, {has<flag::Invisible>}},
                    {"is_angry"sv, {has<flag::Angry>}},
                    {"is_tamed"sv, {has<flag::Tamed>}},
                    {"is_sitting"sv, {has<flag::Sitting>}},
                    {"is_sited"sv, {has<flag::Sitting>}},
                    {"is_sheared"sv, {has<flag::Sheared>}},
                    {"is_charged"sv, {has<flag::Charged>}},
                    {"is_powered"sv, {has<flag::Powered>}},
                    {"is_ignited"sv, {has<flag::Ignited>}},
                    {"is_saddled"sv, {has<flag::Saddled>}},
                    {"is_tempted"sv, {has<flag::Tempted>}},
                    {"is_in_love"sv, {has<flag::InLove>}},
                    {"is_critical"sv, {has<flag::Critical>}},
                    {"is_wall_climbing"sv, {has<flag::WallClimbing>}},
                    {"is_resting"sv, {has<flag::Resting>}},
                    {"is_interested"sv, {has<flag::Interested>}},
                    {"is_orphaned"sv, {has<flag::Orphaned>}},
                    {"is_leashed"sv, {has<flag::Leashed>}},
                    {"is_elder"sv, {has<flag::Elder>}},
                    {"is_chested"sv, {has<flag::Chested>}},
                    {"is_stackable"sv, {has<flag::Stackable>}},
                    {"is_idling"sv, {has<flag::Idling>}},
                    {"is_silent"sv, {has<flag::Silent>}},
                    {"is_fire_immune"sv, {has<flag::FireImmune>}},
                    {"is_dancing"sv, {has<flag::Dancing>}},
                    {"is_enchanted"sv, {has<flag::Enchanted>}},
                    {"is_transforming"sv, {has<flag::Transforming>}},
                    {"is_bribed"sv, {has<flag::Bribed>}},
                    {"is_pregnant"sv, {has<flag::Pregnant>}},
                    {"is_laying_egg"sv, {has<flag::LayingEgg>}},
                    {"is_eating"sv, {has<flag::Eating>}},
                    {"has_collision"sv, {has<flag::HasCollision>}},
                    {"has_gravity"sv, {has<flag::Gravity>}},
                    {"is_lingering"sv, {has<flag::Linger>}},
                    {"is_rearing"sv, {has<flag::Rearing>}},
                    {"is_shaking"sv, {has<flag::Shaking>}},
                    {"is_casting"sv, {has<flag::Casting>}},
                    {"is_charging"sv, {has<flag::Charging>}},
                    {"can_damage_nearby_mobs"sv, {has<flag::SpinAttack>}},
                    {"can_climb"sv, {has<flag::CanClimb>}},
                    {"can_swim"sv, {has<flag::CanSwim>}},
                    {"can_fly"sv, {has<flag::CanFly>}},
                    {"can_walk"sv, {has<flag::CanWalk>}},
                    {"is_laying_down"sv, {hasExtended<flag::LayingDown.bit>}},
                    {"is_sneezing"sv, {hasExtended<flag::Sneezing.bit>}},
                    {"is_rolling"sv, {hasExtended<flag::Rolling.bit>}},
                    {"is_scared"sv, {hasExtended<flag::Scared.bit>}},
                    {"is_illager_captain"sv, {hasExtended<flag::IllagerCaptain.bit>}},
                    {"is_stunned"sv, {hasExtended<flag::Stunned.bit>}},
                    {"is_roaring"sv, {hasExtended<flag::Roaring.bit>}},
                    {"is_delayed_attacking"sv, {hasExtended<flag::DelayedAttacking.bit>}},
                    {"is_avoiding_mobs"sv, {hasExtended<flag::AvoidingMobs.bit>}},
                    {"is_avoiding_block"sv, {hasExtended<flag::AvoidingBlock.bit>}},
                    {"facing_target_to_range_attack"sv, {hasExtended<flag::FacingTargetToRangeAttack>}},
                    {"is_facing_target_to_range_attack"sv, {hasExtended<flag::FacingTargetToRangeAttack>}},
                    {"is_stalking"sv, {hasExtended<flag::Stalking.bit>}},
                    {"is_emoting"sv, {hasExtended<flag::Emoting.bit>}},
                    {"is_celebrating"sv, {hasExtended<flag::Celebrating.bit>}},
                    {"is_admiring"sv, {hasExtended<flag::Admiring.bit>}},
                    {"is_celebrating_special"sv, {hasExtended<flag::CelebratingSpecial.bit>}},
                    {"out_of_control"sv, {hasExtended<flag::OutOfControl.bit>}},
                    {"is_ram_attacking"sv, {hasExtended<flag::RamAttack.bit>}},
                    {"is_playing_dead"sv, {hasExtended<flag::PlayingDead.bit>}},
                    {"is_croaking"sv, {hasExtended<flag::Croaking.bit>}},
                    {"is_eating_mob"sv, {hasExtended<flag::EatingMob.bit>}},
                    {"is_jump_goal_jumping"sv, {hasExtended<flag::JumpGoalJump.bit>}},
                    {"is_emerging"sv, {hasExtended<flag::Emerging.bit>}},
                    {"is_sniffing"sv, {hasExtended<flag::Sniffing.bit>}},
                    {"is_digging"sv, {hasExtended<flag::Digging.bit>}},
                    {"is_sonic_boom"sv, {hasExtended<flag::SonicBoom.bit>}},
                    {"has_dash_cooldown"sv, {hasExtended<flag::DashCooldown.bit>}},
                    {"is_searching"sv, {hasExtended<flag::Searching.bit>}},
                    {"is_scenting"sv, {hasExtended<flag::Timer1.bit>}},
                    {"timer_flag_1"sv, {hasExtended<flag::Timer1.bit>}},
                    {"is_rising"sv, {hasExtended<flag::Timer2.bit>}},
                    {"is_feeling_happy"sv, {hasExtended<flag::Timer2.bit>}},
                    {"timer_flag_2"sv, {hasExtended<flag::Timer2.bit>}},
                    {"timer_flag_3"sv, {hasExtended<flag::Timer3.bit>}},
                    {"is_alive"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->health != 0;
                     }}},
                    {"is_on_ground"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->onGround;
                     }}},
                    {"is_jumping"sv, {[](const QueryContext& c, const Args&) -> double {
                         return !c.e->onGround && c.verticalSpeed > 0.5f && (c.classic || c.e->isPlayer);
                     }}},
                    {"is_moving"sv, {[](const QueryContext& c, const Args&) -> double {
                         return Moving(c, *c.e);
                     }}},
                    {"base_swing_duration"sv, {[](const QueryContext&, const Args&) -> double {
                         return 0.3;
                     }}},
                    {"modified_swing_duration"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.swingDuration;
                     }}},
                    {"is_on_screen"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.onScreen;
                     }}},
                    {"is_spectator"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->spectator;
                     }}},
                    {"is_sleeping"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->sleeping;
                     }}},
                    {"is_levitating"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.classic ? !c.e->onGround && !c.e->Has(flag::Gravity) && c.e->flags != 0
                                          : c.e->levitation.AmplifierAt(SimClock::Now()) >= 0;
                     }}},
                    {"has_head_gear"sv, {[](const QueryContext& c, const Args&) -> double {
                         return !c.e->armor[0].empty();
                     }}},
                    {"has_cape"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->skin && c.e->skin->capeWidth > 0;
                     }}},
                    {"has_target"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->targetUid != 0 && c.e->targetUid != -1;
                     }}},
                    {"has_owner"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->Has(flag::Tamed);
                     }}},
                    {"is_blocking"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.blocking;
                     }}},
                    {"blocking"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.blocking;
                     }}},
                    {"is_shield_powered"sv, {[](const QueryContext& c, const Args&) -> double {
                         return !c.e->aerialAttack;
                     }}},
                    {"is_carrying_block"sv, {[](const QueryContext& c, const Args&) -> double {
                         return !EmptyHand(c.e->mainHand);
                     }}},
                    {"modified_move_speed"sv, {[](const QueryContext& c, const Args&) -> double {
                         return ModifiedMoveSpeed(c, *c.e);
                     }}},
                    {"modified_distance_moved"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.limbSwing;
                     }}},
                    {"walk_distance"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.walkDistance;
                     }}},
                    {"ground_speed"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.groundSpeed;
                     }}},
                    {"vertical_speed"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.verticalSpeed;
                     }}},
                    {"delta_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.dt;
                     }}},
                    {"average_frame_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.dt;
                     }}},
                    {"maximum_frame_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.dt;
                     }}},
                    {"minimum_frame_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.dt;
                     }}},
                    {"life_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.life;
                     }}},
                    {"anim_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.animTime;
                     }}},
                    {"frame_alpha"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.partial;
                     }}},
                    {"time_stamp"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.classic ? std::floor(c.now * 20.0) : static_cast<double>(c.e->tick);
                     }}},
                    {"yaw_speed"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.yawSpeed;
                     }}},
                    {"time_of_day"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.timeOfDay;
                     }}},
                    {"day"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.day;
                     }}},
                    {"moon_phase"sv, {[](const QueryContext& c, const Args&) -> double {
                         return std::fmod(c.day, 8.0);
                     }}},
                    {"moon_brightness"sv, {moonBrightness}},
                    {"position"sv, {position}},
                    {"position_delta"sv, {positionDelta}},
                    {"movement_direction"sv, {movementDirection}},
                    {"distance_from_camera"sv, {[](const QueryContext& c, const Args&) -> double {
                         return glm::length(c.pos - c.camera);
                     }}},
                    {"camera_rotation"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return Axis(args) == 0 ? c.cameraPitch : c.cameraYaw;
                     }}},
                    {"rotation_to_camera"sv, {rotationToCamera}},
                    {"camera_distance_range_lerp"sv, {cameraDistanceRange}},
                    {"shake_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.classic || c.java ? 0 : c.e->arrowShakeTicks;
                     }}},
                    {"target_x_rotation"sv, {[](const QueryContext& c, const Args&) -> double {
                         // Java entities also use the pack's arrow model and pitch animation.
                         return motion::IsArrow(c.e->type) ? -c.pitch : c.pitch;
                     }}},
                    {"target_y_rotation"sv, {targetYaw}},
                    {"head_x_rotation"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.pitch;
                     }}},
                    {"body_x_rotation"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.pitch;
                     }}},
                    {"eye_target_x_rotation"sv, {[](const QueryContext& c, const Args&) -> double {
                         return WatchingEye(c).x;
                     }}},
                    {"eye_target_y_rotation"sv, {[](const QueryContext& c, const Args&) -> double {
                         return WatchingEye(c).y;
                     }}},
                    {"head_y_rotation"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return HeadYaw(c, args);
                     }}},
                    {"body_y_rotation"sv, {[](const QueryContext& c, const Args&) -> double {
                         return math::WrapDegrees(c.bodyYaw);
                     }}},
                    {"invulnerable_ticks"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->invulnerableTicks;
                     }}},
                    {"hurt_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.classic ? c.hurtTime : c.e->hitTicks;
                     }}},
                    {"sit_amount"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.classic ? c.sitAmount
                                          : std::lerp(c.e->prevSitting, c.e->sitting, c.partial);
                     }}},
                    {"swim_amount"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.swimAmount;
                     }}},
                    {"lie_amount"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.classic ? c.lieAmount : std::lerp(c.e->prevLying, c.e->lying, c.partial);
                     }}},
                    {"swell_amount"sv, {swellAmount}},
                    {"standing_scale"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.classic
                                    ? 90.0 / 63.0 - (90.0 / 63.0 - 1.0) * c.standAmount
                                    : std::pow(std::lerp(c.e->prevStanding, c.e->standing, c.partial) / 6.0,
                                               2.0);
                     }}},
                    {"health"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->health < 0 ? 20.0 : c.e->health;
                     }}},
                    {"max_health"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->health < 0 ? 20.0 : std::max<double>(c.e->health, 20.0);
                     }}},
                    {"variant"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->variant;
                     }}},
                    {"mark_variant"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->markVariant;
                     }}},
                    {"cape_flap_amount"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.capeFlap;
                     }}},
                    {"armor_color_slot"sv, {[](const QueryContext&, const Args&) -> double {
                         return 1;
                     }}},
                    {"has_armor_slot"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return Axis(args) >= 0 && Axis(args) < 4 && !c.e->armor[Axis(args)].empty();
                     }}},
                    {"equipment_count"sv, {equipmentCount}},
                    {"cardinal_facing_2d"sv, {cardinalFacing}},
                    {"cardinal_facing"sv, {cardinalFacing}},
                    {"cardinal_player_facing"sv, {cardinalFacing}},
                    {"model_scale"sv, {[](const QueryContext& c, const Args&) -> double {
                         return (c.e->scale > 0.0f ? c.e->scale : 1.0f) * (c.classic ? 1.0 : 1.0 / 16.0);
                     }}},
                    {"death_ticks"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->dying ? c.deathTicks : 0.0f;
                     }}},
                    {"current_squish_value"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->squish;
                     }}},
                    {"previous_squish_value"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->prevSquish;
                     }}},
                    {"swelling_dir"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->Has(flag::Ignited) ? 1.0 : -1.0;
                     }}},
                    {"fuse_time"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->fuseTicks;
                     }}},
                    {"ticks_since_last_kinetic_weapon_hit"sv,
                     {[](const QueryContext&, const Args&) -> double {
                         return -1;
                     }}},
                    {"owner_identifier"sv,
                     {nullptr,
                      [](const QueryContext&, const Args&) {
                          return Value::Str("");
                      }}},
                    {"life_span"sv, {[](const QueryContext& c, const Args&) -> double {
                         return std::max(c.e->limitedLife.value_or(22), 0);
                     }}},
                    {"is_crawling"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->crawling;
                     }}},
                    {"is_riding_any_entity_of_type"sv, {ridesAny}},
                    {"kinetic_weapon_delay"sv, {spear<&perlin::bedrock::SpearTiming::raiseTicks>}},
                    {"kinetic_weapon_dismount_duration"sv,
                     {spear<&perlin::bedrock::SpearTiming::dismountTicks>}},
                    {"kinetic_weapon_knockback_duration"sv,
                     {spear<&perlin::bedrock::SpearTiming::knockbackTicks>}},
                    {"kinetic_weapon_damage_duration"sv, {spear<&perlin::bedrock::SpearTiming::damageTicks>}},
                    {"heartbeat_phase"sv, {heartbeatPhase}},
                    {"overlay_alpha"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->spawnOverlay;
                     }}},
                    {"time_since_last_vibration_detection"sv,
                     {[](const QueryContext& c, const Args&) -> double {
                         return c.e->vibrationTicks < 0 ? -1.0f : (c.e->vibrationTicks + c.partial) * 0.05f;
                     }}},
                    {"is_item_equipped"sv, {itemEquipped}},
                    {"is_using_item"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return itemUse("is_using_item", c, args);
                     }}},
                    {"main_hand_item_max_duration"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return itemUse("main_hand_item_max_duration", c, args);
                     }}},
                    {"item_max_use_duration"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return itemUse("item_max_use_duration", c, args);
                     }}},
                    {"item_in_use_duration"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return itemUse("item_in_use_duration", c, args);
                     }}},
                    {"main_hand_item_use_duration"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return itemUse("main_hand_item_use_duration", c, args);
                     }}},
                    {"item_remaining_use_duration"sv, {[](const QueryContext& c, const Args& args) -> double {
                         return itemUse("item_remaining_use_duration", c, args);
                     }}},
                    {"is_item_name_any"sv, {itemNameAny}},
                    {"equipped_item_any_tag"sv, {equippedItemAnyTag}},
                    {"is_name_any"sv, {nameAny}},
                    {"has_any_family"sv, {familyAny}},
                    {"get_name"sv,
                     {nullptr,
                      [](const QueryContext& c, const Args&) {
                          return Value::Str(c.e->name);
                      }}},
                    {"get_equipped_item_name"sv,
                     {nullptr,
                      [](const QueryContext& c, const Args& args) {
                          return equippedItemName(c, args);
                      }}},
                    {"property"sv,
                     {nullptr,
                      [](const QueryContext& c, const Args& args) {
                          return QueryProperty(*c.e, "property", args);
                      }}},
                    {"has_property"sv,
                     {nullptr,
                      [](const QueryContext& c, const Args& args) {
                          return QueryProperty(*c.e, "has_property", args);
                      }}},
                    {"in_range"sv, {[](const QueryContext&, const Args& args) -> double {
                         return args.size() >= 3 && args[0].n >= args[1].n && args[0].n <= args[2].n;
                     }}},
                    {"approx_eq"sv, {approxEqual}},
                    {"all"sv, {allEqual}},
                    {"any"sv, {anyEqual}},
                    {"count"sv, {[](const QueryContext&, const Args& args) -> double {
                         return static_cast<double>(args.size());
                     }}},
                    {"all_animations_finished"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.allFinished;
                     }}},
                    {"any_animation_finished"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.anyFinished;
                     }}},
                    {"get_default_bone_pivot"sv, {defaultBonePivot}},
                    {"is_first_person"sv, {zero}},
                    {"is_local_player"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.e->isSelf;
                     }}},
                    {"item_slot_to_bone_name"sv,
                     {nullptr,
                      [](const QueryContext&, const Args& args) {
                          return Value::Str(!args.empty() && args[0].s.contains("off") ? "leftitem"
                                                                                       : "rightitem");
                      }}},
                    {"is_in_ui"sv, {[](const QueryContext& c, const Args&) -> double {
                         return c.inUi;
                     }}},
                    {"get_pack_setting"sv,
                     {nullptr,
                      [](const QueryContext& c, const Args& args) {
                          return QueryPackSetting(c.packSettings, "get_pack_setting", args);
                      }}},
                    {"is_pack_setting_enabled"sv,
                     {nullptr,
                      [](const QueryContext& c, const Args& args) {
                          return QueryPackSetting(c.packSettings, "is_pack_setting_enabled", args);
                      }}},
                    {"is_pack_setting_selected"sv,
                     {nullptr,
                      [](const QueryContext& c, const Args& args) {
                          return QueryPackSetting(c.packSettings, "is_pack_setting_selected", args);
                      }}},
                    {"is_persona_or_premium_skin"sv, {zero}},
                    {"is_ghost"sv, {zero}},
                    {"is_breeding_stock"sv, {zero}},
                    {"is_selected_item"sv, {zero}},
                    {"has_biome_tag"sv, {zero}},
                    {"has_block_property"sv, {zero}},
                    {"block_neighbor_has_any_tag"sv, {zero}},
                    {"item_is_charged"sv, {itemIsCharged}},
                    {"cooldown_time_remaining"sv, {zero}},
                    {"armor_damage_slot"sv, {zero}},
                    {"is_trading"sv, {zero}},
                    {"unhappy_counter"sv, {zero}},
                    {"shield_blocking_bob"sv, {zero}},
                    {"surface_particle_color"sv, {zero}},
                    {"spellcolor"sv, {zero}},
                    {"lod_index"sv, {zero}},
                    {"sleep_rotation"sv, {zero}},
                    {"armor_texture_slot"sv, {zero}},
                    {"armor_material_slot"sv, {zero}},
                    {"player_level"sv, {zero}},
                    {"max_trade_tier"sv, {zero}},
                    {"scoreboard"sv, {zero}},
                    {"remaining_durability"sv, {zero}},
                    {"heightmap"sv, {zero}},
                    {"total_emitter_count"sv, {zero}},
                    {"cardinal_block_face_placed_on"sv, {zero}},
                    {"block_face"sv, {zero}},
                    {"current_squad_target"sv, {zero}},
                    {"previous_squad_block"sv, {zero}},
                    {"get_actor_info_id"sv, {zero}},
                    {"has_any_leashed_entity_of_type"sv, {zero}},
                    {"key_frame_lerp_time"sv, {zero}},
                    {"surface_particle_texture_coordinate"sv, {zero}},
                    {"surface_particle_texture_size"sv, {zero}},
                    {"bone_origin"sv, {zero}},
                    {"bone_rotation"sv, {zero}},
                    {"bone_aabb"sv, {zero}},
                    {"equipped_item_all_tags"sv, {zero}},
                    {"equipped_item_is_attachable"sv, {zero}},
                    {"is_owner_identifier_any"sv, {zero}},
                    {"log"sv, {zero}},
                    {"debug_output"sv, {zero}},
                    {"get_root_locator_offset"sv, {zero}},
                    {"get_locator_offset"sv, {zero}},
                    {"bone_orientation_matrix"sv, {zero}},
                    {"bone_orientation_trs"sv, {zero}},
                    {"get_animation_frame"sv, {zero}},
                    {"combine_player_texture"sv, {zero}},
                };
                for (const auto& [name, read] : AnimalQueries()) {
                    out[name] = {nullptr, nullptr, read};
                }
                return out;
            }();
            return all;
        }

        const EntityQuery* queryOf(std::string_view name) {
            const auto found = queries().find(name);
            return found == queries().end() ? nullptr : &found->second;
        }

        const EntityQuery* queryOf(molang::Symbol symbol) {
            static const auto bySymbol = [] {
                std::vector<const EntityQuery*> out;
                for (const auto& [name, query] : queries()) {
                    const molang::Symbol id = molang::Intern(name);
                    out.resize(std::max<size_t>(out.size(), id + 1));
                    out[id] = &query;
                }
                return out;
            }();
            return symbol < bySymbol.size() ? bySymbol[symbol] : nullptr;
        }

        bool answer(const EntityQuery* query, const QueryContext& c, const std::string& name,
                    const Args& args, Value& out) {
            if (!c.e) {
                return false;
            }
            if (query) {
                out = query->Read(c, args);
                return true;
            }
            if (name.starts_with("kinetic_weapon_"sv)) {
                out = Value::Num(spear<&perlin::bedrock::SpearTiming::damageTicks>(c, args));
                return true;
            }
            if (PERLIN_ENV("PERLIN_MOLANG_LOG")) {
                static std::set<std::string> logged;
                if (logged.insert(name).second) {
                    Log("molang", "unhandled query.{} ({})", name, c.e->type);
                }
            }
            return false;
        }
    }

    bool EvalEntityQuery(const QueryContext& c, const std::string& name, const Args& args, Value& out) {
        return answer(queryOf(name), c, name, args, out);
    }

    bool EntityHost::Query(const std::string& name, const Args& args, Value& out) {
        return EvalEntityQuery(*this, name, args, out);
    }

    bool EntityHost::QueryById(molang::Symbol id, molang::QueryCode, const Args& args, Value& out) {
        return answer(queryOf(id), *this, molang::SymbolName(id), args, out);
    }

    molang::Host::Status EntityHost::QueryNumber(molang::Symbol id, molang::QueryCode code,
                                                 std::span<const double> args, double& out) {
        const EntityQuery* query = queryOf(id);
        if (!e || !query || query->value) {
            return Host::QueryNumber(id, code, args, out);
        }
        if (args.empty()) {
            out = query->Number(*this, {});
            return Status::Number;
        }
        thread_local Args values;
        values.resize(args.size());
        for (size_t i = 0; i < args.size(); ++i) {
            values[i].n = args[i];
        }
        out = query->Number(*this, values);
        return Status::Number;
    }

    bool EntityHost::Context(const std::string& name, Value& out) {
        if (name == "is_first_person"sv) {
            out = Value::Num(firstPerson ? 1 : 0);
            return true;
        }
        if (name == "player_offhand_arm_height"sv) {
            out = Value::Num(offArmHeight);
            return true;
        }
        return false;
    }
}
