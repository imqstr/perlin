#include "client/features/interaction/JavaCombat.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/features/interaction/JavaInteraction.hpp"
#include "client/features/interaction/PlayerInteraction.hpp"
#include "network/java/1.20.1/Java1201Play.hpp"
#include "util/java/1.20.1/Java1201Traits.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace perlin::interaction {
    namespace {
        using namespace physics::interact;
        using java::v763::UseResult;

        constexpr std::string_view brush = "minecraft:brush";
        constexpr std::string_view trident = "minecraft:trident";
        constexpr std::string_view bow = "minecraft:bow", crossbow = "minecraft:crossbow";
        constexpr std::string_view rocket = "minecraft:firework_rocket";
        constexpr std::string_view horn = "minecraft:goat_horn";
        constexpr std::string_view writableBook = "minecraft:writable_book";

        std::string slabName(const java::Slot& held) {
            std::string name = java::Empty(held) ? std::string() : java::v763::SlotName(held);
            return name.ends_with("_slab") ? name : std::string();
        }

        std::optional<uint16_t> wireState(java::GameSession& live, const glm::ivec3& at) {
            const auto states = live.NetLevel().JavaStatesSnapshot(at.x >> 4, at.z >> 4);
            const uint16_t state = states ? states->WireState(at.x, at.y, at.z) : UINT16_MAX;
            return state != UINT16_MAX ? std::optional(state) : std::nullopt;
        }

        bool isAmmunition(const java::Slot& stack) {
            static constexpr std::string_view arrows[] = {"minecraft:arrow", "minecraft:spectral_arrow",
                                                          "minecraft:tipped_arrow"};
            return !java::Empty(stack) &&
                   std::ranges::find(arrows, java::v763::SlotName(stack)) != std::end(arrows);
        }

        class Java1201Interaction final : public JavaInteraction {
        public:
            Java1201Interaction(Player& hands, const Services& services)
                : JavaInteraction(java::Version::Release1201, java1201Rules, hands, services) {}

            float miningStep(java::GameSession& live, const glm::ivec3& at) const override {
                const auto state = wireState(live, at);
                if (!state) {
                    return JavaInteraction::miningStep(live, at);
                }
                auto conditions = miningConditions(live);
                conditions.headInWater = headInWater(live);
                return live.javaWorld.MiningProgress(*state, conditions);
            }

        private:
            bool headInWater(java::GameSession& live) const {
                constexpr int water = 1;
                constexpr double belowEye = 0.1111111119389534;
                const auto& player = services.player.State();
                const double eye = player.y + services.player.EyeHeight(live) - belowEye;
                const glm::ivec3 cell(static_cast<int>(std::floor(player.x)),
                                      static_cast<int>(std::floor(eye)),
                                      static_cast<int>(std::floor(player.z)));
                const auto column = live.NetLevel().JavaStatesSnapshot(cell.x >> 4, cell.z >> 4);
                if (!column) {
                    return false;
                }
                const auto* block = java::v763::Properties(column->WireState(cell.x, cell.y, cell.z));
                const auto* above = java::v763::Properties(column->WireState(cell.x, cell.y + 1, cell.z));
                return block && block->fluid == water &&
                       ((above && above->fluid == water) || eye < cell.y + block->fluidHeight);
            }

            void attack(java::GameSession& live, const entity::Entity& target, bool charged) override {
                const auto held = live.javaInventory.HeldStack();
                auto input = combat::describe(live, services.player, charged);
                input.sword = java::v763::SlotName(held).ends_with("_sword");
                bool sharp = false;
                // A book keeps its enchantments for the anvil.
                if (held.id != physics::item::EnchantedBook) {
                    for (const auto& [id, level] : java::v763::DescribeItem(held).display.enchants) {
                        if (id == combat::Knockback) {
                            input.knockback = std::clamp(level, 0, 255);
                        }
                        sharp |= id == combat::Sharpness && level > 0;
                    }
                }
                combat::attack(live, services.player, services.particles, target, input, sharp);
            }

            bool mayPlace(java::GameSession& live, const java::Slot& held, const BlockUse& use) override {
                return !slabName(held).empty() || JavaInteraction::mayPlace(live, held, use);
            }

            Use useOn(java::GameSession& live, const java::Slot& held, const BlockUse& use,
                      bool offhand) override {
                if (java::v763::SlotName(held) == brush && mayBuild(live) &&
                    !live.Cooldowns().UseOnCooldown(brush)) {
                    beginTimedUse(live, offhand);
                    return Use::Held;
                }
                const auto slab = slabName(held);
                if (slab.empty()) {
                    return JavaInteraction::useOn(live, held, use, offhand);
                }
                return placeSlab(live, held, slab, use, offhand) ? Use::Succeeded : Use::Failed;
            }

            bool placeSlab(java::GameSession& live, const java::Slot& held, const std::string& slab,
                           const BlockUse& use, bool offhand) {
                const Cell at{use.at.x, use.at.y, use.at.z};
                const Cell beside = at.Beside(use.face);
                const auto world = placementWorld(live, held);
                const auto wire = [&](Cell cell) {
                    return wireState(live, {cell.x, cell.y, cell.z}).value_or(UINT16_MAX);
                };
                const bool replaces = rules.Replaceable(world.state(at), world.state({at.x, at.y - 1, at.z}));
                const auto result = java::v763::PlaceSlab(slab, wire(at), wire(beside), use.face,
                                                          hands.aimHit.point.y - at.y, replaces);
                if (!result) {
                    return false;
                }
                const Cell cell = result->atClick ? at : beside;
                const auto* traits = java::v763::Properties(result->state);
                if (!world.mayEditOn(cell.Beside(use.face ^ 1)) || !traits) {
                    return false;
                }
                for (const auto& bounds : java::v763::Boxes(traits->collision)) {
                    const physics::Box box{bounds[0], bounds[1], bounds[2], bounds[3], bounds[4], bounds[5]};
                    if (Obstructed(world, cell, box)) {
                        return false;
                    }
                }
                if (!live.javaWorld.PredictBlockState(cell.x, cell.y, cell.z, result->state)) {
                    return false;
                }
                services.sounds.PlayBlockEvent(slab, "place", glm::dvec3(cell.x, cell.y, cell.z) + 0.5);
                if (SessionGameMode(live) != ui::GameMode::Creative) {
                    live.javaInventory.AdjustHeldCount(-1, offhand);
                }
                return true;
            }

            void tickHeldUse(java::GameSession& live) override {
                const auto& use = *hands.ItemInUse();
                if (use.item.name != brush) {
                    return;
                }
                const auto& aim = hands.aimHit;
                const int elapsed = hands.HeldItemUseTicks();
                if (aim.kind != AimHit::Kind::Block || elapsed > use.duration) {
                    hands.StopItemUse();
                    live.Carried().useOffhand = false;
                    return;
                }
                const glm::ivec3 at(aim.bx, aim.by, aim.bz);
                const auto states = live.NetLevel().JavaStatesSnapshot(at.x >> 4, at.z >> 4);
                if (!states) {
                    return;
                }
                const auto block = java::v763::BlockName(states->WireState(at.x, at.y, at.z));
                const auto sound = java::v763::BrushSound(block, static_cast<uint64_t>(elapsed));
                if (sound.empty()) {
                    return;
                }
                services.sounds.PlayNamed(std::string(sound), glm::dvec3(at) + 0.5, 1.0f, 1.0f);
                if (const auto id = live.NetLevel().GetBlock(at.x, at.y, at.z)) {
                    services.particles.Crack(at.x, at.y, at.z, aim.face, id);
                }
            }

            void beginTimedUse(java::GameSession& live, bool offhand) {
                const auto& item = services.player.Equipped().inHand(offhand);
                beginUse(live, offhand, java::v763::UseDuration(item.name, item.enchants));
            }

            java::v763::UseContext useContext(java::GameSession& live, std::string_view name,
                                              bool offhand) const {
                java::v763::UseContext context;
                const auto& vitals = live.Player().vitals;
                if (vitals.known) {
                    context.hunger = static_cast<int>(vitals.hunger);
                }
                const auto& state = services.player.State();
                context.invulnerable = live.javaPlayer.Invulnerable();
                context.creative = SessionGameMode(live) == ui::GameMode::Creative;
                context.gliding = services.player.Gliding();
                if (name == trident) {
                    context.wet = state.inWater || hands.RainingOnPlayer(live);
                }
                if (name == bow || name == crossbow) {
                    for (int slot = kFirstInventorySlot; slot <= kOffhandSlot && !context.arrows; ++slot) {
                        context.arrows = isAmmunition(live.javaInventory.PlayerStack(slot));
                    }
                    const auto other = offhand ? live.javaInventory.HeldStack()
                                               : live.javaInventory.PlayerStack(kOffhandSlot);
                    context.heldRocket = !java::Empty(other) && java::v763::SlotName(other) == rocket;
                }
                return context;
            }

            bool startUse(java::GameSession& live, const std::string& name, const std::string& instrument,
                          bool offhand) {
                if (name == horn) {
                    const int variant = live.javaPlayer.HornInstrument(instrument);
                    if (variant < 0) {
                        return false;
                    }
                    const auto& state = services.player.State();
                    live.javaPlayer.SetItemCooldown(name, java::v763::UseDuration(name, {}));
                    services.sounds.PlayNamed("item.goat_horn.sound." + std::to_string(variant),
                                              {state.x, state.y, state.z}, 16.0f, 1.0f);
                }
                beginTimedUse(live, offhand);
                return true;
            }

            bool useHeld(java::GameSession& live, const java::Slot& held, bool offhand) override {
                auto& player = services.player;
                const auto& state = player.State();
                const java::PositionLook pose{
                    {state.x, state.y, state.z}, player.JavaYaw(), player.JavaPitch()};
                if (!live.javaPlayer.SendUseItem(offhand, pose)) {
                    return false;
                }
                const auto name = java::v763::SlotName(held);
                if (live.Cooldowns().UseOnCooldown(name)) {
                    return false;
                }
                const auto context = useContext(live, name, offhand);
                const auto details = java::v763::DescribeItem(held);
                switch (java::v763::UseInAir(name, details, context)) {
                case UseResult::Pass:
                    return false;
                case UseResult::Consume:
                    return true;
                case UseResult::Start:
                    return startUse(live, name, details.instrument, offhand);
                case UseResult::Throw:
                    if (!context.creative) {
                        live.javaInventory.AdjustHeldCount(-1, offhand);
                    }
                    [[fallthrough]];
                case UseResult::Swing:
                    if (name == writableBook && !offhand) {
                        live.OpenHeldBook();
                    }
                    swing(live, offhand);
                    return true;
                }
                std::unreachable();
            }
        };
    }

    std::unique_ptr<JavaInteraction> makeJava1201(Player& hands, const JavaInteraction::Services& services) {
        return std::make_unique<Java1201Interaction>(hands, services);
    }
}
