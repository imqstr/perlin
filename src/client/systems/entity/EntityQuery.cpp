#include <string_view>
#include <set>
#include <unordered_map>
#include "util/Env.hpp"
#include <iostream>
#include <cstdlib>
#include "client/systems/entity/EntityQuery.hpp"
#include "client/systems/actor/PropertyQuery.hpp"
#include "client/systems/actor/SpearTiming.hpp"
#include "client/systems/entity/HeldUse.hpp"

#include <algorithm>
#include <cmath>
#include "util/Log.hpp"
#include "util/Strings.hpp"
#include "util/Angles.hpp"

namespace perlin::entity {
    using namespace std::string_view_literals;
    using molang::Value;

    namespace {
        float ModifiedMoveSpeed(const QueryContext& c, const Entity& e) {
            return std::min(c.limbAmount, 1.0f) * (e.Has(flag::Baby) ? 1.5f : 1.0f);
        }

        int Axis(const molang::Args& a, size_t i = 0) {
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

        std::string SlotItem(const Entity& e, const molang::Value& slot, int index) {
            if (slot.isString) {
                const std::string& s = slot.s;
                if (s.contains("offhand") || s == "off_hand")
                    return e.offHand;
                if (s.contains("armor.head"))
                    return e.armor[0];
                if (s.contains("armor.chest"))
                    return e.armor[1];
                if (s.contains("armor.legs"))
                    return e.armor[2];
                if (s.contains("armor.feet"))
                    return e.armor[3];
                return e.mainHand;
            }
            (void)index;
            return e.mainHand;
        }
    }

    bool EvalEntityQueryFast(const QueryContext& c, molang::QueryCode code, const std::string& name,
                             const molang::Args& args, Value& out) {
        if (!c.e)
            return false;
        const Entity& e = *c.e;
        const auto num = [&](double v) {
            out = Value::Num(v);
            return true;
        };
        const auto yes = [&](bool b) {
            return num(b ? 1.0 : 0.0);
        };
        using Q = molang::QueryCode;
        switch (code) {
        case Q::AnimTime:
            return num(c.animTime);
        case Q::LifeTime:
            return num(c.life);
        case Q::ModifiedDistanceMoved:
            return num(c.limbSwing);
        case Q::WalkDistance:
            return num(c.walkDistance);
        case Q::ModifiedMoveSpeed:
            return num(ModifiedMoveSpeed(c, e));
        case Q::GroundSpeed:
            return num(c.groundSpeed);
        case Q::VerticalSpeed:
            return num(c.verticalSpeed);
        case Q::DeltaTime:
            return num(c.dt);
        case Q::FrameAlpha:
            return num(c.partial);
        case Q::YawSpeed:
            return num(c.yawSpeed);
        case Q::TimeOfDay:
            return num(c.timeOfDay);
        case Q::IsOnGround:
            return yes(e.onGround);
        case Q::IsAlive:
            return yes(e.health != 0);
        case Q::IsMoving:
            return yes(e.Has(flag::Moving) || c.groundSpeed > 0.1f);
        case Q::IsFirstPerson:
            return yes(false);
        case Q::HeadXRotation:
            return num(c.pitch);
        case Q::HeadYRotation:
            return num(math::WrapDegrees(c.headYaw - c.bodyYaw));
        case Q::BodyYRotation:
            return num(math::WrapDegrees(c.bodyYaw));
        default:
            return EvalEntityQuery(c, name, args, out);
        }
    }

