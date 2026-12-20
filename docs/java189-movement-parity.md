# Java 1.8.9 movement regression pass

Scope: the protocol 47 Java player simulation and movement packet integration. The
reference was the supplied 1.8.9 client JAR, examined with `javap -p -c` (not a
newer Java version or Bedrock). No server checks are disabled or bypassed.

## Changes

- `bew.m` / `bew.j`: four push-out-of-block probes at the vanilla positions and
  order, using the two-block normal-cube predicate rather than collision boxes.
  A collision box such as glass is not automatically a normal cube.
- `wn.m` / `pr.g`: retain the previous tick's jump movement factor for air
  acceleration; read the current movement attribute for ground acceleration;
  distinguish server metadata sprint state from the modifier instance. Preserve
  Java float-to-double conversions, yaw arithmetic, ladder and sneak scaling.
- `pk.d`: preserve the bounding box for no-clip movement, use the float-rounded
  floor probe offset, respect fence/wall/gate floor support, apply landing and
  block callbacks in the right order (including slime, soul sand, webs), and
  skip callbacks over unloaded regions.
- `bew.t_` / `adm.a` / `pr.g`: gate the local update on actual Java chunk data,
  not mesh/streaming settlement; skip unavailable collision columns and apply
  vanilla unloaded-destination vertical motion. Do not wipe velocity or emit a
  movement tick when the local player update would be skipped.
- `bcy` S08/S12/S27: preserve state across relative position corrections except
  for the position, rotation and specified absolute velocity components. Keep
  signed S12 fixed-point velocity in double precision and add explosion velocity
  in packet order. Do not reset the tick accumulator on every correction.
- Continue using vanilla client-side collision semantics for entities. Living
  entities and minecarts do not supply solid local collision boxes; boats do.
  Server-applied velocity is authoritative.
- Java movement tests and the affected networking translation unit use strict
  floating-point evaluation. Bedrock's movement implementation is unchanged.

- `Timer.updateTimer`: retain fractional ticks, use real elapsed time rather
  than the rendering delta clamp, and cap catch-up at ten simulation ticks.
- `MathHelper` and `BlockLiquid`: match saturated Java float-to-int lookup
  indices, material-based falling-water wall checks (including the ice
  exception), and the 0–255 world height boundary.

## Follow-up: fluid, spectator and border transitions

- `pr.a` / `pk.W`: recheck water after moving when the player was dry at
  the start of the move. Apply newly encountered current before horizontal
  collision velocity resets and landing callbacks. Flight still suppresses
  the current push. An already-wet player does not receive a duplicate push.
- `aui.a`: reproduce the float-rounded square root used by the original
  Vec3 normalization; retain double precision for the vector components.
- `pk.a`: subtract downward motion from fall distance in double precision,
  then round the result to float, instead of rounding the displacement first.
- `pr.k_`: do not clamp spectator motion to ladder speed, even inside the
  ladder block. Ordinary flight retains the ladder interaction.
- `adm.a(ams, pk)`: track the player's previous outside-border flag and apply
  the original one-block hysteresis in collision queries. Position corrections
  preserve the flag; a new player starts with the vanilla default.

## Verification

Run the CMake tests with `PERLIN_BUILD_TESTS=ON`, or build the standalone test
executables with C++23 and strict floating-point flags. Standalone test results:

- `java189_movement_selftest`: 811 checks, including 240 consecutive movement
  ticks, 287 wall-axis contacts, 20 jumps and 20 landings; correction axes,
  velocity precision, air-speed transition, normal cubes, chunk boundaries, water entry, vector normalization, spectator
  ladders, border hysteresis, and fall-distance rounding.
- `java189_world_selftest`: passed, including repeated carpet transitions and
  non-solid living entity versus solid boat cases.
- `java189_parity_selftest`: 91,846 checks passed, including existing collision,
  contextual block state, chunk data and movement fixtures.

- `java189_play_selftest`: 119 checks, including world-border reentry.
- `java189_oauth_selftest`: 138 checks for the fixed Live client identity,
  saved-token migration and ownership validation.
- `java189_inventory_selftest`: 87 checks.

The tests are focused C++ fixtures, not a live tick-by-tick comparison against
an entire running Minecraft client. The complete client build was not verified:
this environment lacks generated protocol headers and external libraries such
as GLM. No authenticated Hypixel playtest was performed. Exact parity remains
unverified for all block states, world-border transitions, vehicles, potion and
fluid interactions, and all possible packet/input orderings. The original JAR
is not distributed in the output.

## Differential movement traces

`TestJava189Traces` replays 12 courses against results recorded from the local
Java 1.8.9 client JAR (SHA-1 `3870888a6c3d349d3771a3e9d16c9bf5e076b908`).
The offline comparison matched all 12,000 simulation ticks and 12,780 movement
reports, including 65 stationary reports at the end of each course.

The reference used a client-side `adm` world with loaded columns, no other
entities and metadata zero for each block in the test's course layout. A
`wn` subclass enabled local simulation and supplied the jump input. Each tick
set sprint, yaw, strafe (opposite sign to Perlin), forward and jump directly,
then applied replacement and additive velocity through `pk.i` and `pk.g`.
It called `pk.W` and `wn.m` for water handling and player travel. The resulting
position, yaw, test pitch and ground flag were replayed on a separate `bew`
instance with the local view enabled. Its `p()` method selected the movement
packet. A recording connection serialized each packet into a buffer.

For each course the test starts at 14695981039346656037 and updates the
unsigned 64-bit accumulator with `(accumulator XOR value) * 1099511628211`.
Each simulated tick contributes the raw double bits of X, Y, Z, VX, VY, VZ
in order and the ground flag (0 or 1). Each report then contributes the
packet ID (3 through 6) followed by each payload byte individually. The
stationary tail contributes only reports. A single snow layer has no collision
height, so its trace matches stone.

These fixtures exercise physics and movement serialization with scripted
inputs. They exclude input sampling, sprint activation decisions, packet
arrival timing, transport framing, multiplayer server logic and other packet
families. The Java classes are only needed to regenerate reference results.
