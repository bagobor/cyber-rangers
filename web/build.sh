#!/bin/sh
# Builds the browser version and puts the page together:
#   web/build.sh [BUILD_DIR] [SITE_DIR]      (defaults: build/web, build/web/site)
# Needs Emscripten (emcmake on PATH) and Ninja. Extra arguments for CMake
# can go in CR_WEB_CMAKE_ARGS, e.g. -DFETCHCONTENT_SOURCE_DIR_FXFORGE=../fxforge.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-$root/build/web}
site=${2:-$build/site}

# shellcheck disable=SC2086
emcmake cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release ${CR_WEB_CMAKE_ARGS:-}
cmake --build "$build" --target cyber_rangers

mkdir -p "$site"
for f in manifest.webmanifest cloud.js firebase-config.js cyber_rangers.js cyber_rangers.wasm cyber_rangers.data; do
	if [ -f "$root/web/$f" ]; then cp "$root/web/$f" "$site/$f"; else cp "$build/$f" "$site/$f"; fi
done
# the loading bar's total: the data file's real size (servers may gzip it)
bytes=$(wc -c < "$build/cyber_rangers.data" | tr -d ' ')
sed "s/@CR_DATA_BYTES@/$bytes/" "$root/web/index.html" > "$site/index.html"
echo "site in $site"
