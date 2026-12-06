#!/usr/bin/env bash
# Tests for Settings, --config-get/--config-set and the settings dialog dump.
# Needs ./build/snip; the label check also needs tesseract + ImageMagick.
set -u

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
snip=${1:-$repo/build/snip}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/snip-settings-test.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

fail=0
ok()    { printf 'ok   %s\n' "$1"; }
notok() { printf 'FAIL %s\n' "$1"; fail=1; }

check_eq() {
    local desc=$1 expected=$2 actual=$3
    if [ "$actual" = "$expected" ]; then
        ok "$desc"
    else
        notok "$desc (expected '$expected', got '$actual')"
        fail=1
    fi
}

home=$tmp/home
mkdir -p "$home"
ini=$home/.config/snip/snip.ini
run() { env -u XDG_CONFIG_HOME HOME="$home" "$snip" "$@"; }

if [ ! -x "$snip" ]; then
    echo "build snip first: cmake --build build" >&2
    exit 1
fi

# --- defaults on a fresh HOME ----------------------------------------------
check_eq "fresh: autosave default"  true  "$(run --config-get save/autosave)"
check_eq "fresh: save directory"     "$home/Pictures/Screenshots" \
                                     "$(run --config-get save/directory)"
check_eq "fresh: pen colour"         "#ff453a" "$(run --config-get pen/color)"
check_eq "fresh: pen width"          4      "$(run --config-get pen/width)"
check_eq "fresh: highlight colour"   "#ffd60a" "$(run --config-get highlight/color)"
check_eq "fresh: highlight width"    18     "$(run --config-get highlight/width)"
check_eq "fresh: highlight opacity"  0.75   "$(run --config-get highlight/opacity)"
check_eq "fresh: blur mode"          scramble "$(run --config-get blur/mode)"
check_eq "fresh: blur strength"      12     "$(run --config-get blur/strength)"
check_eq "fresh: history budget"     536870912 "$(run --config-get history/maxBytes)"
[ ! -e "$ini" ] && ok "fresh: no config file written" \
    || notok "fresh: no config file written"

# --- writing and reading back ----------------------------------------------
run --config-set save/autosave false >/dev/null 2>&1
check_eq "set: autosave false" false "$(run --config-get save/autosave)"
[ -f "$ini" ] && ok "set: ini file created" || notok "set: ini file created"
run --config-set save/autosave true >/dev/null 2>&1
check_eq "set: autosave back to true" true "$(run --config-get save/autosave)"
run --config-set save/directory "$tmp/shots" >/dev/null 2>&1
check_eq "set: save directory" "$tmp/shots" "$(run --config-get save/directory)"
run --config-set pen/width 9 >/dev/null 2>&1
check_eq "set: pen width" 9 "$(run --config-get pen/width)"
run --config-set highlight/width 32 >/dev/null 2>&1
check_eq "set: highlight width" 32 "$(run --config-get highlight/width)"
run --config-set highlight/opacity 0.9 >/dev/null 2>&1
check_eq "set: highlight opacity" 0.9 "$(run --config-get highlight/opacity)"
run --config-set pen/color "#AABBCC" >/dev/null 2>&1
check_eq "set: pen colour normalised" "#aabbcc" "$(run --config-get pen/color)"
run --config-set blur/mode scramble >/dev/null 2>&1
check_eq "set: blur mode" scramble "$(run --config-get blur/mode)"
run --config-set blur/strength 24 >/dev/null 2>&1
check_eq "set: blur strength" 24 "$(run --config-get blur/strength)"
run --config-set history/maxBytes 268435456 >/dev/null 2>&1
check_eq "set: history budget" 268435456 "$(run --config-get history/maxBytes)"

# --- invalid keys and values ----------------------------------------------
expect_rc() {
    local desc=$1 want=$2
    shift 2
    "$@" >/dev/null 2>&1
    local rc=$?
    if [ "$rc" -eq "$want" ]; then
        ok "$desc (exit $want)"
    else
        notok "$desc (expected exit $want, got $rc)"
        fail=1
    fi
}
expect_rc "invalid: unknown key on get"   2 run --config-get nope/key
expect_rc "invalid: unknown key on set"   2 run --config-set nope/key 1
expect_rc "invalid: bool value"           2 run --config-set save/autosave maybe
expect_rc "invalid: width text"           2 run --config-set pen/width abc
expect_rc "invalid: width zero"           2 run --config-set pen/width 0
expect_rc "invalid: width too large"      2 run --config-set pen/width 999
expect_rc "invalid: colour"               2 run --config-set pen/color notacolour
expect_rc "invalid: blur mode"            2 run --config-set blur/mode pixelate
expect_rc "invalid: blur strength"        2 run --config-set blur/strength 0
expect_rc "invalid: history budget text"  2 run --config-set history/maxBytes abc
expect_rc "invalid: highlight opacity low" 2 run --config-set highlight/opacity 0.1
expect_rc "invalid: highlight opacity high" 2 run --config-set highlight/opacity 0.95
expect_rc "invalid: highlight opacity text" 2 run --config-set highlight/opacity abc
expect_rc "invalid: history below floor"  2 run --config-set history/maxBytes 1048576
expect_rc "invalid: config-get with file" 1 run --config-get save/autosave testdata/sample.png

