#!/bin/sh
# Compiles the harness. Usage: build.sh JDK8 REMAPPED_CLIENT_JAR LIBS_DIR OUT_DIR
set -eu
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$4"
"$1/bin/javac" -nowarn -encoding UTF-8 -source 8 -target 8 -cp "$2:$3/*" -d "$4" $(find "$here/src" -name '*.java')
