# Gameplay: crafting, durability, held items and combat

Base: `perlite-gameplay-inventory-fixes.zip`. This revision is a gameplay-focused continuation, not a new terrain parity measurement.

## Changes

- Inventory stack requests: validate positive stack IDs against live stacks (including empty destinations), distinguish the virtual output of each crafting station, validate the full manually placed shapeless grid and each ingredient count, and keep automatic recipe ingredient matching separate.
- Enchanting: resolve the selected offer's actual seed-based option index, verify that the offer belongs to the current item and seed, and charge the correct lapis/level cost.
- Mining: acknowledge `MineBlock` with the server's current tool and durability; do not apply tool wear a second time or change the stack ID for a read-only acknowledgement.
- Rejecting/replaying stack requests now resynchronizes the player inventory, cursor, station inputs and persistent open container. Closing windows returns cursor and crafting items to the inventory and drops overflow, rather than discarding them. Stale window closes do not close a different active container.
- Bow ammunition and durability are committed only after projectile spawning succeeds. Preserve the recovered arrow's item and auxiliary metadata; Infinity applies only to plain arrows. Arrow metadata preservation does not implement all tipped-arrow effects.
- Player melee damage uses the plugin-adjusted value, applies knockback/fire-aspect, and respects the PvP rule for arrows and thrown projectiles (including when their owner is not currently in the dimension). Shield damage uses the actual raised hand. Lethal non-void/non-kill damage can consume a held totem and grant the survival effects.
- Replace Java-style armor toughness damage reduction for players with Bedrock armor-point reduction, and add the protection enchantment factors and Breach adjustment. Mace bonus includes Density, rejects slow-falling smash attempts, and resets fall distance on a successful smash. Movement accumulates the last descending collision segment and clears fall distance on teleports; invalid auth input is rejected before interacting with inventory/world.

Armor, protection and mace rules reference the Minecraft Wiki pages https://minecraft.wiki/w/Armor, https://minecraft.wiki/w/Protection and https://minecraft.wiki/w/Mace. These are behavior references, not a BDS combat capture.

## Verification performed

- GCC 14/C++23 standalone compile and run of `server_gameplay_rules_test`: zero failures; new armor, protection and mace calculations plus existing protocol, placement/pickup/inventory cases.
- GCC 14/C++23 standalone compile and run of `server_crafting_rules_test` with the checked-in fallback catalog: 982 crafting/station recipes loaded, zero test failures.
- Same test with the locally imported BDS 1.26.66.1 behavior pack: 1,062 crafting + 291 station recipes loaded, 130 cooking recipes, zero test failures for the selected cases. The offline importer still reports 296 rejected recipe definitions and 34 unsupported/deprecated definitions with this offline block/item catalog; this does not demonstrate all recipes work.
- Previous creative catalog executable replayed on unchanged data: 1,805 entries and 120 groups passed.
- Six edited full-server translation units passed a GCC syntax-only check against actual regenerated protocol headers and a temporary interface-only substitute for the unavailable plugin SDK. The substitute was not linked, executed, or included in the archive. This check cannot establish SDK compatibility.
- Added full-server loopback checks for MineBlock acknowledgement, cursor recovery and totem survival to `server_inventory_sync_test`. These require the actual server build and have not been executed.

## Limits

The environment could not resolve the pinned SDK download host. Full server linking, Windows CI, live-client testing, and BDS packet/combat comparison were not available. This is not verified complete gameplay parity. Combat damage rounding, advanced mace knockback/wind burst, crossbows, thrown tridents, wind charges, tipped-arrow effects, many entities and remaining recipes require additional implementation/verification. Previous terrain generator sources and reference fixtures are unchanged; previous terrain accuracy measurements are historical, not newly replayed.
