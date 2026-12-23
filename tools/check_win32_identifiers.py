#!/usr/bin/env python3
"""Reject legacy Windows SDK macro names in first-party C/C++ identifiers.

Windows headers define near and far as empty macros and small as a type
macro. NOMINMAX does not disable these. Keep the SDK macros intact and
use descriptive C++ names instead; shader strings and comments are not code.
"""
import re
import sys
from pathlib import Path

RESERVED = frozenset(('near', 'far', 'small', 'NEAR', 'FAR'))
EXTENSIONS = {'.c', '.cc', '.cpp', '.h', '.hpp', '.inl', '.mm'}
SKIP_DIRS = {'build', '.git', '_deps', '.cpm-cache', 'third_party', 'external', 'vendor'}

# Consume whole literals (including raw GLSL strings and numeric digit
# separators) before looking for identifiers. Preserve original positions.
TOKEN = re.compile(
    r'//(?:[^\n\\]|\\[^\n]|\\\n)*|/\*.*?\*/'
    r'|(?:u8|u|U|L)?R"(?P<delimiter>[^\s()\\]{0,16})\(.*?\)(?P=delimiter)"'
    r'|(?:u8|u|U|L)?"(?:\\.|[^"\\])*"'
    r"|(?:u8|u|U|L)?'(?:\\.|[^'\\])*'"
    r"|(?:\d|\.\d)(?:[\w.]|'(?=\w)|(?<=[eEpP])[+-])*"
    r'|[A-Za-z_]\w*',
    re.DOTALL,
)


def conflicts(source):
    for match in TOKEN.finditer(source):
        if match.group() in RESERVED:
            yield source.count('\n', 0, match.start()) + 1, match.group()


def main(root):
    problems = []
    for directory in ('src', 'tests', 'tools', 'perlite'):
        for path in sorted((root / directory).rglob('*')):
            if path.suffix not in EXTENSIONS or any(p in SKIP_DIRS for p in path.relative_to(root).parts):
                continue
            if not path.is_file():
                continue
            for line, name in conflicts(path.read_text(encoding='utf-8', errors='replace')):
                problems.append(f'{path.relative_to(root)}:{line}: {name} collides with a Windows SDK macro')
    if problems:
        print('\n'.join(problems))
        return 1
    print('Windows SDK identifier check passed')
    return 0


if __name__ == '__main__':
    sys.exit(main(Path(sys.argv[1] if len(sys.argv) > 1 else '.').resolve()))
