"""Exercise strict state comparisons, including the name-only fixture format."""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from compare_bds_columns import compare, expand_reference, load_actual


class PermutationComparisonTest(unittest.TestCase):
    def setUp(self):
        self.fixture = {
            'dimension': 'nether', 'chunk': [-1, 2], 'column_step': 4,
            'permutation_palette': [['minecraft:bedrock', {'infiniburn_bit': True}]],
            'structure': 'example', 'structure_marker_ids': ['bedrock'],
            'columns': [[x, z, [[0, 127, 0]]] for x in range(-16, 0, 4) for z in range(32, 48, 4)]
        }
        self.states = {}
        self.reference = expand_reference(self.fixture, self.states)

    def test_one_incorrect_type_fails_a_matching_block(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'actual.txt'
            with path.open('w', encoding='utf-8') as actual:
                for (x, y, z), name in self.reference.items():
                    props = '{"infiniburn_bit":1}' if (x, y, z) == (-12, 72, 40) else self.states[x, y, z]
                    print(x, y, z, name, props, file=actual)
            states = {}
            blocks = load_actual(path, states)
        result, _ = compare(self.fixture, self.reference, blocks, self.states, states)
        self.assertEqual(result['matched'], len(blocks))
        self.assertEqual(result['same_id_wrong_states'], 1)
        self.assertEqual(result['permutations_matched'], len(blocks) - 1)
        self.assertEqual(result['marker_permutations_matched'], len(blocks) - 1)
        del states[-12, 72, 40]
        with self.assertRaisesRegex(ValueError, 'every sampled position'):
            compare(self.fixture, self.reference, blocks, self.states, states)

    def test_invalid_capture(self):
        self.fixture['columns'][0][2] = [[0, 127, -1]]
        with self.assertRaisesRegex(ValueError, 'palette index'):
            expand_reference(self.fixture)

    def test_name_only_reference(self):
        del self.fixture['permutation_palette']
        for _, _, runs in self.fixture['columns']:
            runs[0][2] = 'minecraft:bedrock'
        blocks = expand_reference(self.fixture)
        result, _ = compare(self.fixture, blocks, blocks)
        self.assertEqual(result['matched'], len(blocks))
        self.assertNotIn('permutations_matched', result)


if __name__ == '__main__':
    unittest.main()
