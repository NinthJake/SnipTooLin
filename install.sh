#!/usr/bin/env bash
# install.sh — install snip into $PREFIX (default ~/.local), no sudo.
#
#   ./install.sh              install or upgrade snip, snip-capture, the
#                             desktop entry and the icon
#   ./install.sh --force      replace files this script did not install
#   ./install.sh --uninstall  remove exactly the files it installed
#   PREFIX=/some/prefix ./install.sh
#
# Builds the app first if build/snip is missing; an existing build is left
# alone (run cmake --build build to refresh it). A second run only rewrites
# files whose content changed. The installed paths are recorded in
# $PREFIX/share/snip/manifest; that list is what --uninstall removes.

set -euo pipefail

repo=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
prefix=${PREFIX:-$HOME/.local}
manifest=$prefix/share/snip/manifest

usage() {
    sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'
}

mode=install
force=0
for arg in "$@"; do
    case $arg in
        --uninstall) mode=uninstall ;;
        --force)     force=1 ;;
        -h|--help)   usage; exit 0 ;;
        *)           echo "install.sh: unknown argument: $arg" >&2; exit 2 ;;
    esac
done

if [ "$mode" = uninstall ]; then
    if [ ! -f "$manifest" ]; then
        echo "install.sh: nothing installed by this script under $prefix"
        exit 0
    fi
    kept=0
    while read -r rel hash; do
        [ -n "$rel" ] || continue
        dst=$prefix/$rel
        if [ ! -e "$dst" ] && [ ! -L "$dst" ]; then
            continue
        fi
        # Only remove what this script wrote: a file whose content changed
        # since the install belongs to whoever changed it.
        if [ -L "$dst" ] || [ ! -f "$dst" ] \
            || [ "$(sha256sum -- "$dst" | cut -d' ' -f1)" != "$hash" ]; then
            echo "kept $dst (changed since install)" >&2
            kept=$((kept + 1))
            continue
        fi
        rm -f -- "$dst"
        echo "removed $dst"
    done < "$manifest"

    if [ "$kept" -gt 0 ]; then
        echo "kept $kept changed file(s); left $manifest in place" >&2
        echo "nothing else was touched"
        exit 0
    fi

    rm -f -- "$manifest"
    echo "removed $manifest"
    # Drop the directories only when nothing else lives in them, so a prefix
    # that held only snip disappears while ~/.local with other apps is kept.
    for dir in bin share/applications \
               share/icons/hicolor/scalable/apps share/icons/hicolor/scalable \
               share/icons/hicolor share/icons share/snip share; do
        rmdir -- "$prefix/$dir" 2>/dev/null || true
    done
    rmdir -- "$prefix" 2>/dev/null || true
    echo "uninstalled snip from $prefix"
    exit 0
fi

if [ ! -x "$repo/build/snip" ]; then
    command -v cmake >/dev/null 2>&1 || {
        echo "install.sh: cmake not found; cannot build snip" >&2
        exit 1
    }
    echo "install.sh: building snip in $repo/build"
    cmake -S "$repo" -B "$repo/build" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$repo/build" -j"$(nproc)"
fi

rel_paths=(bin/snip
           bin/snip-capture
           share/applications/snip.desktop
           share/icons/hicolor/scalable/apps/snip.svg)
src_paths=("$repo/build/snip"
           "$repo/bin/snip-capture"
           "$repo/share/applications/snip.desktop"
           "$repo/share/icons/hicolor/scalable/apps/snip.svg")
perms=(755 755 644 644)

# A destination is ours when the manifest records its current content. A file
# installed by hand (or by another project) is not, and is never replaced
# silently.
owned() {
    local rel=$1 dst=$2 hash
    [ -f "$manifest" ] || return 1
    hash=$(sha256sum -- "$dst" | cut -d' ' -f1)
    grep -Fqx -- "$rel $hash" "$manifest"
}

conflict=0
for i in "${!rel_paths[@]}"; do
    dst=$prefix/${rel_paths[$i]}
    [ -e "$dst" ] || [ -L "$dst" ] || continue
    cmp -s -- "${src_paths[$i]}" "$dst" && continue
    owned "${rel_paths[$i]}" "$dst" && continue
    [ "$force" = 1 ] && continue
    echo "install.sh: $dst exists and was not installed by this script" >&2
    conflict=1
done
if [ "$conflict" -ne 0 ]; then
    echo "install.sh: refusing to overwrite it; use --force to replace it" >&2
    exit 1
fi

new_manifest=$(mktemp)
trap 'rm -f -- "$new_manifest"' EXIT
for i in "${!rel_paths[@]}"; do
    rel=${rel_paths[$i]}
    src=${src_paths[$i]}
    dst=$prefix/$rel
    if [ ! -e "$dst" ] || ! cmp -s -- "$src" "$dst"; then
        install -Dm"${perms[$i]}" -- "$src" "$dst"
        echo "installed $dst"
    fi
    printf '%s %s\n' "$rel" "$(sha256sum -- "$src" | cut -d' ' -f1)" \
        >> "$new_manifest"
done
if [ ! -f "$manifest" ] || ! cmp -s -- "$new_manifest" "$manifest"; then
    install -Dm644 -- "$new_manifest" "$manifest"
fi

if ! printf ':%s:' "$PATH" | grep -q ":$prefix/bin:"; then
    echo "note: $prefix/bin is not in \$PATH; add it, or the Hyprland binding will not find snip-capture." >&2
fi

cat <<EOF

Installed snip, snip-capture, the desktop entry and the icon under $prefix.

Hyprland bindings for ~/.config/hypr/hyprland.lua (SUPER+P = area, SUPER+SHIFT+P = all outputs).
Full paths because Hyprland's PATH usually does not include $prefix/bin:

  hl.bind(mainMod .. " + P",         hl.dsp.exec_cmd("$prefix/bin/snip-capture area"))
  hl.bind(mainMod .. " + SHIFT + P", hl.dsp.exec_cmd("$prefix/bin/snip-capture output"))

Then reload/restart Hyprland the way you normally do, and try SUPER+P.
To undo the install: ./install.sh --uninstall
EOF
