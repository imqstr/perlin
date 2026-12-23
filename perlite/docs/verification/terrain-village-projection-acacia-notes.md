# Village ground projection, multiface placement and acacia parsing

This revision continues from `perlite-current-bds-parity.zip`, which was rebased onto the supplied current source. No fixture coordinates or reference blocks are consulted during production generation.

## Changes

- Legacy village terrain-matching pieces project onto the undecorated ground height when available. Other structure types retain their existing projection.
- Multiface searches reject a solid origin instead of searching out through an adjacent opening. The changed feature stream can also change later placements; this is not a recovered native RNG sequence.
- The tree-feature parser accepts acacia trunk and canopy definitions, with bounded lean, branch and leaf placement using the supplied ranges. This is a pack-driven approximation of geometry. The attempted legacy savanna tree scatter overgenerated trees and was not enabled. Direct acacia support has a synthetic regression test, not a claim of native savanna parity.

## Measured results

The two capture sets are reported separately. All 70 full captures were generated again. Construction markers measure position union, not structure identity. All state names are compared literally; no alias-based score inflation.

| Measurement | Baseline | Current |
| --- | ---: | ---: |
| overworld primary IDs | 2,626,661/2,654,208 (98.9621%) | 2,626,721/2,654,208 (98.9644%) |
| nether primary IDs | 430,208/458,752 (93.7779%) | 430,208/458,752 (93.7779%) |
| the_end primary IDs | 917,503/917,504 (99.9999%) | 917,503/917,504 (99.9999%) |
| Village markers | 554/4,548 (12.1812%) | 589/4,525 (13.0166%) |
| Bastion markers | 5,408/24,923 (21.6988%) | 5,408/24,923 (21.6988%) |
| overworld_ores | 8,695/9,860 (88.1846%) | 8,695/9,860 (88.1846%) |
| overworld_vegetation | 1,344/4,064 (33.0709%) | 1,383/4,213 (32.8270%) |
| overworld_aquatic_vegetation | 2,348/3,659 (64.1705%) | 2,348/3,659 (64.1705%) |
| overworld_cave_decoration | 665/3,863 (17.2146%) | 658/3,813 (17.2568%) |
| nether_surface_materials | 18,695/23,290 (80.2705%) | 18,695/23,290 (80.2705%) |
| nether_vegetation | 603/1,633 (36.9259%) | 603/1,633 (36.9259%) |
| end_stone | 98,239/98,239 (100.0000%) | 98,239/98,239 (100.0000%) |
| end_chorus | 107/107 (100.0000%) | 107/107 (100.0000%) |
| New capture IDs | 974,735/983,040 (99.1552%) | 974,737/983,040 (99.1554%) |
| New capture exact permutations | 950,409/983,040 (96.6806%) | 950,407/983,040 (96.6804%) |

The original captures gained 60 primary-ID matches. Fifteen chunks improved, 36 were unchanged and four regressed (28 lost positions total). The permutation captures gained two primary matches but lost two exact state matches. Glow lichen generated count fell from 152 to 102, with one expected position still matching. The cave marker union improved slightly despite losing seven matching solid dripstone blocks. Overworld vegetation marker accuracy fell despite gaining 39 matching positions, because the number of extra generated plants increased. These tradeoffs are retained explicitly; this is not monotonic improvement across every category.

## Verification and remaining limitations

All 11 focused C++ tests, three Python permutation tests and the existing isolated coordinate-assignment executable passed. The synthetic feature test now checks an acacia trunk with a lean and branch, leaf canopy, deterministic replay and rejection of solid multiface origins. Full Windows build and fresh BDS captures are not verified in this environment. The standalone comparison used the supplied version-matched pack. No external dependency trees, generated binaries or BDS assets are included in the source archive.

Alternative native jigsaw connector ordering, expanded legacy expression handling, spruce selector, cross-source ore overlay, and savanna scatter were tested and rejected when the comparison worsened. Bastions, precise village child-piece selection, native ore residuals, vegetation and cave decoration remain incomplete. The End fixture results are unchanged. The benchmark is finite and cannot prove world-wide 1:1 equivalence.
