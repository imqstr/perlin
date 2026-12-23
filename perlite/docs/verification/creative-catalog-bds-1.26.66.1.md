# BDS creative catalog verification

Source: BDS 1.26.66.1, `behavior_packs/vanilla_1.26.50/__brarchive/item_catalog.brarchive`, the latest applicable vanilla catalog in the supplied distribution. The `crafting_item_catalog.json` MCB payload SHA-256 is `746f339980ad5fa851525cb089227e6e5d6511dcf43b1d0a1e1606e7307e8557`.

| Category | Catalog entries |
| --- | ---: |
| Construction | 567 |
| Nature | 439 |
| Equipment | 367 |
| Items | 432 |
| Total | 1805 |

The source has 120 ordered sections (84 named groups and 36 unnamed ranges). Item identifiers, aux values, group order and icons are retained. Registry order is independent of creative order. Missing registry entries are logged and safely omitted rather than assigned invalid network IDs.

Regenerate or check using the original BDS ZIP (not shipped with Perlite):

```sh
python tools/gen_creative_catalog.py bedrock-server-1.26.66.1.zip --version 1.26.66.1
python tools/gen_creative_catalog.py bedrock-server-1.26.66.1.zip --version 1.26.66.1 --check
```

Verification performed: exact generator reproduction; all source identifiers and icons present in the supplied running BDS's item registry; focused C++ test (`server_creative_test`) compiled and passed with the generated protocol codecs, including full packet round-trip, ordered group/icon/entry comparisons, item metadata, creative entry lookup, legacy block variants and reduced registry behavior.

Limitations: the source catalog is not a capture of the live creative packet. Runtime-generated entries (potentially including enchanted books, banners and fireworks) are not specified in this catalog and are not fabricated here. The live BDS client connection was blocked by the execution environment, so exact live packet and rendered menu parity remain unverified. Perlite's existing 1.26.60 protocol and minecraft-data pin are unchanged. The complete build and actual Perlite registry completeness could not be checked because external dependency downloads failed; inspect the startup creative catalog counts and missing-entry warnings on a normal build.
