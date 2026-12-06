#!/usr/bin/env bash
# Builds and runs the in-process QML input tests. No compositor and no
# ydotool: QTest sends the mouse events straight to the Qt Quick window.
# Usage: tests/ui/test.sh [build-dir]
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
build=${1:-$repo/build-ui}

cmake -B "$build" -S "$repo" -DCMAKE_BUILD_TYPE=Release \
    -DSNIP_BUILD_UI_TESTS=ON >/dev/null
cmake --build "$build" -j"$(nproc)" >/dev/null
"$build/snip_ui_test"
QT_SCALE_FACTOR=1.5 "$build/snip_ui_test"
QT_SCALE_FACTOR=2 "$build/snip_ui_test"
