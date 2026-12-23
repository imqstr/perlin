#!/usr/bin/env python3
"""Compare direct BDS Nether biome observations with Perlite's biome sampler."""
import argparse
import json
from pathlib import Path
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--reference-exe', type=Path, required=True)
    p.add_argument('--data', type=Path, required=True)
    p.add_argument('--pack', type=Path, required=True)
    p.add_argument('--fixture', type=Path, default=Path(__file__).resolve().parents[1] / 'tests/fixtures/bds_1.26.66.1_nether_biome_samples.json')
    p.add_argument('--output', type=Path)
    args = p.parse_args()
    results = []
    for chunk in json.loads(args.fixture.read_text())['chunks']:
        cx, cz = chunk['chunk']
        raw = subprocess.check_output([str(args.reference_exe.resolve()), str(args.data.resolve()), str(args.pack.resolve()), str(chunk['seed']), str(cx), str(cz), 'biomes', '4', 'nether'], text=True)
        actual = {}
        for line in raw.splitlines():
            x, y, z, biome = line.split()
            key = (int(x), int(y), int(z))
            if key in actual:
                raise ValueError('duplicate generated biome position')
            actual[key] = biome
        reference = {(x, y, z): b for x, y, z, b in chunk['samples']}
        if len(reference) != 512 or reference.keys() != actual.keys():
            raise ValueError('missing or unexpected biome positions')
        matches = sum(actual[k] == v for k, v in reference.items())
        results.append({'seed': chunk['seed'], 'chunk': chunk['chunk'], 'matched': matches, 'positions': len(reference)})
        print(f"{chunk['seed']} ({cx},{cz}): {matches}/{len(reference)}")
    matched = sum(r['matched'] for r in results)
    positions = sum(r['positions'] for r in results)
    print(f'Nether biomes: {matched}/{positions} ({matched/positions:.4%})')
    if args.output:
        args.output.write_text(json.dumps({'chunks': results, 'matched': matched, 'positions': positions}, indent=2)+'\n')


if __name__ == '__main__':
    main()
