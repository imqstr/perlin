# JSON UI engine — known gaps

Issues found while wiring the engine into Perlin. Each entry names the reproducer, the
expected behaviour and the file that owns the fix.

Both gaps below are fixed. Each is covered by a check in `tests/ui_engine_selftest.cpp` that fails
on the unfixed engine.

- **G1. A controller binding that writes `visible` did not remove the control's geometry.** Fixed:
  the property-expression slot was compiled as a `View` slot (`mSource = owner`), so
  `BindingSystem::evaluateLocal` read the control's own authored value back into itself and the
  controller was never asked; it is now a `Global` slot, so the value reaches
  `ControlTree::setProperty`, which sets `mLayoutDirty`/`mDrawDirty` and makes `ScreenDraw::update`
  drop the control's cached pieces (and restore them when the value flips back).
- **G2. Shorthand `"visible": "#name"` did not reach the controller.** Fixed: the `node.mExpressions`
  loop in `json/bindings/BindingCompile.cpp` now emits a controller slot whose target is the
  authored property, exactly like the explicit `bindings` record; `mExpressions` itself already
  survived inheritance, so `json/defs/DefResolver.cpp` and `json/defs/DefMerger.cpp` needed no
  change.

## Harness

`/home/qstr/TuxTools/.ref/testbuild` builds the engine, the host bridge and the test in about ten
seconds, without the rest of the client:

```
cmake -S /home/qstr/TuxTools/.ref/testbuild -B /home/qstr/TuxTools/.ref/testbuild/build -G Ninja
cmake --build /home/qstr/TuxTools/.ref/testbuild/build -j 4
/home/qstr/TuxTools/.ref/testbuild/build/ui_engine_selftest
```

It links `tests/ui_engine_selftest.cpp`, `engine_host/EngineHost.cpp`, `engine_host/EngineData.cpp`,
`util/JsonValue.cpp`, the engine library and a small `stb_truetype` implementation object.

## Defects found by review after the first round

Fixed while reading the bridge, each with the reason it mattered:

- **Solid fills and gradients were dropped.** `PerlinUiBackend::submit` resolved every quad through
  the texture page table, so a solid (sample mode `Solid`, no page) was skipped — panels and
  gradients would have vanished. The backend now samples a one-texel white texture for solids; a
  two-stop gradient already carries both colours in its expanded corner tints, so the same texel
  reproduces it exactly. Covered by a `gradient_renderer` control in `ui_engine_selftest`.
- **`Vertices` and `Instances` shared a stride.** Both are 48 bytes today, so nothing broke, but the
  backend also decoded an instance buffer as if it held expanded vertices. `strideOf` now reports
  the real per-kind record, and `submit` skips instance buffers outright rather than misreading them.
- **Font page textures leaked.** `EngineAssets::invalidate()` walked the decode cache, but font pages
  are registered without ever entering it, so their GPU textures were never freed. It now walks the
  page map.
- **`readDirectoryLayer` could drop `ui/` entirely.** It collected a fixed number of walked files and
  filtered afterwards, so a pack root with tens of thousands of textures exhausted the budget before
  the walk reached `ui/`. It now filters during the walk.
- **Job handles were invalidated on retirement.** `InlineJobs` erased completed entries from a vector,
  which shifted every later handle; a handle the glyph atlas still held could then report the wrong
  job as done. Completed jobs now retire from the front of a deque with a base offset, so handles
  stay stable.
- **`push` could not report an unauthored screen.** `UiSystem` gained `hasScreen` and
  `contentPublished`; `EngineRuntime::push` returns the zero id for a name the published content does
  not define, while still allowing a push to precede publication.
- **Collection lengths never resolved.** `EngineScreenLogic::readBinding` returned early for
  collection-detail bindings, so `#collection_length` — an ordinary global whose record names the
  collection — was never answered and collection-backed content produced no rows. It is now answered
  from the provider's row count.
- **Viewport origin was ignored for pointer input.** `EngineInput` divided framebuffer pixels by the
  GUI scale but dropped the origin, so a split-screen viewport would have received positions from
  the wrong corner.

## Known limitation: structured controller values

`IScreenLogic::readBinding` carries `UiValue`, which is scalar only (bool, integer, double, text).
A controller therefore cannot hand the engine a structured array or object directly. The engine
covers this for two fields by decoding text: `#hotbar_items_json` and `#bundle_items_json` accept one
bounded JSON array document, and `#item_renderer_data` accepts a structured object or an opaque
scalar.

Consequence for Perlin: `LegacyData` answers `#hotbar_items` as a collection, which the engine's
hotbar renderer cannot consume — it expects the structured array. Collection rows still work for grid
controls. `HudEngineData` now answers `#hotbar_items_json` with a nine-record envelope rebuilt only
when a slot changes, so the engine HUD draws the real hotbar. For any other provider the fix is the
same:

- answer `#hotbar_items_json` / `#bundle_items_json` with a JSON array of item-key records
  (`#item_identifier`, `#item_variant`, `#item_count`, `#item_enchanted`, optional
  `#preview_subject`, `#preview_yaw`, `#preview_pitch`, optional `#icon_x/y/width/height`), or
- keep the collection and use a grid control instead of the built-in hotbar renderer.

The engine's `BindingSystem` text encoding defaults to `Literal`, so a JSON-looking string is *not*
parsed implicitly; only the explicit `_json` fields above are. Do not switch the encoding globally —
ordinary item strings that happen to look like JSON must stay literal.

## Realms: join works, transport drops later

Verified from a live session log (`~/.local/share/Perlin/perlin.log`):

```
[perlin] connecting to e45315e5-... transport=nethernet
[nethernet] ICE state 3 (completed)     <-- ICE finished
[nethernet] ReliableDataChannel open
[perlin] connected via NetherNet
[bedrock] StartGame spawn=(52.5,72.62,100.5)
[bedrock] SetLocalPlayerAsInitialized
[ui] hud built: 1077 controls from 217 files
[chunk] stats: levelChunks=140 ... subChunksApplied=1111 failed=0
```

So a Realm join completes: handshake, resource packs, start game, spawn, 140 chunks, HUD. The
remaining failure is a *later* drop:

```
[nethernet] ICE state 4 (failed)
[nethernet] peer state 4 (failed)
[net] CONNECTION LOST (transport closed) state=5 lastError=''
```

No `disconnect` packet from the server preceded it, so this is the ICE association failing, not the
Realm asking the client to leave. Two things are true about it:

- `signals->failed` is set by the peer-state callback and is never cleared, so once ICE fails the
  session can never recover even if the association would have re-established.
- The transport has no keepalive of its own; Bedrock's traffic is what holds the association open,
  and a quiet moment lets it lapse.

The first consequence is now decoupled: an ICE failure is logged but no longer reported as the peer
dying, since only the peer state governs teardown. Reconnection (re-gathering candidates and
renegotiating) still has to be implemented at the session layer, because libdatachannel exposes no
ICE restart; the join path would have to be re-run with a fresh peer on the same lease.
