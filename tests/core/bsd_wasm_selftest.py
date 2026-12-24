#!/usr/bin/env python3
"""Build real wasm3 using the new BSD policy; test both compiler dispatch paths.

On BSD, this is a native test of the system's actual stack APIs. On Linux,
--local-netbsd-policy exercises the configuration and interpreter only; it does
not impersonate a BSD OS or test BSD system headers.
"""
import argparse
import json
import pathlib
import platform
import subprocess
import tempfile
from wasm3_arm32_dispatch_selftest import module
ROOT = pathlib.Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('wasm3', type=pathlib.Path)
    parser.add_argument('--cc', default='cc')
    parser.add_argument('--local-netbsd-policy', action='store_true')
    args = parser.parse_args()
    source = args.wasm3.resolve()
    if not (source / 'source/m3_core.c').is_file():
        parser.error('expected pinned wasm3 source')
    if platform.system() not in ('OpenBSD', 'NetBSD') and not args.local_netbsd_policy:
        parser.error('native BSD required, or pass --local-netbsd-policy for a host-policy test')
    override = 'set(PERLIN_NEW_BSD ON)\nset(PERLIN_NETBSD ON)' if args.local_netbsd_policy else ''
    with tempfile.TemporaryDirectory(prefix='perlin-bsd-wasm-') as tmp:
        tmp = pathlib.Path(tmp)
        (tmp / 'w32.wasm').write_bytes(module(False))
        (tmp / 'w64.wasm').write_bytes(module(True))
        (tmp / 'CMakeLists.txt').write_text(f'''cmake_minimum_required(VERSION 3.28)
project(bsd_wasm_test C)
include("{ROOT.as_posix()}/cmake/PerlinBsd.cmake")
{override}
set(PERLIN_WASM3 ON)
macro(CPMAddPackage)
  set(wasm3_SOURCE_DIR "{source.as_posix()}")
endmacro()
include("{ROOT.as_posix()}/cmake/PerlinWasm.cmake")
add_executable(check "{ROOT.as_posix()}/tests/core/wasm3_arm32_dispatch_selftest.c")
if(_perlin_wasm_checked_dispatch)
  target_compile_options(wasm3_core PRIVATE -fno-optimize-sibling-calls)
else()
  target_compile_definitions(check PRIVATE PERLIN_TEST_NATIVE_TAIL_CALL)
endif()
target_compile_definitions(check PRIVATE PERLIN_TEST_STACK_PROBE)
target_link_libraries(check PRIVATE wasm3_core m Threads::Threads)
''')
        build = tmp / 'build'
        subprocess.run(['cmake', '-S', str(tmp), '-B', str(build), '-G', 'Ninja',
                        '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
                        f'-DCMAKE_C_COMPILER={args.cc}'], check=True)
        commands = json.loads((build / 'compile_commands.json').read_text())
        for entry in commands:
            name = pathlib.Path(entry['file']).name
            cmd = entry['command']
            if name == 'wasm3_arm32_dispatch_selftest.c':
                assert 'PERLIN_TEST_STACK_PROBE' in cmd
                continue
            assert 'd_m3GuardedMemory=0' in cmd
            assert 'd_m3MaxNativeStack=262144' in cmd
            assert 'd_m3HasThreadStackProbe=1' in cmd
            assert 'd_m3MaxLinearMemoryPages=4096' not in cmd
            assert ('OpenBsdStack.h' in cmd) == (platform.system() == 'OpenBSD' and name == 'm3_core.c')
        subprocess.run(['cmake', '--build', str(build), '--parallel', '3'], check=True)
        subprocess.run([str(build / 'check'), str(tmp / 'w32.wasm'), str(tmp / 'w64.wasm')],
                       check=True, timeout=120)


if __name__ == '__main__':
    main()
