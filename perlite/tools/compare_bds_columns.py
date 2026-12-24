#!/usr/bin/env python3
"""Strict positional primary-block comparison against BDS Script API fixtures.

Counts include air; non-air and structure-marker scores are reported separately.
Markers are a deliberately limited proxy for construction, not all structure blocks.
"""
import argparse
import collections
import json
from functools import lru_cache
from pathlib import Path

Y_RANGES = {'overworld': (-64, 320), 'nether': (0, 128), 'the_end': (0, 256)}
AIR = 'minecraft:air'


def canonical_states(states):
    # JSON preserves the distinction between true, 1, and "1".
    if not isinstance(states, dict) or any(type(v) not in (bool, int, str) for v in states.values()):
        raise ValueError('invalid block state map')
    return json.dumps(states, sort_keys=True, separators=(',', ':'))


def load_reference(path, states=None):
    fixture = json.loads(path.read_text(encoding='utf-8'))
    return fixture, expand_reference(fixture, states)


def expand_reference(fixture, states=None):
    dimension = fixture.get('dimension', 'overworld')
    if dimension not in Y_RANGES:
        raise ValueError('invalid dimension')
    ymin, ymax = Y_RANGES[dimension]
    if tuple(fixture.get('y_range', (ymin, ymax))) != (ymin, ymax):
        raise ValueError('incorrect dimension height range')
    reference = {}
    palette = None
    if 'permutation_palette' in fixture:
        palette = [(name, canonical_states(props)) for name, props in fixture['permutation_palette']]
    for x, z, runs in fixture['columns']:
        for lo, hi, name in runs:
            if palette is not None:
                if type(name) is not int or not 0 <= name < len(palette):
                    raise ValueError('invalid permutation palette index')
                name, properties = palette[name]
            if not isinstance(name, str) or not name.startswith('minecraft:'):
                raise ValueError('invalid reference block identifier')
            if not ymin <= lo <= hi < ymax:
                raise ValueError('invalid BDS run')
            for y in range(lo, hi + 1):
                if (x, y, z) in reference:
                    raise ValueError('duplicate reference position')
                reference[x, y, z] = name
                if states is not None and palette is not None:
                    states[x, y, z] = properties
    step = fixture.get('column_step', 4)
    if step not in (1, 2, 4):
        raise ValueError('invalid column step')
    cx, cz = fixture['chunk']
    expected = {(cx*16+x, y, cz*16+z) for x in range(0,16,step) for z in range(0,16,step) for y in range(ymin,ymax)}
    if set(reference) != expected:
        raise ValueError(f'expected exactly {len(expected):,} reference positions')
    return reference


def load_actual(path, states=None):
    actual = {}
    @lru_cache(maxsize=4096)
    def parse_states(raw):
        return canonical_states(json.loads(raw))
    with path.open(encoding='utf-8') as stream:
        for line in stream:
            x, y, z, name, *props = line.split(maxsplit=4)
            key = (int(x), int(y), int(z))
            if key in actual:
                raise ValueError('duplicate Perlite position')
            actual[key] = name
            if states is not None and props:
                states[key] = parse_states(props[0])
    return actual


def structure_marker(fixture, block):
    # Use the same marker predicate for both worlds, so incorrect extra structures
    # cannot inflate the score. Some markers may also occur naturally.
    name = block.removeprefix('minecraft:')
    return (name in fixture.get('structure_marker_ids', ()) or
            any(name.endswith(s) for s in fixture.get('structure_marker_suffixes', ())))