# Bad values must not have changed anything.
check_eq "invalid values leave pen width" 9 "$(run --config-get pen/width)"

# --- autosave toggle and save folder (offscreen, killed after startup) -----
if command -v timeout >/dev/null 2>&1; then
    shots=$tmp/shots
    run --config-set save/directory "$shots" >/dev/null 2>&1
    run --config-set save/autosave true >/dev/null 2>&1
    mkdir -p "$tmp/run"
    env -u XDG_CONFIG_HOME HOME="$home" XDG_RUNTIME_DIR="$tmp/run" \
        QT_QPA_PLATFORM=offscreen timeout 5 "$snip" --captured \
        "$repo/testdata/sample.png" >/dev/null 2>&1
    saved=$(find "$shots" -maxdepth 1 -name 'snip-*.png' 2>/dev/null | head -1)
    [ -n "$saved" ] && ok "autosave on: one file written" \
        || notok "autosave on: one file written"
    case "$saved" in
        */snip-[0-9]*-[0-9]*.png) ok "autosave: name pattern" ;;
        *) notok "autosave: name pattern ($saved)" ;;
    esac
    count_before=$(find "$shots" -maxdepth 1 -type f | wc -l)
    run --config-set save/autosave false >/dev/null 2>&1
    env -u XDG_CONFIG_HOME HOME="$home" XDG_RUNTIME_DIR="$tmp/run" \
        QT_QPA_PLATFORM=offscreen timeout 5 "$snip" --captured \
        "$repo/testdata/sample.png" >/dev/null 2>&1
    count_after=$(find "$shots" -maxdepth 1 -type f | wc -l)
    [ "$count_before" -eq "$count_after" ] && ok "autosave off: nothing written" \
        || notok "autosave off: nothing written ($count_before -> $count_after)"
    run --config-set save/autosave true >/dev/null 2>&1
else
    echo "skip autosave run (timeout not found)"
fi

# --- corrupt ini: defaults, warning, file untouched ------------------------
printf '\x00\x01 this is not an INI file\nno equals sign here\n' > "$ini"
before=$(sha256sum "$ini" | cut -d' ' -f1)
value=$(env -u XDG_CONFIG_HOME HOME="$home" "$snip" --config-get save/autosave \
        2> "$tmp/corrupt.err")
rc=$?
check_eq "corrupt: falls back to default" true "$value"
[ "$rc" -eq 0 ] && ok "corrupt: exits 0" || notok "corrupt: exits 0 (got $rc)"
grep -qi "not a readable INI" "$tmp/corrupt.err" \
    && ok "corrupt: warns on stderr" || notok "corrupt: warns on stderr"
after=$(sha256sum "$ini" | cut -d' ' -f1)
[ "$before" = "$after" ] && ok "corrupt: file left untouched" \
    || notok "corrupt: file left untouched"
expect_rc "corrupt: still serves defaults" 0 run --config-get pen/width

# --- dialog dump (and OCR of its labels) -----------------------------------
rm -f "$ini"
dump=$tmp/dialog.png
env -u XDG_CONFIG_HOME HOME="$home" "$snip" --dump "$dump" --settings \
    "$repo/testdata/sample.png" >/dev/null 2> "$tmp/dump.err"
rc=$?
[ "$rc" -eq 0 ] && ok "dump --settings: exits 0" \
    || notok "dump --settings: exits 0 (got $rc)"
[ -s "$dump" ] && ok "dump --settings: writes a PNG" \
    || notok "dump --settings: writes a PNG"

ocr=""
if run --ocr "$dump" > "$tmp/dialog.ocr" 2>/dev/null && [ -s "$tmp/dialog.ocr" ]; then
    ocr=$(cat "$tmp/dialog.ocr")
    echo "dialog OCR via snip --ocr"
elif command -v tesseract >/dev/null 2>&1; then
    crop=$tmp/dialog-crop.png
    if command -v magick >/dev/null 2>&1; then
        magick "$dump" -crop 720x520+280+140 +repage "$crop" 2>/dev/null
    elif command -v convert >/dev/null 2>&1; then
        convert "$dump" -crop 720x520+280+140 +repage "$crop" 2>/dev/null
    else
        crop=$dump
    fi
    ocr=$(tesseract "$crop" stdout 2>/dev/null)
fi
if [ -n "$ocr" ]; then
    for label in Settings Autosave "Save folder" "Pen colour" "Pen width" \
                 "Highlight colour" "Blur mode" "Blur strength"; do
        printf '%s' "$ocr" | grep -qi "$label" \
            && ok "dialog labels: $label" || notok "dialog labels: $label"
    done
else
    echo "skip dialog OCR (no --ocr and no tesseract)"
fi

if [ "$fail" -ne 0 ]; then
    echo "FAILED"
    exit 1
fi
echo "all settings tests passed"
