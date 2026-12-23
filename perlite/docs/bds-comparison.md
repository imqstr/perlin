# Comparing with the Bedrock Dedicated Server

Perlite's terrain, mob, loot and redstone rules are its own code. They aim at the behaviour of the Bedrock Dedicated Server (BDS) but are not block for block the same. The tools here record what a real BDS does, so a change can be compared with it. Nothing in this page is needed to build or run Perlite.

All of them need your own copy of BDS, unpacked, stopped and used for nothing else. They create a temporary world and behavior pack, put `server.properties` back afterwards and never touch the executable. Recorded observations live in `tests/fixtures`.

| Tool | What it does |
| --- | --- |
| `tools/import_bds_pack.py <bds.zip> <new folder>` | Merges the vanilla behavior packs of a BDS download into one folder, newest version last. |
| `tools/bds_parity_probe.py <bds> <out.json> --seed 42 --chunk-x 0 --chunk-z 0 --column-step 1` | Records the blocks of one chunk. |
| `tools/bds_automation_probe.py <bds> <out.json> --probe crafter` | Records redstone, container, animal, loot and fishing observations. |
| `tools/bds_pregenerate.py <bds> <new world> --seed 42` | Lets BDS generate an area and copies the world. |
| `tools/compare_bds_columns.py <reference.json> <columns.txt>` | Compares a recorded chunk with Perlite's. |
| `tools/benchmark_bds.py`, `tools/benchmark_bds_nether_biomes.py` | Score every recorded chunk at once. |

The test build makes the Perlite side of the comparison:

```sh
bedrock_reference_columns perlite/data <imported pack> 42 0 0 > columns.txt
python3 perlite/tools/compare_bds_columns.py reference.json columns.txt --report-only
```

`bedrock_pack_integration_test <data> <imported pack>` checks that the generator reads an imported pack. The server itself never reads one.
