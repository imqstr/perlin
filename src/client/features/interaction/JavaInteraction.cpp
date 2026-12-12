// Java 1.8.9 click handling: Minecraft.clickMouse, rightClickMouse, middleClickMouse and
// sendClickBlockToController, with PlayerControllerMP's block-breaking state machine. Key
// presses are queued per frame and consumed in the game tick, as KeyBinding.isPressed is in
// Minecraft.runTick, so the packets of one tick keep the reference order: dig, use and
// swing packets precede the tick's C03 movement packet.
#include "client/features/interaction/JavaTargeting.hpp"
#include "client/features/interaction/PlayerInteraction.hpp"
#include "client/systems/player/BlockDestroy.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"
#include "world/movement/java/1.8.9/Interaction.hpp"
#include "world/movement/java/1.8.9/Mining.hpp"
#include "world/movement/java/1.12.2/Interaction.hpp"
#include "world/movement/java/1.12.2/Mining.hpp"
#include "world/movement/java/1.12.2/Physics.hpp"
#include "network/java/JavaWindows.hpp"
#include "util/JsonValue.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::interaction {
    using namespace targeting;
    namespace targeting {
        bool BorderContains(GameSession& live, int x, int z) {
            const auto b = live.javaWorld.Border();
            if (!b.active)
                return true;
            // WorldBorder.contains(BlockPos)
            return static_cast<double>(x + 1) > b.minX && (static_cast<double>(x) < b.maxX) &&
                   (static_cast<double>(z + 1) > b.minZ) && static_cast<double>(z) < b.maxZ;
        }
        uint16_t RawAt(GameSession& live, int x, int y, int z) {
            if (y < 0 || y > 255)
                return 0;
            return live.NetLevel().GetJavaBlock(x, y, z).value_or(0);
        }
    }
    namespace {
        using namespace physics::java189;
        using namespace physics::java189::interact;

        bool Sword(int id) {
            return id == 267 || id == 268 || id == 272 || id == 276 || id == 283;
        }
    }
    void Player::JavaSwing(GameSession& live, bool offhand) {
        // EntityPlayerSP.swingItem: the animation may already be running, C0A is always sent.
        if (offhand && live.IsJava1122())
            handRenderer.SwingOffhand();
        else
            SwingHand();
        live.javaPlayer.SendSwing(offhand);
    }

    std::string Player::JavaBlockName(GameSession& live, int x, int y, int z) const {
        bool loaded = false;
        const uint16_t id = live.NetLevel().GetBlock(x, y, z, loaded);
        return loaded ? blockPalette.Name(id) : std::string();
    }

    // Block.getPlayerRelativeBlockHardness.
    float Player::JavaRelativeHardness(GameSession& live, int x, int y, int z, uint16_t raw) const {
        const auto& held = hudState.hotbar[std::clamp(hudState.selectedSlot, 0, 8)];
        const std::string name = JavaBlockName(live, x, y, z);
        MiningConditions c;
        c.item = held.Empty() ? std::string_view{} : std::string_view{held.name};
        c.onGround = player.State().onGround;
        for (const auto& [id, level] : held.enchants)
            if (id == 32)
                c.efficiency = std::max(c.efficiency, level);
        for (const auto& [id, level] : hudState.armorItems[0].enchants)
            if (id == 6 && level > 0)
                c.aquaAffinity = true;
        for (const auto& fx : live.GetEffects()) {
            if (fx.id == 3)
                c.haste = std::max(c.haste, fx.amplifier + 1);
            if (fx.id == 4)
                c.fatigue = std::max(c.fatigue, fx.amplifier + 1);
        }
        const auto& state = player.State();
        const double eye =
            state.y + (live.IsJava1122()
                           ? physics::java1122::EyeHeight(state, player.Sneaking(), live.Player().Sleeping(),
                                                          state.gliding)
                           : (player.Sneaking() ? kSneakEyeHeight : kEyeHeight));
        const int ey = Floor(eye);
        c.headInWater = EyeInWater(RawAt(live, Floor(state.x), ey, Floor(state.z)), eye - ey);
        const auto data = destroy::Lookup(name);
        MiningTool fallback = MiningTool::None;
        switch (data.tool) {
        case 1:
            fallback = MiningTool::Pickaxe;
            break;
        case 2:
            fallback = MiningTool::Axe;
            break;
        case 3:
            fallback = MiningTool::Shovel;
            break;
        case 5:
            fallback = MiningTool::Shears;
            break;
        case 6:
            fallback = MiningTool::Sword;
            break;
        default:
            break;
        }
        const MiningBlock provisional{data.hardness, fallback, data.harvestLevel};
        return MiningProgress(raw,
                              live.IsJava1122() ? physics::java1122::MiningProfile(raw, provisional)
                                                : MiningProfile(raw, provisional),
                              c);
    }

    // PlayerControllerMP.isHittingPosition: same block and the same held item (metadata is
    // ignored for damageable items).
    bool Player::JavaHittingPosition(GameSession& live, int x, int y, int z) const {
        const java::Slot held = live.javaInventory.HeldStack();
        const auto& was = javaCtl.item;
        bool same = java::Empty(was) && java::Empty(held);
        if (!java::Empty(was) && !java::Empty(held))
            same = held.id == was.id && java::SameTag(held, was) &&
                   (java::Damageable(held.id) || held.damage == was.damage);
        return x == javaCtl.x && y == javaCtl.y && z == javaCtl.z && same;
    }

    // The adventure-mode rules shared by clickBlock and onPlayerDestroyBlock.
    bool Player::JavaMayEdit(GameSession& live, int x, int y, int z) const {
        const int type = live.GameType();
        if (type == 6)
            return false;
        if (type != 2)
            return true;
        const auto& held = hudState.hotbar[std::clamp(hudState.selectedSlot, 0, 8)];
        if (held.Empty())
            return false;
        std::string name = JavaBlockName(live, x, y, z);
        if (name.starts_with("minecraft:"))
            name.erase(0, 10);
        return std::ranges::any_of(held.canDestroy, [&](std::string n) {
            if (n.starts_with("minecraft:"))
                n.erase(0, 10);
            return n == name;
        });
    }

    // PlayerControllerMP.onPlayerDestroyBlock.
    bool Player::JavaDestroyBlock(GameSession& live, int x, int y, int z) {
        const int type = live.GameType();
        if (type == 1 && Sword(live.javaInventory.HeldStack().id))
            return false;
        const uint16_t raw = RawAt(live, x, y, z);
        if (!JavaMayEdit(live, x, y, z) || raw == 0)
            return false;
        FinishBlockBreak(live, x, y, z, JavaBlockName(live, x, y, z));
        javaCtl.y = -1;
        return true;
    }

    // PlayerControllerMP.clickBlockCreative: World.extinguishFire, otherwise destroy.
    void Player::JavaClickBlockCreative(GameSession& live, int x, int y, int z, int face) {
        const int fx = x + kFaceOffset[face][0], fy = y + kFaceOffset[face][1], fz = z + kFaceOffset[face][2];
        if (BlockId(RawAt(live, fx, fy, fz)) == 51) {
            live.javaWorld.PredictBreak(fx, fy, fz);
            sounds.PlayBlockEvent("minecraft:fire", "break", glm::dvec3(fx + 0.5, fy + 0.5, fz + 0.5));
            return;
        }
        JavaDestroyBlock(live, x, y, z);
    }

    // PlayerControllerMP.clickBlock.
    bool Player::JavaClickBlock(GameSession& live, int x, int y, int z, int face) {
        const uint16_t raw = RawAt(live, x, y, z);
        if (live.GameType() == 6 || (live.GameType() == 2 && !JavaMayEdit(live, x, y, z)))
            return false;
        if (!BorderContains(live, x, z))
            return false;
        if (dispatchModInteract(abi::InteractKind::StartBreak, x, y, z, face, 0))
            return false;
        if (live.GameType() == 1) {
            live.javaPlayer.SendDigging(0, x, y, z, face);
            JavaClickBlockCreative(live, x, y, z, face);
            javaCtl.hitDelay = 5;
        } else if (!javaCtl.hitting || !JavaHittingPosition(live, x, y, z)) {
            if (javaCtl.hitting)
                live.javaPlayer.SendDigging(1, javaCtl.x, javaCtl.y, javaCtl.z, face);
            live.javaPlayer.SendDigging(0, x, y, z, face);
            const bool solid = raw != 0;
            if (solid && JavaRelativeHardness(live, x, y, z, raw) >= 1.0f) {
                JavaDestroyBlock(live, x, y, z);
            } else {
                javaCtl.hitting = true;
                javaCtl.x = x;
                javaCtl.y = y;
                javaCtl.z = z;
                javaCtl.item = live.javaInventory.HeldStack();
                javaCtl.damage = 0.0f;
                javaCtl.stepSound = 0.0f;
                localCrack.active = false;
            }
        }
        return true;
    }

    // PlayerControllerMP.onPlayerDamageBlock.
    bool Player::JavaDamageBlock(GameSession& live, int x, int y, int z, int face) {
        live.javaPlayer.SyncHeldItem();
        if (javaCtl.hitDelay > 0) {
            --javaCtl.hitDelay;
            return true;
        }
        if (live.GameType() == 1 && BorderContains(live, x, z)) {
            javaCtl.hitDelay = 5;
            live.javaPlayer.SendDigging(0, x, y, z, face);
            JavaClickBlockCreative(live, x, y, z, face);
            return true;
        }
        if (!JavaHittingPosition(live, x, y, z))
            return JavaClickBlock(live, x, y, z, face);
        const uint16_t raw = RawAt(live, x, y, z);
        if (raw == 0) {
            javaCtl.hitting = false;
            return false;
        }
        javaCtl.damage += JavaRelativeHardness(live, x, y, z, raw);
        const std::string name = JavaBlockName(live, x, y, z);
        if (std::fmod(javaCtl.stepSound, 4.0f) == 0.0f)
            sounds.PlayBlockEvent(name, "hit", glm::dvec3(x + 0.5, y + 0.5, z + 0.5));
        ++javaCtl.stepSound;
        if (javaCtl.damage >= 1.0f) {
            javaCtl.hitting = false;
            live.javaPlayer.SendDigging(2, x, y, z, face);
            JavaDestroyBlock(live, x, y, z);
            javaCtl.damage = 0.0f;
            javaCtl.stepSound = 0.0f;
            javaCtl.hitDelay = 5;
        }
        const int stage = static_cast<int>(javaCtl.damage * 10.0f) - 1;
        localCrack = {stage >= 0, x, y, z, std::clamp(stage, 0, 9), std::clamp(javaCtl.damage, 0.0f, 1.0f)};
        return true;
    }

    // PlayerControllerMP.resetBlockRemoving.
    void Player::JavaResetBlockRemoving(GameSession& live) {
        if (!javaCtl.hitting)
            return;
        live.javaPlayer.SendDigging(1, javaCtl.x, javaCtl.y, javaCtl.z, 0);
        live.ClearCrack(javaCtl.x, javaCtl.y, javaCtl.z);
        javaCtl.hitting = false;
        javaCtl.damage = 0.0f;
        localCrack.active = false;
    }

    // Minecraft.sendClickBlockToController.
    void Player::JavaSendClickBlockToController(GameSession& live, bool leftClick) {
        if (!leftClick)
            javaCtl.leftClickCounter = 0;
        if (javaCtl.leftClickCounter > 0 || usingItem)
            return;
        if (leftClick && aimHit.kind == AimHit::Kind::Block) {
            const int x = aimHit.bx, y = aimHit.by, z = aimHit.bz, face = std::clamp(aimHit.face, 0, 5);
            const uint16_t raw = RawAt(live, x, y, z);
            if (raw != 0 && JavaDamageBlock(live, x, y, z, face)) {
                bool loaded = false;
                const uint16_t id = live.NetLevel().GetBlock(x, y, z, loaded);
                if (loaded && id)
                    particles.Crack(x, y, z, face, id);
                JavaSwing(live);
            }
        } else {
            JavaResetBlockRemoving(live);
        }
    }

    // Minecraft.clickMouse.
    void Player::JavaClickMouse(GameSession& live) {
        if (javaCtl.leftClickCounter > 0)
            return;
        if (!live.IsJava1122())
            JavaSwing(live);
        const bool creative = live.GameType() == 1;
        if (aimHit.kind == AimHit::Kind::Entity) {
            if (dispatchModInteract(abi::InteractKind::Attack, 0, 0, 0, 0, aimHit.entity))
                return;
            entity::Entity target;
            const bool known = live.Entities().Find(aimHit.entity, target);
            live.javaPlayer.SendAttack(aimHit.entity);
            const bool sprintBonus = live.javaPlayer.SprintAttackBonus();
            live.javaPlayer.ResetAttackCooldown();
            // attackTargetEntityWithCurrentItem runs on the client outside spectator mode.
            if (known && live.GameType() != 6 && AttackKnocksBack(target.type, target.isPlayer)) {
                int knockback = player.Sprinting() && sprintBonus ? 1 : 0;
                for (const auto& [id, level] :
                     hudState.hotbar[std::clamp(hudState.selectedSlot, 0, 8)].enchants)
                    if (id == 19)
                        knockback += level;
                if (knockback > 0)
                    player.JavaAttackKnockback(live);
            }
            if (live.IsJava1122())
                JavaSwing(live);
            return;
        }
        if (aimHit.kind == AimHit::Kind::Block && RawAt(live, aimHit.bx, aimHit.by, aimHit.bz) != 0) {
            JavaClickBlock(live, aimHit.bx, aimHit.by, aimHit.bz, std::clamp(aimHit.face, 0, 5));
            if (live.IsJava1122())
                JavaSwing(live);
            return;
        }
        if (!creative)
            javaCtl.leftClickCounter = 10;
        if (live.IsJava1122()) {
            live.javaPlayer.ResetAttackCooldown();
            JavaSwing(live);
        }
    }

    void Player::UpdateJavaInput(GameSession& live) {
        heldDestroy.Reset();
        heldBuild.Stop();
        if (aimHit.kind == AimHit::Kind::Block)
            live.javaPlayer.SetLookBlock(std::array<int, 3>{aimHit.bx, aimHit.by, aimHit.bz});
        else
            live.javaPlayer.SetLookBlock(std::nullopt);
        const auto queue = [](int& n) {
            n = std::min(n + 1, 8);
        };
        if (inputManager.Pressed(Action::Attack))
            queue(javaCtl.attackPresses);
        if (inputManager.Pressed(Action::Use))
            queue(javaCtl.usePresses);
        if (inputManager.Pressed(Action::PickBlock))
            queue(javaCtl.pickPresses);
        if (live.IsJava1122() && inputManager.Pressed(Action::SwapOffhand))
            queue(javaCtl.swapPresses);
        if (inputManager.Pressed(Action::Drop)) {
            queue(javaCtl.dropPresses);
            javaCtl.dropAll = inputManager.IsDown(Action::Sprint);
        }
        live.SetUseOffhand(live.IsJava1122() && usingItem && useItemOffhand);
    }

    // Item use state outside the click handlers: EntityPlayer clears the use when the held
    // stack changes, and entity status 9 from the server finishes it without a release.
    void Player::UpdateJavaItemUse(GameSession& live) {
        offhandUse = live.IsJava1122() && usingItem && useItemOffhand;
        live.SetUseOffhand(offhandUse);
        const auto& held =
            offhandUse ? hudState.offhand : hudState.hotbar[std::clamp(hudState.selectedSlot, 0, 8)];
        if (offhandUse)
            useItemSlot = hudState.selectedSlot; // Hotbar selection does not replace the active offhand.
        ReconcileHeldItemUse(held);
        if (live.TakeServerStoppedUsingItem() && usingItem)
            StopHeldItemUse();
        UpdateHeldItemMovement(usingItem, held.name, live);
    }

    // The input part of Minecraft.runTick for a Java session; runs before the player's tick.
    void Player::TickJavaInput(GameSession& live) {
        if (javaCtl.rightClickDelay > 0)
            --javaCtl.rightClickDelay;
        const bool focused = input.Captured() && !input.TextMode() && !replayPlaying();
        if (!focused) {
            // A screen without user input skips the whole block, mining state included.
            javaCtl.leftClickCounter = 10000;
            javaCtl.attackPresses = javaCtl.usePresses = javaCtl.pickPresses = javaCtl.dropPresses =
                javaCtl.swapPresses = 0;
            return;
        }
        if (javaCtl.leftClickCounter > 0)
            --javaCtl.leftClickCounter;
        for (; javaCtl.swapPresses > 0; --javaCtl.swapPresses)
            if (live.IsJava1122() && live.GameType() != 6)
                live.Inventory().SwapOffhand();
        for (; javaCtl.dropPresses > 0; --javaCtl.dropPresses)
            if (live.GameType() != 6)
                live.Actions().DropSelected(javaCtl.dropAll ? 0 : 1);
        const bool useDown = inputManager.IsDown(Action::Use);
        if (usingItem) {
            if (!useDown) {
                const float eye[3] = {camera.x, camera.y, camera.z};
                ReleaseHeldItem(&live,
                                live.IsJava1122() && useItemOffhand
                                    ? hudState.offhand
                                    : hudState.hotbar[std::clamp(hudState.selectedSlot, 0, 8)],
                                eye);
            }
            javaCtl.attackPresses = javaCtl.usePresses = javaCtl.pickPresses = 0;
        } else {
            for (; javaCtl.attackPresses > 0; --javaCtl.attackPresses)
                JavaClickMouse(live);
            for (; javaCtl.usePresses > 0; --javaCtl.usePresses)
                JavaRightClickMouse(live);
            for (; javaCtl.pickPresses > 0; --javaCtl.pickPresses) {
                if (aimHit.kind == AimHit::Kind::Block)
                    live.Actions().SendPickBlock(aimHit.bx, aimHit.by, aimHit.bz);
                else if (aimHit.kind == AimHit::Kind::Entity)
                    live.Actions().SendPickEntity(aimHit.entity);
            }
        }
        if (useDown && javaCtl.rightClickDelay == 0 && !usingItem)
            JavaRightClickMouse(live);
        JavaSendClickBlockToController(live, inputManager.IsDown(Action::Attack));
    }
}
