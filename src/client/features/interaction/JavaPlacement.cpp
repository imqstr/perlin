#include "client/features/interaction/JavaInteraction.hpp"
#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/features/interaction/PlayerInteraction.hpp"
#include "util/Java189BlockRules.hpp"
#include "util/JsonValue.hpp"
#include "util/Strings.hpp"

#include <algorithm>

namespace perlin::interaction {
    namespace {
        using namespace physics::interact;

        // Arrows, items, hanging entities and other projectiles do not keep a block from being placed.
        bool stopsBlocks(const entity::Entity& entity) {
            static constexpr std::string_view passable[] = {
                "minecraft:xp_orb",           "minecraft:arrow",
                "minecraft:snowball",         "minecraft:egg",
                "minecraft:fireball",         "minecraft:small_fireball",
                "minecraft:ender_pearl",      "minecraft:wither_skull",
                "minecraft:item_frame",       "minecraft:eye_of_ender_signal",
                "minecraft:splash_potion",    "minecraft:xp_bottle",
                "minecraft:fireworks_rocket", "minecraft:leash_knot",
                "minecraft:fishing_hook",     "minecraft:painting",
                "minecraft:lightning_bolt",   "minecraft:item"};
            return !entity.isItem && std::ranges::find(passable, entity.type) == std::end(passable);
        }

        std::vector<std::string> placeableOn(const java::Slot& held) {
            std::vector<std::string> names;
            const auto tag = java::SlotNbt(held);
            const java::Nbt* list = tag ? tag->Find("CanPlaceOn") : nullptr;
            if (list && list->type == java::Nbt::List) {
                for (const auto& entry : list->list) {
                    if (entry.type == java::Nbt::String) {
                        names.emplace_back(str::StripNamespace(entry.s));
                    }
                }
            }
            return names;
        }

        bool potIsEmpty(const BlockEntity& pot) {
            json::Value nbt;
            std::string error;
            if (!json::Value::Parse(pot.nbt, nbt, error)) {
                return true;
            }
            const auto* item = nbt.Find("Item");
            if (!item) {
                return true;
            }
            if (item->IsString()) {
                return item->StringOrEmpty().empty() || item->StringOrEmpty() == "minecraft:air";
            }
            return item->IsNumber() && item->NumberOr() == 0;
        }

        HeldStack stackOf(const java::Slot& slot) {
            return {slot.id, slot.count, slot.damage};
        }
    }

    PlacementWorld JavaInteraction::placementWorld(java::GameSession& live, const java::Slot& held) const {
        PlacementWorld world;
        world.bottomY = live.Rules().bottomY;
        world.topY = live.Rules().topY;
        world.state = [this, &live](Cell cell) {
            return stateAt(live, {cell.x, cell.y, cell.z});
        };
        world.light = [&live](Cell cell) {
            return live.NetLevel().GetJavaLight(cell.x, cell.y, cell.z).value_or(0);
        };
        if (SessionGameMode(live) == ui::GameMode::Adventure) {
            world.mayEditOn = [this, &live, names = placeableOn(held)](Cell cell) {
                const std::string block = hands.BlockNameAt(live, cell.x, cell.y, cell.z);
                return std::ranges::find(names, str::StripNamespace(block)) != names.end();
            };
        } else {
            world.mayEditOn = [allowed = mayBuild(live)](Cell) {
                return allowed;
            };
        }
        world.player = rules.body(services.player.State());
        if (const auto* entities = nearbyEntities()) {
            for (const auto& entity : *entities) {
                if (entity.runtimeId == live.Movement().RuntimeId()) {
                    continue;
                }
                const auto [width, height] = services.entityRenderer.HitBox(entity);
                const double half = width * 0.5;
                const auto& at = entity.pos;
                world.actors.push_back(
                    {{at.x - half, at.y, at.z - half, at.x + half, at.y + height, at.z + half},
                     stopsBlocks(entity)});
            }
        }
        return world;
    }

    bool JavaInteraction::mayPlace(java::GameSession& live, const java::Slot& held, const BlockUse& use) {
        if (java::Empty(held) || rules.ItemBlock(held.id) == 0) {
            return true;
        }
        return CanPlaceItemBlock(rules, placementWorld(live, held), stackOf(held),
                                 {{use.at.x, use.at.y, use.at.z}, use.face, use.hit.y});
    }

    JavaInteraction::Use JavaInteraction::useOn(java::GameSession& live, const java::Slot& held,
                                                const BlockUse& use, bool offhand) {
        const auto result =
            UseItemOnBlock(rules, placementWorld(live, held), stackOf(held),
                           {{use.at.x, use.at.y, use.at.z}, use.face, use.hit.y, services.player.JavaYaw()});
        for (const auto& [at, state] : result.changes) {
            live.javaWorld.PredictPlace(at.x, at.y, at.z, state);
        }
        if (result.sounds) {
            const auto& name = services.player.Equipped().inHand(offhand).name;
            const auto& at = result.changes.front().at;
            if (!name.empty()) {
                services.sounds.PlayBlockEvent(name, "place", glm::dvec3(at.x, at.y, at.z) + 0.5);
            }
        }
        if (result.usesItem && SessionGameMode(live) != ui::GameMode::Creative) {
            live.javaInventory.AdjustHeldCount(-1, offhand);
        }
        return result.succeeded ? Use::Succeeded : Use::Failed;
    }

