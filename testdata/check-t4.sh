#!/usr/bin/env bash
# Headless checks for the T4 drawing tools: pen, highlighter, undo, and the
# stroke width in image pixels. Run from the repository root:
#
#   testdata/check-t4.sh ./build/snip
#
# Needs ImageMagick (`magick`). The dumps are read the same way Canvas.qml
# lays them out: the image is fitted into the #141518 canvas, so the checks
# need no fixed window geometry.
set -euo pipefail

SNIP=${1:-./build/snip}
command -v magick >/dev/null 2>&1 || { echo "needs ImageMagick (magick)" >&2; exit 2; }
[ -x "$SNIP" ] || { echo "no snip binary at $SNIP" >&2; exit 2; }

tmp=$(mktemp -d "${XDG_RUNTIME_DIR:-/tmp}/snip-t4-XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

fails=0
ok() { printf 'ok   %s\n' "$*"; }
bad() { printf 'FAIL %s\n' "$*"; fails=$((fails + 1)); }

# --- reading dumps ----------------------------------------------------------

bbox() { # <file> <srgb(...)> -> WxH+X+Y of pixels with exactly that colour
    magick "$1" -alpha off -fill white +opaque "$2" -fill black -opaque "$2" \
           -format '%@' info:
}

pixel() { magick "$1" -format "%[pixel:p{$2,$3}]" info:; }

color_bbox() { # <file> <srgb(...)> -> WxH+X+Y of pixels with exactly that colour
    magick "$1" -alpha off -fill black +opaque "$2" -fill white -opaque "$2" \
           -format '%@' info:
}

layout() { # <file> <imgW> <imgH> <ref srgb> <refW> <refH>; sets SCALE IX IY
    # Find the canvas, then the image rectangle from a known image colour
    # (the image is centred and never enlarged past 1:1, so the canvas bbox
    # alone no longer tells the image position).
    local geom cw ch cx cy ref qw qh qx qy
    geom=$(bbox "$1" 'srgb(20,21,24)')
    IFS='x+' read -r cw ch cx cy <<<"$geom"
    magick "$1" -crop "${cw}x${ch}+${cx}+${cy}" +repage "$tmp/layout-canvas.png"
    ref=$(color_bbox "$tmp/layout-canvas.png" "$4")
    IFS='x+' read -r qw qh qx qy <<<"$ref"
    SCALE=$(awk -v qw="$qw" -v qh="$qh" -v rw="$5" -v rh="$6" \
            'BEGIN { s = qw/rw; if (qh/rh < s) s = qh/rh; printf "%.6f", s }')
    IX=$((cx + qx))
    IY=$((cy + qy))
}

sx() { awk -v base="$IX" -v s="$SCALE" -v v="$1" 'BEGIN { printf "%d", base + v*s }'; }
sy() { awk -v base="$IY" -v s="$SCALE" -v v="$1" 'BEGIN { printf "%d", base + v*s }'; }
sd() { awk -v s="$SCALE" -v v="$1" 'BEGIN { printf "%d", v*s }'; }

crop() { # <src> <dst> <image x> <y> <w> <h>
    magick "$1" -crop "$(sd "$5")x$(sd "$6")+$(sx "$3")+$(sy "$4")" \
           +repage "$2"
}

# --- pen --------------------------------------------------------------------

sample_base=$tmp/sample-base.png
sample_pen=$tmp/sample-pen.png
"$SNIP" --dump "$sample_base" testdata/sample.png
"$SNIP" --script testdata/ops/pen-red.json --dump "$sample_pen" testdata/sample.png
layout "$sample_base" 256 256 'srgb(198,40,40)' 128 128

diagonal_ok=1
for t in 0.15 0.35 0.55 0.75 0.9; do
    i=$(awk -v t="$t" 'BEGIN { printf "%d", 20 + (200 - 20)*t }')
    c=$(pixel "$sample_pen" "$(sx "$i")" "$(sy "$i")")
    if [ "$c" != "srgb(255,0,0)" ]; then
        bad "pen stroke missing red at image ($i,$i): $c"
        diagonal_ok=0
    fi
done
[ "$diagonal_ok" = 1 ] && ok "pen stroke is red along (20,20)->(200,200)"

# Everything away from the stroke must be identical to the unedited dump.
untouched() { # <x> <y> <w> <h> <label>
    local ae
    crop "$sample_base" "$tmp/a.png" "$1" "$2" "$3" "$4"
    crop "$sample_pen" "$tmp/b.png" "$1" "$2" "$3" "$4"
    ae=$(magick compare -metric AE "$tmp/a.png" "$tmp/b.png" null: 2>&1 || true)
    ae=${ae%% *}
    if [ "$ae" = "0" ]; then
        ok "pen leaves $5 pixel-identical"
    else
        bad "pen changed $5 ($ae pixels)"
    fi
}
untouched 140 10 110 110 "the top-right quadrant"
untouched 10 140 110 110 "the bottom-left quadrant"
untouched 215 215 35 35 "the bottom-right corner"

# --- undo: a finished red stroke, a blue one, then undo ---------------------

sample_undo=$tmp/sample-undo.png
"$SNIP" --script testdata/ops/undo.json --dump "$sample_undo" testdata/sample.png
layout "$sample_base" 256 256 'srgb(198,40,40)' 128 128
c=$(pixel "$sample_undo" "$(sx 40)" "$(sy 100)")
[ "$c" = "srgb(255,0,0)" ] && ok "undo keeps the first stroke" \
                           || bad "first stroke missing after undo: $c"
blue=$(magick "$sample_undo" -format %c histogram:info:- | grep -c 'srgb(0,0,255)' || true)
[ "$blue" = "0" ] && ok "undo removed the second stroke" \
                  || bad "the undone blue stroke is still in the dump"

# --- highlighter over the text fixture --------------------------------------

text_base=$tmp/text-base.png
text_hl=$tmp/text-hl.png
"$SNIP" --dump "$text_base" testdata/text-fixture.png
"$SNIP" --script testdata/ops/highlight.json --dump "$text_hl" testdata/text-fixture.png
layout "$text_base" 480 160 'srgb(255,255,255)' 480 160

bx=$(sx 20); by=$(sy 41); bw=$(sd 440); bh=$(sd 18)
mean() { magick "$1" -crop "${bw}x${bh}+${bx}+${by}" +repage \
                -colorspace gray -format "%[fx:mean]" info:; }
base_mean=$(mean "$text_base")
hl_mean=$(mean "$text_hl")
hl_min=$(magick "$text_hl" -crop "${bw}x${bh}+${bx}+${by}" +repage \
                   -colorspace gray -format "%[fx:minima]" info:)
base_b=$(magick "$text_base" -crop "${bw}x${bh}+${bx}+${by}" +repage \
                   -format "%[fx:mean.b]" info:)
hl_b=$(magick "$text_hl" -crop "${bw}x${bh}+${bx}+${by}" +repage \
                 -format "%[fx:mean.b]" info:)

# Strength invariants on a white gap inside the band: green drops by 20/255,
# blue by 120/255, and the glyphs stay dark. Coordinates are image pixels.
pixel() { magick "$1" -format "%[pixel:p{$2,$3}]" info:; }
white_px=$(pixel "$text_base" "$(sx 392)" "$(sy 50)")
hl_px=$(pixel "$text_hl" "$(sx 392)" "$(sy 50)")
base_g=$(awk -F'[(),]' '{print $3}' <<<"$white_px")
hl_g=$(awk -F'[(),]' '{print $3}' <<<"$hl_px")
base_blue=$(awk -F'[(),]' '{print $4}' <<<"$white_px")
hl_blue=$(awk -F'[(),]' '{print $4}' <<<"$hl_px")

awk -v a="$base_mean" -v b="$hl_mean" 'BEGIN { exit !(b < a - 0.005) }' \
    && ok "highlighter lowers the band's luminance ($base_mean -> $hl_mean)" \
    || bad "highlighter does not lower the band's luminance ($base_mean -> $hl_mean)"

awk -v m="$hl_min" 'BEGIN { exit !(m <= 0.3137) }' \
    && ok "text under the highlighter stays dark" \
    || bad "text under the highlighter is no longer dark (min $hl_min)"

awk -v a="$base_b" -v b="$hl_b" 'BEGIN { exit !(b < a - 0.1) }' \
    && ok "multiply reduces the band's blue ($base_b -> $hl_b)" \
    || bad "band's blue channel not reduced ($base_b -> $hl_b)"

if [ "$base_g" = "255" ] && [ "$base_blue" = "255" ] \
        && [ $((base_g - hl_g)) -ge 20 ] && [ $((base_blue - hl_blue)) -ge 120 ]; then
    ok "highlight strength 0.75 is strong yellow (white -> $hl_px)"
else
    bad "highlight too weak or not on white (base $white_px, band $hl_px)"
fi

# --- width 24 stays 24 image pixels -----------------------------------------

width_dump=$tmp/width24.png
"$SNIP" --script testdata/ops/width24.json --dump "$width_dump" testdata/sample.png
layout "$sample_base" 256 256 'srgb(198,40,40)' 128 128

colx=$(sx 170)
coly=$(sy 30)
colh=$(sd 68)
mean_r=$(magick "$width_dump" -crop "1x${colh}+${colx}+${coly}" +repage \
                    -format "%[fx:mean.r]" info:)
width=$(awk -v rows="$colh" -v bg=46 -v m="$mean_r" -v s="$SCALE" \
        'BEGIN { printf "%.2f", rows * ((m*255) - bg) / (255 - bg) / s }')
awk -v w="$width" 'BEGIN { exit !(w >= 23 && w <= 25) }' \
    && ok "a 24 px stroke measures ${width} image pixels" \
    || bad "a 24 px stroke measures ${width} image pixels"

# --- summary ----------------------------------------------------------------

if [ "$fails" -ne 0 ]; then
    echo "$fails check(s) failed"
    exit 1
fi
echo "all checks passed"
