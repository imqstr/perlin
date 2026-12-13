# JSON UI engine

Perlin renders Bedrock-authored `ui/*.json` screens through a component that lives in
`src/client/ui/engine/`. The component is self-contained: it parses and merges definitions,
builds control trees, evaluates bindings and expressions, lays out, animates, routes input and
emits an ordered list of draw records. It knows nothing about Perlin. Everything that connects
it to the game lives in `src/client/ui/engine_host/`.

## Layers

| Layer | Directory | Responsibility |
| --- | --- | --- |
| Engine | `src/client/ui/engine/` | Definition merge, control construction, expressions, layout, text, animation, input, custom renderers, draw batching |
| Content | `src/client/ui/engine/content/` | Pack byte ingestion, font metadata and page decoding, language merge |
| Host | `src/client/ui/engine_host/` | Render backend, texture bridging, host services, screen data adapters, runtime ownership |

The engine's public entry points are small on purpose:

```cpp
engine::UiSystem system{services};
system.setContent({documents, fonts, strings});   // published at the next frame boundary
auto id = system.pushScreen("hud.hud_screen", std::move(controller));
system.input(events);
system.update({extent, guiScale, timeSeconds, deltaSeconds, hudSnapshot, globals});
system.popScreen(id);
```

`EngineRuntime` (host layer) owns that lifecycle for one viewport: it builds content from the
mounted packs, publishes globals and the text environment, and forwards frames. Two drivers use it:

| Driver | File | Purpose |
| --- | --- | --- |
| `EngineScreens` | `engine_host/EngineScreens.{hpp,cpp}` | One runtime for the JSON screen stack: content from the mounted packs, push/pop, input, per-frame update |
| `HudEngine` | `engine_host/HudEngine.{hpp,cpp}` | The in-game HUD, behind `PERLIN_ENGINE_HUD` (default off) |

Both take the renderer, the client's image store and the pack stack by reference; neither looks a
global up. A runtime is rebuilt when content is republished, because its asset service holds GPU
textures decoded from the files that just changed.

## Frame flow

1. `PerlinUiBackend` records the extent and GUI scale from `submit`.
2. `UiSystem::update` advances content publication, ticks controllers, updates bindings and
   factory rows, routes queued input, then lays out and emits.
3. `PerlinUiBackend::submit` receives the layers. Because the backend advertises no GPU quad
   expansion, the draw builder writes four vertices per quad; `submit` gathers the runs that share
   a texture, scissor and material into one frame mesh and hands it to `RenderContext::UiSubmit`
   with the GUI scale in the model matrix and the clip bounds as a scissor rectangle. Solid fills
   and gradients carry colour only and sample a one-texel white texture.
4. `ScreenDraw` retains geometry between frames: unchanged controls are rewritten in place, not
   re-emitted.

## Backend capabilities

Perlin advertises no bindless texture table, no GPU animation and no GPU quad expansion, so the
engine bakes animation and quad expansion on the CPU and splits draw runs per texture page. Clip
rectangles arrive as a table and are converted into scissor state. When the renderer grows a
shader-side clip/animation path, flip the corresponding `UiBackendFeatures` flags; nothing else
has to change.

Textures reach the backend through two namespaces. Content textures use the page word the engine
assigns when it meets a `UiTextureInfo`, and engine-created texture arrays use `base + slice`.
`PerlinUiBackend::page` and `createTextureArray` keep both live, and `destroy` retires them.

## Host services

Seven services are supplied by Perlin:

- `IUiAssets`: pack-relative image lookup through `UiAssets`, premultiplied upload, nine-slice
  metadata from the texture sidecar, and font page registration.
- `IUiJobs`: inline queue drained once per frame. Glyph generation and document work are bounded,
  so a dedicated thread pool buys nothing and costs lifetime complexity.
- `IUiSoundSink`: forwards to the audio system.
- `IUiEventSink`: optional hooks for script-facing draw callbacks. Unset hooks report no interest.
- `IPreviewRenderService`: Perlin draws model previews with its own entity renderer, so this
  service only reports the tickets the host already produced.
