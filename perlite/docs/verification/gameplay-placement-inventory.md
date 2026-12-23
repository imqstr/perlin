# Placement and authoritative inventory reconciliation

Base: perlite-bds-village-projection-acacia.zip. All earlier terrain generator
changes, original fixtures, benchmark tools and Windows coordinate assignment
fix are retained. This revision does not claim a new terrain parity score.

## Changes

- Resolve the placed block separately from the inventory item's protocol block
  hash. Added aliases for seeds, crops, berries, reeds, redstone, repeaters,
  comparators, tripwire, cocoa and standing signs. Harvested wheat and beetroot
  are not their growing crop blocks. Unknown or air mappings cannot consume a
  block as a successful placement.
- Check loaded chunks, dimension height, face, finite hit coordinates, reach,
  permission, obstruction, player collision, slab combinations and paired
  blocks before normal placement. Preview both halves to the existing support
  rules before committing. Correct predicted blocks and the active inventory
  slot on rejection. Paired placement and fluid behavior use the current
  dimension. These checks are not a replacement for exact Bedrock hit shapes.
- Keep stack IDs on direct count-only consumption and pickup merges; reject
  stale positive stack IDs and incorrect item/aux snapshots. Existing legacy
  empty-snapshot compatibility is retained. Offhand actions do not fall back to
  the main hand. Send active-hand slot updates to the correct window.
- Roll back rejected stack requests, including explicit drop actions cancelled
  by a plugin, before committing inventory changes. Preserve overflow items
  when returning them to a full inventory is impossible. Cache recent negative
  stack-request responses (bounded to 64) and reject repeated/out-of-order
  nonzero authoritative input ticks. Zero ticks remain supported for legacy
  and test input. This is not deduplication of all possible legacy transactions.
- Cancel pending use/break state on relevant selection and dimension changes;
  verify the stack identity during use. Correct the consumed-item event and
  consume throwable items only after successful projectile creation.
- Bucket operations validate supported types, permissions and resulting items;
  a failed fish spawn does not consume its bucket. TNT ignition checks entity
  creation and applies flint-and-steel durability. Dimension-aware chunk write
  guards reject out-of-range writes.

## Executed verification

- Regenerated protocol 2225 headers and six codec translation units from the
  existing protocol/bedrock-1.26.60.json using the repository protogen.
- Compiled the actual inventory, item NBT, stations, block catalog, registry,
  JSON, NBT codec, recipes and generated packet codec with GCC 14/C++23.
  A temporary external logging shim was used only to avoid the missing miniz
  dependency; it is not included in the source archive.
- `server_gameplay_rules_test data`: zero failures. Added stable stack ID,
  repeated consumption, pickup merge, wrong stack ID/metadata, offhand
  isolation, slot packet round-trip, known placement aliases, invalid item
  mapping and atomic failed-request/drop/transfer checks.
- `server_creative_test data`: all 1805 entries and 120 groups, wire round-trip,
  variants and reduced registry passed.
- Compiler syntax checks: ChunkManager.cpp and Session.hpp passed.

## Not verified

Full server/Windows CI, session/placement implementation linkage and live
Bedrock behavior remain unverified. Pinned external dependencies are absent
and fetching the Perlin API failed because GitHub could not be resolved. The
expanded `server_inventory_sync_test` loopback scenarios (placement, rejection,
actual outbound slot updates and offhand isolation) are included but not run.
The item disappearance reported by the user was not reproduced against a real
client. This is targeted gameplay repair, not full BDS gameplay parity. Exact
adventure CanPlaceOn, complete item/block-state mechanics, native collision,
all transport retries, crafting, combat and other systems still need live
integration coverage. No new BDS chunk capture or terrain benchmark was run.
