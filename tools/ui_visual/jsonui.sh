#!/usr/bin/env bash
set -euo pipefail

jsonui_build=${PERLIN_UI_VISUAL_JSONUI_BUILD:-build/ui-visual-jsonui-dependency}
cmake -S tools/ui_visual/jsonui -B "$jsonui_build" \
  -DCMAKE_CXX_COMPILER="${CXX:-g++}" -DCMAKE_BUILD_TYPE=Release \
  -DPERLIN_JSONUI_DIR="${PERLIN_JSONUI_DIR:-}" \
  -DPERLIN_JSONUI_REF="${PERLIN_JSONUI_REF:-main}" \
  -DJSONUI_REFERENCE_PARSER="${JSONUI_REFERENCE_PARSER:-OFF}"
cmake --build "$jsonui_build" --target jsonui gtest_main --parallel "${PERLIN_BUILD_JOBS:-2}"
mapfile -t jsonui_paths < "$jsonui_build/jsonui-paths.txt"
jsonui_include=(-I"${jsonui_paths[0]}")
jsonui_link=("${jsonui_paths[1]}")
gtest_include=(-isystem "${jsonui_paths[2]}")
gtest_link=("${jsonui_paths[4]}" "${jsonui_paths[3]}")
