#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from check_win32_identifiers import conflicts, main


class Win32IdentifiersTest(unittest.TestCase):
    def test_detects_sdk_names(self):
        self.assertEqual(list(conflicts('float near;\nfloat far; bool small;\nint NEAR, FAR;')),
                         [(1, 'near'), (2, 'far'), (2, 'small'), (3, 'NEAR'), (3, 'FAR')])

    def test_ignores_literals_comments_and_longer_identifiers(self):
        self.assertEqual(list(conflicts('''// near and far
/* small */
const char* s = "near far small";
auto shader = R"glsl(uniform float near, far;)glsl";
const char* escaped = "\\\"near\\\"";
int nearEdge = 1'000, farEdge = 0x1'000;
char ch = 'f';
''')), [])

    def test_digit_separators_do_not_hide_identifiers(self):
        self.assertEqual(list(conflicts("int x = 1'000; int far = 2'000;")), [(1, 'far')])

    def test_repository(self):
        self.assertEqual(main(ROOT), 0)


if __name__ == '__main__':
    unittest.main()
