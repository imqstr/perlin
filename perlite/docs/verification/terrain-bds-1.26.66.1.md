# Terrain fidelity: BDS 1.26.66.1

The native Bedrock generator is **not** yet seed-for-seed equivalent to BDS.
This update preserves the native generator, fixes full-resolution biome storage
and point sampling, and offers an optional finite-area BDS world import.

## Village ground projection and feature coverage

See [this revision's verification notes](terrain-village-projection-acacia-notes.md) for the latest primary and permutation reports, test results, and remaining discrepancies.

## Current-source rebase and forest adjustment (historical revision)

The previous revision uses the supplied current source base and retains earlier terrain changes and the new strict permutation benchmark. See [the rebase verification notes](terrain-current-base-rebase-notes.md) and its primary/permutation reports for current scores and test limitations. Earlier measurements below are historical.

## Ore exposure and Nether small vegetation (historical revision)

The ore feature now samples the fractional air-exposure discard probability
before checking neighboring cells. Every eligible replacement candidate
consumes a probability word when the configured chance is strictly between
zero and one; the endpoints consume none. A fully buried candidate is never
rejected by this check. This improves the seed-derived vein stream, rather
than adjusting individual ore blocks to match fixtures. Other decoration
passes restart the feature stream per eligible biome, consistent with the
already implemented underground and after-surface dispatch. This produces a
small improvement in cave decoration, but the exact order is not established.

Nether roots, sprouts and small fungi now use nine independently seeded
scatter rules from the imported BDS 1.26.66.1 pack, including cross-biome
fungi and soul-sand-valley crimson roots. Their origin counts, vertical
extents, nested triangular offsets and z/y/x evaluation order replace the
legacy combined patch generator. Each nested single-block selection consumes
one word regardless of placement success. Small-plant replay follows the
giant fungus pass; the old compatibility draw schedule remains for vines.
Exact substrate checks, stage ordering and giant fungi/vine generation are
still incomplete. No fixture positions are used by generation code.

| Measurement | Previous | Current |
| --- | ---: | ---: |
| Overworld primary IDs | 2,624,694/2,654,208 (98.8880%) | 2,626,247/2,654,208 (98.9465%) |
| Nether primary IDs | 418,209/458,752 (91.1623%) | 418,341/458,752 (91.1911%) |
| End primary IDs | 917,503/917,504 (99.9999%) | unchanged |
| Combined primary IDs | 3,960,406/4,030,464 (98.2618%) | 3,962,091/4,030,464 (98.3036%) |
| Overworld ore marker union | 7,921/10,623 (74.5646%) | 8,694/9,859 (88.1834%) |
| Nether vegetation marker union | 215/2,280 (9.4298%) | 367/2,312 (15.8737%) |
| Cave decoration marker union | 218/3,069 (7.1033%) | 222/3,063 (7.2478%) |

Coal matches increased from 1,034 to 1,588 positions; deepslate gold from
368 to 522; crimson roots from 4 to 113; crimson fungus from 0 to 19;
warped fungus from 0 to 5; sprouts from 1 to 17; warped roots from 0 to 3.
The existing 27 Overworld and 14 Nether fixtures were regenerated; the
unchanged 14 End outputs were carried forward. 31 chunks improved, 22 were
unchanged and two bastion-site chunks lost two and three primary-ID matches
respectively due to plant placement. This is a net recovery of 1,685 primary
block matches. Bastion and village construction marker unions are unchanged
(2,642/22,689 and 310/5,338); Overworld land and aquatic vegetation and
Nether surface materials are also unchanged. Alternative jigsaw aliases,
village start-height anchoring, large-dripstone cones and grass-expression
support were evaluated but not retained because they did not establish
improved parity. This is not complete native world generation.

The benchmark JSON now includes per-block marker counts for every component.
`bedrock_native_feature_test` checks the exposure RNG schedule and the new
`bedrock_nether_vegetation_test` checks independently captured BDS plant
positions and deterministic replay. Nine focused C++ suites and the Clang
protocol coordinate-assignment check passed using the standalone local
harness. Production dependencies could not be fetched and fresh BDS capture
remained blocked at service startup; full Windows/server builds and state
parity are unverified. Reports: `terrain-ore-nether-plants-baseline.json`,
`terrain-ore-nether-plants-current.json`, and
`terrain-ore-nether-plants-focused-tests.txt`.

## Native End decoration stream and regression coverage (preceding revision)

BDS 1.26.66.1 outer island and chorus decoration consumes an initial word
from the chunk-seeded MT19937 stream before selecting its scatter. Advancing
that stream once corrects all observed chorus and small-island discrepancies.
This is a seed-derived procedural change, not a reference lookup. The prior
consuming stage and behavior for unobserved End city sites are not established.
The existing DragonFight::OnChunkReady path places fire when the pillar
crystal is spawned; terrain-only capture does not include that entity-side
operation. It is intentionally not duplicated in terrain generation.

The original source was rebuilt with a local standalone terrain harness and
its output reproduced every one of the 55 existing reference measurements.
All 14 End chunks were regenerated; the 41 other outputs are identical
because their generation code is unchanged. No new BDS reference capture
succeeded (both transport configurations stalled awaiting Minecraft services).

| Measurement | Baseline | Updated |
| --- | ---: | ---: |
| End primary identifiers | 917,189/917,504 (99.9657%) | 917,503/917,504 (99.9999%) |
| End stone marker union | 98,196/98,239 | 98,239/98,239 |
| End chorus marker union | 0/271 | 107/107 |
| Combined primary identifiers | 3,960,092/4,030,464 (98.2540%) | 3,960,406/4,030,464 (98.2618%) |

Five chunks improved, 50 remained unchanged and none regressed. A new
`bedrock_end_decoration_test` compares every primary block identifier in all
13 non-pillar End fixtures (851,968 positions) and is registered in CTest.
The remaining pillar-site difference is the crystal fire described above.
End city layouts, complete block states and arbitrary seeds remain unverified.

The benchmark now reports Overworld ore IDs, land vegetation and aquatic
vegetation separately, using position unions rather than diluting their
errors with air and stone. These sets are primary-ID proxies, not feature
instances or stage-isolated measurements. The baseline and updated scores
are unchanged for these components: ore IDs 7,921/10,623 (74.56%), land
vegetation 1,129/3,799 (29.72%), aquatic vegetation 2,348/3,659 (64.17%).
Cave decoration 218/3,069, Nether vegetation 215/2,280, village assembly
310/5,338 and bastion assembly 2,642/22,689 remain unresolved. Alternative
jigsaw shuffle and alias candidates regressed structure marker scores and
were not retained. No exact-world claim is made.

The Windows test compilation error is fixed by explicitly constructing the
transaction BlockCoordinates from the three Vec3I components. The assignment
was compiled and executed with Clang against freshly regenerated protocol
headers. Full Windows/server builds are unverified: the environment could
not fetch pinned dependencies. Focused tests use a local standalone build
with a miniz-compatible system-library shim, not changes to production
third-party dependencies. See `terrain-end-decoration-baseline.json`,
`terrain-end-decoration-current.json`, and `terrain-end-decoration-focused-tests.txt`.

## Native End density and Nether fungus scatter (preceding revision)

The End now initializes the legacy MT19937 octave stacks in native coordinate
order. The horizontal scale is 1368.824, vertical scale 684.412, and blend
scales are divided by 80 and 160 respectively. The extra half-amplitude
factor has been removed. Island radii use integer modular arithmetic and
floor-based terrain-cell anchors. The native End decoration path also uses
chunk-seeded MT19937, the observed -20 and 40 island-field thresholds, and
positive eight-block scatter offsets. Temporary neighbour writes are visible
within a decoration replay. Exact chorus shapes, prior feature RNG consumption,
End cities, and small floating islands remain incomplete.

The Nether huge-fungus pass now uses the imported rule identifiers, eight
uniform x/z/y scatter attempts, independent MT rule scatter/shape streams,
height draws before placement validation, and a downward search which aborts
at lava. Its trunk/cap generator remains approximate. Smaller plant patches
retain a legacy RNG sequence with the old fungus coordinate draws consumed;
their exact RNG, geometry and cross-chunk interactions are not reproduced.
These are native seed-derived procedural changes, not fixture lookup.

Both changed dimensions were rerun against all 28 existing complete BDS
references. The 27 Overworld generated column outputs were reused from the
unchanged baseline. No new BDS captures were made. Full comparison:

| Measurement | Previous | Current |
| --- | ---: | ---: |
| Overworld | 2,624,694/2,654,208 (98.8880%) | unchanged |
| Nether | 417,043/458,752 (90.9082%) | 418,209/458,752 (91.1623%) |
| End | 901,444/917,504 (98.2496%) | 917,189/917,504 (99.9657%) |
| Combined | 3,943,181/4,030,464 (97.8344%) | 3,960,092/4,030,464 (98.2540%) |
| End non-air | | 103,347/103,498 (99.8541%) |

18 chunks improved, 37 were unchanged, and none regressed in whole-chunk
primary-ID accuracy. Raw End density agrees at 453,450 of 453,493 comparable
positions in y=0..127 (air/end-stone only, excluding other identifiers).
Nine complete air/end-stone masks now have exact BDS-derived FNV-1a hash
regressions. The remaining final End differences are 43 missing end-stone
blocks in one small island, 271 chorus position mismatches and one fire block.

Separate position-union marker scores are added to the benchmark to expose
remaining work without dilution by air or common stone. A position is counted
if either the reference or generated identifier belongs to the marker set;
a match requires the exact primary identifier. These are not block-state,
loot, feature-instance or pure surface-stage measurements. Cave markers can
also appear at the surface, and Nether materials can appear in ore veins or
structures. The existing cave fixtures are not a comprehensive cave survey.

| Marker | Previous | Current |
| --- | ---: | ---: |
| End stone | 89,563/105,359 (85.0075%) | 98,196/98,239 (99.9562%) |
| End chorus | 2/280 (0.7143%) | 0/271 (0%) |
| Nether vegetation | 37/3,292 (1.1239%) | 215/2,280 (9.4298%) |
| Nether surface-material IDs | 14,694/24,840 (59.1546%) | unchanged |
| Overworld cave-decoration IDs | 218/3,069 (7.1033%) | unchanged |
| Bastion construction | 2,642/22,689 (11.6444%) | unchanged |
| Village construction | 310/5,338 (5.8074%) | unchanged |

The End chorus marker score regressed despite the large underlying density
improvement. Retained native origin/threshold rules are supported by the
supplied BDS executable, but RNG dispatch and actual growth need further work.
Bastion and village layouts, Nether cap material selection, and cave decoration
were not changed in this revision. All ten focused C++ suites passed using the
local dependency-limited reference build; full server compilation and live
client gameplay remain unverified. See `terrain-end-vegetation-baseline.json`,
`terrain-end-vegetation-current.json` and `terrain-end-vegetation-focused-tests.txt`.

## Five-style village pools and expanded structure benchmark (earlier revision)

The BDS 1.26.66.1 executable registers ordered, weighted normal village
street and house pools. This revision adds the missing savanna, snowy,
taiga and desert tables (eight pools, 504 weighted slots across 177 distinct
template paths). Names in the native registry are mapped to the corresponding
imported NBT templates. Consecutive crop-combination slots retain their total
weight but still use the base farm template; crop processors are unfinished.
The snowy crossroad_01 template and other unregistered files are not added
to the known pools merely because they exist in a complete imported pack.
House and street terminator fallbacks are preserved: BDS explicitly registers
that fallback for the plains houses pool. Decoration and feature elements
remain incomplete.

Fresh BDS captures in an isolated local world (no connected clients) add 13
complete village chunks: five adjacent to the previous seed-1 site, and
one at each of eight seed-42 village locations obtained with the BDS locate
command. They use the same construction-marker predicate as the old village
fixture. The full benchmark now has 44 chunks, including 14 village chunks
at nine sites across two seeds. The previous release was evaluated on all 14
village chunks; its other 30 existing measurements were carried forward from
the prior unchanged fixtures. The current build was evaluated on all 44.

| Measurement | Previous on expanded set | Current |
| --- | ---: | ---: |
| Overworld primary IDs (27 chunks) | 2,624,760 / 2,654,208 (98.8905%) | 2,624,694 / 2,654,208 (98.8880%) |
| Nether primary IDs (5 chunks) | 145,503 / 163,840 (88.8080%) | unchanged |
| End primary IDs (12 chunks) | 767,650 / 786,432 (97.6117%) | unchanged |
| Combined primary IDs | 3,537,913 / 3,604,480 (98.1532%) | 3,537,847 / 3,604,480 (98.1514%) |
| Village primary IDs (14 chunks) | 1,352,478 / 1,376,256 (98.2723%) | 1,352,412 / 1,376,256 (98.2675%) |
| Village non-air IDs | 95.9735% | 95.9658% |
| Village construction-marker union | 301 / 5,247 (5.7366%) | 310 / 5,338 (5.8074%) |

The native pool definitions are retained because they match the observed
registration weights and order and increase matched village marker positions
by nine. They do not fix the assembly algorithm and cause 66 fewer primary-ID
matches. Seed-42 chunks (-156,-151) and (-235,149) regress by 36 and 115
positions; (108,150) and (16,125) improve by 58 and 27. All other chunk totals
are unchanged, including the previous 31 references. The expanded benchmark
must not be compared directly to the old headline percentages. Major structure
site primary matching is 2,102,885 / 2,129,920 (98.7307%). Shipwreck, ruined
portal and End pillar marker totals are unchanged.

Experimental native depth-first traversal, forward shuffling, rotation ordering,
horizontal collision and projected-height changes were evaluated and reverted:
they reduced village construction-marker accuracy on the expanded seed-1
reference area. Native feature-element registration (lamp, tree, hay pile and
empty choices), connector ordering, actual village layout, abandoned villages
and crop processors remain outstanding. The seven focused C++ suites passed;
the village test now checks all five styles and house/street fallbacks. Full
server compilation and live gameplay are unverified. Reproduce the full
comparison with `tools/benchmark_bds.py`; reports are
`terrain-village-pools-baseline.json`, `terrain-village-pools-current.json` and
`terrain-village-pools-focused-tests.txt`.

## Weighted village generation (preceding revision)

The village assembler previously selected equally weighted, alphabetically
sorted templates. The BDS 1.26.66.1 executable registers ordered, weighted
pools. The new pool table includes all five normal town-center styles and the
plains street and house pools, preserving repeated entries as weights. Farm
crop-combination entries currently resolve to the base farm template; their
individual crop processors are not implemented. Other street and house pools
still use the directory fallback. The assembler uses the existing Bedrock
large-feature MT19937 seed candidate for villages, consumes the observed
rotation and abandoned-village draws before selecting the start template,
and checks the village biome at the start chunk center rather than the
rotated template center. Heights now sample generated solid terrain instead
of the preliminary surface estimate. The 2% abandoned-village draw is
consumed, but abandoned layouts and processors are not implemented.

The same 31 complete BDS reference chunks were compared, with major structures
on. Only the seed-1 plains village chunk (9, 50) changed in primary IDs;
all other reference chunk totals are unchanged.

| Dimension | Chunks | Previous primary IDs | Current primary IDs | Current BDS non-air |
| --- | ---: | ---: | ---: | ---: |
| Overworld | 14 | 1,368,599 / 1,376,256 (99.44%) | 1,369,026 / 1,376,256 (99.47%) | 433,145 / 439,320 (98.59%) |
| Nether | 5 | 145,503 / 163,840 (88.81%) | unchanged | 94,584 / 108,920 (86.84%) |
| End | 12 | 767,650 / 786,432 (97.61%) | unchanged | 70,759 / 81,380 (86.95%) |
| Combined | 31 | 2,281,752 / 2,326,528 (98.08%) | 2,282,179 / 2,326,528 (98.09%) | |

The village chunk improves from 96,317 / 98,304 (97.98%) to 96,744 /
98,304 (98.41%); BDS non-air matching is 34,732 / 36,070 (96.29%).
The village construction-marker union improves from 0 / 366 to 15 / 484
(3.10%); 15 of 166 BDS reference markers are matched, but the generator
adds 318 marker positions not present in the reference. A preliminary
weighted-pool candidate without the observed abandoned-village draw had
96,886 matching primary IDs but zero matching markers; the current build
keeps the observed start sequence and reports both metrics rather than
optimizing only background terrain. The building and street attachment
sequence remains incorrect, and the marker score cannot be interpreted
as village parity. This reference covers one chunk in one village; a fresh
adjacent BDS capture failed at server startup. No template is hard-coded
to that reference site.

End pillars (5,151 / 5,151), shipwrecks (900 / 957) and ruined portals
(672 / 738) are unchanged. The remaining cave, vegetation, End and Nether
limitations from the preceding revisions remain. Reproduce the comparison
using `tools/benchmark_bds.py`; exact JSON reports are
`terrain-villages-baseline.json` and `terrain-villages-current.json`.
The new `bedrock_village_structure_test` uses synthetic templates to check
weighted order, start biome, random draw sequence, generated ground height,
and repeatability. Seven focused tests passed (see
`terrain-villages-focused-tests.txt`); full server compilation and live
gameplay are unverified.

## Ruined portal generation (preceding revision)

The previous 31-chunk benchmark was rerun on the same BDS 1.26.66.1
fixtures, with structures enabled, using the freshly imported vanilla pack.
The portal piece stream now uses MT19937 with the Bedrock chunk seed: burial,
rotation, Z reflection, giant-template chance, template index and height are
selected separately from the region-spread stream. The template transform also
reflects directional block states, block entities' placement coordinates, and
data markers. The foundation uses the measured Manhattan-distance probability
curve, the template-size offset, and a bounded random netherrack/magma drip.
It is generated once per start and clipped to every destination chunk, including
chunks outside the actual template bounding box. No reference lookup is used.

| Dimension | Chunks | Previous primary IDs | Current primary IDs | Current BDS non-air |
| --- | ---: | ---: | ---: | ---: |
| Overworld | 14 | 1,367,334 / 1,376,256 (99.35%) | 1,368,599 / 1,376,256 (99.44%) | 432,504 / 439,320 (98.45%) |
| Nether | 5 | 145,503 / 163,840 (88.81%) | unchanged | 94,584 / 108,920 (86.84%) |
| End | 12 | 767,650 / 786,432 (97.61%) | unchanged | 70,759 / 81,380 (86.95%) |
| Combined | 31 | 2,280,487 / 2,326,528 (98.02%) | 2,281,752 / 2,326,528 (98.08%) | |

The three seed-1 portal-site chunks improve by 1,265 primary identifiers in
aggregate, from 292,968 / 294,912 to 294,233 / 294,912 (99.77%). Two chunks
improve and the third is unchanged. The portal construction marker union
score rises from 0 / 898 to 672 / 738 (91.06%); the reference contains 737
marker positions, and the candidate adds one marker outside those positions.
The measured portal is template 7, rotation 2, reflected Z, with its origin
at (48, -44, 368). This one structure guided the implementation; the attempt
to capture a second fresh BDS portal timed out during server startup. The
surface height support check and placement modes remain approximations;
portal template material processors (including lava, crying obsidian and
weathered stone), additional template drips and loot are not reproduced
exactly. Nether portal placement has not been independently verified.

No other reference chunk regressed. Shipwreck, End pillar and village marker
scores remain 900 / 957, 5,151 / 5,151, and 0 / 366, respectively. Village
jigsaw assembly, remaining Nether/End terrain differences, vegetation and
cave decoration are still unresolved. A marker score is not full structure
block-state, block-entity or loot parity.

Run `tools/benchmark_bds.py` using the built `bedrock_reference_columns`,
`--data data`, and `--pack` pointing to the imported BDS pack. The exact
before and after JSON reports are `terrain-portals-baseline.json` and
`terrain-portals-current.json`. The focused `bedrock_portal_structure_test`
uses a synthetic template to verify the seed-derived choices, mirror and
rotation, buried air clearing, cross-chunk placement and generation-order
independence. Full server compilation and live gameplay are unverified.

## Expanded dimension benchmark (preceding revision)

BDS 1.26.66.1 was run in an isolated temporary reference instance. Eleven new
full chunks (three Nether, eight End) extend the previous 20-chunk fixture set.
Both the immediately preceding and current Perlite generators were compared on
all 31 full chunks with major structures enabled and the same imported vanilla
pack. No reference lookup is used during procedural generation.

| Dimension | Chunks | Previous primary IDs | Current primary IDs | Current BDS non-air |
| --- | ---: | ---: | ---: | ---: |
| Overworld | 14 | 99.35% | 1,367,334 / 1,376,256 (99.35%) | 431,626 / 439,320 (98.25%) |
| Nether | 5 | 86.63% | 145,503 / 163,840 (88.81%) | 94,584 / 108,920 (86.84%) |
| End | 12 | 91.95% | 767,650 / 786,432 (97.61%) | 70,759 / 81,380 (86.95%) |

The new End density approximation uses an MT-initialized legacy limit/blend
noise grid and a seed-derived simplex island field, with an 8 x 4 x 8 block
cell size and empirical shaping constants. The first eight fixtures guided
development; four additional End chunks were captured after choosing the
candidate. Their combined primary-ID accuracy rises from 88.08% to 94.66%,
with three improvements and one regression (seed 7, chunk 72,-49: 95.61%
to 92.99%). The underlying End algorithm, chorus and small island placement
remain approximate. The aggregate 12-chunk result must not be interpreted
as worldwide parity.

The Nether bedrock floor and roof now use the full coordinate seed constants
before truncating to the MT seed. All 8,224 bedrock union positions match,
including three non-origin chunks at positive and negative coordinates. The
previous generator matched 7,114 of 9,384 union positions. The biome candidate
uses two MT-derived low-frequency climate fields; direct BDS Script API
`Dimension.getBiome` samples from 13 chunks at four-block spacing are invariant
with height at each measured horizontal position. Of 6,656 biome positions,
1,056 matched before and 5,888 match now (15.87% to 88.46%). These observations
guided development and are not an independent biome holdout. The capped
surface pass preserves density stone beyond a provisional two-block exposed
cap in soul sand valleys and basalt deltas; the exact cap thickness and noise
selection remain unknown. The biome-only candidate reduced primary-ID accuracy,
so the bounded cap was introduced and tested with it. Coarse Nether occupancy
regresses from 156,916 to 155,509 of 163,840 due to material/feature changes,
and two seed-42 Nether chunks regress in total block matching. All five
Nether chunks remain in the reported totals.

Shipwreck markers remain 900/957, End pillar markers 5,151/5,151, village
markers 0/366 and ruined portal markers 0/898. All Overworld primary-ID
comparisons are unchanged. No new village, ruined portal, cave-decoration,
tree or aquatic parity is claimed here. Structure measurements remain marker
proxies and exclude complete block states, block entities and loot.

Reproduce the primary-ID measurements with `tools/benchmark_bds.py`, and
biome comparisons with `tools/benchmark_bds_nether_biomes.py`. Both accept
`--reference-exe`, `--data`, `--pack` and `--output`. The biome fixture contains
all 13 direct capture grids; the reference probe also provides a new optional
`--nether-biomes` mode. That option was syntax-checked; the fixture was captured
with the same Script API calls in a temporary local probe. The baseline and
current JSON reports and five focused test results are stored beside this
document as `terrain-expanded-*.json`, `terrain-nether-biomes-*.json` and
`terrain-expanded-focused-tests.txt`. Focused tests compiled actual generation
sources with local dependency shims. Full server compilation and live gameplay
are still unverified. Use a fresh world to avoid mixed-generator seams.

## Legacy Nether density update (preceding revision)

The native Nether now initializes its two 16-octave limit noise stacks and
8-octave blend stack from MT19937, interpolates a 5 x 5 x 17 density grid at
4 x 8 x 4 block spacing, and applies the legacy cosine shaping and top slide.
The approximate Java cave carver is disabled for this backend: it was carving
large, incorrect cavities through the new density field. The additional
native BDS carve pass has not yet been reproduced. Surface materials, biome
selection, and decorative features still use the previous approximate paths.
The separate contiguous bedrock floor and roof use the existing chunk random
source, consuming 256 draws for the floor and then 256 for the roof.

All 20 existing full-chunk BDS 1.26.66.1 captures were remeasured with major
structures enabled and a freshly imported vanilla behavior pack. No fixture
lookup is used by the native generator. The exact primary-ID comparison is:

| Dimension | Full chunks | Primary IDs matched | BDS non-air matched |
| --- | ---: | ---: | ---: |
| Overworld | 14 | 1,367,334 / 1,376,256 (99.35%) | 431,626 / 439,320 (98.25%) |
| Nether | 2 | 60,550 / 65,536 (92.39%) | 37,169 / 41,352 (89.88%) |
| End | 4 | 252,375 / 262,144 (96.27%) | 25,453 / 33,264 (76.52%) |

The Nether's seed-1 origin chunk matches 30,097/32,768 and the seed-42
origin chunk matches 30,453/32,768. Together they gain 32,952 primary-ID
matches over the preceding structure-inclusive build (42.11% Nether accuracy).
The same two chunks match all 3,256 bedrock union positions, with no extra
bedrock, and 64,149/65,536 coarse solid/open occupancy classifications
(97.88%; air and lava treated as open, other identifiers as occupied).
These two fixtures are origin chunks and were used during development; the
results are not independent holdout or worldwide estimates. A fresh BDS
capture attempt for a non-origin chunk failed because BDS did not finish
starting while waiting for Minecraft services. Full 64-bit seed behavior,
non-origin BDS bedrock parity, and high-distance density parity are therefore
unverified. The generator is deterministic outside the origin in focused
unit tests, but that alone does not establish BDS agreement.

Every existing Overworld/End chunk and construction-marker result is unchanged
from the preceding build. Shipwreck markers remain 900/957, End pillar markers
5,151/5,151, village markers 0/366 and ruined portal markers 0/898. No further
structure, outer End island, tree, aquatic or cave-decoration parity is claimed
for this update. Nether ores, crimson nylium, soul sand and soul soil, among
other material and feature differences, remain significant sources of error.

The updated benchmark JSON is `terrain-structured-nether-current.json`.
The immediately preceding 20-chunk results are retained in
`terrain-structured-current.json`. `bedrock_nether_density_test` verifies
reference-derived bedrock thickness hashes, coordinate and seed determinism,
point-versus-bulk sampling and cross-thread repeatability. Focused tests use
actual generation sources with local dependency shims; full server builds and
live gameplay remain unverified. Use a fresh world for this generator revision;
existing saved chunks are not regenerated and can form terrain seams.

## Structure-enabled benchmark (preceding revision)

All 20 complete chunks are captured from fresh BDS 1.26.66.1 worlds and
compared with native Perlite generation **with major structures enabled**.
There are 1,703,936 primary block positions, including nine labeled
structure-site chunks (some are adjacent negative controls). The previous
six-chunk 99.55% result disabled Perlite's major structures and is not
comparable to this expanded benchmark. The same original six chunks with
structures enabled match 586,814/589,824 (99.49%).

| Dimension | Full chunks | Primary IDs matched | BDS non-air matched |
| --- | ---: | ---: | ---: |
| Overworld | 14 | 1,367,334 / 1,376,256 (99.35%) | 431,626 / 439,320 (98.25%) |
| Nether | 2 | 27,598 / 65,536 (42.11%) | 19,150 / 41,352 (46.31%) |
| End | 4 | 252,375 / 262,144 (96.27%) | 25,453 / 33,264 (76.52%) |

On the same 14 Overworld chunks with structures enabled, the previous
implementation matched 1,366,218 positions (99.27%). The new implementation
adds 1,116 matching positions without regressing any of those chunk totals.

| Structure sites | Chunks | Full-chunk IDs matched | Construction marker union matched |
| --- | ---: | ---: | ---: |
| Shipwreck | 4 | 391,235 / 393,216 (99.50%) | 900 / 957 (94.04%) |
| Village | 1 | 96,317 / 98,304 (97.98%) | 0 / 366 (0%) |
| Ruined portal | 3 | 292,968 / 294,912 (99.34%) | 0 / 898 (0%) |
| End pillar | 1 | 64,700 / 65,536 (98.72%) | 5,151 / 5,151 (100%) |

A marker union counts every position matching the fixture's construction
block predicate in **either** implementation. A match requires identical
primary block identifiers. Extra positions are therefore penalized. This
is a proxy for structure placement, not exact structure segmentation:
naturally occurring blocks and nearby mineshafts can also satisfy these
predicates. Neither score checks block states, secondary fluid layers,
block entities, loot, entities, biome parity or lighting.

The shipwreck generator now uses independent seed-derived rotation,
template, wood palette and ground-height placement rather than the generic
template placement path. In the seed-1 shipwreck, all 541 reference marker
positions match across the two occupied chunks, with two extra chests.
The independent seed-42 site still differs (359 matching positions out of
414 in the marker union, including one extra position). Beach placement
has not been independently verified. End pillar generation uses the
observed forward MT19937 shuffle and truncation of center coordinates.
The focused regression test checks all 20 observed centers and heights
across seeds 1 and 42. The tested pillar chunk has all 5,151 construction
markers correct, but extra end stone remains. Full-resolution network
biomes are preserved in both dimensions; this is not a validation of
biome accuracy. Village and ruined portal layouts remain incorrect.
Nether density, outer End islands (including one reference island missing
entirely), caves, aquatic decoration and dark oak canopy geometry remain
incomplete. Two experimental dark oak changes were reverted after
regressing the non-air score; the previous vegetation fixes are retained.

### Reproduce the measurements

Build the `bedrock_reference_columns` target using the project's test build
configuration, import a fresh vanilla pack from BDS 1.26.66.1, and run:

```sh
python tools/benchmark_bds.py --reference-exe /path/to/bedrock_reference_columns --data /path/to/perlite/data --pack /path/to/fresh-pack --output terrain-results.json
```

The runner uses `structured` mode, all 256 columns per chunk, and each
dimension's full height. It rejects duplicate fixtures or missing/extra
coordinates. `--strict` returns a nonzero exit status if any primary ID
mismatches (expected at this revision). `--columns-dir` compares previously
recorded column dumps; these must have been generated with structures enabled
for a like-for-like measurement. Reference captures can be refreshed using
`tools/bds_parity_probe.py`, with the appropriate dimension and structure
label. The committed `terrain-structured-current.json` contains all 20
results; `terrain-structured-baseline.json` contains the earlier 17-chunk
run, including the same 14 Overworld chunks. Do not compare dimension totals
across those unequal sets. The End pillar survey is in
`tests/fixtures/bds_1.26.66.1_end_pillar_centers.json`.

Focused C++ tests (`bedrock_worldgen_test`, `bedrock_native_feature_test`,
`bedrock_end_pillar_test`) passed using the actual world-generation sources
in a local standalone harness with dependency shims. Full server compilation
and live gameplay remain unverified: the external dependency build was
unavailable. No BDS binaries or behavior-pack archives are bundled.

The sections below retain historical measurements for earlier revisions.

## Generate a finite area with BDS

Use a dedicated, stopped, unpacked copy of the official BDS 1.26.66.1 for your
OS. Accept its EULA and meet its normal runtime requirements. The tool changes
its server.properties temporarily, creates a temporary world and script pack,
and restores the properties on exit. Do not use a live or production BDS
installation. The requested output must not exist and must be outside BDS.
The tool temporarily changes and restores one block per target chunk to ensure
BDS marks it for saving. This path was tested with a small Overworld region;
Nether, End, large regions and Windows have not been validated.

```sh
python tools/bds_pregenerate.py /path/to/bds /path/to/perlite/worlds/bds-world --seed 42 --min-chunk-x -8 --max-chunk-x 7 --min-chunk-z -8 --max-chunk-z 7
```

Build the tests and run `bedrock_saved_region_check DATA WORLD`, substituting
the Perlite `data` directory and the generated world directory. This checks
that every requested chunk is finalized and that the saved biome and available
subchunk records can be decoded. Do not use the result if verification fails.
Run the verifier only against a stopped world or a copy. The verifier source
compiled, but its end-to-end LevelDB run was not possible in the validation
environment because the full dependency build was unavailable.

Configure Perlite with `level-name=bds-world`, `perlite-world-storage=leveldb`,
`perlite-generator=bedrock`, and the matching `level-seed` and vanilla behavior
pack. Put the world inside the server's `worlds` directory. Back it up before
starting Perlite. The generated BDS world is not a runtime dependency on BDS.
Only the generated region is covered; newly generated chunks use Perlite's
native algorithm and may differ. This does not establish parity for block
entities, entity behavior, block updates, lighting, or all block-state mappings.
Each pregeneration invocation makes a new world; it does not extend an existing
world or merge dimensions. The pregeneration manifest records the region.

## Native procedural generation: feature parity update

The native generator now uses the observed BDS feature-rule hash and seed
combination, independent scatter/shape MT19937 streams, biome-specific stream
resets, the observed relative vanilla ore rule order, inclusive triangular
scatter, and offset vein geometry with precomputed sphere radii. Modern
versioned vanilla data now overrides the built-in legacy definitions rather
than the reverse. This corrects major differences in ore and stone-variant
placement. Extra source-chunk replay covers large offset veins near boundaries.
These are general seed-driven algorithms, not fixture lookups. The rule order
was derived from observations of BDS 1.26.66.1; other versions, additional rules,
feature ordering across chunks, exposure tests and non-ore features may differ.

**Reimport any old offline pack** into a new directory. The importer now writes
`bds-pack 5`; the automatic downloader also recognizes this layout. If the
server cannot download a replacement, an older cached pack may still be used,
so pin a freshly imported pack for comparisons.

```sh
python tools/import_bds_pack.py bedrock-server-1.26.66.1.zip /path/to/fresh-pack
```

### Full-chunk measurements

Each of six full Overworld chunks was captured directly from BDS 1.26.66.1
using the Script API, then compared with Perlite's native generator using the
freshly imported pack. Every one of the 98,304 positions per chunk was compared
at y=-64 through 319; no sampled positions were omitted. The test harness
includes pack feature decoration but disables the separate major structure
placement system. All numbers compare primary block identifiers, not states,
secondary layers, light, biomes or entities. Air positions are included in the
first percentage; the non-air column independently reports BDS non-air matches.

| Seed | Chunk | Matching / total | All positions | BDS non-air |
| --- | --- | ---: | ---: | ---: |
| 42 | (0, 0) | 97,808 / 98,304 | 99.50% | 98.50% |
| 1 | (-1, 0) | 98,115 / 98,304 | 99.81% | 99.43% |
| 12345 | (0, 0) | 97,929 / 98,304 | 99.62% | 98.93% |
| 987654321 | (0, 0) | 97,155 / 98,304 | 98.83% | 97.57% |
| 42 | (20, 20) | 97,991 / 98,304 | 99.68% | 99.05% |
| 1 | (10, 10) | 98,181 / 98,304 | 99.87% | 99.77% |
| **Total** | | **587,179 / 589,824** | **99.55%** | **98.88%** |

The new revision gains 970 primary block matches over the preceding
586,209 / 589,824 result, with no regression in any of the six chunk totals.
Non-air matches increased from 185,902 to 186,706 of 188,818 positions.
These tests use the same reference observations as the previous revision.
They are regression measurements, not independent evidence of global parity.

The aquatic generator now evaluates the fixed-seed (2345) single-octave
2D simplex noise used by Molang query.noise. All 117 sampled BDS noise
values matched in the local observation experiment. After-surface rules
are evaluated in biome-specific streams, with the prior eligible rule origin
carried into the iteration expression, and the observed relative order of
surface grass, shallow seagrass, kelp and deep seagrass. Kelp and seagrass
consume the observed additional MT19937 words on successful placement;
occupied aquatic columns preserve the observed failure consumption. Kelp
height selection is still depth-dependent. The seed-1 deep-ocean chunk
improved from 487 to 189 mismatches. Aquatic cross-chunk interactions,
exact block states and some feature failures are not fully established.

Roofed forest placement now uses the original terrain height rather than
prior foliage, observes trunk clearance against existing leaves, and draws
branch positions and lengths along the 2x2 trunk perimeter. The first
reference tree's branch log positions and lengths match the observed BDS
branch stream. The dark forest improved from 1,604 to 1,149 mismatches.
Trunk lean, branch canopy geometry, and all tree variants are still
approximate. The ordinary forest remains at over 99.87% primary matching.
Cave feature geometry and placement remain incomplete; this revision does
not claim a separate cave-decoration fix.

Structure placement now consistently writes both block layers, preserves
water in waterloggable states, respects explicit template waterlogged values
at placement, and clears stale secondary water for solid blocks. Major
structure start positions, jigsaw assemblies, and code-generated layouts have
not been fully verified against BDS. The comparison above disables major structures.

### Structure-enabled comparison

A fresh seed-1 BDS world located a shipwreck at (-184, -136) with `/locate
structure shipwreck`. The full chunk (-12, -9) was captured independently.
The `structured` mode now enables major structure placement in the reference
executable. That chunk matched 97,510/98,304 primary block IDs (99.19%) and
27,746/28,517 BDS non-air positions (97.30%). This result is separate from
the six-chunk benchmark. BDS has 225 wood construction blocks in this chunk;
Perlite generated only five wood construction blocks, of different species.
Template shape comparison identified the upside-down shipwreck shape,
rotated 180 degrees, in the BDS capture. The exact template, material,
rotation and vertical-placement RNG is not established in Perlite. No
unverified shipwreck-generation change has been made. The fixture is
`tests/fixtures/bds_1.26.66.1_seed1_chunk-12_-9_shipwreck_full.json`.

```sh
bedrock_reference_columns data /path/to/fresh-pack 1 -12 -9 structured 1 > shipwreck-columns.txt
python tools/compare_bds_columns.py tests/fixtures/bds_1.26.66.1_seed1_chunk-12_-9_shipwreck_full.json shipwreck-columns.txt --report-only
```

The isolated native feature test includes grass-supported trees, kelp and
seagrass starting above the water, their secondary water layers, and structure
fluid-layer writes, in addition to the existing cave and template tests.

Earlier sparse-column comparisons for seed 42 (0,0) and seed 1 (-1,0)
were 5,722/6,144 and 5,591/6,144, respectively; a preceding corrected revision
matched 6,110/6,144 and 6,104/6,144 on the same observations. The largest residual
full-chunk differences include forest trees, leaf litter, kelp, seagrass,
clay/moss/dripstone features, geodes and some ore/rock overlap. Nether, End,
structure placement, full block states and arbitrary seeds are not established
at 99%. The measured full-chunk result is not a global parity guarantee.
The new full-chunk observations are in `tests/fixtures/*_full.json`.

Reproduce a full-chunk comparison with the CMake test executable:

```sh
python tools/bds_parity_probe.py /path/to/bds reference.json --seed 42 --chunk-x 0 --chunk-z 0 --server-version 1.26.66.1 --column-step 1
bedrock_reference_columns data /path/to/fresh-pack 42 0 0 decorated 1 > perlite-columns.txt
python tools/compare_bds_columns.py reference.json perlite-columns.txt --report-only
```

Strict mode (without `--report-only`) still fails on any mismatch. The probe
also accepts step 2 or 4 for sparser comparisons. The importer was checked
against the supplied BDS archive. The isolated C++ `bedrock_worldgen_test`
and `bedrock_native_feature_test` passed, including the measured rule seeds
and scatter origins, fixed-seed Molang noise values, deterministic feature
placement and biome enumeration.
Full server build and live-client testing are unverified because the external
build dependencies were unavailable.

### Earlier saved-world compatibility results

A two-chunk seed-1 BDS pregeneration run persisted finalized records for both
(-1, 0) and (0, 0). Independently sampled script API block IDs were compared
with the production Perlite subchunk decoder, using records extracted from the
BDS LevelDB write-ahead log. Both chunks matched 6144/6144 sampled primary IDs.
Each chunk's 98,304 biome cells round-tripped through the Perlite Data3D codec.
This is not a full-block-state or live-client comparison.

`bedrock_chunk_fidelity_test` passed in the earlier isolated C++ build. It
exercises block-resolution biome network and storage encoding, point/volume
consistency, legacy paths, clone behavior, malformed input, and secondary layers.
No BDS binaries, BDS behavior packs or third-party libraries are bundled.


### Legacy dimension density and Nether complex placement (50 full chunks)

The shared legacy Nether/End octave gradient must use the original fractional
Y coordinate, not reduce it modulo the octave step a second time. The density
correction is seed-driven, not fixture replay. On the original five Nether
chunks it increases primary-ID matches from 145,503 to 150,978 before the
placement correction; independent Nether holdouts also improve. The End
aggregate improves, though individual End chunks regress.

BDS 1.26.66.1 `/locate` observations in the Nether establish the following
candidate formula across seeds 1 and 42 (32 unique starts, both positive and
negative coordinates): use 30-chunk regions, 4-chunk separation, salt 30084232,
and MT19937 seeded with the low 32 bits of the full region seed formula.
Use the first two words modulo 26 for the X/Z offsets, and the third word
modulo 6 (less than 2 means fortress, otherwise bastion). The production
candidate and type-selection paths now share this calculation. The separate
location test checks all 32 observations, not merely the previous origin
fixtures. The stored raw block-coordinate observations are in
`tests/fixtures/bds_1.26.66.1_nether_structure_locations.json`. Bastion biome
eligibility/rejection behavior and exact fortress and bastion assemblies
remain unverified. A rejected candidate is not rerolled with the incompatible
Java weighted selector. No claim of 100% structure layout accuracy is made.

Six additional complete BDS captures cover Nether seeds 17 (7,-9), 12345
(-12,11), End seeds 17 (0,0), 12345 (-105,32), and seed-42 Nether fortress
(-30,-17) and bastion (24,18) sites. Both candidate starts are independently
confirmed by `/locate`. All six are included, even the weaker holdouts.
The structure-enabled benchmark now covers 50 complete chunks (27 Overworld,
9 Nether, 14 End), 3,866,624 primary block identifiers:

| Dimension | Prior build on expanded set | Updated build | Matched / positions |
|---|---:|---:|---:|
| Overworld | 98.8880% | 98.8880% | 2,624,694 / 2,654,208 |
| Nether | 85.4702% | 87.7550% | 258,800 / 294,912 |
| End | 97.5687% | 98.2496% | 901,444 / 917,504 |
| Combined | 97.5516% | 97.8874% | 3,784,938 / 3,866,624 |

The seven Nether chunks not explicitly labeled as construction sites improve
from 203,529 to 210,800 matching primary IDs out of 229,376. The coarse
solid/open occupancy rises from 219,522 to 227,010 of 229,376 on those seven
chunks. The nine-chunk Nether bedrock union is 14,867/14,867. Including the
new fortress and bastion sites lowers the headline Nether score relative to
older, easier sample sets. Thirteen chunk totals improve, seven regress, and
thirty are unchanged. All 27 Overworld chunks are unchanged.

Construction marker unions (exact primary IDs, penalizing extra positions):

| Structure | Prior | Updated |
|---|---:|---:|
| End pillar | 5,151 / 5,151 | 5,151 / 5,151 |
| Shipwreck | 900 / 957 | 900 / 957 |
| Ruined portal | 672 / 738 | 672 / 738 |
| Village | 310 / 5,338 | 310 / 5,338 |
| Fortress | 0 / 553 | 137 / 1,100 |
| Bastion | 0 / 7,375 | 5 / 7,384 |

The fortress chunk loses 635 primary matches while gaining construction
marker matches; the bastion chunk gains 102 primary matches. Marker unions
change because incorrectly placed extra construction blocks count against
accuracy. Construction site whole-chunk scores should not be mistaken for
layout parity. The partial village decoration pool experiment was reverted
because it regressed the prior village fixture set. Village assembly, native
feature elements, Nether materials and vegetation, End island details, and
exact fortress/bastion geometry remain unfinished.

Reproduce using `tools/benchmark_bds.py` with the CMake
`bedrock_reference_columns` executable, the `data` directory and a freshly
imported BDS behavior pack; the two complete comparison JSONs are
`terrain-nether-placement-baseline.json` and
`terrain-nether-placement-current.json`. The eight focused tests passed in the
isolated native build, including `bedrock_nether_structure_test`. See
`terrain-nether-placement-focused-tests.txt`. Full server compilation and
live gameplay are still unverified because external dependencies are not
available in the isolated build environment. No BDS executable, game pack,
or third-party library is included.

### Bastion pool resolution and Nether materials (55 full chunks)

Bastion jigsaws reference logical pools whose names do not always correspond
to directories in the extracted pack. The importer stores some names as
flattened prefixes (for example `treasure/walls/outer__*`, `units/stages/stage_0_*`
and `hoglin_stable/large_stables/inner_*`). The generator now resolves these
pools, including mirrored stairs and several explicit alias pools, while
leaving unrelated custom pool lookup unchanged. The bastion start uses the
native chunk MT stream with subtype selection preceding rotation, and aligns
the rotated bounding box to the starting chunk. These are tested corrections
but the full native pool weights, processors, random sequence, and assembly
are not yet known. Five new actual BDS chunk captures cover three additional
fortresses and two additional bastions (seeds 1 and 42). All are included.

The capped Nether surface depth is raised from two to three blocks, consistent
with common observed layers but not an exact implementation of all surfaces.
The old Java-style soul sand vein pass is replaced by a rule-seeded candidate
using the supplied vanilla pack's twelve size-12 veins, coordinate order,
height range, and soul sand valley restriction. The rule seed and ore geometry
are based on the native Overworld implementation; the precise Nether stream
and feature ordering remain unverified. Neighboring origins are replayed to
allow veins crossing chunk borders. Other Nether ores, fungi and decorations
still use approximate generation.

Both the previous and updated reference executables were run over the same
55 full chunks with structures enabled, 4,030,464 primary-ID positions:

| Dimension | Prior build | Updated build | Updated matches / positions |
|---|---:|---:|---:|
| Overworld (27) | 98.8880% | 98.8880% | 2,624,694 / 2,654,208 |
| Nether (14) | 83.7141% | 84.5016% | 387,653 / 458,752 |
| End (14) | 98.2496% | 98.2496% | 901,444 / 917,504 |
| Combined | 97.0156% | 97.1052% | 3,913,791 / 4,030,464 |

Eight chunk totals improve, one regresses and 46 are unchanged. The regression
is seed 42 Nether chunk (-4,5), which loses 598 primary-ID matches, predominantly
from the capped surface change. The overall improvement is 3,613 positions.
All 23,095 Nether bedrock positions still match. Lower headline scores than the
previous 50-chunk release reflect the extra structure-heavy references.

| Construction-marker union | Prior matches / union | Updated matches / union |
|---|---:|---:|
| Bastion (3 sites) | 13 / 19,367 | 2,642 / 22,689 |
| Fortress (4 sites) | 421 / 5,372 | 421 / 5,372 |
| Village | 310 / 5,338 | 310 / 5,338 |
| Shipwreck | 900 / 957 | 900 / 957 |
| Ruined portal | 672 / 738 | 672 / 738 |
| End pillar | 5,151 / 5,151 | 5,151 / 5,151 |

The three bastion samples gain 1,790, 276 and 563 exact construction-marker
matches, respectively, and all three whole-chunk scores improve. The increased
marker union reflects additional extra construction blocks; layout is far from
exact. Fortress geometry and height selection were investigated but no layout
change is shipped. Village, Overworld vegetation, cave decoration and End
algorithms are unchanged in this revision; these still need further work.

The complete paired reports are `terrain-bastion-materials-baseline.json` and
`terrain-bastion-materials-current.json`. All eight focused native C++ tests
passed; the Nether structure test additionally checks seven synthetic logical
pool discovery cases. See `terrain-bastion-materials-focused-tests.txt`.
Full server compilation and live client gameplay are unverified because the
full external dependency build is unavailable. No BDS binary or imported pack
is included in the source archive.


## Native Nether fortress assembly

The previous fortress implementation started with a synthetic spawner room
and added generic bridges. The new generator uses the native regional MT19937
stream, after the two candidate-coordinate draws and structure-type draw.
The assembly starts with a 19 x 19 x 10 bridge crossing, expands the weighted
bridge and castle pools, consumes the repeat/limit/collision-dependent random
choices, selects pending pieces by random index, and relocates the completed
layout vertically. Piece-specific orientations and selected downward support
columns are applied in the normal chunk structure writer. The start geometry,
bridges, turns, crossing windows, throne and wart-room geometry were compared
with the existing native full-chunk references. Some room interiors, end
fillers, states, block entities, loot and decorations remain approximations.

`tests/fixtures/bds_1.26.66.1_fortress_layouts.json` contains runtime observations
of generated piece kinds, directions, and inclusive bounding boxes after
vertical relocation. It contains no game executable, raw runtime memory, or
addresses. The first four sites were used in development; three additional
sites on seed 12345 are holdouts. The new C++ regression test compares all
912 pieces in generation order across the seven sites, verifies that their
bounding boxes do not overlap, and tests the same production assembly path.
The holdout observations test layouts, not all blocks of those fortresses.

The 14 Nether chunks were generated again using the updated reference executable;
unchanged Overworld and End reference-column outputs were reused because the
changes are restricted to Nether fortress templates and their support columns.
All 55 chunks remain in the comparison, 4,030,464 primary identifiers in total.

| Dimension | Prior build | Updated build | Updated matches / positions |
|---|---:|---:|---:|
| Overworld (27) | 98.8880% | 98.8880% | 2,624,694 / 2,654,208 |
| Nether (14) | 84.5016% | 86.0578% | 394,792 / 458,752 |
| End (14) | 98.2496% | 98.2496% | 901,444 / 917,504 |
| Combined | 97.1052% | 97.2823% | 3,920,930 / 4,030,464 |

All four sampled fortress chunks improved; the other 51 are unchanged. The
combined gain is 7,139 primary identifiers. The four fortress chunks improve
from 110,889 to 118,028 matches out of 131,072. Their construction-marker
union improves from 421 / 5,372 (7.8369%) to 3,069 / 3,200 (95.9062%);
3,069 of the 3,157 native marker positions match, with 43 extra positions.
Nether bedrock remains 23,095 / 23,095. The seven Nether samples without a
structure-site label remain at 92.3305% primary identifier accuracy.
Bastion, village, shipwreck, portal and End pillar marker scores are unchanged.

See `terrain-fortress-current.json` and the previous
`terrain-bastion-materials-current.json` for the paired reports. All eight
previous focused native tests passed, as did the new fortress layout test
with the expanded holdout fixture. See `terrain-fortress-focused-tests.txt`.
Full server compilation and live gameplay are still unverified; the focused
build uses the available local world-generation objects and dependency shim.
No BDS binaries or imported vanilla pack are bundled. Existing generated
chunks are not automatically regenerated.

### Native Nether surface follow-up

The supplied BDS 1.26.66.1 crimson and warped forest biome definitions specify
nylium top/sea-floor materials, with netherrack middle/foundation. Inspection
of the full-chunk observations also found nylium directly beneath the roof
bedrock and below lava. The revised forest column writer restores the density
substrate, then applies a one-block top to exposed dry and submerged floors and
the first block beneath the roof bedrock. The material adjustment uses the
existing native surface noise implementation, cached per backend; its exact
Nether-specific calibration and sea-floor depth rules are not yet verified.
The basalt-deltas capped builder lists basalt and blackstone as floor materials,
and only basalt as ceiling material. The revised writer fills the observed
three-block exposed cap, keeps the previous blackstone floor choice, and does
not overwrite cavities, lava or the unexposed world boundaries. Floor noise
and cap variations remain approximate. Soul sand valley generation is unchanged.

A candidate based on the behavior-pack small-plant scatter distributions was
reverted: it lost 114 matching primary identifiers relative to the initial
forest-surface correction. Native fungus, roots, and vines are not claimed fixed.

All 14 Nether reference chunks were generated again using the final focused
reference executable. The other 41 column dumps were reused because no
Overworld or End path changed. Compared with `terrain-fortress-current.json`:

| Dimension | Previous | Updated | Matching / positions |
|---|---:|---:|---:|
| Overworld (27) | 98.8880% | 98.8880% | 2,624,694 / 2,654,208 |
| Nether (14) | 86.0578% | 86.4820% | 396,738 / 458,752 |
| End (14) | 98.2496% | 98.2496% | 901,444 / 917,504 |
| Combined (55) | 97.2823% | 97.3306% | 3,922,876 / 4,030,464 |

The seven Nether chunks without an explicit structure-site label improve from
211,784 to 212,650 / 229,376 (92.3305% to 92.7080%). Nether non-air accuracy
improves from 85.2253% to 85.6232%. Nether bedrock remains 23,095 / 23,095.
Seven chunks improve, one (seed 1, origin Nether) loses three matches, and
47 remain unchanged. All construction-marker scores remain unchanged.

`terrain-nether-surface-current.json` contains the full report. All nine
focused suites pass (`terrain-nether-surface-focused-tests.txt`), including
new production-column checks for dry/submerged floors, roof thickness,
basalt/blackstone caps and preservation of non-foundation blocks. These are
existing reference samples, not fresh independent holdouts. Full server
compilation and live gameplay remain unverified. No BDS executable, imported
vanilla behavior pack or external dependency source tree is included.

### Native Nether built-in decoration follow-up

Direct runtime observations of the supplied BDS 1.26.66.1 server showed that
legacy Nether built-in features use one MT19937 stream per source chunk, seeded
with the Bedrock decoration seed. The native schedule runs eight open springs,
variable fire and glowstone attempts, ten additional glowstone attempts, two
mushroom patches, ten gold and sixteen quartz veins, sixteen closed springs,
nine magma veins, two gravel veins and two blackstone veins. Fire and mushroom
patches consume 384 random words per invocation; successful glowstone growth
consumes 7,500. Veins use the same native single-precision geometry as the
Overworld ore writer, with the +8 X/Z center offset. The native schedule
regression checks 151 observed feature origins across two source chunks in
seed 1, including a successful glowstone branch. That test injects observed
success/failure only to isolate the schedule; production uses terrain predicates.
The production writer replays the four possible source chunks with independent
local overlays, preserves raw terrain and previously placed structure blocks,
and commits only changes inside the destination chunk. Repeat generation in
opposite chunk order was tested. Existing soul-sand rules are preserved;
ancient debris and biome-specific fungus/plant features remain approximate.

All 14 Nether reference chunks were regenerated with the final focused
executable. The remaining 41 column outputs were reused because their production
generation paths did not change. The 55-chunk benchmark includes major structures:

| Dimension | Previous | Updated | Matching / positions |
|---|---:|---:|---:|
| Overworld (27) | 98.8880% | 98.8880% | 2,624,694 / 2,654,208 |
| Nether (14) | 86.4820% | 90.8955% | 416,985 / 458,752 |
| End (14) | 98.2496% | 98.2496% | 901,444 / 917,504 |
| Combined (55) | 97.3306% | 97.8330% | 3,943,123 / 4,030,464 |

The seven Nether chunks not explicitly labelled as structure sites improve
from 212,650 to 222,530 / 229,376 (92.7080% to 97.0154%). All fourteen Nether
chunks improve and the remaining 41 are unchanged: 20,247 additional matching
primary identifiers and no full-chunk regressions. Nether non-air matching
improves to 91.4434%; all 23,095 bedrock positions still match. Fortress-site
whole-chunk accuracy improves to 96.0136% and bastion-site accuracy to 69.7917%,
but construction-marker scores are unchanged (95.91% and 11.64%). The improvement
is in their surrounding terrain, not their structure layouts.

The updated benchmark script additionally reports Nether block-specific
intersection/union counts (including incorrect extra positions, and naturally
occurring blocks with the same IDs). This is not a distinct per-feature instance
or block-state comparison. Across all fourteen Nether references:

| Block ID | Previous union | Updated union | Updated matching / reference |
|---|---:|---:|---:|
| `quartz_ore` | 0.30% | 82.30% | 1,841 / 1,988 |
| `nether_gold_ore` | 0.00% | 81.96% | 618 / 693 |
| `magma` | 5.18% | 81.32% | 4,409 / 4,803 |
| `gravel` | 0.23% | 81.89% | 2,275 / 2,534 |
| `blackstone` | 4.91% | 45.87% | 2,123 / 3,499 |
| `glowstone` | 0.00% | 47.30% | 35 / 57 |
| `ancient_debris` | 0.00% | 0.00% | 0 / 53 |

The full measurements are in `terrain-nether-features-baseline.json` and
`terrain-nether-features-current.json`. All ten focused suites pass
(`terrain-nether-features-focused-tests.txt`). The observed source-coordinate
sequence is not proof of exact feature geometry or eligibility in arbitrary
chunks. Ancient debris, forest vegetation, remaining surface/ceiling predicates,
major structure layouts, Overworld decorations and End differences remain
unfinished. The benchmark uses existing reference chunks rather than fresh
independent block captures. Full server compilation and live gameplay remain
unverified. No BDS executable, imported pack, runtime memory dumps, or external
dependency source trees are included.


## Native ancient debris scatter and sparse-ore walks

The ancient debris pass now independently reseeds the native MT19937
chunk decoration stream, consumes the preceding biome-dispatch draws, and
makes two deep attempts (Y 8..23) and three wider attempts (Y 8..119).
The sparse clusters select up to three or two candidate cells respectively;
each successive candidate restarts at the origin and walks twice its index
in one of six cardinal directions. Only eligible netherrack, basalt and
blackstone cells without adjacent air are replaced. Neighboring source
chunks are replayed deterministically, with writes confined to the target
chunk. Existing unrelated vegetation random seeds are preserved.

The origin regression uses all five directly observed attempts from each
of 70 source chunks in the earlier seed-1 runtime trace (350 observations).
The test supplies the observed preceding biome RNG consumption (one or two
words) to isolate the debris schedule. Production approximates that count
from the center biome; it predicts 67 of those 70 traced counts. These
observations are not independent new terrain captures or global proof of
exact biome dispatch. The synthetic terrain test checks deterministic replay,
exposure rejection, preservation of raw chunks and placed structure blocks.

The same 55 full reference chunks were compared against the previous Nether
feature revision: 14 Nether chunks were regenerated; the other 41 outputs
were reused because their generation paths did not change.

| Measurement | Previous | Updated |
|---|---:|---:|
| Overworld primary IDs | 98.8880% | 98.8880% |
| Nether primary IDs | 90.8955% | 90.9082% |
| Nether non-air | 91.4434% | 91.4601% |
| Nether non-structure-labelled chunks | 97.0154% | 97.0272% |
| End primary IDs | 98.2496% | 98.2496% |
| Combined primary IDs | 97.8330% | 97.8344% |
| Ancient debris reference coverage | 0 / 53 | 53 / 53 |
| Ancient debris intersection/union | 0 / 58 | 53 / 55 (96.36%) |

All 14 Nether chunks improved, with 58 additional matching blocks and no
full-chunk regressions. All 53 expected debris positions match. The two extra
positions are seed 42 (-475,13,-272) and seed 1 (383,69,159), where the BDS
reference has air instead of the generated solid substrate. No claim of
exact debris geometry for all seeds or mixed biomes is made. The construction
marker scores and bedrock matching remain unchanged. Bastion/village assembly,
remaining surface materials and vegetation, cave decoration, and outer End
terrain are not resolved by this change. Capped-surface behavior was investigated
but no unverified replacement was retained. Full server compilation and live
gameplay are still unverified.

See `terrain-ancient-debris-baseline.json`,
`terrain-ancient-debris-current.json`, and
`terrain-ancient-debris-focused-tests.txt` for the comparison and focused test
results. Only source and derived regression observations are distributed;
no BDS binary, pack, runtime memory dump or external dependency tree is included.