    bool EvalEntityQuery(const QueryContext& c, const std::string& name, const molang::Args& args,
                         Value& out) {
        if (!c.e)
            return false;
        const Entity& e = *c.e;
        const auto num = [&](double v) {
            out = Value::Num(v);
            return true;
        };
        const auto yes = [&](bool b) {
            return num(b ? 1.0 : 0.0);
        };

        static const struct {
            const char* name;
            uint64_t bit;
        } kFlags[] = {
            {"is_baby", flag::Baby},
            {"is_sneaking", flag::Sneaking},
            {"is_sprinting", flag::Sprinting},
            {"is_swimming", flag::Swimming},
            {"is_gliding", flag::Gliding},
            {"is_riding", flag::Riding},
            {"is_on_fire", flag::Onfire},
            {"is_onfire", flag::Onfire},
            {"is_invisible", flag::Invisible},
            {"is_angry", flag::Angry},
            {"is_tamed", flag::Tamed},
            {"is_sitting", flag::Sitting},
            {"is_sited", flag::Sitting},
            {"is_sheared", flag::Sheared},
            {"is_charged", flag::Charged},
            {"is_powered", flag::Powered},
            {"is_ignited", flag::Ignited},
            {"is_saddled", flag::Saddled},
            {"is_tempted", flag::Tempted},
            {"is_in_love", flag::InLove},
            {"is_critical", flag::Critical},
            {"is_wall_climbing", flag::WallClimbing},
            {"is_resting", flag::Resting},
            {"is_interested", flag::Interested},
            {"is_orphaned", flag::Orphaned},
            {"is_leashed", flag::Leashed},
            {"is_elder", flag::Elder},
            {"is_chested", flag::Chested},
            {"is_stackable", flag::Stackable},
            {"is_idling", flag::Idling},
            {"is_silent", flag::Silent},
            {"is_fire_immune", flag::FireImmune},
            {"is_dancing", flag::Dancing},
            {"is_enchanted", flag::Enchanted},
            {"is_transforming", flag::Transforming},
            {"is_bribed", flag::Bribed},
            {"is_pregnant", flag::Pregnant},
            {"is_laying_egg", flag::LayingEgg},
            {"is_eating", flag::Eating},
            {"has_collision", flag::HasCollision},
            {"has_gravity", flag::Gravity},
            {"is_lingering", flag::Linger},
            {"is_rearing", flag::Rearing},
            {"is_shaking", flag::Shaking},
            {"is_casting", flag::Casting},
            {"is_charging", flag::Charging},
            {"can_damage_nearby_mobs", flag::SpinAttack},
            {"can_climb", flag::CanClimb},
            {"can_swim", flag::CanSwim},
            {"can_fly", flag::CanFly},
            {"can_walk", flag::CanWalk},
        };
        static const struct {
            const char* name;
            flag::Extended flag;
        } kExtendedFlags[] = {
            {"is_laying_down", flag::LayingDown},
            {"is_sneezing", flag::Sneezing},
            {"is_rolling", flag::Rolling},
            {"is_scared", flag::Scared},
            {"is_illager_captain", flag::IllagerCaptain},
            {"is_stunned", flag::Stunned},
            {"is_roaring", flag::Roaring},
            {"is_delayed_attacking", flag::DelayedAttacking},
            {"is_avoiding_mobs", flag::AvoidingMobs},
            {"is_avoiding_block", flag::AvoidingBlock},
            {"facing_target_to_range_attack", {flag::FacingTargetToRangeAttack}},
            {"is_facing_target_to_range_attack", {flag::FacingTargetToRangeAttack}},
            {"is_stalking", flag::Stalking},
            {"is_emoting", flag::Emoting},
            {"is_celebrating", flag::Celebrating},
            {"is_admiring", flag::Admiring},
            {"is_celebrating_special", flag::CelebratingSpecial},
            {"out_of_control", flag::OutOfControl},
            {"is_ram_attacking", flag::RamAttack},
            {"is_playing_dead", flag::PlayingDead},
            {"is_croaking", flag::Croaking},
            {"is_eating_mob", flag::EatingMob},
            {"is_jump_goal_jumping", flag::JumpGoalJump},
            {"is_emerging", flag::Emerging},
            {"is_sniffing", flag::Sniffing},
            {"is_digging", flag::Digging},
            {"is_sonic_boom", flag::SonicBoom},
            {"has_dash_cooldown", flag::DashCooldown},
            {"is_searching", flag::Searching},
            {"is_scenting", flag::Timer1},
            {"timer_flag_1", flag::Timer1},
            {"is_rising", flag::Timer2},
            {"is_feeling_happy", flag::Timer2},
            {"timer_flag_2", flag::Timer2},
            {"timer_flag_3", flag::Timer3},
        };
        struct FlagMask {
            uint64_t bits = 0;
            flag::Extended extended{0};
        };
        static const std::unordered_map<std::string, FlagMask> kFlagMap = [] {
            std::unordered_map<std::string, FlagMask> m;
            for (const auto& f : kFlags)
                m.emplace(f.name, FlagMask{f.bit});
            for (const auto& f : kExtendedFlags)
                m.emplace(f.name, FlagMask{0, f.flag});
            return m;
        }();
        if (const auto f = kFlagMap.find(name); f != kFlagMap.end())
            return yes(e.Has(f->second.bits) || e.Has(f->second.extended));
        // Jump to the first section of the chain below that can match `name`; one hash
        // lookup replaces up to ~150 string comparisons. Unknown names start at the top.
        // Every top-level `if` must test `name` for equality: a test on anything else
        // would be skipped for names listed in a later section.
        static const std::unordered_map<std::string_view, uint8_t> kSection = {
            {"base_swing_duration"sv, 0},
            {"is_alive"sv, 0},
            {"is_first_person"sv, 0},
            {"is_jumping"sv, 0},
            {"is_moving"sv, 0},
            {"is_on_ground"sv, 0},
            {"modified_swing_duration"sv, 0},
            {"is_in_contact_with_water"sv, 1},
            {"is_in_ui"sv, 1},
            {"is_in_water"sv, 1},
            {"is_in_water_or_rain"sv, 1},
            {"is_levitating"sv, 1},
            {"is_on_screen"sv, 1},
            {"is_persona_or_premium_skin"sv, 1},
            {"is_sleeping"sv, 1},
            {"is_spectator"sv, 1},
            {"block_neighbor_has_any_tag"sv, 2},
            {"blocking"sv, 2},
            {"has_biome_tag"sv, 2},
            {"has_block_property"sv, 2},
            {"has_cape"sv, 2},
            {"has_head_gear"sv, 2},
            {"has_owner"sv, 2},
            {"has_rider"sv, 2},
            {"has_target"sv, 2},
            {"is_attached_to_entity"sv, 2},
            {"is_blocking"sv, 2},
            {"is_breeding_stock"sv, 2},
            {"is_carrying_block"sv, 2},
            {"is_ghost"sv, 2},
            {"is_grazing"sv, 2},
            {"is_selected_item"sv, 2},
            {"is_shield_powered"sv, 2},
            {"is_standing"sv, 2},
            {"is_trading"sv, 2},
            {"item_is_charged"sv, 2},
            {"show_bottom"sv, 2},
            {"anim_time"sv, 3},
            {"delta_time"sv, 3},
            {"ground_speed"sv, 3},
            {"life_time"sv, 3},
            {"modified_distance_moved"sv, 3},
            {"modified_move_speed"sv, 3},
            {"vertical_speed"sv, 3},
            {"walk_distance"sv, 3},
            {"average_frame_time"sv, 4},
            {"day"sv, 4},
            {"frame_alpha"sv, 4},
            {"maximum_frame_time"sv, 4},
            {"minimum_frame_time"sv, 4},
            {"moon_brightness"sv, 4},
            {"moon_phase"sv, 4},
            {"time_of_day"sv, 4},
            {"time_stamp"sv, 4},
            {"yaw_speed"sv, 4},
            {"camera_distance_range_lerp"sv, 5},
            {"camera_rotation"sv, 5},
            {"distance_from_camera"sv, 5},
            {"movement_direction"sv, 5},
            {"position"sv, 5},
            {"position_delta"sv, 5},
            {"rotation_to_camera"sv, 5},
            {"shake_time"sv, 5},
            {"body_x_rotation"sv, 6},
            {"body_y_rotation"sv, 6},
            {"eye_target_x_rotation"sv, 6},
            {"eye_target_y_rotation"sv, 6},
            {"head_roll_angle"sv, 6},
            {"head_x_rotation"sv, 6},
            {"head_y_rotation"sv, 6},
            {"hurt_direction"sv, 6},
            {"hurt_time"sv, 6},
            {"invulnerable_ticks"sv, 6},
            {"lod_index"sv, 6},
            {"roll_counter"sv, 6},
            {"shake_angle"sv, 6},
            {"shield_blocking_bob"sv, 6},
            {"sit_amount"sv, 6},
            {"sneeze_counter"sv, 6},
            {"spellcolor"sv, 6},
            {"surface_particle_color"sv, 6},
            {"swim_amount"sv, 6},
            {"tail_angle"sv, 6},
            {"target_x_rotation"sv, 6},
            {"target_y_rotation"sv, 6},
            {"texture_frame_index"sv, 6},
            {"unhappy_counter"sv, 6},
            {"wing_flap_position"sv, 6},
            {"wing_flap_speed"sv, 6},
            {"health"sv, 7},
            {"lie_amount"sv, 7},
            {"mark_variant"sv, 7},
            {"max_health"sv, 7},
            {"sleep_rotation"sv, 7},
            {"standing_scale"sv, 7},
            {"swell_amount"sv, 7},
            {"variant"sv, 7},
            {"armor_color_slot"sv, 8},
            {"armor_material_slot"sv, 8},
            {"armor_texture_slot"sv, 8},
            {"block_face"sv, 8},
            {"cape_flap_amount"sv, 8},
            {"cardinal_block_face_placed_on"sv, 8},
            {"current_squad_target"sv, 8},
            {"equipment_count"sv, 8},
            {"get_actor_info_id"sv, 8},
            {"has_armor_slot"sv, 8},
            {"heightmap"sv, 8},
            {"max_trade_tier"sv, 8},
            {"player_level"sv, 8},
            {"previous_squad_block"sv, 8},
            {"remaining_durability"sv, 8},
            {"scoreboard"sv, 8},
            {"skin_id"sv, 8},
            {"structural_integrity"sv, 8},
            {"total_emitter_count"sv, 8},
            {"cardinal_facing"sv, 9},
            {"cardinal_facing_2d"sv, 9},
            {"cardinal_player_facing"sv, 9},
            {"current_squish_value"sv, 9},
            {"death_ticks"sv, 9},
            {"fuse_time"sv, 9},
            {"model_scale"sv, 9},
            {"previous_squish_value"sv, 9},
            {"swelling_dir"sv, 9},
            {"ticks_since_last_kinetic_weapon_hit"sv, 9},
            {"bone_aabb"sv, 10},
            {"bone_origin"sv, 10},
            {"bone_rotation"sv, 10},
            {"get_equipped_item_name"sv, 10},
            {"has_any_leashed_entity_of_type"sv, 10},
            {"has_player_rider"sv, 10},
            {"heartbeat_phase"sv, 10},
            {"is_crawling"sv, 10},
            {"is_in_lava"sv, 10},
            {"is_item_equipped"sv, 10},
            {"is_riding_any_entity_of_type"sv, 10},
            {"is_shaking_wetness"sv, 10},
            {"is_using_item"sv, 10},
            {"item_in_use_duration"sv, 10},
            {"item_max_use_duration"sv, 10},
            {"item_remaining_use_duration"sv, 10},
            {"key_frame_lerp_time"sv, 10},
            {"kinetic_weapon_damage_duration"sv, 10},
            {"kinetic_weapon_delay"sv, 10},
            {"kinetic_weapon_dismount_duration"sv, 10},
            {"kinetic_weapon_knockback_duration"sv, 10},
            {"life_span"sv, 10},
            {"main_hand_item_max_duration"sv, 10},
            {"main_hand_item_use_duration"sv, 10},
            {"overlay_alpha"sv, 10},
            {"owner_identifier"sv, 10},
            {"surface_particle_texture_coordinate"sv, 10},
            {"surface_particle_texture_size"sv, 10},
            {"time_since_last_vibration_detection"sv, 10},
            {"trade_tier"sv, 10},
            {"equipped_item_all_tags"sv, 11},
            {"equipped_item_any_tag"sv, 11},
            {"equipped_item_is_attachable"sv, 11},
            {"get_name"sv, 11},
            {"has_any_family"sv, 11},
            {"has_property"sv, 11},
            {"is_item_name_any"sv, 11},
            {"is_name_any"sv, 11},
            {"is_owner_identifier_any"sv, 11},
            {"property"sv, 11},
            {"all"sv, 12},
            {"all_animations_finished"sv, 12},
            {"any"sv, 12},
            {"any_animation_finished"sv, 12},
            {"approx_eq"sv, 12},
            {"count"sv, 12},
            {"debug_output"sv, 12},
            {"in_range"sv, 12},
            {"log"sv, 12},
            {"bone_orientation_matrix"sv, 13},
            {"bone_orientation_trs"sv, 13},
            {"combine_player_texture"sv, 13},
            {"get_animation_frame"sv, 13},
            {"get_default_bone_pivot"sv, 13},
            {"get_locator_offset"sv, 13},
            {"get_root_locator_offset"sv, 13},
        };
        const auto found = kSection.find(name);
        switch (found == kSection.end() ? 0 : found->second) {

        case 0:
            if (name == "is_alive"sv)
                return yes(e.health != 0);
            if (name == "is_on_ground"sv)
                return yes(e.onGround);
            if (name == "is_jumping"sv)
                return yes(!e.onGround && c.verticalSpeed > 0.5f);
            if (name == "is_moving"sv)
                return yes(e.Has(flag::Moving) || c.groundSpeed > 0.1f);
            if (name == "is_first_person"sv)
                return yes(
                    false); // Deprecated. Packs use variable.is_first_person or context.is_first_person.
            if (name == "base_swing_duration"sv)
                return num(0.3);
            if (name == "modified_swing_duration"sv)
                return num(c.swingDuration);
            [[fallthrough]];
        case 1:
            if (name == "is_on_screen"sv)
                return yes(c.onScreen);
            if (name == "is_in_water"sv || name == "is_in_contact_with_water"sv)
                return yes(c.inWater);
            if (name == "is_in_water_or_rain"sv)
                return yes(c.inWater || c.inRain);
            if (name == "is_in_ui"sv)
                return yes(false);
            if (name == "is_spectator"sv)
                return yes(e.spectator);
            if (name == "is_sleeping"sv)
                return yes(e.sleeping);
            if (name == "is_levitating"sv)
                return yes(!e.onGround && !e.Has(flag::Gravity) && e.flags != 0);
            if (name == "is_persona_or_premium_skin"sv)
                return yes(false);
            [[fallthrough]];
        case 2:
            if (name == "has_head_gear"sv)
                return yes(!e.armor[0].empty());
            if (name == "has_cape"sv)
                return yes(e.skin && e.skin->capeWidth > 0);
            if (name == "has_target"sv)
                return yes(e.targetUid != 0 && e.targetUid != -1);
            if (name == "has_rider"sv || name == "has_owner"sv || name == "is_attached_to_entity"sv)
                return yes(e.Has(flag::Tamed) && name == "has_owner"sv);
            if (name == "is_blocking"sv || name == "blocking"sv)
                return yes(c.blocking);
            if (name == "is_shield_powered"sv)
                return yes(!e.aerialAttack);
            if (name == "is_carrying_block"sv)
                return yes(!EmptyHand(e.mainHand));
            if (name == "is_ghost"sv || name == "is_grazing"sv || name == "is_breeding_stock"sv ||
                name == "is_standing"sv || name == "is_selected_item"sv || name == "has_biome_tag"sv ||
                name == "has_block_property"sv || name == "block_neighbor_has_any_tag"sv ||
                name == "item_is_charged"sv || name == "show_bottom"sv || name == "is_trading"sv)
                return yes(false);

            [[fallthrough]];
        case 3:
            if (name == "modified_move_speed"sv)
                return num(ModifiedMoveSpeed(c, e));
            if (name == "modified_distance_moved"sv)
                return num(c.limbSwing);
            if (name == "walk_distance"sv)
                return num(c.walkDistance);
            if (name == "ground_speed"sv)
                return num(c.groundSpeed);
            if (name == "vertical_speed"sv)
                return num(c.verticalSpeed);
            if (name == "delta_time"sv)
                return num(c.dt);
            if (name == "life_time"sv)
                return num(c.life);
            if (name == "anim_time"sv)
                return num(c.animTime);
            [[fallthrough]];
        case 4:
            if (name == "frame_alpha"sv)
                return num(c.partial);
            if (name == "time_stamp"sv)
                return num(std::floor(c.now * 20.0));
            if (name == "yaw_speed"sv)
                return num(c.yawSpeed);
            if (name == "average_frame_time"sv || name == "maximum_frame_time"sv ||
                name == "minimum_frame_time"sv)
                return num(c.dt);
            if (name == "time_of_day"sv)
                return num(c.timeOfDay);
            if (name == "day"sv)
                return num(c.day);
            if (name == "moon_phase"sv)
                return num(std::fmod(c.day, 8.0));
            if (name == "moon_brightness"sv) {
                static const double kBright[8] = {1.0, 0.75, 0.5, 0.25, 0.0, 0.25, 0.5, 0.75};
                return num(kBright[static_cast<int>(std::fmod(c.day, 8.0)) & 7]);
            }
            [[fallthrough]];
        case 5:
            if (name == "position"sv)
                return num(Axis(args) == 0 ? c.pos.x : Axis(args) == 1 ? c.pos.y : c.pos.z);
            if (name == "position_delta"sv)
                return num(Axis(args) == 0 ? c.dx : Axis(args) == 1 ? c.dy : c.dz);
            if (name == "movement_direction"sv) {
                const double l = std::sqrt(c.dx * c.dx + c.dy * c.dy + c.dz * c.dz);
                if (l < 1e-6)
                    return num(0);
                return num((Axis(args) == 0 ? c.dx : Axis(args) == 1 ? c.dy : c.dz) / l);
            }
            if (name == "distance_from_camera"sv)
                return num(glm::length(c.pos - c.camera));
            if (name == "camera_rotation"sv)
                return num(Axis(args) == 0 ? c.cameraPitch : c.cameraYaw);
            if (name == "rotation_to_camera"sv) {
                const glm::dvec3 d = c.camera - (c.pos + glm::dvec3(0.0, 1.0, 0.0));
                const double horiz = std::sqrt(d.x * d.x + d.z * d.z);
                if (Axis(args) == 0)
                    return num(-std::atan2(d.y, horiz) * 180.0 / 3.14159265358979);
                return num(std::atan2(-d.x, d.z) * 180.0 / 3.14159265358979);
            }
            if (name == "camera_distance_range_lerp"sv) {
                const double d = glm::length(c.pos - c.camera);
                const double lo = !args.empty() ? args[0].n : 0, hi = args.size() > 1 ? args[1].n : 1;
                return num(hi == lo ? 0.0 : std::clamp((d - lo) / (hi - lo), 0.0, 1.0));
            }
            if (name == "shake_time"sv)
                return num(c.classic || e.javaEdition ? 0 : e.arrowShakeTicks);
            [[fallthrough]];
        case 6:
            if (!e.javaEdition) {
                if (name == "target_x_rotation"sv && e.type == "minecraft:arrow")
                    return num(-c.pitch);
                if (name == "target_y_rotation"sv)
                    return num(std::clamp(math::WrapDegrees(c.headYaw - c.bodyYaw), -85.0f, 85.0f));
            }
            if (name == "target_x_rotation"sv || name == "head_x_rotation"sv || name == "body_x_rotation"sv)
                return num(c.pitch);
            if (name == "eye_target_x_rotation"sv)
                return num(WatchingEye(c).x);
            if (name == "eye_target_y_rotation"sv)
                return num(WatchingEye(c).y);
            if (name == "head_y_rotation"sv || name == "target_y_rotation"sv)
                return num(math::WrapDegrees(c.headYaw - c.bodyYaw));
            if (name == "body_y_rotation"sv)
                return num(math::WrapDegrees(c.bodyYaw));
            if (name == "head_roll_angle"sv || name == "shake_angle"sv || name == "tail_angle"sv ||
                name == "wing_flap_position"sv || name == "wing_flap_speed"sv || name == "roll_counter"sv ||
                name == "sneeze_counter"sv || name == "unhappy_counter"sv ||
                name == "shield_blocking_bob"sv || name == "surface_particle_color"sv ||
                name == "spellcolor"sv || name == "lod_index"sv || name == "hurt_direction"sv ||
                name == "texture_frame_index"sv)
                return num(name == "hurt_direction"sv ? 0 : 0);
            if (name == "invulnerable_ticks"sv)
                return num(e.invulnerableTicks);
            if (name == "hurt_time"sv)
                return num(c.hurtTime);
            if (name == "sit_amount"sv)
                return num(c.sitAmount);
            if (name == "swim_amount"sv)
                return num(c.swimAmount);
            [[fallthrough]];
        case 7:
            if (name == "lie_amount"sv)
                return num(c.lieAmount);
            if (name == "swell_amount"sv)
                return num(c.swellAmount * 30.0 / 28.0);
            if (name == "standing_scale"sv)
                return num(90.0 / 63.0 - (90.0 / 63.0 - 1.0) * c.standAmount);
            if (name == "sleep_rotation"sv)
                return num(0);
            if (name == "health"sv)
                return num(e.health < 0 ? 20.0 : e.health);
            if (name == "max_health"sv)
                return num(e.health < 0 ? 20.0 : std::max<double>(e.health, 20.0));
            if (name == "variant"sv)
                return num(e.variant);
            if (name == "mark_variant"sv)
                return num(e.markVariant);
            [[fallthrough]];
        case 8:
            if (name == "skin_id"sv)
                return num(0);
            if (name == "cape_flap_amount"sv)
                return num(c.capeFlap);
            if (name == "armor_texture_slot"sv)
                return num(0);
            if (name == "armor_color_slot"sv)
                return num(1);
            if (name == "armor_material_slot"sv)
                return num(0);
            if (name == "has_armor_slot"sv)
                return yes(Axis(args) >= 0 && Axis(args) < 4 && !e.armor[Axis(args)].empty());
            if (name == "equipment_count"sv) {
                int n = 0;
                for (const std::string& a : e.armor)
                    n += a.empty() ? 0 : 1;
                return num(n);
            }
            if (name == "player_level"sv || name == "max_trade_tier"sv || name == "scoreboard"sv ||
                name == "structural_integrity"sv || name == "remaining_durability"sv ||
                name == "heightmap"sv || name == "total_emitter_count"sv ||
                name == "cardinal_block_face_placed_on"sv || name == "block_face"sv ||
                name == "current_squad_target"sv || name == "previous_squad_block"sv ||
                name == "get_actor_info_id"sv)
                return num(0);
            [[fallthrough]];
        case 9:
            if (name == "cardinal_facing_2d"sv || name == "cardinal_facing"sv ||
                name == "cardinal_player_facing"sv) {
                const float y = math::WrapDegrees(c.bodyYaw);
                if (y >= -45 && y < 45)
                    return num(3);
                if (y >= 45 && y < 135)
                    return num(4);
                if (y >= -135 && y < -45)
                    return num(5);
                return num(2);
            }

            if (name == "model_scale"sv)
                return num(e.scale > 0.0f ? e.scale : 1.0f);
            if (name == "death_ticks"sv)
                return num(e.dying ? c.deathTicks : 0.0f);
            if (name == "current_squish_value"sv)
                return num(e.squish);
            if (name == "previous_squish_value"sv)
                return num(e.prevSquish);
            if (name == "swelling_dir"sv)
                return num(e.Has(flag::Ignited) ? 1.0 : -1.0);
            if (name == "fuse_time"sv)
                return num(e.fuseTicks);
            if (name == "ticks_since_last_kinetic_weapon_hit"sv)
                return num(-1);
            [[fallthrough]];
        case 10:
            if (name == "owner_identifier"sv) {
                out = Value::Str("");
                return true;
            }
            if (name == "life_span"sv)
                return num(std::max(e.limitedLife.value_or(22), 0));
            if (name == "is_crawling"sv)
                return yes(e.crawling);
            if (name == "is_in_lava"sv || name == "is_shaking_wetness"sv || name == "has_player_rider"sv ||
                name == "has_any_leashed_entity_of_type"sv)
                return yes(false);
            if (name == "is_riding_any_entity_of_type"sv)
                return yes(!e.vehicleType.empty() && std::ranges::any_of(args, [&](const Value& type) {
                    return type.isString &&
                           str::StripNamespace(str::Lower(type.s)) == str::StripNamespace(e.vehicleType);
                }));
            if (name.starts_with("kinetic_weapon_"sv)) {
                const auto* spear = perlin::bedrock::FindSpear(e.mainHand);
                return num(!spear                                          ? 0
                           : name == "kinetic_weapon_delay"sv              ? spear->raiseTicks
                           : name == "kinetic_weapon_dismount_duration"sv  ? spear->dismountTicks
                           : name == "kinetic_weapon_knockback_duration"sv ? spear->knockbackTicks
                                                                           : spear->damageTicks);
            }
            if (name == "heartbeat_phase"sv)
                return num(e.beatLength > 0
                               ? std::min((e.beatTicks + c.partial) / static_cast<float>(e.beatLength), 1.0f)
                               : 0.0f);
            if (name == "overlay_alpha"sv)
                return num(e.spawnOverlay);
            if (name == "time_since_last_vibration_detection"sv)
                return num(e.vibrationTicks < 0 ? -1.0f : (e.vibrationTicks + c.partial) * 0.05f);
            if (name == "key_frame_lerp_time"sv || name == "trade_tier"sv ||
                name == "surface_particle_texture_coordinate"sv ||
                name == "surface_particle_texture_size"sv || name == "bone_origin"sv ||
                name == "bone_rotation"sv || name == "bone_aabb"sv)
                return num(0);

            if (name == "is_item_equipped"sv) {
                const bool off =
                    !args.empty() && (args[0].isString ? args[0].s == "off_hand" : args[0].n == 1.0);
                return yes(!EmptyHand(off ? e.offHand : e.mainHand));
            }
            if (molang::ItemUseQuery(name, args, out, c.using_, c.useOffhand, c.usedTicks, c.maxUseTicks))
                return true;
            if (name == "get_equipped_item_name"sv) {
                bool off = false;
                if (!args.empty())
                    off = args[0].isString ? args[0].s.contains("off") : args[0].n == 1.0;
                out = Value::Str(std::string(str::StripNamespace(str::Lower(off ? e.offHand : e.mainHand))));
                return true;
            }
            [[fallthrough]];
        case 11:
            if (name == "is_item_name_any"sv) {
                if (args.size() < 2 || !args.front().isString)
                    return yes(false);
                const std::string item = str::Lower(SlotItem(e, args[0], Axis(args, 1)));
                for (size_t i = args[1].isString ? 1 : 2; i < args.size(); i++)
                    if (args[i].isString &&
                        str::StripNamespace(str::Lower(args[i].s)) == str::StripNamespace(item))
                        return yes(true);
                return yes(false);
            }
            if (name == "equipped_item_any_tag"sv && args.size() >= 2 && args[0].isString) {
                const std::string item = SlotItem(e, args[0], 0);
                return yes(perlin::bedrock::FindSpear(item) &&
                           std::any_of(args.begin() + 1, args.end(), [](const Value& tag) {
                               return tag.isString && str::StripNamespace(tag.s) == "is_spear";
                           }));
            }
            if (name == "equipped_item_any_tag"sv || name == "equipped_item_all_tags"sv ||
                name == "equipped_item_is_attachable"sv)
                return yes(false);

            if (name == "get_name"sv) {
                out = Value::Str(e.name);
                return true;
            }
            if (name == "is_name_any"sv) {
                for (const auto& a : args)
                    if (a.isString && a.s == e.name)
                        return yes(true);
                return yes(false);
            }
            if (name == "has_any_family"sv) {
                const std::string t = std::string(str::StripNamespace(str::Lower(e.type)));
                for (const auto& a : args)
                    if (a.isString &&
                        (std::string(str::StripNamespace(str::Lower(a.s))) == t ||
                         (e.isPlayer && std::string(str::StripNamespace(str::Lower(a.s))) == "player")))
                        return yes(true);
                return yes(false);
            }
            if (name == "is_owner_identifier_any"sv)
                return yes(false);

            if (name == "property"sv || name == "has_property"sv) {
                out = QueryProperty(e, name, args);
                return true;
            }

            [[fallthrough]];
        case 12:
            if (name == "in_range"sv)
                return yes(args.size() >= 3 && args[0].n >= args[1].n && args[0].n <= args[2].n);
            if (name == "approx_eq"sv) {
                for (size_t i = 1; i < args.size(); i++)
                    if (std::fabs(args[i].n - args[0].n) > 1e-5)
                        return yes(false);
                return yes(true);
            }
            if (name == "all"sv) {
                for (size_t i = 1; i < args.size(); i++)
                    if (args[i].isString ? args[i].s != args[0].s : args[i].n != args[0].n)
                        return yes(false);
                return yes(true);
            }
            if (name == "any"sv) {
                for (size_t i = 1; i < args.size(); i++)
                    if (args[i].isString ? args[i].s == args[0].s : args[i].n == args[0].n)
                        return yes(true);
                return yes(false);
            }
            if (name == "count"sv)
                return num(static_cast<double>(args.size()));
            if (name == "all_animations_finished"sv)
                return yes(c.allFinished);
            if (name == "any_animation_finished"sv)
                return yes(c.anyFinished);
            if (name == "log"sv || name == "debug_output"sv)
                return num(0);
            [[fallthrough]];
        case 13:
            if (name == "get_default_bone_pivot"sv) {
                double value = 0;
                if (c.bonePivot && args.size() >= 2 && args[0].isString &&
                    c.bonePivot(args[0].s, static_cast<int>(args[1].n), value))
                    return num(value);
                return num(0);
            }
            if (name == "get_root_locator_offset"sv || name == "get_locator_offset"sv ||
                name == "bone_orientation_matrix"sv || name == "bone_orientation_trs"sv ||
                name == "get_animation_frame"sv || name == "combine_player_texture"sv)
                return num(0);
            break;
        default:
            break;
        }
        if (PERLIN_ENV("PERLIN_MOLANG_LOG")) {
            static std::set<std::string> logged;
            if (logged.insert(name).second)
                Log("molang", "unhandled query.{} ({})", name, e.type);
        }
        return false;
    }
}
