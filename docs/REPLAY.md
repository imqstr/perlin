# Perlin replays

* **Record**: pause menu -> *Start Replay* / *Stop Replay* (side by side; the inactive one is locked). Recording can start mid-game: the world, entities and players are reconstructed from a state cache. Files go to `<data dir>/replays/*.perlinreplay` (a zip: `metadata.json`, `chunk_N.bin`, optional `thumbnail.png`, `editor.json`). Drop a `.perlinreplay` on the window to import it.
* **Play**: title screen -> *Replays*. Opens Replay Studio directly. See the workspace section below for controls.
* **Keyframes** (Studio -> Keys): camera path (position, rotation, roll, FOV), playback speed (timelapse/slow motion), time of day (with freeze). Smooth, linear, hold and ease interpolation. Stored in `editor.json` inside the replay.
* **Export** (Studio -> Export): any resolution up to 16384, any frame rate (e.g. `23.976`, `30000/1001`, `144`), 1-4x supersampling, range (whole / in-out / custom), hide GUI, file name template, output folder, screenshot, queue. Video is encoded by FFmpeg libraries linked into Perlin. No separate executable is shipped or needed for normal video exports. Formats: MP4, MKV, WebM, MOV, AVI, MXF, TS, FLV, OGV, GIF, WebP, APNG and PNG/JPEG/BMP/TIFF/EXR/WebP sequences, plus *Custom* where any ffmpeg encoder/muxer/extension/extra arguments can be typed in. PNG sequences work without ffmpeg.

## FFmpeg and platform encoders

Every release target uses the pinned FFmpeg 7.1.6 library-only SDK. No `ffmpeg`, `ffmpeg.exe`, `ffprobe`, or `ffplay` is built or packaged. The build cache is keyed by target ABI, SDK, compiler, runtime and configuration. End users do not compile FFmpeg. Use a clean installation directory when replacing a release that previously bundled an executable. Windows builds use the matching MSVC developer environment plus MSYS2 (`make`, `diffutils` and optionally NASM; set `PERLIN_MSYS2_ROOT` if needed); a prebuilt matching static SDK can be supplied through `FFMPEG_ROOT`. Visual Studio multi-configuration builds also prepare a separate Debug CRT SDK (`FFMPEG_ROOT_DEBUG` if supplied manually). Use a Release Ninja preset to build just one SDK.

The native CI jobs restore the most recent compatible FFmpeg SDK cache, independently of game source changes. A new SDK is saved only after its build and link preflight succeed. The builder serializes simultaneous requests for the same SDK and source download. Android's static FFmpeg archives are localized inside `libmain.so` to permit direct NEON transform relocations without exporting FFmpeg internals or disabling ARM SIMD. All Android ABIs undergo a shared-library link probe before the SDK can be cached.

Desktop Windows enables Media Foundation encoding; Apple uses VideoToolbox and Android uses MediaCodec where supported. Xbox uses a minimal WindowsStore software encoder build. The encoder list depends on the compiled SDK; not all codecs are available on every device. If an encoder cannot initialize, choose another supported encoder or format. PNG sequences and explicitly selected legacy AVI work without FFmpeg. The compact SDK does not include GPL or nonfree encoders.

The current multi-input media graph still uses an **optional** external FFmpeg installation on desktop (`<data dir>/ffmpeg/ffmpeg(.exe)` or PATH). Only exports with imported image, video or audio tracks use it; normal replay exports do not even probe for the external program when built-in FFmpeg is present. The Windows Advanced tab offers an explicit optional download. Imported media is not supported by the embedded encoder yet; exports report that limitation instead of dropping layers.

FFmpeg is LGPL 2.1 or later. When distributing statically linked Perlin releases, provide the corresponding FFmpeg source, its build configuration, license notices, and a practical way to relink Perlin against a modified FFmpeg (e.g. compatible relinkable objects or another LGPL-compliant method). See https://ffmpeg.org/legal.html. The SDK contains license and build-recipe notices; these alone are not a complete release compliance package.

## Smooth rewinding, skins and server packs

