#!/bin/sh
# Native OpenBSD and NetBSD build, invoked in their respective CI VMs.
# Usage: sh tools/ci/build_bsd.sh openbsd|netbsd /absolute/path/to/perlin_shaders.pack
set -eu
os=${1:?target OS required}
pack=${2:?prebuilt Vulkan/GLES shader pack required}
case "$os:$(uname -s):$(uname -m)" in
    openbsd:OpenBSD:amd64)
        prefix=/usr/local
        export PATH="/usr/local/bin:/usr/X11R6/bin:$PATH"
        export CC=cc CXX=c++
        x11=/usr/X11R6
        rpath=/usr/local/lib\;/usr/X11R6/lib
        ;;
    netbsd:NetBSD:amd64|netbsd:NetBSD:x86_64)
        prefix=/usr/pkg
        export PATH="/usr/pkg/gcc14/bin:/usr/pkg/bin:/usr/pkg/sbin:/usr/X11R7/bin:$PATH"
        export CC=/usr/pkg/gcc14/bin/gcc CXX=/usr/pkg/gcc14/bin/g++
        x11=/usr/X11R7
        # Ask the selected compiler where its runtime actually lives; using the
        # base system libstdc++/libgcc with GCC 14 can resolve a SONAME but fail
        # on newer C++ symbols at startup.
        cxx_runtime=$("$CXX" -print-file-name=libstdc++.so)
        case "$cxx_runtime" in /*) ;; *) echo "GCC C++ runtime not found: $cxx_runtime" >&2; exit 1 ;; esac
        test -f "$cxx_runtime" || { echo "Missing GCC C++ runtime: $cxx_runtime" >&2; exit 1; }
        cxx_lib=$(cd "$(dirname "$cxx_runtime")" && pwd -P)
        gcc_lib=/usr/pkg/gcc14/lib
        for runtime_name in libgcc_s.so libgcc_s.so.1; do
            gcc_runtime=$("$CXX" -print-file-name="$runtime_name")
            case "$gcc_runtime" in
                /*) if [ -f "$gcc_runtime" ]; then
                        gcc_lib=$(cd "$(dirname "$gcc_runtime")" && pwd -P)
                        break
                    fi ;;
            esac
        done
        runtime_libs="$cxx_lib:$gcc_lib:/usr/pkg/gcc14/lib:/usr/pkg/lib:/usr/X11R7/lib"
        rpath="$cxx_lib;$gcc_lib;/usr/pkg/gcc14/lib;/usr/pkg/lib;/usr/X11R7/lib"
        ;;
    *) echo "Expected a native amd64 OpenBSD or NetBSD VM, not $(uname -sm)" >&2; exit 1 ;;
esac
root=$(pwd -P)
# Do not let a runner/VM LD override hide a broken installed binary.
unset LD_LIBRARY_PATH LD_PRELOAD LD_BIND_NOW LD_DEBUG
printf 'Runtime search path: %s\n' "$rpath"
export CPM_SOURCE_CACHE="$root/.cpm-cache"
export PERLIN_FFMPEG_CACHE="$root/.ffmpeg-cache"
export CCACHE_DIR="$root/.ccache-bsd"
export CCACHE_BASEDIR="$root"
ccache --max-size=600M
ccache --zero-stats
test -s "$pack"
if [ "$os" = netbsd ] && [ ! -f "$x11/include/X11/Xlib.h" ]; then
    sh tools/ci/netbsd_xsets.sh
fi
# CMake, SDL and pkg-config must be able to find native X11 headers/libraries.
if [ ! -f "$x11/include/X11/Xlib.h" ]; then
    echo "Missing native X11 development sets for $os at $x11" >&2
    exit 1
fi
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig:$prefix/share/pkgconfig:$x11/lib/pkgconfig:$x11/share/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
python=$(command -v python3 || command -v python3.13 || command -v python3.12)
# These jobs build OpenSSL rather than accidentally picking OpenBSD's LibreSSL
# or mixing a system libcrypto with headers from another SSL implementation.
: "${OPENSSL_VERSION:=openssl-3.0.15}"
ssl="$root/ossl-$os"
if [ ! -f "$ssl/include/openssl/ssl.h" ] || [ ! -f "$ssl/lib/libcrypto.a" ] || [ ! -f "$ssl/lib/libssl.a" ]; then
    rm -rf "$ssl" "$root/openssl-src-$os" "$root/openssl-build-$os"
    git clone --depth 1 -b "$OPENSSL_VERSION" https://github.com/openssl/openssl "$root/openssl-src-$os"
    mkdir "$root/openssl-build-$os"
    (
        cd "$root/openssl-build-$os"
        "$root/openssl-src-$os/Configure" BSD-x86_64 no-shared no-tests no-ui-console no-engine no-dso \
            --prefix="$ssl" --libdir=lib --openssldir=/etc/ssl
        gmake -j"$(sysctl -n hw.ncpu)" build_libs
        gmake install_dev
    )
fi
# Fail before fetching the full client dependency graph if C++23 or the
# OS-specific platform code is incompatible with this VM's actual headers.
"$CXX" --version
# Exercise the same runtime search path as the installed client before the
# expensive dependency build. Keep the native compiler's exact error output.
probe_rpath=$(printf '%s' "$rpath" | tr ';' ':')
"$CXX" -std=c++23 -O2 -pthread "-Wl,-rpath,$probe_rpath" -Isrc tests/core/bsd_platform_selftest.cpp \
    src/util/Paths.cpp src/util/SystemInfo.cpp src/util/GamePerformance.cpp -o bsd_platform_selftest
if ./bsd_platform_selftest > bsd-platform.log 2>&1; then
    cat bsd-platform.log
else
    status=$?
    cat bsd-platform.log >&2
    ldd ./bsd_platform_selftest >&2 || true
    echo "Native C++ runtime/platform probe failed (exit $status)" >&2
    exit "$status"
fi
"$python" tests/core/android_abi_selftest.py
"$python" tests/core/bsd_config_selftest.py
"$python" tests/core/bsd_smoke_selftest.py
# No GNU-only linker arguments, no downloaded Linux Slang executable, no JIT.
# OpenBSD/NetBSD stay experimental until the VM compiles and runs the client.
# shellcheck disable=SC2086
"$python" tools/ci/retry_configure.py -- cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
    -DCMAKE_PREFIX_PATH="$prefix;$x11" -DCMAKE_INSTALL_RPATH="$rpath" \
    -DCMAKE_INSTALL_RPATH_USE_LINK_PATH=OFF -DCMAKE_BUILD_RPATH="$rpath" -DPython3_EXECUTABLE="$python" \
    -DOPENSSL_ROOT_DIR="$ssl" -DOPENSSL_USE_STATIC_LIBS=ON \
    -DOPENSSL_INCLUDE_DIR="$ssl/include" -DOPENSSL_SSL_LIBRARY="$ssl/lib/libssl.a" \
    -DOPENSSL_CRYPTO_LIBRARY="$ssl/lib/libcrypto.a" \
    -DPERLIN_REQUIRE_FFMPEG=ON -DCONDUIT_VULKAN=ON -DCONDUIT_GLES=ON -DPERLIN_SHADER_PACK_PREBUILT="$pack" \
    ${PERLIN_UPDATE_FLAGS:-}
# An enabled CMake option is not proof that SDL detected the X11 dependencies.
"$python" - <<'PY_CHECK_SDL'
from pathlib import Path
import re
configs = Path('build/_deps/sdl3-build').rglob('SDL_build_config.h')
if not any(re.search(r'^#define\s+SDL_VIDEO_DRIVER_X11\s+1\b', p.read_text(), re.M) for p in configs):
    raise SystemExit('SDL3 did not configure a native X11 video driver')
PY_CHECK_SDL
# Verify the selected SDK and real BSD stack APIs using the exact fetched wasm3
# source. The executable is run in the VM, not a synthetic Linux replacement.
wasm3_src=$(sed -n 's/^CPM_PACKAGE_wasm3_SOURCE_DIR:INTERNAL=//p' build/CMakeCache.txt)
test -f "$wasm3_src/source/m3_core.c"
"$python" tests/core/bsd_wasm_selftest.py "$wasm3_src" --cc "$CC"
# Keep jobs bounded so the 12GiB VM can link and compile without swapping heavily.
cmake --build build --parallel "${PERLIN_BSD_JOBS:-3}"
ccache --show-stats
cmake --install build --prefix dist
# Runtime libraries (including libstdc++ on NetBSD) are system dependencies.
# Do not ship an accidental archive of downloaded source/build dependencies.
rm -rf dist/include dist/lib dist/lib64 dist/cmake dist/share/pkgconfig
find dist -name '*.a' -delete
test -x dist/Perlin
if [ "$os" = netbsd ]; then
    # Capture the ELF metadata even if the loader refuses to execute the client.
    {
        file dist/Perlin
        readelf -W -l -n dist/Perlin
    } > bsd-elf.log 2>&1 || true
    "$python" tools/ci/check_netbsd_elf.py dist/Perlin >> bsd-elf.log 2>&1 || {
        cat bsd-elf.log >&2
        exit 2
    }
    "$python" tests/core/netbsd_elf_selftest.py
fi
# Keep the real smoke check mandatory, including when collecting diagnostics.
sh tools/ci/bsd_smoke.sh "$root/dist" "$root/bsd-smoke-data" "$os" "${runtime_libs:-}"
{
    printf '%s\n' 'Experimental native BSD build; install on the matching OS release.'
    uname -sr -m
    printf '%s\n' 'Extract the archive, install the documented native runtime dependencies, and run ./Perlin from a graphical session.'
    printf '%s\n' 'See https://github.com/theperlinproject/perlin/blob/main/docs/bsd.md'
} > dist/BSD-BUILD.txt
mkdir -p pkg
(cd dist && zip -qry "../pkg/Perlin-$os-x64.zip" .)
ls -l pkg
