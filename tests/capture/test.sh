#!/usr/bin/env bash
# Tests for bin/snip-capture and install.sh, using fake grim/slurp/snip.
# Runs without a compositor. Usage: tests/capture/test.sh
set -u

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
capture=$repo/bin/snip-capture
tmp=$(mktemp -d "${TMPDIR:-/tmp}/snip-capture-test.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

fail=0
ok()    { printf 'ok   %s\n' "$1"; }
notok() { printf 'FAIL %s\n' "$1"; fail=1; }

# --- fake tools -------------------------------------------------------------
shimbin=$tmp/bin
mkdir -p "$shimbin"

cat > "$shimbin/grim" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$@" >> "$GRIM_LOG"
[ "${FAIL_GRIM:-0}" = 1 ] && exit 1
printf 'fake png\n' > "${!#}"
EOF

cat > "$shimbin/slurp" <<'EOF'
#!/usr/bin/env bash
[ "${SLURP_CANCEL:-0}" = 1 ] && exit 1
[ "${SLURP_EMPTY:-0}" = 1 ] && exit 0
printf '%s\n' "${SLURP_GEOM:-10,20 30x40}"
EOF

cat > "$shimbin/snip" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$@" >> "$SNIP_LOG"
last="${!#}"
[ "${1:-}" = "--captured" ] && [ -f "$last" ] && echo exists >> "$SNIP_EXISTS_LOG"
[ "${SNIP_FAIL:-0}" = 1 ] && exit 3
exit 0
EOF

cat > "$shimbin/hyprctl" <<'EOF'
#!/usr/bin/env bash
if [ "${1:-}" = "monitors" ] && [ "${2:-}" = "-j" ]; then
    printf '%s\n' '[{"name":"DP-1","x":647,"y":0,"width":2560,"height":1440},{"name":"DP-2","x":3207,"y":0,"width":2560,"height":1440},{"name":"HDMI-A-1","x":5767,"y":0,"width":2560,"height":1440}]'
    exit 0
fi
exit 1
EOF
chmod +x "$shimbin/grim" "$shimbin/slurp" "$shimbin/snip" "$shimbin/hyprctl"

# A PATH with grim/slurp but no snip, for the "snip missing" case.
gsbin=$tmp/gs
mkdir -p "$gsbin"
ln -s "$shimbin/grim" "$gsbin/grim"
ln -s "$shimbin/slurp" "$gsbin/slurp"

# A PATH where jq exists but fails, for "no layout origin" on output mode.
failbin=$tmp/failbin
mkdir -p "$failbin"
printf '#!/bin/sh\nexit 1\n' > "$failbin/jq"
chmod +x "$failbin/jq"

run=$tmp/run
grimlog=$tmp/grim.log
sniplog=$tmp/snip.log
existlog=$tmp/snip-exists.log

reset() {
    rm -rf -- "$run" "$grimlog" "$sniplog" "$existlog"
    mkdir -p "$run"
}

# run_capture <path> [args...]
run_capture() {
    local path=$1
    shift
    env XDG_RUNTIME_DIR="$run" PATH="$path" \
        GRIM_LOG="$grimlog" SNIP_LOG="$sniplog" SNIP_EXISTS_LOG="$existlog" \
        "${EXTRA_ENV[@]}" "$capture" "$@"
}

EXTRA_ENV=()
snip_files() { find "$run/snip" -maxdepth 1 -type f -name '*.png' 2>/dev/null | wc -l; }

# --- area capture -----------------------------------------------------------
reset
if run_capture "$shimbin:$PATH" area; then ok "area: exit 0"; else notok "area: exit 0"; fi
grep -Fxq -- "10,20 30x40" "$grimlog" 2>/dev/null \
    && ok "area: slurp geometry passed as one argument" \
    || notok "area: slurp geometry passed as one argument"
grep -Fxq -- "-s" "$grimlog" && ok "area: explicit -s" || notok "area: explicit -s"
grep -Fxq -- "-g" "$grimlog" && ok "area: grim -g used" || notok "area: grim -g used"
grep -Fxq -- "--captured" "$sniplog" && ok "area: snip gets --captured" \
    || notok "area: snip gets --captured"
grep -Fxq -- "--origin" "$sniplog" && ok "area: snip gets --origin" \
    || notok "area: snip gets --origin"
grep -Fxq -- "10,20" "$sniplog" && ok "area: origin is the region origin" \
    || notok "area: origin is the region origin"
if [ "$(tail -n 1 "$sniplog")" = "$(tail -n 1 "$grimlog")" ]; then
    ok "area: snip opens the captured file"
else
    notok "area: snip opens the captured file"
fi
grep -Fxq exists "$existlog" && ok "area: file exists when snip starts" \
    || notok "area: file exists when snip starts"

# --- slurp cancelled --------------------------------------------------------
reset
EXTRA_ENV=(SLURP_CANCEL=1)
if run_capture "$shimbin:$PATH" area; then ok "cancel: exit 0"; else notok "cancel: exit 0"; fi
[ ! -e "$grimlog" ] && ok "cancel: grim not run" || notok "cancel: grim not run"
[ ! -e "$sniplog" ] && ok "cancel: snip not run" || notok "cancel: snip not run"
[ "$(snip_files)" -eq 0 ] && ok "cancel: no temp file left" || notok "cancel: no temp file left"

# --- slurp exits 0 without geometry -----------------------------------------
reset
EXTRA_ENV=(SLURP_EMPTY=1)
if run_capture "$shimbin:$PATH" area; then ok "empty slurp: exit 0"; else notok "empty slurp: exit 0"; fi
[ ! -e "$sniplog" ] && ok "empty slurp: snip not run" || notok "empty slurp: snip not run"
[ "$(snip_files)" -eq 0 ] && ok "empty slurp: no temp file left" || notok "empty slurp: no temp file left"

# --- grim fails -------------------------------------------------------------
reset
EXTRA_ENV=(FAIL_GRIM=1)
if run_capture "$shimbin:$PATH" area; then notok "grim fail: non-zero exit"; else ok "grim fail: non-zero exit"; fi
[ ! -e "$sniplog" ] && ok "grim fail: snip not run" || notok "grim fail: snip not run"
[ "$(snip_files)" -eq 0 ] && ok "grim fail: no temp file left" || notok "grim fail: no temp file left"

# --- full output ------------------------------------------------------------
reset
EXTRA_ENV=()
if run_capture "$shimbin:$PATH" output; then ok "output: exit 0"; else notok "output: exit 0"; fi
grep -Fxq -- "-g" "$grimlog" && notok "output: no -g" || ok "output: no -g"
[ -f "$sniplog" ] && ok "output: snip runs" || notok "output: snip runs"
grep -Fxq -- "--origin" "$sniplog" && grep -Fxq -- "647,0" "$sniplog" \
    && ok "output: origin is the layout top-left" \
    || notok "output: origin is the layout top-left"

# Without a working jq the layout origin is unknown and omitted.
reset
if run_capture "$failbin:$shimbin:$PATH" output; then
    ok "output without jq: exit 0"
else
    notok "output without jq: exit 0"
fi
grep -Fxq -- "--origin" "$sniplog" \
    && notok "output without jq: no --origin" \
    || ok "output without jq: no --origin"

# --- negative-origin geometry (monitor left of / above the primary) ---------
reset
EXTRA_ENV=(SLURP_GEOM="-2560,-720 1280x720")
if run_capture "$shimbin:$PATH" area; then ok "negative origin: exit 0"; else notok "negative origin: exit 0"; fi
grep -Fxq -- "-2560,-720 1280x720" "$grimlog" 2>/dev/null \
    && ok "negative origin: geometry untouched" \
    || notok "negative origin: geometry untouched"
grep -Fxq -- "-2560,-720" "$sniplog" \
    && ok "negative origin: origin passed through" \
    || notok "negative origin: origin passed through"

# --- stale temp sweep -------------------------------------------------------
reset
mkdir -p "$run/snip"
old=$run/snip/snip-capture-OLD.png
fresh=$run/snip/snip-capture-FRESH.png
printf x > "$old" && touch -d '2 days ago' -- "$old"
printf x > "$fresh" && touch -d '1 hour ago' -- "$fresh"
EXTRA_ENV=(SLURP_CANCEL=1)
run_capture "$shimbin:$PATH" area
[ ! -e "$old" ] && ok "sweep: file older than a day removed" || notok "sweep: file older than a day removed"
[ -e "$fresh" ] && ok "sweep: fresh file kept" || notok "sweep: fresh file kept"

# --- snip missing -----------------------------------------------------------
reset
err=$tmp/err
if env XDG_RUNTIME_DIR="$run" PATH="$gsbin:/usr/bin:/bin" \
    GRIM_LOG="$grimlog" SNIP_LOG="$sniplog" SNIP_EXISTS_LOG="$existlog" \
    "$capture" area 2> "$err"; then
    notok "no snip: non-zero exit"
else
    ok "no snip: non-zero exit"
fi
grep -q "not found" "$err" && ok "no snip: clear message" || notok "no snip: clear message"
[ "$(snip_files)" -eq 0 ] && ok "no snip: temp file cleaned" || notok "no snip: temp file cleaned"

# --- bad usage --------------------------------------------------------------
reset
if run_capture "$shimbin:$PATH" nonsense 2>/dev/null; then notok "usage: non-zero exit"; else ok "usage: non-zero exit"; fi
if run_capture "$shimbin:$PATH" 2>/dev/null; then notok "usage (no arg): non-zero exit"; else ok "usage (no arg): non-zero exit"; fi

# --- install.sh: idempotent -------------------------------------------------
inst=$tmp/instrepo
mkdir -p "$inst/build" "$inst/bin" "$inst/share/applications" \
         "$inst/share/icons/hicolor/scalable/apps"
cp "$repo/install.sh" "$inst/install.sh"
cp "$capture" "$inst/bin/snip-capture"
cp "$repo/share/applications/snip.desktop" "$inst/share/applications/"
cp "$repo/share/icons/hicolor/scalable/apps/snip.svg" \
   "$inst/share/icons/hicolor/scalable/apps/"
printf '#!/bin/sh\necho fake snip\n' > "$inst/build/snip"
chmod +x "$inst/install.sh" "$inst/build/snip"
chmod 644 "$inst/bin/snip-capture"

snapshot() {
    ( cd "$tmp/prefix" 2>/dev/null && find bin share -type f -print 2>/dev/null \
        | sort | while read -r f; do
            printf '%s %s %s\n' "$f" \
                "$(stat -c '%i:%s:%a' -- "$f")" \
                "$(sha256sum -- "$f" | cut -d' ' -f1)"
        done )
}
prefix=$tmp/prefix
out1=$tmp/install1.log out2=$tmp/install2.log
if PREFIX=$prefix HOME=$tmp/home "$inst/install.sh" > "$out1" 2>&1; then
    ok "install: first run exits 0"
else
    notok "install: first run exits 0"
    sed 's/^/     | /' "$out1"
fi
[ -x "$prefix/bin/snip" ] && [ -x "$prefix/bin/snip-capture" ] \
    && ok "install: both files installed executable" \
    || notok "install: both files installed executable"
[ -f "$prefix/share/applications/snip.desktop" ] \
    && ok "install: desktop entry installed" \
    || notok "install: desktop entry installed"
[ -f "$prefix/share/icons/hicolor/scalable/apps/snip.svg" ] \
    && ok "install: icon installed" \
    || notok "install: icon installed"
if command -v desktop-file-validate >/dev/null 2>&1; then
    if desktop-file-validate "$prefix/share/applications/snip.desktop" \
        > "$tmp/desktop.log" 2>&1; then
        ok "install: desktop entry validates"
    else
        notok "install: desktop entry validates"
        sed 's/^/     | /' "$tmp/desktop.log"
    fi
fi
grep -q 'snip-capture area' "$out1" && grep -q 'snip-capture output' "$out1" \
    && ok "install: prints both bindings" \
    || notok "install: prints both bindings"
grep -Fq "$prefix/bin/snip-capture area" "$out1" \
    && ok "install: binding uses the absolute installed path" \
    || notok "install: binding uses the absolute installed path"
before=$(snapshot)
if PREFIX=$prefix HOME=$tmp/home "$inst/install.sh" > "$out2" 2>&1; then
    ok "install: second run exits 0"
else
    notok "install: second run exits 0"
fi
after=$(snapshot)
[ "$before" = "$after" ] && ok "install: second run changes nothing" \
    || { notok "install: second run changes nothing"; printf '%s\n' "before: $before" "after:  $after"; }
grep -qi 'error' "$out1" "$out2" && notok "install: no errors in output" || ok "install: no errors in output"

# --- install.sh: refuses a foreign binary ------------------------------------
foreign=$tmp/foreign
mkdir -p "$foreign/bin"
printf '#!/bin/sh\necho another snip\n' > "$foreign/bin/snip"
chmod +x "$foreign/bin/snip"
foreign_before=$(sha256sum -- "$foreign/bin/snip")
if PREFIX=$foreign HOME=$tmp/home "$inst/install.sh" > "$tmp/foreign.log" 2>&1; then
    notok "foreign binary: install refuses"
else
    ok "foreign binary: install refuses"
fi
grep -q "was not installed by this script" "$tmp/foreign.log" \
    && ok "foreign binary: clear message" \
    || notok "foreign binary: clear message"
[ "$(sha256sum -- "$foreign/bin/snip")" = "$foreign_before" ] \
    && ok "foreign binary: left untouched" \
    || notok "foreign binary: was overwritten"
[ ! -e "$foreign/share/applications/snip.desktop" ] \
    && ok "foreign binary: nothing else installed" \
    || notok "foreign binary: partial install happened"
if PREFIX=$foreign HOME=$tmp/home "$inst/install.sh" --force \
    > "$tmp/force.log" 2>&1 \
    && cmp -s "$inst/build/snip" "$foreign/bin/snip"; then
    ok "foreign binary: --force replaces it"
else
    notok "foreign binary: --force replaces it"
fi

# --- install.sh: --uninstall removes exactly its files ----------------------
mkdir -p "$prefix/bin" "$prefix/share/applications"
printf 'keep me\n' > "$prefix/bin/other-tool"
printf '[Desktop Entry]\nName=Other\n' > "$prefix/share/applications/other.desktop"
if PREFIX=$prefix HOME=$tmp/home "$inst/install.sh" --uninstall \
    > "$tmp/uninstall.log" 2>&1; then
    ok "uninstall: exits 0"
else
    notok "uninstall: exits 0"
    sed 's/^/     | /' "$tmp/uninstall.log"
fi
for f in bin/snip bin/snip-capture share/applications/snip.desktop \
         share/icons/hicolor/scalable/apps/snip.svg share/snip/manifest; do
    [ ! -e "$prefix/$f" ] && ok "uninstall: removed $f" \
                          || notok "uninstall: left $f behind"
done
grep -q "removed $prefix/bin/snip" "$tmp/uninstall.log" \
    && ok "uninstall: prints what it removed" \
    || notok "uninstall: prints what it removed"
[ -f "$prefix/bin/other-tool" ] && [ -f "$prefix/share/applications/other.desktop" ] \
    && ok "uninstall: unrelated files kept" \
    || notok "uninstall: unrelated files removed"
if PREFIX=$prefix HOME=$tmp/home "$inst/install.sh" --uninstall \
    > "$tmp/uninstall2.log" 2>&1; then
    ok "uninstall: second run is a no-op"
else
    notok "uninstall: second run is a no-op"
fi

# A file replaced after the install is kept by --uninstall: it no longer
# belongs to the script even though its path is in the manifest.
changed=$tmp/changed-prefix
if PREFIX=$changed HOME=$tmp/home "$inst/install.sh" > /dev/null 2>&1; then
    printf '#!/bin/sh\necho foreign-keep\n' > "$changed/bin/snip"
    PREFIX=$changed HOME=$tmp/home "$inst/install.sh" --uninstall \
        > "$tmp/uninstall-changed.log" 2>&1
    grep -q foreign-keep "$changed/bin/snip" 2>/dev/null \
        && ok "uninstall: changed file kept" \
        || notok "uninstall: changed file deleted"
    grep -q "kept $changed/bin/snip" "$tmp/uninstall-changed.log" \
        && ok "uninstall: says it kept the changed file" \
        || notok "uninstall: no message about the changed file"
    [ -f "$changed/share/snip/manifest" ] \
        && ok "uninstall: manifest kept for a later attempt" \
        || notok "uninstall: manifest removed despite kept file"
    [ ! -e "$changed/bin/snip-capture" ] \
        && ok "uninstall: unchanged files still removed" \
        || notok "uninstall: unchanged file left behind"
else
    notok "uninstall: changed file kept (install failed)"
fi

# A prefix that held only snip is removed entirely (rmdir is non-destructive,
# so ~/.local with other programs survives).
solo=$tmp/solo-prefix
if PREFIX=$solo HOME=$tmp/home "$inst/install.sh" > /dev/null 2>&1 \
    && [ -d "$solo" ]; then
    PREFIX=$solo HOME=$tmp/home "$inst/install.sh" --uninstall > /dev/null 2>&1
    [ ! -e "$solo" ] && ok "uninstall: empty prefix removed" \
                      || notok "uninstall: empty prefix left behind"
else
    notok "uninstall: empty prefix removed (install failed)"
fi

# --- install.sh: default prefix is ~/.local ---------------------------------
home2=$tmp/home2
if HOME=$home2 "$inst/install.sh" > /dev/null 2>&1 \
    && [ -x "$home2/.local/bin/snip" ] && [ -x "$home2/.local/bin/snip-capture" ]; then
    ok "install: default prefix ~/.local/bin"
else
    notok "install: default prefix ~/.local/bin"
fi

if [ "$fail" -ne 0 ]; then
    echo "FAILED"
    exit 1
fi
echo "all capture tests passed"
