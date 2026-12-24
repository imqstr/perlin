#!/bin/sh
# Run the installed executable without a display or loader overrides. All logs
# are written in the caller's workspace so the VM action can copy them back.
set -eu
install_dir=${1:?installed directory required}
data_dir=${2:?smoke data directory required}
os=${3:?target OS required}
runtime_libs=${4:-}
exe="$install_dir/Perlin"
unset LD_LIBRARY_PATH LD_PRELOAD LD_BIND_NOW LD_DEBUG PERLIN_RESOURCES
mkdir -p "$data_dir"
run_client() (
    cd "$install_dir"
    export PERLIN_DATA_DIR="$data_dir" PERLIN_BOOT_TRACE=1
    exec ./Perlin "$@"
)
if run_client --help > bsd-boot.log 2>&1; then
    cat bsd-boot.log
else
    status=$?
    cat bsd-boot.log >&2
    echo "Installed Perlin --help failed (exit $status)" >&2
    {
        uname -a
        file "$exe" || true
        readelf -n -l -d "$exe" || true
        ldd "$exe" || true
        if [ "$os" = netbsd ]; then
            printf '\nConfigured GCC runtime paths: %s\n' "$runtime_libs"
            pkg_info -a | grep -E '^(gcc14|gcc14-libs|libgcc|libstdc)' || true
            if (export LD_BIND_NOW=1; run_client --help); then
                echo 'Immediate-binding diagnostic exited 0 (original smoke test still failed)'
            else
                echo "Immediate-binding diagnostic exited $?"
            fi
            if [ -n "$runtime_libs" ]; then
                if (export LD_LIBRARY_PATH="$runtime_libs"; run_client --help); then
                    echo 'Explicit runtime-path diagnostic exited 0; inspect installed RPATH'
                else
                    echo "Explicit runtime-path diagnostic exited $?"
                fi
            fi
        fi
    } > bsd-loader.log 2>&1
    cat bsd-loader.log >&2
    exit "$status"
fi
if ! grep -q 'Perlin options:' bsd-boot.log || grep -q 'required resource missing' bsd-boot.log; then
    echo 'Installed client help/resource smoke check failed' >&2
    exit 1
fi
