from copy import deepcopy
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from performance_gate import compare

base = dict(platform='Windows', renderer='d3d12', gpu='Test GPU', shader_pack='',
            resolution=[1920, 1080], render_scale=1, render_distance=12, vsync=False,
            max_fps=0, frame_generation=1, seed=42, path='flight', warmup_seconds=10,
            seconds=60, frames=6000, generated_frames=0, average_fps=100,
            slowest_1_percent_fps=70, slowest_0_1_percent_fps=50, frame_ms={'p99': 14},
            telemetry=dict(samples=6000, unfocused_frames=0, resolution_changes=0,
                           shader_not_ready_frames=0, safe_mode_frames=0, min_scale=1, max_scale=1,
                           min_effective_distance=12, min_granted_distance=12,
                           meshed_at_start=500, meshed_at_end=700))
old = [deepcopy(base) for _ in range(3)]
new = deepcopy(old)
assert compare(old, new)['pass']
new[0]['average_fps'] = 30  # median rejects one extreme measurement
assert compare(old, new)['pass']
new[1]['average_fps'] = 90
assert not compare(old, new)['pass']
for key, change in [('resolution', [1280, 720]), ('seed', 1), ('frame_generation', 2),
                    ('renderer', 'vulkan'), ('seconds', 5), ('generated_frames', 300), ('frames', 0)]:
    new = deepcopy(old)
    new[0][key] = change
    try:
        compare(old, new)
        raise AssertionError(key)
    except ValueError:
        pass
for key, change in [('unfocused_frames', 1), ('min_scale', 0.5), ('min_granted_distance', 4),
                    ('meshed_at_end', 100), ('safe_mode_frames', 1)]:
    new = deepcopy(old)
    for report in new:
        report['telemetry'][key] = change
    try:
        compare(old, new)
        raise AssertionError(key)
    except ValueError:
        pass
print('performance_gate_selftest: median, regression and 12 incomparable-workload cases passed')
