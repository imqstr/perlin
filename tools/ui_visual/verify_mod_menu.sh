#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/ui_visual/jsonui.sh
out=${1:-/tmp/perlin-mod-menu-scene-test}
mkdir -p "$(dirname "$out")"
"${CXX:-g++}" -std=c++23 -O1 -g0 -ffunction-sections -fdata-sections -DPERLIN_UI_VISUAL_BITMAP_ONLY -Isrc "${jsonui_include[@]}" "${gtest_include[@]}" \
  tests/interface/mod_menu_scene_selftest.cpp tools/ui_visual/bitmap_only_ten.cpp \
  src/client/ui/{ModScreen,Scene,SceneKit}.cpp \
  src/client/ui/draw/{Canvas,Color,SceneView,Style,Text}.cpp \
  src/client/systems/text/{McFont,FontProviderTables,FormatCodes}.cpp \
  src/util/{Resources,Paths}.cpp "${jsonui_link[@]}" "${gtest_link[@]}" -Wl,--gc-sections -pthread -o "$out"
"$out"
