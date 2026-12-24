#!/usr/bin/env python3
"""Dependency-free configuration tests; native execution happens in BSD CI."""
import pathlib
import subprocess
import tempfile
ROOT = pathlib.Path(__file__).resolve().parents[2]


def main():
    count = 0
    with tempfile.TemporaryDirectory(prefix='perlin-bsd-') as tmp:
        script = pathlib.Path(tmp) / 'check.cmake'
        for os, arch, size, expected in [('OpenBSD', 'amd64', 8, True), ('NetBSD', 'x86_64', 8, True),
                                         ('NetBSD', 'arm64', 8, False), ('OpenBSD', 'amd64', 4, False),
                                         ('FreeBSD', 'amd64', 8, True), ('Linux', 'x86_64', 8, True),
                                         ('Android', 'x86_64', 8, True)]:
            new = os in ('OpenBSD', 'NetBSD')
            bsd = new or os == 'FreeBSD'
            script.write_text(f'''cmake_minimum_required(VERSION 3.28)
set(CMAKE_SYSTEM_NAME "{os}")
set(CMAKE_SYSTEM_PROCESSOR "{arch}")
set(CMAKE_SIZEOF_VOID_P {size})
include("{ROOT.as_posix()}/cmake/PerlinBsd.cmake")
if(NOT PERLIN_NEW_BSD STREQUAL "{'ON' if new else 'OFF'}" OR NOT PERLIN_BSD STREQUAL "{'ON' if bsd else 'OFF'}")
  message(FATAL_ERROR "wrong platform flags")
endif()
if(PERLIN_BSD AND NOT PERLIN_BSD_UPDATE_ASSET STREQUAL "Perlin-{os.lower()}-x64.zip")
  message(FATAL_ERROR "wrong artifact")
endif()
if(PERLIN_NEW_BSD AND (NOT SDL_X11 OR SDL_WAYLAND OR SDL_PIPEWIRE))
  message(FATAL_ERROR "wrong window system")
endif()
''')
            result = subprocess.run(['cmake', '-P', str(script)], capture_output=True, text=True)
            assert (result.returncode == 0) == expected, result.stdout + result.stderr
            if not expected:
                assert 'require amd64' in result.stderr, result.stderr
            count += 1
    print(f'{count} BSD configuration cases passed')


if __name__ == '__main__':
    main()
