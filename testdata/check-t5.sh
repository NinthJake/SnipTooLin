#!/usr/bin/env bash
# Headless checks for the T5 shape tools: rectangle, ellipse, arrow, line,
# fill/outline and undo, through the --script op format. Run from the repo
# root:
#
#   testdata/check-t5.sh ./build/snip
#
# Needs ImageMagick (`magick`). Dumps are read the way Canvas.qml lays them
# out: the image is fitted into the #141518 canvas, so no window geometry is
# assumed. The fitted image is scaled back to image pixels first, which makes
# the checks compare image pixels rather than screen pixels.
set -euo pipefail

SNIP=${1:-./build/snip}
command -v magick >/dev/null 2>&1 || { echo "needs ImageMagick (magick)" >&2; exit 2; }
[ -x "$SNIP" ] || { echo "no snip binary at $SNIP" >&2; exit 2; }

tmp=$(mktemp -d "${XDG_RUNTIME_DIR:-/tmp}/snip-t5-XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

fails=0
ok() { printf 'ok   %s\n' "$*"; }
bad() { printf 'FAIL %s\n' "$*"; fails=$((fails + 1)); }

# --- reading dumps ----------------------------------------------------------

bbox() { # <file> <srgb(...)> -> WxH+X+Y of pixels with that colour
    magick "$1" -alpha off -fill white +opaque "$2" -fill black -opaque "$2" \
           -format '%@' info:
}

layout() { # <file> <image-width> <image-height>; sets SCALE IX IY
    # The image is centred and never enlarged past 1:1, so the canvas is not
    # necessarily the image extent. Trim the canvas background to find the
    # image rectangle, then derive the image-to-screen scale from it.
    local geom cw ch cx cy ref qw qh qx qy
    geom=$(bbox "$1" 'srgb(20,21,24)')
    IFS='x+' read -r cw ch cx cy <<<"$geom"
    magick "$1" -crop "${cw}x${ch}+${cx}+${cy}" +repage \
           -trim -format '%wx%h%O\n' info: > "$tmp/layout.geom"
    IFS='x+' read -r qw qh qx qy < "$tmp/layout.geom"
    SCALE=$(awk -v qw="$qw" -v qh="$qh" -v iw="$2" -v ih="$3" \
            'BEGIN { s = qw/iw; if (qh/ih < s) s = qh/ih; printf "%.6f", s }')
    IX=$((cx + qx))
    IY=$((cy + qy))
}

sx() { awk -v base="$IX" -v s="$SCALE" -v v="$1" 'BEGIN { printf "%d", base + v*s }'; }
sy() { awk -v base="$IY" -v s="$SCALE" -v v="$1" 'BEGIN { printf "%d", base + v*s }'; }
sd() { awk -v s="$SCALE" -v v="$1" 'BEGIN { printf "%d", v*s }'; }

# The test image is 714x714: with the 46 px header and 40 px options bar the
# 800 px dump window fits it exactly 1:1, so recovery needs no resampling.
image_size=714

# Crop the fitted image out of a dump; point sampling keeps image pixels
# exact even if a different window size ever makes the fit non-1:1.
image_of() { # <dump> <out>
    magick "$1" -crop "$(sd $image_size)x$(sd $image_size)+$(sx 0)+$(sy 0)" \
           +repage -filter point -resize "${image_size}x${image_size}!" "$2"
}

pixel() { magick "$1" -format "%[pixel:p{$2,$3}]" info:; }

same_region() { # <a> <b> <x> <y> <w> <h> <label>
    local ae
    magick "$1" -crop "$5x$6+$3+$4" +repage "$tmp/ra.png"
    magick "$2" -crop "$5x$6+$3+$4" +repage "$tmp/rb.png"
    ae=$(magick compare -metric AE "$tmp/ra.png" "$tmp/rb.png" null: 2>&1 || true)
    ae=${ae%% *}
    if [ "$ae" = "0" ]; then
        ok "$7 is pixel-identical to the base"
    else
        bad "$7 changed ($ae pixels)"
    fi
}

one_pixel() { # <file> <x> <y> <out>
    magick "$1" -crop "1x1+$2+$3" +repage "$4"
}

pixel_is() { # <file> <x> <y> <#rrggbb> <label>
    local ae
    one_pixel "$1" "$2" "$3" "$tmp/pa.png"
    magick -size 1x1 "xc:$4" "$tmp/pb.png"
    ae=$(magick compare -metric AE "$tmp/pa.png" "$tmp/pb.png" null: 2>&1 || true)
    ae=${ae%% *}
    if [ "$ae" = "0" ]; then
        ok "$5"
    else
        bad "$5 (at $2,$3: $(pixel "$1" "$2" "$3"), want $4)"
    fi
}

pixel_same() { # <a> <x> <y> <b> <x> <y> <label>
    local ae
    one_pixel "$1" "$2" "$3" "$tmp/pa.png"
    one_pixel "$4" "$5" "$6" "$tmp/pb.png"
    ae=$(magick compare -metric AE "$tmp/pa.png" "$tmp/pb.png" null: 2>&1 || true)
    ae=${ae%% *}
    if [ "$ae" = "0" ]; then
        ok "$7"
    else
        bad "$7 ($1[$2,$3] differs from $4[$5,$6])"
    fi
}

dump() { # <ops> <out>
    "$SNIP" --script "$1" --dump "$2" "$source_image"
}

source_image=$tmp/source.png
magick -size "${image_size}x${image_size}" xc:'#303030' "$source_image"
base_dump=$tmp/base.png
"$SNIP" --dump "$base_dump" "$source_image"
layout "$base_dump" "$image_size" "$image_size"
image_of "$base_dump" "$tmp/base.png"
base=$tmp/base.png

# --- filled rectangle -------------------------------------------------------
filled_dump=$tmp/filled-dump.png
dump testdata/ops/shape-filled-rect.json "$filled_dump"
image_of "$filled_dump" "$tmp/filled.png"
filled=$tmp/filled.png

for point in "20 20" "21 21" "70 50" "119 79"; do
    pixel_is "$filled" "${point% *}" "${point#* }" "#00ff00" \
             "filled rect covers image ($point)"
done
for point in "19 20" "120 20" "20 19" "20 80" "120 80"; do
    pixel_same "$filled" "${point% *}" "${point#* }" \
               "$base" "${point% *}" "${point#* }" \
               "filled rect leaves 1 px outside ($point) untouched"
done
magick -size 98x58 xc:'#00ff00' "$tmp/green.png"
magick "$filled" -crop 98x58+21+21 +repage "$tmp/filled-inside.png"
inside_ae=$(magick compare -metric AE "$tmp/filled-inside.png" "$tmp/green.png" null: 2>&1 || true)
if [ "${inside_ae%% *}" = "0" ]; then
    ok "filled rect interior is solid fill"
else
    bad "filled rect interior is not solid fill"
fi
same_region "$base" "$filled" 0 0 714 19 "above the filled rect"
same_region "$base" "$filled" 121 0 400 714 "right of the filled rect"

# --- outline rectangle: transparent interior --------------------------------
outline_dump=$tmp/outline-dump.png
dump testdata/ops/shape-outline-rect.json "$outline_dump"
image_of "$outline_dump" "$tmp/outline.png"
outline=$tmp/outline.png

pixel_is "$outline" 20 50 "#0000ff" "outline rect border is blue at (20,50)"
pixel_is "$outline" 119 50 "#0000ff" "outline rect border is blue at (119,50)"
same_region "$base" "$outline" 40 30 60 40 "outline rect interior"
same_region "$base" "$outline" 140 0 400 130 "space right of the outline rect"

# --- ellipse: filled, bounding-box corners stay ---------------------------------
ellipse_dump=$tmp/ellipse-dump.png
dump testdata/ops/shape-ellipse.json "$ellipse_dump"
image_of "$ellipse_dump" "$tmp/ellipse.png"
ellipse=$tmp/ellipse.png

pixel_is "$ellipse" 190 70 "#00ffff" "ellipse centre is filled"
for point in "140 20" "239 20" "140 119" "239 119"; do
    pixel_same "$ellipse" "${point% *}" "${point#* }" \
               "$base" "${point% *}" "${point#* }" \
               "ellipse leaves bbox corner ($point) untouched"
done

# --- arrow: shaft through the points, head at the tip ------------------------
arrow_dump=$tmp/arrow-dump.png
dump testdata/ops/shape-arrow.json "$arrow_dump"
image_of "$arrow_dump" "$tmp/arrow.png"
arrow=$tmp/arrow.png

pixel_is "$arrow" 130 150 "#ff00ff" "arrow shaft is a straight line at (130,150)"
pixel_is "$arrow" 220 150 "#ff00ff" "arrow head reaches (220,150) near the tip"
for ypoint in 140 160; do
    pixel_same "$arrow" 130 "$ypoint" "$base" 130 "$ypoint" \
               "arrow leaves (130,$ypoint) untouched"
done

# --- line ------------------------------------------------------------------
line_dump=$tmp/line-dump.png
dump testdata/ops/shape-line.json "$line_dump"
image_of "$line_dump" "$tmp/line.png"
line=$tmp/line.png

pixel_is "$line" 130 200 "#ffff00" "line is straight at (130,200)"
pixel_same "$line" 130 190 "$base" 130 190 "line leaves (130,190) untouched"

# --- undo removes the whole shape ------------------------------------------
undo_dump=$tmp/undo-dump.png
dump testdata/ops/shape-undo.json "$undo_dump"
image_of "$undo_dump" "$tmp/undo.png"
undo=$tmp/undo.png

ae=$(magick compare -metric AE "$base" "$undo" null: 2>&1 || true)
if [ "${ae%% *}" = "0" ]; then
    ok "undo of a shape restores the base exactly"
else
    bad "undo of a shape differs (${ae%% *} pixels)"
fi

# --- invalid shape ops fail with a message ---------------------------------
invalid() { # <name> <json> <label>
    printf '%s\n' "$2" > "$tmp/op.json"
    if "$SNIP" --script "$tmp/op.json" --dump "$tmp/invalid.png" \
            "$source_image" >/dev/null 2> "$tmp/invalid.err"; then
        bad "$3 exits non-zero"
    elif grep -q "snip:" "$tmp/invalid.err"; then
        ok "$3 is rejected with a message"
    else
        bad "$3 is rejected without a message"
    fi
}

invalid "kind" '[{"tool":"shape","kind":"star","x0":1,"y0":1,"x1":9,"y1":9,"stroke":"#ff0000","strokeWidth":3,"fill":null}]' \
    "unknown shape kind"
invalid "line-width" '[{"tool":"shape","kind":"line","x0":1,"y0":1,"x1":9,"y1":9,"stroke":"#ff0000","strokeWidth":0,"fill":null}]' \
    "line with strokeWidth 0"
invalid "fill" '[{"tool":"shape","kind":"rect","x0":1,"y0":1,"x1":9,"y1":9,"stroke":"#ff0000","strokeWidth":3,"fill":"nope"}]' \
    "invalid fill colour"
invalid "coords" '[{"tool":"shape","kind":"rect","x0":1,"y0":1,"stroke":"#ff0000","strokeWidth":3,"fill":null}]' \
    "missing coordinates"
invalid "stroke" '[{"tool":"shape","kind":"rect","x0":1,"y0":1,"x1":9,"y1":9,"strokeWidth":3,"fill":null}]' \
    "missing stroke colour"

if [ "$fails" -ne 0 ]; then
    echo "FAILED ($fails)"
    exit 1
fi
echo "all shape checks passed"
