#!/usr/bin/env python3
"""Run all full-chunk BDS 1.26.66.1 fixtures with major structures enabled.

Requires the built bedrock_reference_columns executable and a freshly imported
vanilla behavior pack. --columns-dir/--prefix permits comparison of saved runs.
"""
import argparse
from collections import defaultdict, Counter
import json
from pathlib import Path
import subprocess
import tempfile
from compare_bds_columns import load_reference, load_actual, compare

NETHER_FEATURE_IDS = {"minecraft:" + name for name in (
    "quartz_ore", "nether_gold_ore", "magma", "gravel", "blackstone", "glowstone",
    "ancient_debris", "lava", "fire", "brown_mushroom", "red_mushroom"
)}


# Compare rare blocks separately from ubiquitous terrain and air. These are
# position-union markers, not a proof of feature identity, states or generation
# stage (some materials also appear as ores or in structure templates).
COMPONENT_MARKERS = {
    'nether_vegetation': ('nether', {
        'crimson_stem','warped_stem','nether_wart_block','warped_wart_block',
        'shroomlight','crimson_roots','warped_roots','nether_sprouts',
        'crimson_fungus','warped_fungus','weeping_vines','twisting_vines',
        'weeping_vines_plant','twisting_vines_plant'}),
    'nether_surface_materials': ('nether', {
        'soul_sand','soul_soil','crimson_nylium','warped_nylium',
        'basalt','blackstone','gravel'}),
    'overworld_ore_blocks': ('overworld', {
        *{ore+'_ore' for ore in ('coal','iron','copper','gold','redstone','lapis','diamond','emerald')},
        *{'deepslate_'+ore+'_ore' for ore in ('coal','iron','copper','gold','redstone','lapis','diamond','emerald')},
        'lit_redstone_ore','deepslate_lit_redstone_ore'}),
    'overworld_vegetation': ('overworld', {
        *{wood+'_'+part for wood in ('oak','spruce','birch','jungle','acacia','dark_oak','mangrove','cherry','pale_oak')
          for part in ('log','leaves','wood')},
        'short_grass','tall_grass','fern','large_fern','deadbush','cactus','reeds','bamboo','vine',
        'dandelion','poppy','blue_orchid','allium','azure_bluet','red_tulip','orange_tulip','white_tulip',
        'pink_tulip','oxeye_daisy','cornflower','lily_of_the_valley','sunflower','lilac','rose_bush','peony',
        'leaf_litter','pink_petals','wildflowers','firefly_bush','sweet_berry_bush','brown_mushroom','red_mushroom',
        'brown_mushroom_block','red_mushroom_block','mushroom_stem','pumpkin','melon_block',
        'mangrove_roots','muddy_mangrove_roots'}),
    'overworld_aquatic_vegetation': ('overworld', {
        'kelp','kelp_plant','seagrass','tall_seagrass','sea_pickle','waterlily','lily_pad'}),
    'overworld_cave_decoration': ('overworld', {
        'moss_block','moss_carpet','azalea','flowering_azalea','hanging_roots',
        'small_dripleaf_block','big_dripleaf','spore_blossom','pointed_dripstone',
        'dripstone_block','cave_vines','cave_vines_body_with_berries',
        'cave_vines_head_with_berries','glow_lichen','sculk','sculk_vein',
        'sculk_sensor','sculk_shrieker','sculk_catalyst'}),
    'overworld_ores': ('overworld', {
        host + ore + '_ore' for host in ('', 'deepslate_')
        for ore in ('iron', 'copper', 'gold', 'redstone', 'lapis', 'diamond', 'emerald', 'coal')}),
    'end_stone': ('the_end', {'end_stone'}),
    'end_chorus': ('the_end', {'chorus_plant','chorus_flower'}),
}
COMPONENT_MARKERS = {k:(dim,{'minecraft:'+v for v in names})
                     for k,(dim,names) in COMPONENT_MARKERS.items()}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--fixtures', type=Path, default=Path(__file__).resolve().parents[1]/'tests/fixtures')
    p.add_argument('--reference-exe', type=Path)
    p.add_argument('--data', type=Path)
    p.add_argument('--pack', type=Path)
    p.add_argument('--columns-dir', type=Path)
    p.add_argument('--prefix', default='')
    p.add_argument('--output', type=Path)
    p.add_argument('--strict', action='store_true')
    args = p.parse_args()
    if args.columns_dir is None and not all((args.reference_exe,args.data,args.pack)):
        p.error('supply --columns-dir or --reference-exe, --data and --pack')
    paths = sorted(args.fixtures.glob('bds_1.26.66.1_*_full.json'))
    if not paths:
        p.error('no full fixtures found')
    totals = defaultdict(Counter)
    rows = []
    nether_features = defaultdict(Counter)
    components = defaultdict(Counter)
    component_blocks = defaultdict(lambda: defaultdict(Counter))
    seen = set()
    with tempfile.TemporaryDirectory(prefix='perlite-benchmark-') as tmp:
        for path in paths:
            reference_states, actual_states = {}, {}
            fixture, ref = load_reference(path, reference_states)
            dimension = fixture.get('dimension','overworld')
            seed = fixture['seed']; x,z = fixture['chunk']
            key = (dimension, seed, x, z)
            if fixture.get('column_step') != 1 or key in seen:
                raise ValueError(f'invalid or duplicate full reference: {path.name}')
            seen.add(key)
            if args.columns_dir is None:
                column_path = Path(tmp)/'columns.txt'
                with column_path.open('w',encoding='utf-8') as stream:
                    command = [str(args.reference_exe.resolve()), str(args.data.resolve()), str(args.pack.resolve()),
                               str(seed), str(x), str(z), 'structured', '1', dimension]
                    if 'permutation_palette' in fixture:
                        command.append('--block-states')
                    subprocess.run(command, stdout=stream, check=True)
            else:
                column_path = args.columns_dir/(args.prefix+path.stem+'.txt')
            actual = load_actual(column_path, actual_states)
            result, diff = compare(fixture, ref, actual, reference_states, actual_states)
            if dimension == 'nether':
                for pos, expected in ref.items():
                    generated = actual[pos]
                    if expected in NETHER_FEATURE_IDS:
                        nether_features[expected]['reference'] += 1
                    if generated in NETHER_FEATURE_IDS:
                        nether_features[generated]['generated'] += 1
                        if generated == expected:
                            nether_features[generated]['matched'] += 1
            for name,(dim,ids) in COMPONENT_MARKERS.items():
                if dim != dimension:
                    continue
                c = components[name]
                for pos,expected in ref.items():
                    generated = actual[pos]
                    want,got = expected in ids, generated in ids
                    if want or got:
                        c['union'] += 1
                        c['reference'] += want
                        c['generated'] += got
                        c['matched'] += expected == generated
                        if reference_states:
                            c['permutation_positions'] += 1
                            c['permutations_matched'] += expected == generated and reference_states[pos] == actual_states[pos]
                        if want:
                            component_blocks[name][expected]['reference'] += 1
                        if got:
                            component_blocks[name][generated]['generated'] += 1
                            component_blocks[name][generated]['matched'] += expected == generated
            row = dict(fixture=path.name,dimension=dimension,seed=seed,chunk=[x,z],structure=fixture.get('structure'),**result)
            rows.append(row)
            totals[dimension].update(result)
            if fixture.get('structure'):
                totals['major_structure_sites'].update(result)
                totals['structure:'+fixture['structure']].update(result)
            print(f'{dimension:10} {seed:12} ({x:5},{z:5}) {result["matched"]:6}/{result["positions"]:6} {result["matched"]/result["positions"]:.4%} {fixture.get("structure") or ""}',flush=True)
    for name, r in totals.items():
        nonair = f'{r["nonair_matched"]/r["nonair"]:.4%}' if r['nonair'] else 'n/a'
        marker = f'{r["marker_matched"]}/{r["marker_positions"]}' if r['marker_positions'] else 'n/a'
        print(f'{name}: {r["matched"]}/{r["positions"]} ({r["matched"]/r["positions"]:.4%}), non-air {nonair}, marker union {marker}')
        if r['occupancy_positions']:
            print(f'  coarse occupancy: {r["occupancy_matched"]}/{r["occupancy_positions"]}; bedrock union: {r["bedrock_matched"]}/{r["bedrock_positions"]}')
        if r['permutation_positions']:
            print(f'  exact primary permutations: {r["permutations_matched"]}/{r["permutation_positions"]}; same ID with incorrect states: {r["same_id_wrong_states"]}')
        if r['marker_permutation_positions']:
            print(f'  exact construction-marker permutations: {r["marker_permutations_matched"]}/{r["marker_permutation_positions"]}')
    feature_report = {}
    for name in sorted(nether_features):
        r = nether_features[name]
        union = r['reference'] + r['generated'] - r['matched']
        feature_report[name] = dict(reference=r['reference'], generated=r['generated'],
                                    matched=r['matched'], union=union)
        if union:
            print(f'  Nether {name}: {r["matched"]}/{union} union ({r["matched"]/union:.4%})')
    for name,c in sorted(components.items()):
        print(f'  Component {name}: {c["matched"]}/{c["union"]} union '
              + (f'({c["matched"]/c["union"]:.4%})' if c['union'] else '(no observations)'))
    block_report = {
        component: {
            name: dict(reference=c['reference'], generated=c['generated'], matched=c['matched'],
                       union=c['reference'] + c['generated'] - c['matched'])
            for name,c in sorted(counts.items())
        } for component,counts in sorted(component_blocks.items())
    }
    if args.output:
        args.output.write_text(json.dumps({'perlite_mode':'structured','measurement':'primary block identifiers at all positions and primary permutations where captured; construction-marker union is a proxy','chunks':rows,'totals':dict(totals),'nether_feature_markers':feature_report,'component_markers':dict(components),'component_block_markers':block_report},indent=2)+'\n',encoding='utf-8')
    return int(args.strict and any(r.get('permutations_matched', r['matched']) != r['positions'] for r in rows))


if __name__ == '__main__':
    raise SystemExit(main())
