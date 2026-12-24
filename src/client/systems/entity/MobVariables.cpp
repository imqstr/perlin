#include "client/systems/entity/MobVariables.hpp"
#include "client/systems/entity/AnimalVariables.hpp"

#include "client/systems/entity/HeldUse.hpp"
#include "util/Angles.hpp"

#include <array>
#include <numbers>

namespace perlin::entity {
    namespace {
        void setHumanoid(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kHasTarget = molang::Intern("has_target"),
                                        kHoldingRight = molang::Intern("is_holding_right"),
                                        kHoldingLeft = molang::Intern("is_holding_left"),
                                        kSpear = molang::Intern("is_brandishing_spear"),
                                        kBow = molang::Intern("is_bow_and_arrow"),
                                        kSneaking = molang::Intern("is_sneaking"),
                                        kBlocking = molang::Intern("is_blocking"),
                                        kNearbyMobs = molang::Intern("damage_nearby_mobs"),
                                        kSwim = molang::Intern("swim_amount"),
                                        kLeftSwim = molang::Intern("left_arm_swim_amount"),
                                        kRightSwim = molang::Intern("right_arm_swim_amount"),
                                        kCharge = molang::Intern("charge_amount"),
                                        kStartup = molang::Intern("use_item_startup_progress"),
                                        kInterval = molang::Intern("use_item_interval_progress"),
                                        kSpyglass = molang::Intern("is_holding_spyglass");
            const Entity& e = *c.e;
            const bool target = e.targetUid != 0 && e.targetUid != -1;
            const HeldUse held = HeldUseOf(e.mainHand);
            // Only players use items over time.
            for (const auto unused : {kCharge, kStartup, kInterval, kSpyglass})
                vars.SetNumber(unused, 0.0);
            vars.SetNumber(kHasTarget, target);
            vars.SetNumber(kHoldingRight, !EmptyHand(e.mainHand));
            vars.SetNumber(kHoldingLeft, !EmptyHand(e.offHand));
            vars.SetNumber(kSpear, target && held == HeldUse::Trident);
            vars.SetNumber(kBow, target && held == HeldUse::Bow);
            vars.SetNumber(kSneaking, e.Has(flag::Sneaking));
            vars.SetNumber(kBlocking, e.Has(flag::Blocking));
            vars.SetNumber(kNearbyMobs,
                           e.Has(flag::SpinAttack) && !e.Has(flag::Gliding) && c.swimAmount <= 0.0f);
            vars.SetNumber(kSwim, c.swimAmount);
            vars.SetNumber(kLeftSwim, c.swimAmount);
            vars.SetNumber(kRightSwim, c.attackTime > 0.0f ? 0.0f : c.swimAmount);
        }

        void setAttack(const Entity& e, molang::VariableTable& vars) {
            static const molang::Symbol kState = molang::Intern("attack_state"),
                                        kCharge = molang::Intern("crossbow_charge"),
                                        kCharging = molang::Intern("ischarging"),
                                        kHoldingItem = molang::Intern("isholdingitem"),
                                        kAttackTick = molang::Intern("attack_animation_tick"),
                                        kFlowerTick = molang::Intern("offer_flower_tick");
            // 0 idle, 1 holds a loaded crossbow, 2 draws it.
            vars.SetNumber(kState, e.Has(flag::Charged) ? 1 : e.chargeAmount > 0 ? 2 : 0);
            vars.SetNumber(kCharge, std::abs(e.chargeAmount / 127.0f));
            vars.SetNumber(kCharging, e.chargeAmount != 0);
            vars.SetNumber(kHoldingItem, !EmptyHand(e.mainHand));
            vars.SetNumber(kAttackTick, e.attackTicks);
            vars.SetNumber(kFlowerTick, e.offerFlowerTicks);
        }

        void setShulker(const QueryContext& c, molang::VariableTable& vars) {
            static const molang::Symbol kShulker = molang::Intern("shulker"),
                                        kPeek = molang::Intern("peekamount"),
                                        kFacing = molang::Intern("facingdirection");
            const float peek = std::lerp(c.e->prevPeek, c.e->peek, c.partial);
            auto& shulker = vars.Ref(kShulker);
            shulker.MemberRef(kPeek).n = 0.5f - 0.5f * std::cos(peek * std::numbers::pi_v<float>);
            shulker.MemberRef(kFacing).n = c.e->attachFace;
        }

        void setFlightFrames(const FlightFrames& frames, float partial, molang::VariableTable& vars) {
            static const auto kFrames = [] {
                std::array<molang::Symbol, std::tuple_size_v<FlightFrames> - 1> names;
                for (size_t i = 0; i < names.size(); ++i)
                    names[i] = molang::Intern("historical_frame_" + std::to_string(i));
                return names;
            }();
            static const molang::Symbol kYaw = molang::Intern("rot_y"), kY = molang::Intern("pos_y");
            for (size_t i = 0; i < kFrames.size(); ++i) {
                const FlightFrame &before = frames[i + 1], &now = frames[i];
                auto& frame = vars.Ref(kFrames[i]);
                frame.MemberRef(kYaw).n = before.yaw + math::WrapDegrees(now.yaw - before.yaw) * partial;
                frame.MemberRef(kY).n = std::lerp(before.y, now.y, partial);
            }
        }
    }

    void SetMobVariables(const QueryContext& c, molang::VariableTable& vars) {
        setHumanoid(c, vars);
        setAttack(*c.e, vars);
        setShulker(c, vars);
        SetAnimalVariables(c, vars);
        if (c.e->flightFrames)
            setFlightFrames(*c.e->flightFrames, c.partial, vars);
    }
}
