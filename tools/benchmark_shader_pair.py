#!/usr/bin/env python3
"""Compare two clients with the same installed Java shader pack and offline scene."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

from renderer_benchmark import backend_matches, rank


def workload(report, backend, pack):
    if not backend_matches(backend, report['renderer']) or report['shader_pack'] != pack:
        raise ValueError('renderer or Java shader pack fell back')
    if report['frame_generation'] != 1 or report['render_scale'] != 1 or report['vsync']:
        raise ValueError('expected native resolution, no generated frames and no vsync')
    if not report['gpu'] or len(report['resolution']) != 2 or min(report['resolution']) <= 0:
        raise ValueError('invalid GPU or resolution')
    return {key: report[key] for key in ('gpu', 'resolution', 'seed', 'render_distance', 'max_fps')}


def compare(results, backend, pack, rounds):
    reference = None
    scores = {}
    for label in ('baseline', 'candidate'):
        for report in results[label]:
            settings = workload(report, backend, pack)
            if reference is None:
                reference = settings
            elif settings != reference:
                raise ValueError('workload changed between runs')
        summary = rank({backend: results[label]}, rounds)
        if not summary:
            raise ValueError(f'{label} has incomplete runs or invalid frame statistics')
        scores[label] = summary[0]
    scores['settings'] = reference
    scores['change_percent'] = {
        metric: round(100 * (scores['candidate'][metric] / scores['baseline'][metric] - 1), 2)
        for metric in ('average_fps', 'slowest_1_percent_fps', 'p99_ms')
    }
    return scores


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--template', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--rounds', type=int, default=4)
    parser.add_argument('--renderers', nargs='+', choices=['d3d12', 'vulkan'], default=['d3d12', 'vulkan'])
    args = parser.parse_args()
    profile = args.template.resolve()
    output = args.output.resolve()
    if output.is_relative_to(profile) or output.exists() or args.rounds < 1:
        parser.error('choose a new output folder outside the profile and at least one round')
    if not all(binary.is_file() for binary in (args.baseline, args.candidate)):
        parser.error('two built Perlin executables are required')
    settings = json.loads((profile / 'options.json').read_text(encoding='utf-8'))
    pack = settings.get('shaderPack')
    if not pack:
        parser.error('select a Java shader pack in the prepared benchmark profile')
    output.mkdir(parents=True)
    summary = {'shader_pack': pack, 'rounds': args.rounds}
    for backend in dict.fromkeys(args.renderers):
        results = {'baseline': [], 'candidate': []}
        for i in range(args.rounds):
            for label in list(results)[::(-1 if i % 2 else 1)]:
                folder = output / backend / f'{label}-{i + 1}'
                subprocess.run([sys.executable, str(Path(__file__).with_name('renderer_benchmark.py')),
                                str(getattr(args, label)), '--template', str(profile), '--output', str(folder),
                                '--renderers', backend, '--rounds', '1'], check=True)
                report = json.loads((folder / f'{backend}-1.json').read_text(encoding='utf-8'))
                workload(report, backend, pack)
                results[label].append(report)
        summary[backend] = compare(results, backend, pack, args.rounds)
        print(backend, summary[backend]['change_percent'])
        (output / 'comparison.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')


if __name__ == '__main__':
    main()
