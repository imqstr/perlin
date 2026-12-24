#!/usr/bin/env python3
"""Regression for the allocator's pre-CRT TLS access (no Windows SDK needed)."""
import argparse
import pathlib
import shutil
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
HEADER = '''#pragma once
#define mi_decl_hidden
#define mi_decl_thread __declspec(thread)
struct mi_heap_t { int value; };
extern mi_decl_hidden mi_decl_thread mi_heap_t* _mi_heap_default;  // default heap to allocate from
'''
DEFINITION = '''#include "mimalloc/prim.h"
const mi_heap_t _mi_heap_empty = {0};
mi_decl_thread mi_heap_t* _mi_heap_default = (mi_heap_t*)&_mi_heap_empty;
'''
ACCESS = '''#include "mimalloc/prim.h"
extern "C" mi_heap_t* allocator_heap() { return _mi_heap_default; }
'''
APP = '''extern int seed();
thread_local int app_state = seed();
extern "C" int read_app_state() { return app_state; }
'''


def run(args, cwd):
    return subprocess.check_output(args, cwd=cwd, stderr=subprocess.STDOUT, text=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--clang-cl', default=shutil.which('clang-cl'))
    parser.add_argument('--objdump', default=shutil.which('llvm-objdump'))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='perlin-mimalloc-tls-') as name:
        work = pathlib.Path(name)
        header = work / 'include/mimalloc/prim.h'
        source = work / 'src/init.c'
        header.parent.mkdir(parents=True)
        source.parent.mkdir(parents=True)
        header.write_text(HEADER)
        source.write_text(DEFINITION)
        (work / 'access.cpp').write_text(ACCESS)
        (work / 'ClientApplication.cpp').write_text(APP)
        (work / 'patch.cmake').write_text(
            f'include("{(ROOT / "cmake/PerlinMimalloc.cmake").as_posix()}")\n'
            f'perlin_mimalloc_static_tls("{work.as_posix()}")\n')
        run(['cmake', '-P', 'patch.cmake'], work)
        patched = header.read_bytes(), source.read_bytes()
        run(['cmake', '-P', 'patch.cmake'], work)
        assert patched == (header.read_bytes(), source.read_bytes()), 'patch is not idempotent'
        assert b'MI_PERLIN_CONSTINIT_TLS mi_heap_t* _mi_heap_default' in patched[0]
        assert b'MI_PERLIN_CONSTINIT_TLS mi_heap_t* _mi_heap_default' in patched[1]
        print('Pinned-source patch and idempotency: passed')

        if not (args.clang_cl and args.objdump):
            print('Windows COFF code generation: skipped (clang-cl/llvm-objdump unavailable)')
            return
        for arch in ['x86_64', 'aarch64']:
            common = [args.clang_cl, f'--target={arch}-pc-windows-msvc', '/nologo', '/c', '/O2',
                      '/std:c++20', '/Iinclude']
            run(common + ['/DPERLIN_MIMALLOC_CONSTINIT_TLS=1', '/Fo:allocator.obj', 'access.cpp'], work)
            run(common + ['/DPERLIN_MIMALLOC_CONSTINIT_TLS=1', '/TP', '/Fo:definition.obj', 'src/init.c'], work)
            run(common + ['/Fo:application.obj', 'ClientApplication.cpp'], work)
            allocator = run([args.objdump, '-r', 'allocator.obj'], work)
            definition = run([args.objdump, '-r', 'definition.obj'], work)
            application = run([args.objdump, '-r', 'application.obj'], work)
            assert '_mi_heap_default' in allocator, allocator
            assert '__dyn_tls_on_demand_init' not in allocator, allocator
            assert '__dyn_tls_on_demand_init' not in definition, definition
            # The application still has genuine dynamic TLS; do not globally
            # disable the compiler's TLS initialization mechanism.
            assert 'seed' in application, application
            print(f'{arch}: allocator TLS is direct, application TLS remains dynamic')


if __name__ == '__main__':
    main()
