# Gameplay: ranged weapons, thrown tridents and projectile effects

Base: `perlite-gameplay-crafting-combat.zip` (665 source/archive files). No terrain files were edited in this revision.

## Implementation

- Crossbows: validate the active hand and stack identity during loading; consume one arrow only on successful completion; store charged ammunition using the Bedrock `chargedItem` NBT field; preserve unrelated item tags; implement Quick Charge, arrow Multishot, Piercing and a release/firing latch. Durability and charge changes follow projectile creation. The three-arrow pattern permits recovery of only the central arrow.
- Tridents: hold/release timing, durability checks, Unbreaking-aware wear, a carried copy of the actual named/enchanted item, wet-target Impaling, Loyalty return and water-only Riptide. Recover the actual thrown item rather than generating an unrelated default stack. Return waits if the inventory is full. Preserve recoverable thrown tridents in an optional `ThrownTridents` list in existing actor saves, including the account owner, item NBT, position, velocity, age, and stuck/return/spent state; do not persist creative copies. Resolve owner identity on reconnect. The serialization regression is not a full server restart test.
- Wind charges: dedicated projectile, ten-tick cooldown, radial impulse and direct-hit damage, no terrain damage; track launch height for protected descent. Clear transient launch state on game-mode, dimension, teleport and death transitions.
- Tipped arrows and splash potions: share the existing potion auxiliary-data table, include metadata before projectile spawn, apply player effects, preserve recoverable arrow aux and clear it after the stuck-arrow timeout. Splash uses distance-scaled player effects. Harmful splash, direct projectile damage, and player wind impulses respect the PvP rule.
- Projectile physics: distinguish wind, thrown trident and splash trajectories, account for dimension height, and track pierced entity IDs to avoid re-hitting a target. Reject nonfinite spawn inputs. The collision, damage, cooldown and motion constants remain approximations until measured against BDS.

Behavior references (not direct BDS capture measurements): https://minecraft.wiki/w/Crossbow, https://minecraft.wiki/w/Trident, https://minecraft.wiki/w/Loyalty, https://minecraft.wiki/w/Wind_Charge, https://minecraft.wiki/w/Arrow, https://minecraft.wiki/w/Splash_Potion.

## Verification

- GCC C++23 standalone tests against actual inventory, NBT, catalog, recipes and generated protocol code, with an offline logging substitute: `server_ranged_rules_test`, `server_gameplay_rules_test`, `server_crafting_rules_test`, `server_creative_test` all passed. Ranged tests cover charged-item save/load, unrelated NBT preservation, duplicate load rejection, creative and offhand ammunition, Quick Charge, Multishot/Piercing selection, potion metadata, wind impulse/fall-height math, and thrown-trident serialization (including invalid record rejection).
- 982 built-in crafting and station recipes loaded; 1,805 creative entries and 120 groups verified. These are selected test coverage, not proof of all gameplay mechanics.
- Ten affected server translation units checked individually using GCC syntax-only mode and regenerated protocol headers with an interface-only substitute for the unavailable SDK. The final syntax pass reached ActorPersistence without errors; that last translation unit was independently rechecked successfully. Neither a full server link nor actual SDK compatibility was established. Temporary substitutes and generated build objects are excluded from the archive.
- GitHub DNS resolution failed for the pinned external SDK; no full Windows build or live Bedrock session was verified.
- Prior world-generation measurements remain historical; the generator sources and BDS fixtures are unchanged, not newly benchmarked.

## Remaining limitations

Crossbow firework ammunition, Channeling and rain-aware Riptide/Impaling, exact Riptide collisions and motion, wind-triggered switches and doors, exact BDS wind exposure and damage, full mob/lingering potion effects, newer potion-effect mechanics, client animation/packet ordering, and full projectile integration and restart/reconnect tests are outstanding. Arrow auxiliary data is preserved but arbitrary custom arrow NBT is not fully carried through a projectile. Normal item-drop persistence and crash-atomic transfer between player and actor saves are not established by the trident serializer. The arrow/trident timing and projectile mechanics have not been compared against a BDS gameplay capture. Previous recipe importer rejections and world-generation discrepancies remain open. No claim of complete Bedrock gameplay parity.
