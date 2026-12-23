# BDS 1.26.66.1 world-generation comparison

This revision is an incremental reconstruction, not a complete native generator. The baseline is the preceding ore and Nether small-plant revision. Both measurements use the same 55 full-chunk fixtures (4,030,464 primary block IDs), structures enabled and a locally imported BDS 1.26.66.1 vanilla pack. No fixture-dependent block placement is added to production generation. The comparison does not measure block states, NBT, entities, or all possible seeds/coordinates.

## Retained changes

- Village assembly: candidate region-seeded RNG with four initial words skipped. This improves fixture marker overlap, but the exact native assembly seed, draw schedule, abandoned-village processing and layout remain unresolved. Bastion RNG is unchanged.
- Plains vegetation: evaluate the previously unsupported vanilla noise-conditional iteration expression, using the existing Molang noise implementation. This is not a general-purpose Molang parser.
- Large dripstone: separate solid tapered formations from small pointed-dripstone clusters, search opposing cave surfaces and respect host materials and cavity height. Shape/radius sampling remains approximate. Of 1,881 expected solid dripstone positions, 471 match (previously 26); 1,468 are generated, previously 100. Pointed-dripstone overlap declines from four to two. The selected taper reduces excess solid placements relative to the wider candidates.
- Giant Nether fungi: distinct cap underside, interior, edge and corner branches; corrected cap height radius condition; replaceability and vine RNG ordering refinements. Stem/cap placement and cross-chunk interactions remain incomplete.
- Previous Windows coordinate-assignment fix, ore exposure RNG and End decoration changes are retained.

## Measurement

| Component | Previous | Current |
| --- | ---: | ---: |
| Overall primary IDs | 3,962,091/4,030,464 | 3,963,070/4,030,464 |
| Overworld ores | 8,694/9,859 | 8,695/9,860 |
| Overworld vegetation | 1,129/3,799 | 1,344/4,064 |
| Aquatic vegetation | 2,348/3,659 | 2,348/3,659 |
| Cave decoration | 222/3,063 | 665/3,863 |
| Nether vegetation | 367/2,312 | 456/1,802 |
| Nether surface markers | 14,694/24,840 | 14,694/24,840 |
| Village construction markers | 310/5,338 | 554/4,548 |
| Bastion construction markers | 2,642/22,689 | 2,642/22,689 |
| End stone | 98,239/98,239 | 98,239/98,239 |
| End chorus | 107/107 | 107/107 |

Component denominators are the union of expected and generated marker positions, and construction markers are a proxy for assembly rather than a direct structural equivalence test. Thirteen chunks improve, 37 are unchanged, five regress. See the two JSON reports for per-chunk counts and complete component breakdowns. The remaining ore discrepancy has not been materially corrected. The End generator remains unchanged and one non-terrain fire block differs.

Rejected experiments include alternative bastion assembly RNG, village rotation/shuffle alternatives, ore replacement and exposure variants, a fixed-noise capped Nether surface depth model, vine scatter variations and other dripstone tapers. The retained revision is not a claim of complete parity for any unverified component.

## Build limitations

The complete Windows CI build was not run here: pinned external dependencies could not be fetched. Focused terrain and protocol tests were compiled locally against regenerated headers and the existing standalone terrain harness. The archive does not bundle BDS binaries or external dependencies. Fresh BDS capture stalled during startup, so the comparison uses existing BDS observations.
