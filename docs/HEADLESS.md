# Headless Perlin and developer automation (API revision 4)

Use a desktop build of Perlin linked against API revision 4. `--headless` is not `--hidden`: the SDL video subsystem and native window are not created. Rendering uses Conduit's offscreen texture and the normal gameplay, resource-pack, replay, and plugin pipeline. A usable GPU backend (or compatible software graphics driver) is still required. Mobile and web launch flags are not supported. GUI-only native services (clipboard, file dialogs, browser launch) are disabled; sign-in codes are logged rather than opening a browser. Accept the EULA explicitly on new profiles. Mods remain sandboxed and require the usual permissions and approvals.

## Command line

```sh
perlin --headless --offline --accept-eula --control-port 39000
perlin --headless --offline --accept-eula --join 127.0.0.1:19132 --control-port 39000
perlin --headless --offline --accept-eula --control-port 39000 --world /path/to/world
perlin --headless --offline --accept-eula --control-port 39000 --size 1920x1080 --world /path/to/world
perlin --headless --offline --accept-eula --replay clip.perlinreplay --export-config job.json --headless-timeout 3600
```

Use `--export` for default MP4 settings (requires FFmpeg), or a JSON settings file for a specific format. `--keep-running` preserves the process after a successful export; without it the process exits after encoding finishes. Exit codes: 0 success or requested shutdown, 1 startup/export failure, 2 invalid CLI arguments/settings file, 124 headless timeout (measured from first render frame). When opening a replay without an export the process continues until shutdown. A fresh profile may still need normal assets and resource packs; `--offline` disables account login, not network downloads. Use `PERLIN_DATA_DIR` to isolate multiple worker processes; choose unique control ports and output folders. Example job:

```json
{
  "container": "png",
  "width": 1280,
  "height": 720,
  "fps": 30,
  "ssaa": 1,
  "hideGui": true,
  "range": 0,
  "outputDir": "exports",
  "nameTemplate": "{replay}_{date}"
}
```

`--size <WxH>` sets the offscreen render size of a headless run (default 1280x720; each side 64 to 16384), so `/frame` captures and replay exports come out at that size. In a windowed run it is the window's initial size and takes precedence over `PERLIN_WINDOW_SIZE`. An invalid value exits with status 2.

`--world <dir>` opens a Bedrock world folder (one holding `level.dat` and `db/`) in singleplayer at startup, at the point where `--join` would connect, with no menu clicks. It works with `--headless`, `--hidden` and a normal window. The world opens exactly as the world list's Play button opens one: the embedded Perlite server reads the seed, game mode, difficulty and cheats setting from its `level.dat`, nothing is regenerated, and changes are saved into the folder. Perlite only opens worlds under its own data directory, so Perlin reaches the folder through a symbolic link in `<data>/linked-worlds/<hash>/worlds/world`; on Windows that needs Developer Mode or the right to create symbolic links. A missing folder, a folder without `level.dat` or `db/`, or a combination with `--join`, `--join-lan`, `--replay`, `--export` or `--benchmark` exits with status 2. Shutting down (`{"op":"shutdown"}` on `/command`, or closing the window) saves the world and closes its LevelDB before the process exits, so another program can write the folder afterwards. Wait for `/state` to report `connected` and `initialized` before reading frames:

```sh
perlin --headless --offline --accept-eula --control-port 39000 --world ~/worlds/test &
# read the token from the "[control]" log line
curl -H "X-Perlin-Token: $TOKEN" http://127.0.0.1:39000/state
curl -H "X-Perlin-Token: $TOKEN" http://127.0.0.1:39000/frame -o frame.jpg
curl -H "X-Perlin-Token: $TOKEN" -H "Content-Type: application/json" -d '{"op":"shutdown"}' http://127.0.0.1:39000/command
```

The JSON configuration uses the existing Replay Studio export format (see `ExportConfig.hpp`): `range: 0` whole, `1` in/out, `2` custom (`customStart`/`customEnd` in seconds). PNG sequences and builtin AVI do not require external FFmpeg. GPU support and resource availability determine render results. For a plugin-controlled job, open the replay, submit timeline changes, then start the export through `ReplaySubmit`; poll each ticket and status on later callbacks.

