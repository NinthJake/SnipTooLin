#!/usr/bin/env bash
# install.sh — install snip and snip-capture into ~/.local/bin (no sudo).
#
#   ./install.sh              install into $HOME/.local/bin
#   PREFIX=/some/prefix ./install.sh
#
# Builds the app first if build/snip is missing; an existing build is left
# alone (run cmake --build build to refresh it). Running it twice is safe and
# rewrites nothing that did not change.

set -euo pipefail

repo=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
prefix=${PREFIX:-$HOME/.local}
bindir=$prefix/bin

# Copy only when the content differs, so a second run touches nothing.
install_file() {
    local src=$1 dst=$2
    if [ -e "$dst" ] && cmp -s -- "$src" "$dst"; then
        chmod 755 -- "$dst"     # keep an executable bit someone stripped
        return 0
    fi
    install -Dm755 -- "$src" "$dst"
}

if [ ! -x "$repo/build/snip" ]; then
    command -v cmake >/dev/null 2>&1 || {
        echo "install.sh: cmake not found; cannot build snip" >&2
        exit 1
    }
    echo "install.sh: building snip in $repo/build"
    cmake -S "$repo" -B "$repo/build" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$repo/build" -j"$(nproc)"
fi

install_file "$repo/build/snip" "$bindir/snip"
install_file "$repo/bin/snip-capture" "$bindir/snip-capture"

echo "installed $bindir/snip and $bindir/snip-capture"

if ! printf ':%s:' "$PATH" | grep -q ":$bindir:"; then
    echo "note: $bindir is not in \$PATH; add it, or the Hyprland binding will not find snip-capture." >&2
fi

cat <<EOF

Hyprland bindings for ~/.config/hypr/hyprland.lua (SUPER+P = area, SUPER+SHIFT+P = all outputs).
Full paths because Hyprland's PATH usually does not include $bindir:

  hl.bind(mainMod .. " + P",         hl.dsp.exec_cmd("$bindir/snip-capture area"))
  hl.bind(mainMod .. " + SHIFT + P", hl.dsp.exec_cmd("$bindir/snip-capture output"))

Then reload/restart Hyprland the way you normally do, and try SUPER+P.
EOF
