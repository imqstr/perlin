# Perlite

Minecraft: Bedrock Edition server software written in C++23. Perlite runs as a standalone dedicated server for regular Bedrock clients, and the [Perlin](../README.md) client embeds it for singleplayer worlds. Plugins are WebAssembly modules built against [perlin-api](https://github.com/theperlinproject/perlin-api), the same API Perlin's client plugins use.

Not affiliated with Mojang AB.

| Minecraft | Protocol |
|-----------|----------|
| 1.26.70   | 2259     |

## Downloads

The [nightly packages](https://github.com/theperlinproject/perlin/releases/tag/perlite-nightly) are built from the `main` branch for Windows, Linux, macOS and FreeBSD.

## Building

Needs CMake 3.28+, a C++23 compiler, Python 3 and OpenSSL. CMake fetches everything else. Run these commands at the root of the repository:

```sh
cmake -S perlite -B build/perlite -G Ninja
cmake --build build/perlite
ctest --test-dir build/perlite
./build/perlite/perlite --data run
```

| Option | Default | What it does |
|--------|---------|--------------|
| `PERLITE_NETHERNET` | ON | NetherNet transport (WebRTC), the only way clients join over the network. The program needs it; turn it off only together with `PERLITE_BUILD_EXE`. |
| `PERLITE_LEVELDB` | ON | Save worlds in the Bedrock LevelDB format. Needs zlib. |
| `PERLITE_BUILD_EXE`, `PERLITE_BUILD_SHARED`, `PERLITE_BUILD_TESTS` | ON | The program, the shared library with the C API, the tests. |

The libraries that the server shares with the Perlin client, with their versions, are in [PerlinSharedDependencies.cmake](../cmake/PerlinSharedDependencies.cmake); only LevelDB and zlib are declared in [PerliteDependencies.cmake](cmake/PerliteDependencies.cmake). For an offline build, pass the path of a checkout for each of them:

```sh
cmake -S perlite -B build/perlite -G Ninja \
  -DPERLIN_API_SOURCE_DIR=/deps/perlin-api \
  -DCPM_glaze_SOURCE=/deps/glaze \
  -DCPM_miniz_SOURCE=/deps/miniz \
  -DCPM_httplib_SOURCE=/deps/cpp-httplib \
  -DCPM_wasm3_SOURCE=/deps/wasm3 \
  -DCPM_leveldb_SOURCE=/deps/leveldb \
  -DCPM_libdatachannel_SOURCE=/deps/libdatachannel \
  -DPERLITE_MINECRAFT_DATA_DIR=/deps/minecraft-data/data/bedrock/1.26.70
```

The libdatachannel checkout must be recursive. The minecraft-data revision is in [PerliteBedrockData.cmake](cmake/PerliteBedrockData.cmake), which also checks the hashes of its files.

The sources in `src/util`, `src/network` and `src/world` of the repository belong to the client and the server; Perlite includes nothing else from the client.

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
| `perlite-generator` | `bedrock` | `bedrock` or `flat`. `vanilla` in an old file means `bedrock`. |
| `perlite-plugin-dir`, `perlite-block-data-dir`, `perlite-flat-layers`, `perlite-ice-servers`, `perlite-ice-bind-address`, `perlite-auth-root-keys` | | See the comments in `server.properties`. |

### Ports and joining

Players join with the server's address and `server-port` (19132 by default): the client first sends an HTTP request over **TCP** to that port, then plays over **UDP** on `server-udp-ports` (also 19132 by default). Open both TCP and UDP for that port in your firewall and router. LAN discovery uses **UDP 7551** broadcasts, so it only works on the same subnet.

Connect to `127.0.0.1` or the machine's LAN address (for example `192.168.1.20`), never `0.0.0.0`: that is a "listen on every interface" address for `server-ip`, not one a client can reach.

NetherNet is the only transport for players on the network; there is no RakNet. The server's NetherNet identity key lives in `nethernet-identity.pem` in the data folder. Keep and back it up securely: a new key makes every player confirm the server again on their next join. The LAN network ID is derived from the public key. An invalid or unreadable key stops the server instead of being replaced.

### Logs

The console and `logs/latest.log` use one line per event, `[HH:MM:SS] [thread/LEVEL]: message`: startup, the spawn area being prepared, players joining and leaving (with their address, entity id and position), commands players run, deaths, saves, and a warning when the server cannot keep up. On the next start the previous `latest.log` is compressed to `logs/YYYY-MM-DD-N.log.gz`. `debug-log-packets=true` adds the packet log.

### Vanilla data

The server's terrain, structures, mobs, loot, recipes, redstone and block shapes are its own code and tables. They aim at Bedrock's behaviour but are not block for block the same, and a newer version may generate new chunks differently next to old ones: back up a world before you update. The item list and the block properties come from [minecraft-data](https://github.com/PrismarineJS/minecraft-data) and are compiled in. The server never downloads or reads a behavior pack for them. [Comparing with BDS](docs/bds-comparison.md) describes the tools that measure the differences.

## Gameplay

Besides building, combat, mobs, containers, crafting and the commands, the world changes by itself around players: random ticks (the `randomtickspeed` game rule) grow crops, stems, sugar cane, cactus, berries, nether wart, cocoa, kelp and amethyst, turn saplings into trees, spread grass and mycelium, dry and wet farmland, decay leaves that lost their logs, and age copper. Digging in survival shows the crack animation to everyone nearby, and its speed follows the tool, Efficiency, Haste, Mining Fatigue, water and being in the air.

Other files in the data folder: `allowlist.json`, `permissions.json`, `banned-players.json`, `banned-ips.json`, `plugins/`, `resource_packs/` and `behavior_packs/` (folders, `.zip` or `.mcpack`, with an optional `<pack>.key` holding the content key).


## The C API

`include/perlite/perlite.h` creates a server, starts it on its own thread or ticks it from the host, runs console commands, and opens in-process loopback connections. Perlin's singleplayer uses `include/perlite/LocalWorld.hpp` instead, a C++ interface that hands over whole packets without batches. The `config_json` option overrides `server.properties` keys for an embedded server: `view_distance`, `max_view_distance`, `max_players`, `gamemode`, `seed`, `generator`, `block_data_dir`, `plugin_dir`, `max_threads`, `world_storage`, `level_name`, and `autosave_seconds`. The Bedrock item list a client needs to join is compiled in, so an embedded server needs no `data/bedrock` folder.
For embedded loopback worlds, `host_plugins` is an explicit array of objects with `id`, absolute WASM `path`, `manifest` (JSON text), and approved `permissions` (bitmask). Only manifests explicitly targeting `server` are accepted. Each plugin runs in a separate server WASM instance, with storage under the save's `perlite_mods/<id>` directory. An explicit empty list disables discovery of unrelated plugins. Perlin supplies this list from its enabled and approved mods; dedicated server plugin loading is unchanged.

### View distance

A local world follows the distance that the client asks for, from 2 to 128 chunks. For a server, `view-distance` is the maximum it grants, and `0` means that there is none. An embedding host sets that maximum with `max_view_distance`; `view_distance` still works for servers that accept network connections and is ignored for local ones.