## HTTP and MCP

The existing developer server remains opt-in, loopback-only, token-protected, and bounded. Read the token printed at startup; pass `X-Perlin-Token` on every request. Do not expose this server to untrusted networks. Existing endpoints include `/state`, `/frame`, `/trace`, `/command` (including shutdown). Revision 4 adds:

- `POST /replay/submit` with JSON body: HTTP 202 and ticket. Action numbers match `ReplayAction` in `api/80_rev4.papi` (0 start record, 1 stop, 2 open, 3 close, 4 seek, 5 transport, 6 replace timeline, 7 save timeline, 8 export, 9 cancel, 10 marker).
- `GET /replay/result?ticket=1`: done/success/message/outputPath, 404 after eviction or for unknown tickets.
- `GET /replay/status`: recording, playback position/duration, export state and written/total frames, output and error paths/messages. Export state: 0 idle, 1 running, 2 succeeded, 3 failed, 4 cancelled.
- `GET /replay/timeline`: full camera, speed and time-of-day tracks.

HTTP uses the SDK's field names. All timeline and replay-action times are milliseconds. For example:

```sh
curl -H "X-Perlin-Token: $PERLIN_CONTROL_TOKEN" -H "Content-Type: application/json" \
  -d '{"action":2,"path":"clip.perlinreplay"}' http://127.0.0.1:39000/replay/submit
curl -H "X-Perlin-Token: $PERLIN_CONTROL_TOKEN" http://127.0.0.1:39000/replay/result?ticket=1
curl -H "X-Perlin-Token: $PERLIN_CONTROL_TOKEN" -H "Content-Type: application/json" \
  -d '{"action":8,"exportSettings":{"container":"png","width":1280,"height":720,"fps":30}}' http://127.0.0.1:39000/replay/submit
```

The supplied `tools/perlin_mcp.py` is a dependency-free MCP stdio bridge. Start Perlin separately, then configure an MCP host to launch `python /absolute/path/to/tools/perlin_mcp.py` with `PERLIN_CONTROL_PORT=39000` and `PERLIN_CONTROL_TOKEN=<startup token>` in its environment. It offers seven tools: state, frame, command, replay_submit, replay_result, replay_status, replay_timeline. It does not start a remote listener or discover credentials. Retain the authenticated local boundary. Use the existing `/command` API for game input and shutdown. MCP handshake/tool listing has been tested independently; the full client/MCP integration needs a running native build.

## WASM SDK

`perlin-api` revision 4 exposes `perlin::api::replay_submit`, `replay_result`, `replay_status`, `replay_timeline_get`, `local_actor_spawn`, `local_actor_update`, `local_actor_get`, `local_actor_remove`, `local_actor_list`, and `client_headless`. Replay commands are accepted into a bounded queue and execute at a frame boundary; ticket acceptance is not successful completion. Poll from subsequent callbacks instead of blocking the render thread. See the API repository's `docs/AUTOMATION.md` for usage. Headless-capable plugins should test `client_headless()` and avoid native dialog/clipboard operations.

## Compatibility and test status

The schema remains ABI major 1, revision 4. Existing opcodes and event IDs are unchanged. Perlite requires no change for these client-only operations. Compile client and SDK together; if singleplayer is enabled pass the matching existing Perlite source via `PERLITE_SOURCE_DIR`.

SDK's nine tests passed with GCC 14, including code generation and the frozen ABI compatibility check. Both the local actor binary codec and replay HTTP JSON codec standalone tests passed. The MCP initialization/tools-list smoke test passed. Native client configuration was attempted but blocked while fetching the pinned `mcbe_shaders` archive from GitHub. The full client executable, actual GPU/headless export, replay archive integration, resource-pack visuals, and live MCP interaction have not been end-to-end verified in this environment. `PERLIN_BUILD_TESTS=ON` includes the new codec tests and extended replay selftest for subsequent native builds.
