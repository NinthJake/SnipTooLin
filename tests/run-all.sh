#!/usr/bin/env bash
# Runs every test suite in one go. Builds snip first when needed.
#
#   tests/run-all.sh            build in ./build
#   tests/run-all.sh /tmp/build
#
# Needs the system packages the suites use: a C++/Qt dev setup, ImageMagick,
# tesseract and wl-clipboard (the suites stub out the compositor parts).
set -uo pipefail

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=${1:-$repo/build}

start=$(date +%s)
if [ ! -x "$build/snip" ]; then
    echo "== building snip in $build"
    cmake -S "$repo" -B "$build" -DCMAKE_BUILD_TYPE=Release || exit 1
    cmake --build "$build" -j"$(nproc)" || exit 1
fi

fail=0
suites=0
run() {
    suites=$((suites + 1))
    echo
    echo "=== $*"
    "$@" || { echo "=== FAILED: $*"; fail=1; }
}

run "$repo/tests/capture/test.sh"
run "$repo/tests/ocr/test.sh" "$build/snip"
run "$repo/tests/settings/test.sh" "$build/snip"
run "$repo/testdata/check-t4.sh" "$build/snip"
run "$repo/testdata/check-t5.sh" "$build/snip"
run "$repo/testdata/check-t6.sh" "$build/snip"
run "$repo/testdata/check-t9.sh" "$build/snip"
run "$repo/tests/window/test.sh" "$build/snip"
run "$repo/tests/e2e/test.sh" "$build/snip"
run "$repo/tests/ui/test.sh" "$build"

elapsed=$(( $(date +%s) - start ))
echo
if [ "$fail" -ne 0 ]; then
    echo "$suites suites, at least one failed (${elapsed}s)"
    exit 1
fi
echo "all $suites suites passed in ${elapsed}s"