- `IItemIconService`: item key to page address and normalized UVs.
- `IUiRenderBackend`: the adapter described above.

## Content

`collectPackLayers` walks `TexturePack` layer by layer and gathers `ui/*.json`, `font/**` and
`texts/*.lang` with `AssetRead`. `buildEngineContent` then builds the document set, the font data
(decoding bitmap pages through `UiAssets` so cell dimensions and occupancy are real) and the merged
string table. The result is immutable and published together with the next frame, so a pack reload
never tears a half-built screen.

Bitmap pages that cannot be decoded are simply absent; the engine falls back to the declared face
list and finally to a built-in sheet.

## Text

Glyphs come from three sources: authored bitmap pages, MSDF pages shipped by packs, and TrueType
faces. TrueType outlines are rasterized with `stb_truetype` into 64x64 cells, uploaded as
premultiplied coverage, and drawn as smoothed bitmap quads. That keeps the engine free of a
FreeType/msdfgen dependency while preserving the authored cell geometry: the cell spans the
ascender-to-descender band, as Bedrock's own sheets do.

## Adding a screen

Implement `EngineData`: answer `global`, `collectionValue` and `factory` by the authored spelling,
fill `mNames` with every spelling the provider answers, then push the screen by name. Buttons
arrive in `event` with `mId` equal to the FNV-1a hash of the button's authored name, which the
provider resolves through its name table.

## What is wired today

| Surface | Path | State |
| --- | --- | --- |
| HUD | `hud.hud_screen` | Driven by `HudEngine` behind `PERLIN_ENGINE_HUD`; the old pipeline still runs and still presents, so the flag is a comparison switch, not a cutover |
| Authored screens | any `namespace.screen_name` | `EngineScreens::push` works and is covered by `engine_ui_selftest`; no client screen calls it yet |
| Forms, chest, title, pause | old pipeline | Unchanged |

`EngineScreens` is the seam for replacing the remaining screens. Each one needs an `EngineData`
provider (see below) and a controller that translates the engine's screen events into the game
action the old `OverlayScreen` callback performed.

## Remaining work to retire the old pipeline

1. **Screen controllers.** One `EngineData` per screen: title, pause, inventory/chest, forms,
   death, bed, book, credits, disconnect, loading, replay. Each answers its `#`/`$` bindings and
   maps `ScreenEventData::mId` (an FNV-1a hash of the authored button name) to the game action.
2. **Input.** `EngineInput` converts Perlin's queues into engine events; it needs to be called from
   the screen host and its pointer fed to cursor drawing.
3. **Presenters.** The overlay backend currently owns hover, click sounds and the exit animation
   (`DetachOverlay`/`SetExitOverlay`). The engine has its own screen stack and exit tracks, so
   those call sites move to `EngineScreens`.
4. **HUD cutover.** Once the engine HUD matches, `PERLIN_ENGINE_HUD` becomes the default and the
   old `Hud` document path is deleted.
5. **Delete the old implementation** (`JsonUi.cpp`, `JsonScreen.cpp`, `UiLibrary.cpp`, `SceneEmit*`,
   `UiLayout*`, `layout/*`, `draw/SceneView.cpp`, `UiExpr.cpp`, `UiBackend.cpp`) once nothing calls
   it. Keep `draw/Text.cpp`, `TenFont`, `UiAssets` and `Scene` where non-UI code still uses them.

## Tests

| Test | What it proves |
| --- | --- |
| `ui_engine_selftest` | The engine renders an authored pack held in memory: inheritance, binds, clipping, retention, solid fills, pop, texture arrays |
| `ui_engine_content_selftest` | Pack ingestion: layer priority, later-layer override, language merge, malformed-document reporting, missing directory |
| `engine_ui_selftest` | The same engine against the real Bedrock pack through Perlin's pack loader and image store: 184 documents, `hud.hud_screen` submits draw runs; skips when no pack is installed |
