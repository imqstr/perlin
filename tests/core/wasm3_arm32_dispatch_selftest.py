#!/usr/bin/env python3
"""Build and exercise the actual pinned wasm3 fallback, without an Android device.

Pass the directory containing wasm3's source/ directory, already fetched by
CPM. No network, dependency modifications, Android SDK or downloaded test data.
The fixture includes the real PerlinWasm.cmake and disables ordinary sibling
calls to ensure the regression cannot pass merely because x86-64 supports them.
"""
import argparse
import json
import pathlib
import struct
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]


def leb(n):
    assert n >= 0
    out = bytearray()
    while n >= 128:
        out.append((n & 127) | 128)
        n >>= 7
    out.append(n)
    return bytes(out)


def vec(parts):
    parts = list(parts)
    return leb(len(parts)) + b''.join(parts)


def section(tag, contents):
    return bytes([tag]) + leb(len(contents)) + contents


def export(name, index):
    return leb(len(name)) + name.encode() + b'\0' + leb(index)


def body(code, locals=b'\0'):
    contents = locals + code + b'\x0b'
    return leb(len(contents)) + contents


def module(memory64):
    # i32 -> i32, () -> i32, f64 -> f64, i64 -> i64
    types = vec([b'\x60\x01\x7f\x01\x7f', b'\x60\x00\x01\x7f',
                 b'\x60\x01\x7c\x01\x7c', b'\x60\x01\x7e\x01\x7e'])
    # Extended constant initializer: a long, valid straight-line expression.
    initializer = b'\x7f\x00\x41\x01' + b'\x41\x01\x6a' * 50000 + b'\x0b'
    addr = b'\x42\x00' if memory64 else b'\x41\x00'
    # Passive data segment and memory.init with the correct address width.
    bulk = addr + b'\x41\x00\x41\x04\xfc\x08\x00\x00' + addr + b'\x28\x02\x00'
    funcs = [('bulk', 1, body(bulk)), ('global', 1, body(b'\x23\x00'))]
    if not memory64:
        funcs.append(('inc', 0, body(b'\x20\x00\x41\x01\x6a')))
        # Sum 1..n with a bounded loop.
        loop = bytes.fromhex('02 40 03 40 20 00 45 0d 01 20 01 20 00 6a 21 01 '
                             '20 00 41 01 6b 21 00 0c 00 0b 0b 20 01')
        funcs.append(('loop', 0, body(loop, b'\x01\x01\x7f')))
        rec = bytes.fromhex('20 00 45 04 7f 41 00 05 20 00 41 01 6b 10 04 41 01 6a 0b')
        funcs.append(('rec', 0, body(rec)))
        funcs.append(('chain', 0, body(b'\x20\x00' + b'\x41\x01\x6a' * 120000)))
        funcs.append(('float', 2, body(b'\x20\x00\x44' + struct.pack('<d', 2.0) + b'\xa2')))
        funcs.append(('wide', 3, body(b'\x20\x00\x42\x02\x7e')))
        # return_call falls back to a normal call plus return on ARM32.
        funcs.append(('tail', 0, body(b'\x20\x00\x12\x02')))
    return (b'\0asm\x01\0\0\0' + section(1, types) +
            section(3, vec(leb(t) for _, t, _ in funcs)) +
            section(5, b'\x01' + bytes([4 if memory64 else 0, 1])) +
            section(6, vec([initializer])) +
            section(7, vec(export(n, i) for i, (n, _, _) in enumerate(funcs))) +
            section(12, b'\x01') + section(10, vec(b for _, _, b in funcs)) +
            section(11, b'\x01\x01\x04\x78\x56\x34\x12'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('wasm3', type=pathlib.Path)
    parser.add_argument('--cc', default='clang')
    args = parser.parse_args()
    source = args.wasm3.resolve()
    if not (source / 'source/m3_compile.c').is_file():
        parser.error('expected the pinned wasm3 source checkout')
    with tempfile.TemporaryDirectory(prefix='perlin-wasm3-') as tmp:
        tmp = pathlib.Path(tmp)
        (tmp / 'w32.wasm').write_bytes(module(False))
        (tmp / 'w64.wasm').write_bytes(module(True))
        (tmp / 'CMakeLists.txt').write_text(f'''cmake_minimum_required(VERSION 3.28)
project(arm32_dispatch_test C)
set(PERLIN_WASM3 ON)
option(PERLIN_TEST_ARM32 "Exercise the ARM32 engine" ON)
set(PERLIN_ANDROID_ARM32 ${{PERLIN_TEST_ARM32}})
macro(CPMAddPackage)
  set(wasm3_SOURCE_DIR "{source.as_posix()}")
endmacro()
include("{ROOT.as_posix()}/cmake/PerlinWasm.cmake")
target_compile_options(wasm3_core PRIVATE -fno-optimize-sibling-calls)
add_executable(check "{ROOT.as_posix()}/tests/core/wasm3_arm32_dispatch_selftest.c")
target_link_libraries(check PRIVATE wasm3_core m pthread)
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
                assert 'M3_HAS_TAIL_CALL=0' not in cmd
            else:
                assert 'M3_HAS_TAIL_CALL=0' in cmd
                assert 'd_m3MaxNativeStack=524288' in cmd
                assert ('-include' in cmd) == (name in {'m3_compile.c', 'm3_env.c'})
        # The same pinned wasm3 target on other platforms must not inherit the
        # ARM32 dispatch shim or its memory/stack configuration.
        other = tmp / 'other'
        subprocess.run(['cmake', '-S', str(tmp), '-B', str(other), '-G', 'Ninja',
                        '-DPERLIN_TEST_ARM32=OFF', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
                        f'-DCMAKE_C_COMPILER={args.cc}'], check=True)
        other_commands = (other / 'compile_commands.json').read_text()
        assert 'Arm32Dispatch' not in other_commands
        assert 'M3_HAS_TAIL_CALL=0' not in other_commands
        assert 'd_m3MaxNativeStack=524288' not in other_commands
        subprocess.run(['cmake', '--build', str(build), '--parallel', '4'], check=True)
        subprocess.run([str(build / 'check'), str(tmp / 'w32.wasm'), str(tmp / 'w64.wasm')],
                       check=True, timeout=60)


if __name__ == '__main__':
    main()
