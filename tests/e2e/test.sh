#!/usr/bin/env bash
# End-to-end: capture hook -> pen/highlight/shape/redact -> OCR -> clipboard ->
# autosave. Runs without a compositor: grim is replaced by the capture hook,
# wl-copy by a stub that writes the PNG stream to a file, and the window is on
# the offscreen platform.
#
# Usage: tests/e2e/test.sh [path-to-snip]
set -uo pipefail

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
snip=${1:-$repo/build/snip}
[ -x "$snip" ] || { echo "no snip binary at $snip (build first)" >&2; exit 2; }
command -v magick >/dev/null 2>&1 || { echo "needs ImageMagick (magick)" >&2; exit 2; }
command -v tesseract >/dev/null 2>&1 || { echo "needs tesseract" >&2; exit 2; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/snip-e2e.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

# Isolate every side effect: HOME, XDG_CONFIG_HOME and XDG_RUNTIME_DIR.
export HOME=$tmp/home
export XDG_CONFIG_HOME=$HOME/.config
export XDG_RUNTIME_DIR=$tmp/run
mkdir -p "$HOME/Pictures" "$XDG_CONFIG_HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"

fail=0
ok()  { printf 'ok   %s\n' "$1"; }
bad() { printf 'FAIL %s\n' "$1"; fail=1; }

fixture=$repo/testdata/ocr/ui-light.png
shots() { find "$HOME/Pictures/Screenshots" -maxdepth 1 -type f -name 'snip-*.png' 2>/dev/null | wc -l; }

# wl-copy stub: snip hands it the clipboard PNG on stdin. Using a stub keeps
# the test off the real clipboard and lets it run without a compositor.
shim=$tmp/bin
mkdir -p "$shim"
cat > "$shim/wl-copy" <<'EOF'
#!/bin/sh
cat > "${WL_COPY_OUT:?}"
EOF
chmod +x "$shim/wl-copy"

# Starts snip-capture through the file: hook, waits for the clipboard and the
# autosave, then closes the window. Returns after the side effects happened.
run_capture() { # <source.png> <clipboard-out.png>
    env PATH="$shim:$PATH" WL_COPY_OUT="$2" QT_QPA_PLATFORM=offscreen \
        SNIP_CAPTURE_SOURCE="file:$1" "$repo/bin/snip-capture" area \
        >/dev/null 2>"$tmp/capture.err" &
    local pid=$!
    local i
    for i in $(seq 1 60); do
        [ -s "$2" ] && break
        kill -0 "$pid" 2>/dev/null || break
        sleep 0.05
    done
    sleep 0.2       # autosave runs right after the clipboard write
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
}

# --- 1. capture path and clipboard -----------------------------------------
src=$tmp/source.png
cp -- "$fixture" "$src"
clip=$tmp/clipboard.png
before=$(shots)
run_capture "$src" "$clip"
if [ -s "$clip" ]; then
    ok "capture: snip wrote the image to the clipboard"
else
    bad "capture: no clipboard image (see $tmp/capture.err)"
fi
if [ -s "$clip" ]; then
    diff=$(magick compare -metric AE "$src" "$clip" null: 2>&1 || true)
    [ "${diff%% *}" = 0 ] && ok "capture: clipboard pixels equal the source" \
                          || bad "capture: clipboard pixels differ ($diff)"
fi
[ "$(shots)" -eq "$((before + 1))" ] \
    && ok "capture: autosave wrote one screenshot" \
    || bad "capture: autosave did not write exactly one screenshot"

# --- 2. every annotation tool and the redaction proof ----------------------
base=$tmp/base.png
annotated=$tmp/annotated.png
noredact=$tmp/no-redact.png
"$snip" --dump "$base" "$fixture" 2>/dev/null
"$snip" --script "$repo/testdata/e2e/annotate.json" --dump "$annotated" "$fixture"
"$snip" --script "$repo/testdata/e2e/annotate-no-redact.json" --dump "$noredact" "$fixture"

[ -s "$annotated" ] && ok "annotate: dump written" || bad "annotate: no dump"
diff=$(magick compare -metric AE "$base" "$annotated" null: 2>&1 || true)
[ "${diff%% *}" != 0 ] && ok "annotate: pen/highlight/shape/redact changed the image" \
                       || bad "annotate: annotated dump is identical to the plain one"

base_text=$("$snip" --ocr "$base" 2>/dev/null | tr 'A-Z' 'a-z')
case "$base_text" in
    *"capture the screen"*) ok "ocr: the unedited dump is readable" ;;
    *) bad "ocr: cannot read the unedited dump" ;;
esac

annotated_text=$("$snip" --ocr "$annotated" 2>/dev/null | tr 'A-Z' 'a-z')
case "$annotated_text" in
    *"capture the screen"*) ok "annotate: highlighted line 1 is still readable" ;;
    *) bad "annotate: highlight/pen hid the untouched line" ;;
esac
leaked=""
for word in "every snip" "pictures folder" "saved to the"; do
    case "$annotated_text" in
        *"$word"*) leaked="$leaked '$word'" ;;
    esac
done
if [ -z "$leaked" ]; then
    ok "redact: no word of the scrambled line comes back from OCR"
else
    bad "redact: OCR still reads$leaked"
fi

# The same script without the blur stroke must leak the line: then the check
# above is actually about the redaction, not about OCR failing generally.
noredact_text=$("$snip" --ocr "$noredact" 2>/dev/null | tr 'A-Z' 'a-z')
case "$noredact_text" in
    *"every snip"*) ok "redact: proof is meaningful (without blur the line is read)" ;;
    *) bad "redact: the no-redaction control does not read the line" ;;
esac

# --- 3. autosave off --------------------------------------------------------
"$snip" --config-set save/autosave false >/dev/null
before=$(shots)
src2=$tmp/source2.png
cp -- "$fixture" "$src2"
run_capture "$src2" "$tmp/clipboard2.png"
[ "$(shots)" -eq "$before" ] \
    && ok "autosave off: no new screenshot" \
    || bad "autosave off: a screenshot was written anyway"

if [ "$fail" -ne 0 ]; then
    echo "e2e failed"
    exit 1
fi
echo "all e2e checks passed"
