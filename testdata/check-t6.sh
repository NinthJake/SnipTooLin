#!/usr/bin/env bash
# Headless checks for the T6 redaction brush. Run from the repository root:
#
#   testdata/check-t6.sh ./build/snip
#
# Needs ImageMagick (`magick`) and tesseract (for `snip --ocr`).
set -euo pipefail

SNIP=${1:-./build/snip}
command -v magick >/dev/null 2>&1 || { echo "needs ImageMagick (magick)" >&2; exit 2; }
[ -x "$SNIP" ] || { echo "no snip binary at $SNIP" >&2; exit 2; }

tmp=$(mktemp -d "${XDG_RUNTIME_DIR:-/tmp}/snip-t6-XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

fails=0
ok() { printf 'ok   %s\n' "$*"; }
bad() { printf 'FAIL %s\n' "$*"; fails=$((fails + 1)); }

# --- reading dumps ----------------------------------------------------------

bbox() { # <file> <srgb(...)> -> WxH+X+Y of pixels with exactly that colour
    magick "$1" -alpha off -fill white +opaque "$2" -fill black -opaque "$2" \
           -format '%@' info:
}

# Mirrors Canvas.qml: the image is fitted into the #141518 canvas.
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

crop() { # <src> <dst> <image x> <y> <w> <h>
    magick "$1" -crop "$(sd "$5")x$(sd "$6")+$(sx "$3")+$(sy "$4")" \
           +repage "$2"
}

ae() { # <a> <b> -> 0 or the pixel count
    local out
    out=$(magick compare -metric AE "$1" "$2" null: 2>&1 || true)
    printf '%s' "${out%% *}"
}

ocr() { "$SNIP" --ocr "$1" 2>/dev/null | tr 'A-Z' 'a-z'; }

# --- dumps ------------------------------------------------------------------

fixture=testdata/ocr/ui-light.png
base=$tmp/base.png
scr=$tmp/scr.png
blur=$tmp/blur.png
undo=$tmp/undo.png
ink=$tmp/ink.png
hl=$tmp/hl.png
bake=$tmp/bake.png

"$SNIP" --dump "$base" "$fixture"
"$SNIP" --script testdata/ops/blur-ui-light-scramble.json --dump "$scr" "$fixture"
"$SNIP" --script testdata/ops/blur-ui-light-blur.json --dump "$blur" "$fixture"
"$SNIP" --script testdata/ops/blur-undo.json --dump "$undo" "$fixture"
"$SNIP" --script testdata/ops/ink-over-text.json --dump "$ink" "$fixture"
"$SNIP" --script testdata/ops/highlight-over-text.json --dump "$hl" "$fixture"
"$SNIP" --script testdata/ops/blur-over-ink.json --dump "$bake" "$fixture"

layout "$base" 900 200

# OCR must work at all, or the redaction proof means nothing. Match into a
# variable: grep -q closes the pipe early, which trips pipefail (SIGPIPE on tr).
base_text=$(ocr "$base")
case "$base_text" in
*"capture the screen"*) ok "unredacted dump is readable by OCR" ;;
*) bad "OCR cannot read the unredacted dump (is tesseract installed?)" ;;
esac

# The redaction must destroy every word of both fixture lines.
for dump in "$scr" "$blur"; do
    name=$(basename "$dump" .png)
    text=$(ocr "$dump")
    leaked=""
    for word in capture screen "mark it up" result saved pictures "every snip"; do
        case "$text" in
        *"$word"*) leaked="$leaked '$word'" ;;
        esac
    done
    if [ -z "$leaked" ]; then
        ok "$name: no original word comes back from OCR"
    else
        bad "$name: OCR still reads$leaked"
    fi
done

# Without the redaction, a highlight alone must not hide the text, so the
# previous check really is about the bake. (Highlight only: a pen line across
# the glyphs confuses tesseract, which made the old version flaky.)
hl_text=$(ocr "$hl")
case "$hl_text" in
*"capture the screen"*"copy the result"*)
    ok "highlight alone leaves the text readable (test is meaningful)" ;;
*) bad "highlight alone already hides the text; the bake test proves nothing" ;;
esac

# After the redaction over ink, line 1 is gone but line 2 is untouched.
bake_text=$(ocr "$bake")
case "$bake_text" in
*"capture"*|*"screen"*|*"mark it up"*) bad "text under the pen+highlight survived the redaction" ;;
*) ok "redaction over pen+highlight hides the text underneath" ;;
esac
case "$bake_text" in
*"every snip is saved"*) ok "the untouched second line is still readable" ;;
*) bad "the second line did not survive the redaction" ;;
esac

# Outside the brush everything is identical to the unedited dump.
untouched() { # <x> <y> <w> <h> <label>
    local diff
    crop "$base" "$tmp/a.png" "$1" "$2" "$3" "$4"
    crop "$scr" "$tmp/b.png" "$1" "$2" "$3" "$4"
    diff=$(ae "$tmp/a.png" "$tmp/b.png")
    if [ "$diff" = "0" ]; then
        ok "scramble leaves $5 pixel-identical"
    else
        bad "scramble changed $5 ($diff pixels)"
    fi
}
untouched 0 0 900 40 "the top of the image"
untouched 0 163 900 37 "the bottom of the image"
untouched 730 20 170 160 "the right of the redaction"

# The chrome outside the image is unchanged as well (the Undo button itself
# becomes enabled, so the header is not compared).
strip_untouched() { # <x> <y> <w> <h> <label>
    local diff
    magick "$base" -crop "$3x$4+$1+$2" +repage "$tmp/a.png"
    magick "$scr" -crop "$3x$4+$1+$2" +repage "$tmp/b.png"
    diff=$(ae "$tmp/a.png" "$tmp/b.png")
    if [ "$diff" = "0" ]; then
        ok "the redaction leaves $5 alone"
    else
        bad "the redaction changed $5 ($diff pixels)"
    fi
}
strip_untouched 0 46 1280 40 "the tool options bar"
strip_untouched 0 86 56 714 "the tool strip"

# Undo restores the image exactly. The chrome differs (Redo becomes enabled),
# so the comparison is on the image rectangle.
crop "$base" "$tmp/a.png" 0 0 900 200
crop "$undo" "$tmp/b.png" 0 0 900 200
diff=$(ae "$tmp/a.png" "$tmp/b.png")
if [ "$diff" = "0" ]; then
    ok "undo after a redaction restores the image exactly"
else
    bad "undo did not restore the image ($diff pixels differ)"
fi

# --- summary ----------------------------------------------------------------

if [ "$fails" -ne 0 ]; then
    echo "$fails check(s) failed"
    exit 1
fi
echo "all checks passed"