    // The upper half of a wooden door passes the click on to the lower half.
    bool JavaInteraction::upperDoorAlone(java::GameSession& live, const glm::ivec3& at) const {
        constexpr int upperHalf = 8;
        const uint16_t clicked = stateAt(live, at);
        const int id = BlockId(clicked);
        return physics::java189::Door(id) && id != physics::block::IronDoor &&
               (BlockMeta(clicked) & upperHalf) != 0 &&
               BlockId(stateAt(live, at - glm::ivec3(0, 1, 0))) != id;
    }

    bool JavaInteraction::activates(java::GameSession& live, const java::Slot& held,
                                    const glm::ivec3& at) const {
        const bool emptyHands =
            java::Empty(live.javaInventory.HeldStack()) &&
            (!live.Rules().offhand || java::Empty(live.javaInventory.PlayerStack(kOffhandSlot)));
        if (services.player.Sneaking() && !emptyHands) {
            return false;
        }
        if (version != java::Version::Release1201 && upperDoorAlone(live, at)) {
            return false;
        }
        BlockEntity contents;
        const bool known = live.BlockEntities().Get(at.x, at.y, at.z, contents);
        return rules.BlockActivates(stateAt(live, at), held.id, held.damage, mayBuild(live),
                                    SessionGameMode(live) == ui::GameMode::Creative, known,
                                    !known || potIsEmpty(contents));
    }

    JavaInteraction::Use JavaInteraction::useOnBlock(java::GameSession& live, const java::Slot& held,
                                                     const BlockUse& use, bool offhand) {
        const glm::ivec3 at = use.at;
        if (!insideBorder(live, at)) {
            return Use::Failed;
        }
        const bool spectator = SessionGameMode(live) == ui::GameMode::Spectator;
        const bool activated = !spectator && activates(live, held, at);
        if (activated && BlockId(stateAt(live, at)) == physics::block::CommandBlock) {
            live.javaScreens.OpenCommandBlock(at.x, at.y, at.z);
        }
        if (activated) {
            activate(live, held, at);
        }
        if (!spectator && !activated && !mayPlace(live, held, use)) {
            return Use::Failed;
        }
        if (!live.javaPlayer.SendBlockPlacement(at.x, at.y, at.z, use.face, use.hit.x, use.hit.y, use.hit.z,
                                                offhand)) {
            return Use::Failed;
        }
        if (activated || spectator) {
            return Use::Succeeded;
        }
        return java::Empty(held) ? Use::Failed : useOn(live, held, use, offhand);
    }

    bool JavaInteraction::useOnEntity(java::GameSession& live, const java::Slot& held, bool offhand) {
        const auto& aim = hands.aimHit;
        entity::Entity target;
        if (!live.Entities().Find(aim.entity, target) ||
            services.dispatchModInteract(abi::InteractKind::InteractEntity, 0, 0, 0, 0, aim.entity)) {
            return false;
        }
        const glm::vec3 hit(aim.point - target.pos);
        live.javaPlayer.SendInteractAt(aim.entity, hit.x, hit.y, hit.z, offhand);
        const auto mode = SessionGameMode(live);
        const bool spectator = mode == ui::GameMode::Spectator;
        // Only a marker armor stand has no box, and it ignores the click.
        if (!spectator && target.type == "minecraft:armor_stand" && target.boxWidth > 0.0f) {
            return true;
        }
        live.javaPlayer.SendInteract(aim.entity, offhand);
        constexpr int commandBlockMinecart = 6;
        if (mode == ui::GameMode::Creative && target.type == "minecraft:minecart" &&
            target.variant == commandBlockMinecart) {
            live.javaScreens.OpenCommandMinecart(aim.entity);
        }
        const auto& stack = services.player.Equipped().inHand(offhand);
        return InteractSucceeds(target.type, target.isPlayer, (target.flags & entity::flag::Baby) != 0,
                                services.player.Sneaking(), target.variant, held.id,
                                !stack.customName.empty(), spectator);
    }

    bool JavaInteraction::useHeld(java::GameSession& live, const java::Slot& held, bool offhand) {
        const auto& stack = services.player.Equipped().inHand(offhand);
        if (!live.javaPlayer.SendUseItem(offhand) || live.Cooldowns().UseOnCooldown(stack.name)) {
            return false;
        }
        const bool creative = SessionGameMode(live) == ui::GameMode::Creative;
        const int slots = live.Rules().offhand ? kOffhandSlot + 1 : kOffhandSlot;
        bool hasArrow = false;
        for (int slot = kFirstInventorySlot; slot < slots && !hasArrow; ++slot) {
            hasArrow = rules.item(live.javaInventory.PlayerStack(slot).id).arrow;
        }
        const auto& vitals = live.Player().vitals;
        constexpr int fullHunger = 20;
        const int hunger = vitals.known ? static_cast<int>(vitals.hunger) : fullHunger;
        const bool starts = rules.StartsUsing(held.id, held.damage, hunger, live.javaPlayer.Invulnerable(),
                                              creative, hasArrow);
        if (starts) {
            beginUse(live, offhand, kUseUntilReleased);
        }
        if (rules.ThrowsOnClient(held.id, held.damage, creative)) {
            live.javaInventory.AdjustHeldCount(-1, offhand);
        }
        if (held.id == physics::item::FishingRod) {
            swing(live, offhand);
        }
        if (held.id == physics::item::WritableBook && !offhand) {
            live.OpenHeldBook();
        }
        return starts || rules.AirUseSucceeds(held.id, live.Player().ServerGliding());
    }
}