- **Rewinding never rebuilds terrain.** While a replay plays, the world keeps a per-second undo log (up to 768 MB). Seeking backwards rolls the loaded chunks back to that second and keeps every chunk already meshed; chunks that only exist later in the replay are simply kept. Only if the undo log no longer reaches that far (very long replays) or the dimension changed does Perlin fall back to rebuilding the world from the nearest snapshot.
- **Seeking forwards** just applies the packets in between faster; there is no restart.
- **Recorded player**: drawn standing on the ground (recorded positions are eye height) with movement and rotation interpolated between samples, wearing the skin from their PlayerList entry (updated by skin-change packets).
- **Server resource packs** in use when recording are stored inside the `.perlinreplay` (`packs/` + `packs.json`, including the pack content key) and are mounted when the replay opens, so it looks the same on any computer. Replays recorded before this change have no stored packs.
- **Mouse**: stays free in the replay; hold the right button or press Tab to capture it, Esc/Tab to release.

## Export speed and progress

- Frames are captured without waiting: the renderer keeps drawing the next frame while finished frames are scaled and encoded on a separate thread (memory is capped, so a slow encoder just throttles the renderer).
- VSync is switched off while exporting, and only the first frame waits for the world to be fully drawn; later frames wait one step.
- The default x264/x265 preset is now `veryfast` (change it under Advanced > Encoder preset).
- Progress is shown in its own small window ("Frame 12/300", a progress bar, percent, speed, time left, and a Cancel button; Esc also cancels) and in the main window's title. Nothing is drawn into the frames being captured, so there is no flicker and nothing can leak into the video. Platforms without that window fall back to an on-screen panel.
- Replay camera: WASD/Space/Shift fly with smooth acceleration, arrow keys turn, scroll changes speed, hold the right mouse button (or press Tab) to look with the mouse. The game HUD and HUD mods are hidden during replays.

## Replay Studio workspace

Opening a replay takes you directly into Studio, paused at the beginning. New projects open the **Start** inspector with a short guide; existing projects open **Keys**. Drag the top edge of the timeline or the left edge of the inspector to resize the docks. **Panel** hides the inspector. **Preview** (P) hides the editor. P or Esc restores it. From the editor, **Exit** or Esc saves the project and returns to the replay list. If the camera is captured or a drag is active, Esc releases it first. The Fit viewport displays the complete camera frame on supported GPU backends; Fill crops the existing full-window render. The editor uses its own DPI-aware scale, separate from gameplay GUI scale.

- Start by clicking the timeline ruler, holding RMB in the viewport to fly with WASD/Space/Shift, then releasing RMB and pressing K or **+ Key**. Move to a later time, create another pose and choose **Play camera path**. Export uses camera keys when present. Tab toggles mouse capture.
- **Keys** edits camera position, easing, FOV and roll; **Scene** controls HUD, entities, players, nametags, fog, weather and daylight. Speed and daylight tracks appear automatically when used, or select **Tracks** to show all tracks.
- Drag a key or clip to retime it; drag clip edges to trim it. Shift disables snapping. Wheel zooms the timeline, Shift+wheel pans, F/Fit shows the full timeline. Space plays/pauses, J/L seek five seconds, I/O define the export range, M adds a marker, Delete removes a selected key or clip.
- **Media** imports images, video and audio through a file picker on supported platforms or by dropping a file. Select a clip to change its position, size, trim or volume, split/duplicate/remove it, or change its stacking order. Media is composited at export, not yet in the live preview. Keep the replay's adjacent `.media` folder with the project.
- **Save** (Ctrl+S) persists the timeline, scene and export range. Undo/Redo (Ctrl+Z, Ctrl+Shift+Z or Ctrl+Y) cover timeline and scene edits, not recording metadata/markers. Export and Library save before leaving. The asterisk indicates unsaved work. Export defaults to In/Out when a range is set.

## Client-side actions (swings, mining, hotbar)

Besides the player's position, recordings now store the serverbound packets that show what the player *did*: arm swings (Animate), block actions inside PlayerAuthInput and PlayerAction (start / crack / continue / predict / stop / abort) and hotbar changes (MobEquipment). During playback they are decoded and acted out: the first-person hand swings, break cracks grow on the block being mined, hit particles and hit/break sounds play, and the selected hotbar slot follows the recording. Older replays only contain the position packets, so they show none of this. Seeking discards these events until the target time is reached.

Limits: mining speed is recomputed from the held item (haste, enchantments and effects are not known), and place/use animations rely on the recorded swing packets.

## Offscreen export

While exporting, the game is rendered into an offscreen target (the frame-generation target is reused) and that target is what gets captured. The window shows a copy of it with the progress panel drawn on top in its own last view, so the panel stays on screen the whole time and never appears in the video. Set `PERLIN_EXPORT_DIRECT=1` to go back to capturing the window directly (the panel then hides on captured frames).
