#!/usr/bin/env bash
# T9 checks: the undo history memory bound, its depth, and multi-step redo.
# Run from the repository root:
#
#   testdata/check-t9.sh ./build/snip
#
# Needs ImageMagick, jq and /usr/bin/time (GNU time, for -v).
set -euo pipefail

SNIP=${1:-./build/snip}
command -v magick >/dev/null 2>&1 || { echo "needs ImageMagick (magick)" >&2; exit 2; }
command -v jq >/dev/null 2>&1 || { echo "needs jq" >&2; exit 2; }
[ -x "$SNIP" ] || { echo "no snip binary at $SNIP" >&2; exit 2; }
if [ ! -x /usr/bin/time ] && ! command -v python3 >/dev/null 2>&1; then
    echo "needs /usr/bin/time -v or python3 (for the peak RSS)" >&2
    exit 2
fi

tmp=$(mktemp -d "${XDG_RUNTIME_DIR:-/tmp}/snip-t9-XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

fails=0
ok() { printf 'ok   %s\n' "$*"; }
bad() { printf 'FAIL %s\n' "$*"; fails=$((fails + 1)); }

bbox() {
    magick "$1" -alpha off -fill white +opaque "$2" -fill black -opaque "$2" \
           -format '%@' info:
}
layout() { # <file> <image-width> <image-height>; sets SCALE IX IY
    local geom cw ch cx cy
    geom=$(bbox "$1" 'srgb(20,21,24)')
    IFS='x+' read -r cw ch cx cy <<<"$geom"
    SCALE=$(awk -v cw="$cw" -v ch="$ch" -v iw="$2" -v ih="$3" \
            'BEGIN { s = cw/iw; if (ch/ih < s) s = ch/ih; printf "%.6f", s }')
    IX=$(awk -v cx="$cx" -v cw="$cw" -v s="$SCALE" -v iw="$2" \
         'BEGIN { printf "%d", cx + (cw - iw*s)/2 }')
    IY=$(awk -v cy="$cy" -v ch="$ch" -v s="$SCALE" -v ih="$3" \
         'BEGIN { printf "%d", cy + (ch - ih*s)/2 }')
}
imagecrop() { # <src> <dst>
    magick "$1" -crop "$(awk -v s="$SCALE" 'BEGIN { printf "%d", 3840*s }')x$(awk -v s="$SCALE" 'BEGIN { printf "%d", 2160*s }')+${IX}+${IY}" +repage "$2"
}
ae() {
    local out
    out=$(magick compare -metric AE "$1" "$2" null: 2>&1 || true)
    printf '%s' "${out%% *}"
}

run() { # <ops-file> <dump>
    env -u XDG_CONFIG_HOME HOME="$tmp/home" "$SNIP" --script "$1" --dump "$2" "$big"
}

big=$tmp/big4k.png
magick -size 3840x2160 gradient:'#303030-#707070' -depth 8 -colorspace sRGB "$big"
ops=testdata/ops/redact-40.json

# --- 1. memory bound --------------------------------------------------------
mkdir -p "$tmp/home"
peak_kb=""
if [ -x /usr/bin/time ]; then
    /usr/bin/time -v env -u XDG_CONFIG_HOME HOME="$tmp/home" \
        "$SNIP" --script "$ops" --dump "$tmp/forty.png" "$big" 2> "$tmp/time.txt"
    peak_kb=$(awk -F: '/Maximum resident set size/ { gsub(/ /, "", $2); print $2 }' \
                    "$tmp/time.txt")
else
    # GNU time is not installed everywhere; getrusage reports the same peak RSS
    # (ru_maxrss is in kilobytes on Linux).
    peak_kb=$(python3 - "$SNIP" "$ops" "$tmp/forty.png" "$big" <<'PY'
import os, resource, subprocess, sys
snip, ops, dump, image = sys.argv[1:]
env = dict(os.environ)
env.pop("XDG_CONFIG_HOME", None)
env["HOME"] = os.path.join(os.path.dirname(dump), "home")
subprocess.run([snip, "--script", ops, "--dump", dump, image], env=env, check=True)
print(resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)
PY
)
fi
if [ -n "$peak_kb" ] && [ "$peak_kb" -lt $((700 * 1024)) ]; then
    ok "peak RSS after 40 redactions: $((peak_kb / 1024)) MB (under 700 MB)"
else
    bad "peak RSS after 40 redactions: ${peak_kb:-?} kB (limit 700 MB)"
fi

# --- 2. history depth: the newest 15 snapshots still undo -------------------
jq '.[0:25]' "$ops" > "$tmp/ref25.json"
jq '. + [range(15) | {"tool": "undo"}]' "$ops" > "$tmp/undo15.json"
run "$tmp/ref25.json" "$tmp/ref25.png"
run "$tmp/undo15.json" "$tmp/undo15.png"
layout "$tmp/ref25.png" 3840 2160
imagecrop "$tmp/ref25.png" "$tmp/a.png"
imagecrop "$tmp/undo15.png" "$tmp/b.png"
if [ "$(ae "$tmp/a.png" "$tmp/b.png")" = "0" ]; then
    ok "15 undos after 40 redactions land on the 25-redaction image"
else
    bad "15 undos do not match the 25-redaction image"
fi

# --- 3. ten undos are still exact at the 4K budget --------------------------
jq '.[0:30]' "$ops" > "$tmp/ref30.json"
jq '. + [range(10) | {"tool": "undo"}]' "$ops" > "$tmp/undo10.json"
run "$tmp/ref30.json" "$tmp/ref30.png"
run "$tmp/undo10.json" "$tmp/undo10.png"
imagecrop "$tmp/ref30.png" "$tmp/a.png"
imagecrop "$tmp/undo10.png" "$tmp/b.png"
if [ "$(ae "$tmp/a.png" "$tmp/b.png")" = "0" ]; then
    ok "10 undos after 40 redactions land on the 30-redaction image"
else
    bad "10 undos do not match the 30-redaction image"
fi

# --- 4. undo 3 then redo 3 is the same pixels -------------------------------
jq '.[0:10]' "$ops" > "$tmp/ref10.json"
jq '.[0:10] + [range(3) | {"tool": "undo"}] + [range(3) | {"tool": "redo"}]' \
    "$ops" > "$tmp/undo-redo.json"
run "$tmp/ref10.json" "$tmp/ref10.png"
run "$tmp/undo-redo.json" "$tmp/undo-redo.png"
imagecrop "$tmp/ref10.png" "$tmp/a.png"
imagecrop "$tmp/undo-redo.png" "$tmp/b.png"
if [ "$(ae "$tmp/a.png" "$tmp/b.png")" = "0" ]; then
    ok "undo 3 + redo 3 returns to the 10-redaction image"
else
    bad "undo 3 + redo 3 differs from the 10-redaction image"
fi

if [ "$fails" -ne 0 ]; then
    echo "$fails check(s) failed"
    exit 1
fi
echo "all checks passed"