def compare(fixture, reference, actual, reference_states=None, actual_states=None):
    if reference.keys() != actual.keys():
        raise ValueError(f'expected exactly the same {len(reference):,} positions in both files')
    diff = collections.Counter((want, actual[key]) for key, want in reference.items() if want != actual[key])
    nonair = [key for key, block in reference.items() if block != AIR]
    out = {'positions': len(reference), 'matched': len(reference)-sum(diff.values()),
           'nonair': len(nonair), 'nonair_matched': sum(reference[k]==actual[k] for k in nonair)}
    if 'permutation_palette' in fixture:
        if (reference_states is None or actual_states is None or
                reference_states.keys() != reference.keys() or actual_states.keys() != reference.keys()):
            raise ValueError('expected block state maps at every sampled position')
        state_only = sum(reference[k] == actual[k] and reference_states[k] != actual_states[k] for k in reference)
        out.update(permutation_positions=len(reference), permutations_matched=out['matched']-state_only,
                   same_id_wrong_states=state_only)
    if fixture.get('dimension') == 'nether':
        # Solid/open occupancy is a coarse proxy; air and lava are open, all
        # other primary identifiers (including vegetation) count as occupied.
        open_ids = {AIR, 'minecraft:lava', 'minecraft:flowing_lava'}
        bedrock = 'minecraft:bedrock'
        union_bedrock = {k for k in reference if reference[k] == bedrock or actual[k] == bedrock}
        out.update(occupancy_positions=len(reference),
                   occupancy_matched=sum((reference[k] in open_ids) == (actual[k] in open_ids) for k in reference),
                   bedrock_positions=len(union_bedrock),
                   bedrock_matched=sum(reference[k] == actual[k] for k in union_bedrock))
    if fixture.get('structure'):
        expected = {k for k,v in reference.items() if structure_marker(fixture,v)}
        generated = {k for k,v in actual.items() if structure_marker(fixture,v)}
        union = expected | generated
        out.update(marker_positions=len(union), marker_matched=sum(reference[k]==actual[k] for k in union),
                   marker_reference=len(expected), marker_reference_matched=sum(reference[k]==actual[k] for k in expected),
                   marker_extras=len(generated-expected))
        if 'permutation_palette' in fixture:
            out.update(marker_permutation_positions=len(union), marker_permutations_matched=sum(
                reference[k] == actual[k] and reference_states[k] == actual_states[k] for k in union))
    return out, diff


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('reference', type=Path)
    p.add_argument('perlite', type=Path)
    p.add_argument('--report-only', action='store_true')
    args = p.parse_args()
    try:
        expected_states, actual_states = {}, {}
        fixture, reference = load_reference(args.reference, expected_states)
        actual = load_actual(args.perlite, actual_states)
        result, diff = compare(fixture, reference, actual, expected_states, actual_states)
    except (ValueError, KeyError, OSError) as e:
        p.error(str(e))
    print(f"BDS {fixture['server_version']}, {fixture.get('dimension','overworld')}, seed {fixture['seed']}, chunk {fixture['chunk']}")
    print(f"Exact primary identifiers: {result['matched']}/{result['positions']}; mismatches: {result['positions']-result['matched']}")
    print(f"Non-air BDS positions: {result['nonair_matched']}/{result['nonair']}")
    if 'permutations_matched' in result:
        print(f"Exact primary permutations: {result['permutations_matched']}/{result['positions']}")
        print(f"Matching identifier with incorrect states: {result['same_id_wrong_states']}")
        examples = 0
        for pos, name in reference.items():
            if name == actual[pos] and expected_states[pos] != actual_states[pos]:
                print(f"  {pos} {name}: BDS {expected_states[pos]} -> Perlite {actual_states[pos]}")
                examples += 1
                if examples == 10:
                    break
    if 'marker_positions' in result:
        print(f"Construction-marker union: {result['marker_matched']}/{result['marker_positions']}; BDS reference markers matched: {result['marker_reference_matched']}/{result['marker_reference']}; extra marker positions: {result['marker_extras']}")
    for (want, got), count in diff.most_common(20):
        print(f"{count:5}  BDS {want} -> Perlite {got}")
    return 0 if args.report_only or result.get('permutations_matched', result['matched']) == result['positions'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
