import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from benchmark_shader_pair import compare


class ShaderPair(unittest.TestCase):
    def test_pair(self):
        report = dict(renderer='Direct3D 12', shader_pack='test.zip', frame_generation=1, render_scale=1,
                      vsync=False, resolution=[1920, 1080], gpu='test', render_distance=16, seed=42,
                      max_fps=0, average_fps=100, slowest_1_percent_fps=40, frame_ms={'p99': 20}, frames=500)
        def run(**updates):
            return compare({'baseline': [report], 'candidate': [dict(report, **updates)]},
                           'd3d12', 'test.zip', 1)
        self.assertEqual(run(average_fps=110, slowest_1_percent_fps=50, frame_ms={'p99': 18})['change_percent'],
                         dict(average_fps=10, slowest_1_percent_fps=25, p99_ms=-10))
        for key, value in dict(renderer='Vulkan', shader_pack='', frame_generation=2, vsync=True,
                               resolution=[800, 600], render_scale=0.75, gpu='other', frames=0,
                               max_fps=60, seed=2, render_distance=12).items():
            with self.subTest(key=key), self.assertRaises(ValueError):
                run(**{key: value})


if __name__ == '__main__':
    unittest.main()
