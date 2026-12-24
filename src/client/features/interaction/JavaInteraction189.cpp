#include "client/features/interaction/JavaCombat.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/features/interaction/JavaInteraction.hpp"
#include "client/features/interaction/PlayerInteraction.hpp"
#include "client/systems/player/BlockDestroy.hpp"
#include "world/movement/java/1.8.9/Interaction.hpp"

namespace perlin::interaction {
    namespace {
        using namespace physics::interact;

        class Java189Interaction final : public JavaInteraction {
        public:
            Java189Interaction(Player& hands, const Services& services)
                : JavaInteraction(java::Version::Release189, java189Rules, hands, services) {}

            void tick(java::GameSession& live) override {
                services.player.ReadEquipment(live);
                aim(live);
                runTick(live);
                endReplacedUse(live);
            }

            void settleItemUse(java::GameSession& live) override {
                // The item was already consumed when the packet arrived.
                if (live.Player().TakeServerStoppedUsingItem()) {
                    hands.StopItemUse();
                }
                hands.SlowForItemUse(&live);
            }

        private:
            // The tick aims before anything moves: with the yaw last sent to the server, the current pitch
            // and the entities where the previous tick left them.
            void aim(java::GameSession& live) {
                live.Entities().Snapshot(entities);
                if (services.input.TouchInteract()) {
                    return;
                }
                auto& player = services.player;
                const float yaw = -player.JavaHeadYaw() * 0.017453292f - 3.1415927f;
                const float pitch = -player.JavaPitch() * 0.017453292f;
                const float level = -physics::java189::JavaCos(pitch);
                const glm::dvec3 look(physics::java189::JavaSin(yaw) * level,
                                      physics::java189::JavaSin(pitch),
                                      physics::java189::JavaCos(yaw) * level);
                hands.AimFrom(live, {player.JavaTickEye(player.EyeHeight(live)), look}, entities);
            }

            const std::vector<entity::Entity>* nearbyEntities() const override {
                return &entities;
            }

            // Ends when the held stack is another object, even if the server resent an identical stack.
            void endReplacedUse(java::GameSession& live) {
                if (!hands.ItemInUse()) {
                    return;
                }
                const java::Slot held = live.javaInventory.HeldStack();
                if (java::Empty(held) || held.object != stackInUse) {
                    hands.StopItemUse();
                    live.javaInventory.SetItemInUse(0);
                }
                hands.SlowForItemUse(&live);
            }

            void beginUse(java::GameSession& live, bool offhand, int duration) override {
                JavaInteraction::beginUse(live, offhand, duration);
                stackInUse = live.javaInventory.HeldStack().object;
            }

            void releaseUse(java::GameSession& live) override {
                const bool bow = live.javaInventory.HeldStack().id == physics::item::Bow;
                const int drawn = hands.HeldItemUseTicks();
                JavaInteraction::releaseUse(live);
                if (bow) {
                    live.javaInventory.ReleaseBow(drawn);
                }
            }

            void selectSlot(java::GameSession& live, int slot) override {
                services.player.Equipped().selected = slot;
                live.Inventory().SelectHotbarSlot(slot);
            }

            // The player's own inventory keeps reading the buttons, as if they were all released.
            void loseFocus(java::GameSession& live) override {
                if (services.replayPlaying() || !live.javaInventory.OwnInventoryOpen()) {
                    return;
                }
                if (hands.ItemInUse()) {
                    JavaInteraction::releaseUse(live);
                }
                holdAttack(live, false);
            }

            void wearHeldTool(java::GameSession& live, int sword, int digging) {
                const auto tool = rules.item(live.javaInventory.HeldStack().id).tool;
                if (tool != ToolClass::None) {
                    live.javaInventory.DamageHeld(tool == ToolClass::Sword ? sword : digging);
                }
            }

            void wearTool(java::GameSession& live, const std::string& brokenBlock) override {
                if (destroy::Lookup(brokenBlock).hardness != 0) {
                    wearHeldTool(live, 2, 1);
                }
            }

            // Only players and a few objects accept an attack before the server answers. Sprinting always
            // adds knockback and does not prevent critical hits.
            void attack(java::GameSession& live, const entity::Entity& target, bool) override {
                if (!physics::java189::AttackKnocksBack(target.type, target.isPlayer)) {
                    return;
                }
                auto& player = services.player;
                int knockback = player.Sprinting() ? 1 : 0, sharpness = 0;
                for (const auto& [id, level] : player.Equipped().held().enchants) {
                    if (id == combat::Knockback) {
                        knockback += level;
                    }
                    if (id == combat::Sharpness) {
                        sharpness = level;
                    }
                }
                if (knockback > 0) {
                    player.JavaAttackKnockback(live);
                }
                const auto& state = player.State();
                const bool critical = target.isPlayer && state.fallDistance > 0 && !state.onGround &&
                                      !state.onClimbable && !state.inWater && !combat::blinded(live) &&
                                      live.Movement().RidingUid() == 0;
                const auto showHit = [&](bool magic) {
                    services.particles.AddJavaCrit(target.runtimeId, target.pos, target.boxWidth,
                                                   target.boxHeight, magic);
                };
                if (critical) {
                    showHit(false);
                }
                if (sharpness > 0) {
                    showHit(true);
                }
                if (target.isPlayer) {
                    wearHeldTool(live, 1, 2);
                }
            }

            std::vector<entity::Entity> entities;
            uint64_t stackInUse = 0;
        };
    }

    std::unique_ptr<JavaInteraction> makeJava189(Player& hands, const JavaInteraction::Services& services) {
        return std::make_unique<Java189Interaction>(hands, services);
    }
}
