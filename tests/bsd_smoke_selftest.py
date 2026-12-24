#!/usr/bin/env python3
"""Exercise the BSD smoke runner's status and diagnostic handling without a VM."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
RUNNER = ROOT / 'tools/ci/bsd_smoke.sh'


def check(mode, expected, target="openbsd"):
    with tempfile.TemporaryDirectory(prefix='perlin-smoke-') as directory:
        root = Path(directory)
        dist = root / 'dist'
        dist.mkdir()
        exe = dist / 'Perlin'
        exe.write_text('''#!/bin/sh
case "$1" in
  --help)
    echo 'fixture stderr' >&2
    if [ "$SMOKE_MODE" = retry ] && [ -z "${LD_LIBRARY_PATH:-}" ]; then
        echo 'fixture: initial runtime lookup failed' >&2
        exit 19
    fi
    if [ "$SMOKE_MODE" = loader ]; then
        echo 'fixture: Undefined PLT symbol' >&2
        exit 17
    fi
    if [ "$SMOKE_MODE" = nohelp ]; then
        echo 'not valid help'
    else
        echo 'Perlin options:'
    fi ;;
  *) exit 2 ;;
esac
''')
        exe.chmod(0o755)
        result = subprocess.run(['sh', str(RUNNER), str(dist), str(root / 'data'), target, str(root / 'runtime')],
                                cwd=root, env={**os.environ, 'SMOKE_MODE': mode},
                                capture_output=True, text=True, timeout=30)
        assert result.returncode == expected, result.stdout + result.stderr
        log = (root / 'bsd-boot.log').read_text()
        assert 'fixture stderr' in log
        if mode == 'loader':
            assert 'Undefined PLT symbol' in result.stderr and 'exit 17' in result.stderr
            assert (root / 'bsd-loader.log').is_file()
        elif mode == 'retry':
            assert 'initial runtime lookup failed' in result.stderr and 'exit 19' in result.stderr
            assert 'Explicit runtime-path diagnostic exited 0' in (root / 'bsd-loader.log').read_text()


if __name__ == '__main__':
    for mode, expected in [('ok', 0), ('loader', 17), ('nohelp', 1)]:
        check(mode, expected)
    check('retry', 19, 'netbsd')
    print('4 BSD smoke runner cases passed (including diagnostic retry that must not mask the failure)')
