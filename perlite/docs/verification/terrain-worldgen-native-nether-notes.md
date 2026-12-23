# Native Nether surface and bastion assembly comparison

BDS version 1.26.66.1. The previous assembly/caves/vegetation revision is the baseline. All 55 reference chunks are evaluated using primary block identifiers (4,030,464 cells), not complete block states, entities, or NBT. The supplied BDS vanilla pack was imported locally, not embedded in the archive. Production generation does not access reference chunks.

## Retained changes

- Nether capped surface materials: use four seed-derived improved-Perlin fields, two for floor selection and two for ceiling selection. Basalt deltas choose basalt or blackstone floors and basalt ceilings; soul sand valleys independently choose soul sand or soil. The gravel beach rule uses the native coordinate field and the sea-level band.
- Variable cap depth: use the four-octave native surface simplex stream initialized after 44 legacy octave initializations; sample at 1/16 scale and consume the chunk RNG after the 512 bedrock thickness draws. Apply both caps against the unmodified density substrate. The precise RNG draw order across mixed-biome columns remains to be verified.
- Bastions: use the recovered ordered start templates, regional MT stream after three draws, rotation/type/singleton pool selection sequence, and depth 15. Keep the existing rotated bounding-box anchor and child-piece assembly pending further work. Candidate placement and type selection continue to match all 32 recorded locate observations. Exact child rotations, collision and pool weights remain unresolved.
- Preserve the earlier Windows `Vec3I` to `BlockCoordinates` assignment fix and all previously accepted Overworld and End generation changes.
- Add four full-column Nether surface regressions in three seeds, deterministic replay, variable-depth synthetic column tests and exact expected soul-soil coverage checks.

## Measured results

| Component | Previous | Current |
| --- | ---: | ---: |
| Overall primary IDs | 3,963,070/4,030,464 | 3,973,595/4,030,464 |
| Nether primary IDs | 418,906/458,752 | 429,431/458,752 |
| Nether surface markers | 14,694/24,840 | 18,053/23,377 |
| Bastion construction markers | 2,642/22,689 | 5,408/24,923 |
| Nether vegetation | 456/1,802 | 441/1,605 |
| Village construction markers | 554/4,548 | 554/4,548 |
| Overworld ores | 8,695/9,860 | 8,695/9,860 |
| Overworld vegetation | 1,344/4,064 | 1,344/4,064 |
| Aquatic vegetation | 2,348/3,659 | 2,348/3,659 |
| Cave decoration | 665/3,863 | 665/3,863 |
| End stone | 98,239/98,239 | 98,239/98,239 |
| End chorus | 107/107 | 107/107 |

9 chunks improve, 46 are unchanged, none regress by total primary ID agreement. All three bastion chunks improve (+5,270, +44, +543); the largest gain includes both assembly and surface fixes. All 3,665 expected soul-soil cells match; 77 extra soul-soil cells remain. Nether vegetation union agreement improves despite 15 fewer matching plants; fewer extra plants are generated, partly because of structure changes. These marker metrics penalize missing and extra cells and are not structural equivalence tests.

The native forest adjustment candidate gained surface matches but regressed the existing giant-fungus fixture, so the prior forest adjustment is restored. Alternative bastion anchoring and jigsaw shuffling, native vine-cluster candidates and the unverified crimson wart noise adjustment were not retained. Exact ore placement, village/bastion assembly, vegetation, cave decoration and the remaining Nether material differences still require work. The End generator is unchanged; one non-terrain fire cell differs.

## Build and validation scope

The standalone GCC C++23 terrain harness passed 11 focused test suites (nine on the first verification build, plus the Nether surface and vegetation suites rerun after restoring the forest adjustment). The final comparison reused the unchanged Overworld and End outputs from this turn and regenerated all 14 Nether chunks after that restoration. See the JSON reports and test log for results. Full Windows CI was not run; pinned dependencies were unavailable. No fresh BDS world captures were obtained, so all results are bounded to the existing observations. No BDS binaries or third-party build dependencies are bundled.
