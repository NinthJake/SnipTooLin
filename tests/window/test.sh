#!/usr/bin/env bash
# Window sizing and high-DPI consistency checks that need no compositor:
# dumps stay 1280x800 and identical whatever QT_SCALE_FACTOR is set, and the
# fitted image keeps its aspect for a 100x100 and a full-desktop capture.
#
#   tests/window/test.sh ./build/snip
set -u

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
snip=${1:-$repo/build/snip}
command -v magick >/dev/null 2>&1 || { echo "needs ImageMagick (magick)" >&2; exit 2; }
[ -x "$snip" ] || { echo "no snip binary at $snip" >&2; exit 2; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/snip-window-test.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

fail=0
ok() { printf 'ok   %s\n' "$*"; }
bad() { printf 'FAIL %s\n' "$*"; fail=$((fail + 1)); }

dump_size() { magick identify -format '%wx%h' "$1"; }
same_pixels() { # <a> <b> <label>
    local ae
    ae=$(magick compare -metric AE "$1" "$2" null: 2>&1 || true)
    ae=${ae%% *}
    if [ "$ae" = "0" ]; then
        ok "$3"
    else
        bad "$3 ($ae pixels differ)"
    fi
}

# Image rectangle of a dump: crop the canvas, trim its background.
image_bbox() { # <dump> -> WxH+X+Y inside the canvas
    local geom cw ch cx cy
    geom=$(magick "$1" -alpha off -fill black +opaque 'srgb(20,21,24)' \
                    -fill white -opaque 'srgb(20,21,24)' -format '%@' info:)
    IFS='x+' read -r cw ch cx cy <<<"$geom"
    magick "$1" -crop "${cw}x${ch}+${cx}+${cy}" +repage \
           -trim -format '%wx%h+%X+%Y' info:
}

magick -size 100x100 xc:'#3778ff' "$tmp/small.png"
magick -size 7680x1440 gradient:'#203040-#c05020' "$tmp/wide.png"
sample=$repo/testdata/sample.png

# --- dumps are 1x and identical whatever the caller's scale factor ----------
"$snip" --dump "$tmp/sample-1.png" "$sample" 2>/dev/null
QT_SCALE_FACTOR=1.5 "$snip" --dump "$tmp/sample-15.png" "$sample" 2>/dev/null
QT_SCALE_FACTOR=2 "$snip" --dump "$tmp/sample-2.png" "$sample" 2>/dev/null

for file in sample-1 sample-15 sample-2; do
    [ "$(dump_size "$tmp/$file.png")" = "1280x800" ] \
        && ok "dump at $file is 1280x800" || bad "dump at $file is 1280x800"
done
same_pixels "$tmp/sample-1.png" "$tmp/sample-15.png" \
    "scale factor 1.5 does not change the dump"
same_pixels "$tmp/sample-1.png" "$tmp/sample-2.png" \
    "scale factor 2 does not change the dump"

# --- a scripted stroke lands on the same image pixels at 2x -----------------
"$snip" --script "$repo/testdata/ops/pen-red.json" --dump "$tmp/stroke-1.png" \
    "$sample" 2>/dev/null
QT_SCALE_FACTOR=2 "$snip" --script "$repo/testdata/ops/pen-red.json" \
    --dump "$tmp/stroke-2.png" "$sample" 2>/dev/null
same_pixels "$tmp/stroke-1.png" "$tmp/stroke-2.png" \
    "a scripted stroke is pixel-identical at scale factor 2"

# --- small and full-desktop captures keep their aspect ----------------------
"$snip" --dump "$tmp/small.png.dump" "$tmp/small.png" 2>/dev/null
"$snip" --dump "$tmp/wide.png.dump" "$tmp/wide.png" 2>/dev/null
small_geom=$(image_bbox "$tmp/small.png.dump")
wide_geom=$(image_bbox "$tmp/wide.png.dump")
IFS='x+' read -r sw sh sx sy <<<"$small_geom"
IFS='x+' read -r ww wh wx wy <<<"$wide_geom"

# Aspect in image pixels: |dumpW*srcH - dumpH*srcW| <= max(srcW, srcH) means
# under one source pixel of error.
if [ "$sw" -gt 0 ] && [ "$sh" -gt 0 ] \
    && [ $((sw * 100 - sh * 100)) -le 100 ] \
    && [ $((sh * 100 - sw * 100)) -le 100 ]; then
    ok "a 100x100 capture is square in the dump ($small_geom)"
else
    bad "a 100x100 capture is square in the dump ($small_geom)"
fi
if [ "$ww" -gt 0 ] && [ "$wh" -gt 0 ] \
    && [ $((ww * 1440 - wh * 7680)) -le 7680 ] \
    && [ $((wh * 7680 - ww * 1440)) -le 7680 ]; then
    ok "a 7680x1440 capture keeps its aspect in the dump ($wide_geom)"
else
    bad "a 7680x1440 capture keeps its aspect in the dump ($wide_geom)"
fi
if [ "$fail" -ne 0 ]; then
    echo "FAILED ($fail)"
    exit 1
fi
echo "all window checks passed"
