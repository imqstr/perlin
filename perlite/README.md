# Perlite

Minecraft: Bedrock Edition server software written in C++23. Perlite runs as a standalone dedicated server for regular Bedrock clients, and the [Perlin](../README.md) client embeds it for singleplayer worlds. Plugins are WebAssembly modules built against [perlin-api](https://github.com/theperlinproject/perlin-api), the same API Perlin's client plugins use.

Not affiliated with Mojang AB.

| Minecraft | Protocol |
|-----------|----------|
| 1.26.70   | 2259     |

## Downloads

The [nightly packages](https://github.com/theperlinproject/perlin/releases/tag/perlite-nightly) are built from the `main` branch for Windows, Linux, macOS and FreeBSD.

## Building

Needs CMake 3.28+, a C++23 compiler, Python 3, OpenSSL and zlib. CMake fetches missing dependencies automatically, or uses local checkouts via the options below. Run these commands at the root of the repository:

```sh
cmake -S perlite -B build/perlite -G Ninja
cmake --build build/perlite
ctest --test-dir build/perlite
./build/perlite/perlite --data run
```

| Option | Default | What it does |
|--------|---------|--------------|
| `PERLITE_NETHERNET` | ON | NetherNet transport (WebRTC), the only way Bedrock 26.60+ clients join. Required for standalone builds. OFF is supported only with `PERLITE_BUILD_EXE=OFF` for embedded-only hosts. Loopback is private to embedded singleplayer and local tests. |
| `PERLITE_LEVELDB` | ON (OFF on the web) | Save worlds in the Bedrock LevelDB format. |
| `PERLITE_EMBED` | OFF | Build `perlite_embed`, the server without a wasm runtime, for hosts that bring their own. |
| `PERLITE_BUILD_EXE`, `PERLITE_BUILD_SHARED`, `PERLITE_BUILD_TESTS` | ON at top level | The executable, the shared library with the C API, the tests. |

For an offline build, extract the dependencies separately from Perlite and pass their paths (replace the example paths with your own):

```sh
cmake -S perlite -B build/perlite -G Ninja \
  -DPERLIN_API_SOURCE_DIR=/deps/perlin-api \
  -DCPM_miniz_SOURCE=/deps/miniz \
  -DCPM_wasm3_SOURCE=/deps/wasm3 \
  -DCPM_leveldb_SOURCE=/deps/leveldb \
  -DCPM_libdatachannel_SOURCE=/deps/libdatachannel \
  -DPERLITE_MINECRAFT_DATA_DIR=/deps/minecraft-data/data/bedrock/1.26.60
cmake --build build/perlite
```

The libdatachannel checkout must be recursive (`v0.23.2`); the Minecraft-data revision is `68c9e840e127858e9548b0d477b992202120dfaa` (catalog hashes are verified). Other pinned revisions are in `cmake/PerliteDependencies.cmake`.

## Running

Perlite ships with a commented `server.properties` and reads it as it is: there are no questions on the first start. If the file is missing, the default one is written next to the server. Every setting has a comment above it saying what it does, and `./perlite --print-default-properties` prints the default file. The keys are the usual Bedrock server keys, plus a few `perlite-*` keys:

| Key | Default | |
|-----|---------|---|
| `enable-lan-visibility` | `true` | Answer NetherNet LAN discovery on UDP 7551 so the server shows under Friends > LAN Games and can be joined from there. |
| `network-encryption` | `true` | The encryption handshake on every non-local login. Over NetherNet the handshake is sent but the stream stays plain, since DTLS already encrypts it. |
| `texturepack-required` | `false` | Players must accept the server's packs. |
| `enable-packet-rate-limiter` | `true` | Drops clients that flood the server with packets. |
| `perlite-world-storage` | `leveldb` | `leveldb` saves the world in `worlds/<level-name>`; `none` keeps it in memory. |
| `perlite-autosave-seconds` | `300` | How often the world is saved; 0 saves only on stop and `/save`. |
| `perlite-generator` | `bedrock` | `bedrock` or `flat`. Legacy `vanilla` selects Bedrock, not Java terrain. Use a fresh world to avoid seams. |
| `perlite-plugin-dir`, `perlite-block-data-dir`, `perlite-flat-layers`, `perlite-ice-servers`, `perlite-ice-bind-address`, `perlite-auth-root-keys` | | Same as before the split; the old `perlin-*` spellings still load. |

### Ports and joining

Players join with the server's address and `server-port` (19132 by default): the client first sends an HTTP request over **TCP** to that port, then plays over **UDP** on `server-udp-ports` (also 19132 by default). Open both TCP and UDP for that port in your firewall and router. LAN discovery uses **UDP 7551** broadcasts, so it only works on the same subnet.

Connect to `127.0.0.1` or the machine's LAN address (for example `192.168.1.20`), never `0.0.0.0`: that is a "listen on every interface" address for `server-ip`, not one a client can reach.

NetherNet is the only public server transport. Legacy transport overrides do not enable RakNet. The server's NetherNet identity key lives in `nethernet-identity.pem` in the data folder. Keep and back it up securely: a new key makes every player confirm the server again on their next join. The LAN network ID is derived from the public key. An invalid or unreadable identity now stops NetherNet startup rather than replacing the key. See [BDS compatibility and validation](docs/BDS_COMPATIBILITY.md).

### Logs

The console and `logs/latest.log` use one line per event, `[HH:MM:SS] [thread/LEVEL]: message`: startup, the spawn area being prepared, players joining and leaving (with their address, entity id and position), commands players run, deaths, saves, and a warning when the server cannot keep up. On the next start the previous `latest.log` is compressed to `logs/YYYY-MM-DD-N.log.gz`. `debug-log-packets=true` adds the packet log.

### Vanilla data

Perlite no longer downloads, imports, or reads BDS vanilla behavior packs during server startup. Native gameplay code provides terrain feature placement, biome surfaces, mob spawn rules, block collision shapes, recipes, loot and procedural structures. The old BDS download and pack-location configuration settings no longer affect runtime generation. Existing downloaded packs are not deleted. The native rules are a coverage baseline, not exact Bedrock parity: in particular, structure layouts, loot, block shapes, mob properties and decoration need further comparison and refinement. New chunks in existing worlds may differ from previously generated terrain; back up your saves.

The pre-existing compiled protocol/gameplay tables and Java-derived dimension-generation data remain in use. No new Mojang asset files or BDS packs are bundled. The local reference importer and historical [BDS terrain verification](docs/verification/terrain-bds-1.26.66.1.md) remain development-only tools; their previous pack-assisted measurements do not establish the accuracy of the new standalone rules.

## Gameplay

Besides building, combat, mobs, containers, crafting and the commands, the world changes by itself around players: random ticks (the `randomtickspeed` game rule) grow crops, stems, sugar cane, cactus, berries, nether wart, cocoa, kelp and amethyst, turn saplings into trees, spread grass and mycelium, dry and wet farmland, decay leaves that lost their logs, and age copper. Digging in survival shows the crack animation to everyone nearby, and its speed follows the tool, Efficiency, Haste, Mining Fatigue, water and being in the air.

Other files in the data folder: `allowlist.json`, `permissions.json`, `banned-players.json`, `banned-ips.json`, `plugins/`, `resource_packs/` and `behavior_packs/` (folders, `.zip` or `.mcpack`, with an optional `<pack>.key` holding the content key).


## The C API

`include/perlite/perlite.h` creates a server, starts it on its own thread or ticks it from the host, runs console commands, and opens in-process loopback connections. Perlin's singleplayer uses it through `perlite_embed`. The `config_json` option overrides `server.properties` keys for an embedded server: `view_distance`, `max_view_distance`, `max_players`, `gamemode`, `seed`, `generator`, `block_data_dir`, `plugin_dir`, `max_threads`, `world_storage`, `level_name`, and `autosave_seconds`. The Bedrock item list a client needs to join is compiled in, so an embedded server needs no `data/bedrock` folder.
For embedded loopback worlds, `host_plugins` is an explicit array of objects with `id`, absolute WASM `path`, `manifest` (JSON text), and approved `permissions` (bitmask). Only manifests explicitly targeting `server` are accepted. Each plugin runs in a separate server WASM instance, with storage under the save's `perlite_mods/<id>` directory. An explicit empty list disables discovery of unrelated plugins. Perlin supplies this list from its enabled and approved mods; dedicated server plugin loading is unchanged.

### Client-controlled view distance

Singleplayer and embedded loopback servers without a configured maximum follow the client's live chunk-radius requests (2–128 chunks). For standalone servers, `view-distance=12` in the shipped configuration is the default cap; set `view-distance=0` for automatic client-controlled distance, or choose a positive maximum. In the embedded API, `max_view_distance` explicitly overrides the configured cap, including 0 for automatic mode. The old `view_distance` JSON override is treated as a legacy startup hint on loopback connections so older Perlin versions cannot accidentally cap the world at the initial setting; for non-loopback servers it remains a maximum. World generation and simulation distance are independent: larger distances may take time and memory to populate.

### Local BDS compatibility verification

See [BDS compatibility and verification](docs/BDS_COMPATIBILITY.md) for the local behavior-pack importer, actual BDS terrain fixture, reference probe, differential tests, and offline dependency configuration. The normal Overworld is Bedrock-only; exact BDS equivalence is not yet established.

### Native mob and world generation rules

Native spawning now includes additional terrestrial, cave and aquatic mobs, with biome, substrate, height and light restrictions. Native mob metadata and additional ore and vegetation placement rules reduce reliance on external reference packs. These are independently implemented approximations, not a claim of exact BDS parity. No BDS runtime or behavior packs are required. Existing world saves should be backed up before testing generation changes.
