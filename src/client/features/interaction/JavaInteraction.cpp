#include "client/features/interaction/JavaInteraction.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"

#include "client/features/interaction/PlayerInteraction.hpp"
#include "client/systems/multiplayer/HudItemConvert.hpp"
#include "client/systems/player/BlockDestroy.hpp"
#include "client/systems/player/InteractionRules.hpp"
#include "world/movement/java/1.8.9/Mining.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace perlin::interaction {
    namespace {
        using namespace physics::interact;

        enum DigAction { StartDigging = 0, AbortDigging = 1, StopDigging = 2 };

        constexpr int blockBreakDelay = 5;
        constexpr int missDelay = 10;
        constexpr int useDelay = 4;
        // Attack must be released before a held button swings again.
        constexpr int untilReleased = 10000;

        glm::ivec3 aimedBlock(const AimHit& aim) {
            return {aim.bx, aim.by, aim.bz};
        }

        int aimedFace(const AimHit& aim) {
            return std::clamp(aim.face, 0, 5);
        }

        MiningBlock sharedMiningData(const std::string& block) {
            static constexpr MiningTool tools[]{MiningTool::None,   MiningTool::Pickaxe, MiningTool::Axe,
                                                MiningTool::Shovel, MiningTool::None,    MiningTool::Shears,
                                                MiningTool::Sword};
            const auto data = destroy::Lookup(block);
            const auto tool = static_cast<size_t>(data.tool);
            return {data.hardness, tool < std::size(tools) ? tools[tool] : MiningTool::None,
                    data.harvestLevel};
        }
    }

    JavaInteraction::JavaInteraction(java::Version version, const InteractionRules& rules, Player& hands,
                                     const Services& services)
        : version(version), rules(rules), hands(hands), services(services) {
        mined.at.y = rules.forgottenY;
    }

    std::unique_ptr<JavaInteraction> JavaInteraction::create(java::Version version, Player& hands,
                                                             const Services& services) {
        switch (version) {
        case java::Version::Release189:
            return makeJava189(hands, services);
        case java::Version::Release1122:
            return makeJava1122(hands, services);
        case java::Version::Release1201:
            return makeJava1201(hands, services);
        }
        std::unreachable();
    }

    void JavaInteraction::queuePresses(java::GameSession& live) {
        presses.collect(services.inputManager, live.Rules().offhand);
    }

    void JavaInteraction::finishFrame(java::GameSession& live) {
        const auto& aim = hands.aimHit;
        live.javaPlayer.SetLookBlock(aim.kind == AimHit::Kind::Block
                                         ? std::optional(std::array<int, 3>{aim.bx, aim.by, aim.bz})
                                         : std::nullopt);
        queuePresses(live);
        live.Carried().useOffhand = hands.UsesOffhand();
    }

    void JavaInteraction::tick(java::GameSession& live) {
        runTick(live);
    }

    void JavaInteraction::settleItemUse(java::GameSession& live) {
        hands.SettleHeldUse(&live, hands.UsesOffhand() ? Hand::Off : Hand::Main);
        if (live.Player().TakeServerStoppedUsingItem()) {
            hands.StopItemUse();
        }
        hands.SlowForItemUse(&live);
    }

    const std::vector<entity::Entity>* JavaInteraction::nearbyEntities() const {
        return hands.VisibleEntities();
    }

    uint16_t JavaInteraction::stateAt(java::GameSession& live, const glm::ivec3& at) const {
        if (at.y < live.Rules().bottomY || at.y > live.Rules().topY) {
            return 0;
        }
        return live.NetLevel().GetJavaBlock(at.x, at.y, at.z).value_or(0);
    }

    bool JavaInteraction::mayBuild(const java::GameSession& live) {
        const auto mode = SessionGameMode(live);
        return mode == ui::GameMode::Survival || mode == ui::GameMode::Creative;
    }

    bool JavaInteraction::insideBorder(java::GameSession& live, const glm::ivec3& at) {
        const auto border = live.javaWorld.Border();
        return !border.active ||
               (at.x + 1 > border.minX && at.x < border.maxX && at.z + 1 > border.minZ && at.z < border.maxZ);
    }

    void JavaInteraction::swing(java::GameSession& live, bool offhand) {
        if (offhand) {
            services.handRenderer.SwingOffhand();
        } else {
            hands.SwingHand();
        }
        // Sent even while the last swing still plays.
        live.javaPlayer.SendSwing(offhand);
    }

    void JavaInteraction::runTick(java::GameSession& live) {
        if (ticksToNextUse > 0) {
            --ticksToNextUse;
        }
        // A button held while the terrain screen closes does not click.
        if (live.javaPlayer.TakeTerrainClosed()) {
            ticksToNextSwing = untilReleased;
        }
        const bool focused = services.input.Captured() && !services.input.TextMode() &&
                             !services.replayPlaying() && !live.javaPlayer.BehindTerrainScreen();
        if (!focused) {
            ticksToNextSwing = untilReleased;
            // The keys of the hotbar are read before the ones that open the inventory and the chat.
            if (presses.hotbarSlot && !services.replayPlaying() &&
                (live.javaInventory.OwnInventoryOpen() || services.input.TextMode())) {
                selectSlot(live, *presses.hotbarSlot);
            }
            presses.clear();
            loseFocus(live);
            return;
        }
        if (ticksToNextSwing > 0) {
            --ticksToNextSwing;
        }
        if (const auto slot = std::exchange(presses.hotbarSlot, std::nullopt)) {
            selectSlot(live, *slot);
        }
        const bool spectator = SessionGameMode(live) == ui::GameMode::Spectator;
        for (; presses.swapHands > 0; --presses.swapHands) {
            if (!spectator) {
                live.Inventory().SwapOffhand();
            }
        }
        for (; presses.drop > 0; --presses.drop) {
            if (!spectator) {
                live.Actions().DropSelected(presses.dropsStack ? 0 : 1);
            }
        }
        const bool useDown = services.inputManager.IsDown(Action::Use);
        if (hands.ItemInUse()) {
            if (!useDown) {
                releaseUse(live);
            }
            presses.attack = presses.use = presses.pick = 0;
        } else {
            for (; presses.attack > 0; --presses.attack) {
                leftClick(live);
            }
            for (; presses.use > 0; --presses.use) {
                rightClick(live);
            }
            for (; presses.pick > 0; --presses.pick) {
                const auto& aim = hands.aimHit;
                if (aim.kind == AimHit::Kind::Block) {
                    live.Actions().SendPickBlock(aim.bx, aim.by, aim.bz);
                } else if (aim.kind == AimHit::Kind::Entity) {
                    live.Actions().SendPickEntity(aim.entity);
                }
            }
        }
        if (useDown && ticksToNextUse == 0 && !hands.ItemInUse()) {
            rightClick(live);
        }
        holdAttack(live, services.inputManager.IsDown(Action::Attack));
        if (hands.ItemInUse()) {
            tickHeldUse(live);
        }
    }

    void JavaInteraction::selectSlot(java::GameSession& live, int slot) {
        if (slot != services.player.Equipped().selected) {
            hands.StopItemUse();
        }
        services.player.Equipped().selected = slot;
        live.Inventory().SelectHotbarSlot(slot);
    }

    void JavaInteraction::loseFocus(java::GameSession&) {}

    void JavaInteraction::wearTool(java::GameSession&, const std::string&) {}

    void JavaInteraction::tickHeldUse(java::GameSession&) {}

    physics::java189::MiningConditions JavaInteraction::miningConditions(java::GameSession& live) const {
        constexpr int efficiency = 32, aquaAffinity = 6;
        constexpr int haste = 3, miningFatigue = 4;
        auto& player = services.player;
        const auto& held = player.Equipped().held();
        physics::java189::MiningConditions conditions;
        conditions.item = held.Empty() ? std::string_view{} : std::string_view{held.name};
        // A replay does not simulate the player, and most blocks are mined from the ground.
        conditions.onGround = player.State().onGround || services.replayPlaying();
        for (const auto& [id, level] : held.enchants) {
            if (id == efficiency) {
                conditions.efficiency = std::max(conditions.efficiency, level);
            }
        }
        for (const auto& [id, level] : player.Equipped().armor[0].enchants) {
            if (id == aquaAffinity && level > 0) {
                conditions.aquaAffinity = true;
            }
        }
        for (const auto& effect : live.Player().EffectsAt(live.Movement().LastAuthTick())) {
            if (effect.id == haste) {
                conditions.haste = std::max(conditions.haste, effect.amplifier + 1);
            }
            if (effect.id == miningFatigue) {
                conditions.fatigue = std::max(conditions.fatigue, effect.amplifier + 1);
            }
        }
        return conditions;
    }

    float JavaInteraction::miningStep(java::GameSession& live, const glm::ivec3& at) const {
        auto conditions = miningConditions(live);
        const auto& state = services.player.State();
        const double eye = state.y + services.player.EyeHeight(live);
        const glm::ivec3 cell(static_cast<int>(std::floor(state.x)), static_cast<int>(std::floor(eye)),
                              static_cast<int>(std::floor(state.z)));
        conditions.headInWater = physics::java189::EyeInWater(stateAt(live, cell), eye - cell.y);
        return rules.MiningProgress(stateAt(live, at), conditions,
                                    sharedMiningData(hands.BlockNameAt(live, at.x, at.y, at.z)));
    }

    bool JavaInteraction::mayBreak(java::GameSession& live, const glm::ivec3& at) const {
        const auto mode = SessionGameMode(live);
        if (mode != ui::GameMode::Adventure) {
            return mode != ui::GameMode::Spectator;
        }
        const auto& held = services.player.Equipped().held();
        return !held.Empty() &&
               ListsDestroyableBlock(held.canDestroy, hands.BlockNameAt(live, at.x, at.y, at.z));
    }

    bool JavaInteraction::finishMining(java::GameSession& live, const glm::ivec3& at) {
        const bool creative = SessionGameMode(live) == ui::GameMode::Creative;
        if (creative && rules.item(live.javaInventory.HeldStack().id).tool == ToolClass::Sword) {
            return false;
        }
        if (!mayBreak(live, at) || stateAt(live, at) == 0) {
            return false;
        }
        const std::string name = hands.BlockNameAt(live, at.x, at.y, at.z);
        hands.FinishBlockBreak(live, at.x, at.y, at.z, name);
        mined.at.y = rules.forgottenY;
        if (!creative) {
            wearTool(live, name);
        }
        return true;
    }

    void JavaInteraction::breakCreative(java::GameSession& live, const glm::ivec3& at, int face) {
        const glm::ivec3 front =
            at + glm::ivec3(kFaceOffset[face][0], kFaceOffset[face][1], kFaceOffset[face][2]);
        if (BlockId(stateAt(live, front)) == physics::block::Fire) {
            live.javaWorld.PredictBreak(front.x, front.y, front.z);
            services.sounds.PlayBlockEvent("minecraft:fire", "break", glm::dvec3(front) + 0.5);
            return;
        }
        finishMining(live, at);
    }

    bool JavaInteraction::startMining(java::GameSession& live, const glm::ivec3& at, int face) {
        const auto mode = SessionGameMode(live);
        if (mode == ui::GameMode::Spectator || (mode == ui::GameMode::Adventure && !mayBreak(live, at))) {
            return false;
        }
        if (!insideBorder(live, at) ||
            services.dispatchModInteract(abi::InteractKind::StartBreak, at.x, at.y, at.z, face, 0)) {
            return false;
        }
        if (mode == ui::GameMode::Creative) {
            live.javaPlayer.SendDigging(StartDigging, at.x, at.y, at.z, face);
            breakCreative(live, at, face);
            ticksToNextBlock = blockBreakDelay;
            return true;
        }
        const java::Slot held = live.javaInventory.HeldStack();
        if (mined.breaking && mined.continues(at, held)) {
            return true;
        }
        if (mined.breaking) {
            live.javaPlayer.SendDigging(AbortDigging, mined.at.x, mined.at.y, mined.at.z, face);
        }
        live.javaPlayer.SendDigging(StartDigging, at.x, at.y, at.z, face);
        if (stateAt(live, at) != 0 && miningStep(live, at) >= 1.0f) {
            finishMining(live, at);
            return true;
        }
        mined = {.breaking = true, .at = at, .tool = held};
        hands.localCrack.active = false;
        return true;
    }

    bool JavaInteraction::continueMining(java::GameSession& live, const glm::ivec3& at, int face) {
        live.javaPlayer.SyncHeldItem();
        if (ticksToNextBlock > 0) {
            --ticksToNextBlock;
            return true;
        }
        if (SessionGameMode(live) == ui::GameMode::Creative && insideBorder(live, at)) {
            ticksToNextBlock = blockBreakDelay;
            live.javaPlayer.SendDigging(StartDigging, at.x, at.y, at.z, face);
            breakCreative(live, at, face);
            return true;
        }
        if (!mined.continues(at, live.javaInventory.HeldStack())) {
            return startMining(live, at, face);
        }
        if (stateAt(live, at) == 0) {
            mined.breaking = false;
            return false;
        }
        mined.progress += miningStep(live, at);
        constexpr int ticksPerHitSound = 4;
        if (mined.ticks++ % ticksPerHitSound == 0) {
            services.sounds.PlayBlockEvent(hands.BlockNameAt(live, at.x, at.y, at.z), "hit",
                                           glm::dvec3(at) + 0.5);
        }
        if (mined.progress >= 1.0f) {
            mined.breaking = false;
            live.javaPlayer.SendDigging(StopDigging, at.x, at.y, at.z, face);
            finishMining(live, at);
            mined.progress = 0.0f;
            mined.ticks = 0;
            ticksToNextBlock = blockBreakDelay;
        }
        const int stage = static_cast<int>(mined.progress * 10.0f) - 1;
        hands.localCrack = {
            stage >= 0, at.x, at.y, at.z, std::clamp(stage, 0, 9), std::clamp(mined.progress, 0.0f, 1.0f)};
        return true;
    }

    void JavaInteraction::stopMining(java::GameSession& live) {
        if (!mined.breaking) {
            return;
        }
        live.javaPlayer.SendDigging(AbortDigging, mined.at.x, mined.at.y, mined.at.z, 0);
        live.BlockChanges().ClearCrack(mined.at.x, mined.at.y, mined.at.z);
        mined.breaking = false;
        mined.progress = 0.0f;
        hands.localCrack.active = false;
    }

    void JavaInteraction::holdAttack(java::GameSession& live, bool down) {
        if (!down) {
            ticksToNextSwing = 0;
        }
        if (ticksToNextSwing > 0 || hands.ItemInUse()) {
            return;
        }
        if (!down || hands.aimHit.kind != AimHit::Kind::Block) {
            stopMining(live);
            return;
        }
        const glm::ivec3 at = aimedBlock(hands.aimHit);
        const int face = aimedFace(hands.aimHit);
        if (stateAt(live, at) == 0 || !continueMining(live, at, face)) {
            return;
        }
        bool loaded = false;
        const uint16_t id = live.NetLevel().GetBlock(at.x, at.y, at.z, loaded);
        if (loaded && id) {
            services.particles.Crack(at.x, at.y, at.z, face, id);
        }
        swing(live);
    }

    void JavaInteraction::leftClick(java::GameSession& live) {
        if (ticksToNextSwing > 0) {
            return;
        }
        const AimHit& aim = hands.aimHit;
        const bool cooldown = live.Rules().attackCooldown;
        const auto& held = services.player.Equipped().held();
        const bool spear = !held.Empty() && held.name.ends_with("_spear");
        if (spear && (hands.ItemInUse() || services.handRenderer.SpearJabActive() ||
                      (cooldown && live.javaPlayer.AttackStrength(1.0f) < 1.0f))) {
            return;
        }
        // Without a cooldown the arm swings before the click is sent.
        if (!cooldown) {
            swing(live);
        }
        const auto mode = SessionGameMode(live);
        if (aim.kind == AimHit::Kind::Entity) {
            if (services.dispatchModInteract(abi::InteractKind::Attack, 0, 0, 0, 0, aim.entity)) {
                return;
            }
            entity::Entity target;
            const bool known = live.Entities().Find(aim.entity, target);
            live.javaPlayer.SendAttack(aim.entity);
            if (spear) {
                services.handRenderer.SpearJab(held.name);
            }
            const bool charged = live.javaPlayer.SprintAttackBonus();
            if (mode != ui::GameMode::Spectator) {
                live.javaPlayer.ResetAttackCooldown();
                if (known) {
                    attack(live, target, charged);
                }
            }
            if (cooldown) {
                swing(live);
            }
            return;
        }
        if (aim.kind == AimHit::Kind::Block && stateAt(live, aimedBlock(aim)) != 0) {
            startMining(live, aimedBlock(aim), aimedFace(aim));
            if (cooldown) {
                swing(live);
            }
            return;
        }
        if (mode != ui::GameMode::Creative) {
            ticksToNextSwing = missDelay;
        }
        if (cooldown) {
            live.javaPlayer.ResetAttackCooldown();
            if (spear) {
                services.handRenderer.SpearJab(held.name);
            }
            swing(live);
        }
    }

    void JavaInteraction::beginUse(java::GameSession& live, bool offhand, int duration) {
        live.Carried().useOffhand = offhand;
        hands.BeginItemUse(live, offhand ? Hand::Off : Hand::Main, duration);
        live.javaInventory.SetItemInUse(live.javaInventory.HeldStack().object);
    }

    void JavaInteraction::releaseUse(java::GameSession& live) {
        hands.ReleaseItemUse(live);
        live.javaInventory.SetItemInUse(0);
    }

    void JavaInteraction::rightClick(java::GameSession& live) {
        if (mined.breaking) {
            return;
        }
        ticksToNextUse = useDelay;
        const AimHit& aim = hands.aimHit;
        const bool bothHands = live.Rules().offhand;
        for (const bool offhand : {false, true}) {
            if (offhand && !bothHands) {
                return;
            }
            const auto stack = [&] {
                return offhand ? live.javaInventory.PlayerStack(kOffhandSlot)
                               : live.javaInventory.HeldStack();
            };
            const java::Slot held = stack();
            if (aim.kind == AimHit::Kind::Entity) {
                if (useOnEntity(live, held, offhand)) {
                    return;
                }
            } else if (aim.kind == AimHit::Kind::Block) {
                const glm::ivec3 at = aimedBlock(aim);
                const int face = aimedFace(aim);
                if (stateAt(live, at) != 0 &&
                    !services.dispatchModInteract(abi::InteractKind::UseOnBlock, at.x, at.y, at.z, face, 0)) {
                    const BlockUse use{at, face, glm::vec3(aim.point - glm::dvec3(at))};
                    const Use result = useOnBlock(live, held, use, offhand);
                    if (result == Use::Succeeded) {
                        swing(live, offhand);
                    }
                    if (result != Use::Failed || (!bothHands && java::Empty(held))) {
                        return;
                    }
                }
            }
            const java::Slot current = stack();
            if (!java::Empty(current) &&
                !services.dispatchModInteract(abi::InteractKind::UseItem, 0, 0, 0, 0, 0) &&
                SessionGameMode(live) != ui::GameMode::Spectator && useHeld(live, current, offhand)) {
                return;
            }
        }
    }
}
