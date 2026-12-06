#!/usr/bin/env bash
# End-to-end checks for the OCR CLI and the editor's --ocr-panel test hook.
# Usage: tests/ocr/test.sh [path-to-snip]
set -u

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
snip=${1:-$repo/build/snip}
fixtures=$repo/testdata/ocr
tmp=$(mktemp -d "${TMPDIR:-/tmp}/snip-ocr-test.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

fail=0
ok()    { printf 'ok   %s\n' "$1"; }
notok() { printf 'FAIL %s\n' "$1"; fail=1; }

# Keep this test's temp files out of the shared runtime directory: another
# agent or the user's session writing there must not make the leftovers check
# flaky.
runtime=$tmp/runtime
mkdir -p "$runtime"
chmod 700 "$runtime"
export XDG_RUNTIME_DIR="$runtime"

# --- fixtures ---------------------------------------------------------------
if "$repo/testdata/ocr/verify.sh" "$snip" >"$tmp/verify.log" 2>&1; then
    ok "fixtures, region and boxes"
else
    cat "$tmp/verify.log"
    notok "fixtures, region and boxes"
fi

# --- timing on the 1200x800 fixture ----------------------------------------
start=$(date +%s%N)
"$snip" --ocr "$fixtures/wide-1200.png" >"$tmp/wide.txt" 2>/dev/null
rc=$?
ms=$(( ($(date +%s%N) - start) / 1000000 ))
if [ "$rc" -eq 0 ] && diff -q "$fixtures/wide-1200.expected.txt" "$tmp/wide.txt" >/dev/null; then
    ok "wide-1200 exact (${ms} ms)"
else
    notok "wide-1200 exact (${ms} ms)"
fi
if [ "$ms" -lt 1500 ]; then
    ok "wide-1200 under 1.5 s"
else
    notok "wide-1200 took ${ms} ms"
fi

# --- panel round trip through a dump ---------------------------------------
# 60,30 640x100 on sample1 holds only its first line.
"$snip" --captured --ocr-panel 60,30,640,100 --dump "$tmp/panel.png" \
    "$fixtures/sample1.png" >/dev/null 2>"$tmp/panel.err"
if [ -s "$tmp/panel.png" ]; then
    # Read only the panel strip (the window is 1280 wide, the panel starts at
    # 960) so an empty panel cannot pass on the text in the image behind it.
    dumped=$("$snip" --ocr "$tmp/panel.png" --ocr-region 960,0,320,800)
    case "$dumped" in
        *"Read the text inside the box."*) ok "panel text survives the dump" ;;
        *) notok "panel text missing from the dump" ;;
    esac
else
    cat "$tmp/panel.err"
    notok "panel dump was not written"
fi

# The panel and the CLI read the same region through the same engine.
cli=$("$snip" --ocr "$fixtures/sample1.png" --ocr-region 60,30,640,100)
if [ "$cli" = "Read the text inside the box." ]; then
    ok "region matches the documented panel region"
else
    notok "region returned '$cli'"
fi

# --- error paths ------------------------------------------------------------
"$snip" --ocr-panel 1,2,3 --dump "$tmp/bad.png" "$fixtures/sample1.png" \
    >/dev/null 2>&1
[ $? -eq 2 ] && ok "bad --ocr-panel exits 2" || notok "bad --ocr-panel exit code"
"$snip" --ocr-panel 60,30,640,100 >/dev/null 2>&1
[ $? -eq 2 ] && ok "--ocr-panel without a file exits 2" \
             || notok "--ocr-panel without a file exit code"

# A region that clips to a single pixel must fail fast, not wait for the dump
# fallback (sample1 is 1000 px wide).
start=$(date +%s%N)
"$snip" --ocr-panel 999,10,20,40 --dump "$tmp/clipped.png" "$fixtures/sample1.png" \
    >/dev/null 2>&1
rc=$?
ms=$(( ($(date +%s%N) - start) / 1000000 ))
if [ "$rc" -eq 2 ] && [ "$ms" -lt 2000 ] && [ ! -e "$tmp/clipped.png" ]; then
    ok "edge-clipped region exits 2 fast (${ms} ms)"
else
    notok "edge-clipped region (exit $rc, ${ms} ms)"
fi

# Without tesseract the window still opens and the panel shows the hint.
env PATH=/nonexistent "$snip" --ocr-panel 60,30,640,100 --dump "$tmp/missing.png" \
    "$fixtures/sample1.png" >/dev/null 2>&1
rc=$?
if [ "$rc" -eq 0 ] && [ -s "$tmp/missing.png" ]; then
    ok "panel opens without tesseract"
else
    notok "panel without tesseract (exit $rc)"
fi

# --- temporary files --------------------------------------------------------
if [ -z "$(ls -A "$runtime/snip" 2>/dev/null)" ]; then
    ok "no leftovers in \$XDG_RUNTIME_DIR/snip"
else
    notok "leftovers in \$XDG_RUNTIME_DIR/snip"
fi

[ "$fail" -eq 0 ] && printf 'all OCR tests passed\n'
exit "$fail"
