# snip

A small Wayland screenshot editor: `snip` opens an image in a Qt Quick window,
keeps a copy on the clipboard, and renders itself offscreen for testing.

## Requirements

- C++17 compiler, CMake ≥ 3.21
- Qt 6.5 or newer: base, declarative, wayland (Arch: `qt6-base qt6-declarative qt6-wayland`)
- `wl-clipboard` (`wl-copy`, `wl-paste`)
- a running Wayland session

## Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

## Run

```sh
./build/snip image.png              # open an image file
./build/snip                        # open the image currently on the clipboard
./build/snip --captured temp.png    # what snip-capture runs
```

Esc closes the window, Ctrl+C copies the current image, Ctrl+S opens a
Save-As dialog (PNG).

A **capture** is an image started with `--captured` (`snip-capture` passes it).
Only a capture has side effects:

- the image is written back to the clipboard with `wl-copy --type image/png`,
  so the SUPER+P workflow still ends with the image ready to paste;
- it is auto-saved to `~/Pictures/Screenshots/snip-YYYYMMDD-HHMMSS.png`
  (turn that off with `[save] autosave=false` in `~/.config/snip/snip.ini`);
- its temp file under `$XDG_RUNTIME_DIR/snip/` is deleted when the window
  closes, so captures do not pile up. A path outside that folder is never
  deleted.

`snip image.png` without the flag opens an existing file and changes nothing:
no clipboard write, nothing saved to disk.

Missing files, unreadable files and an empty clipboard give a message on
stderr and a non-zero exit status.

## Headless render (test hook)

```sh
./build/snip --dump out.png image.png
```

Renders the window content offscreen (`QT_QPA_PLATFORM=offscreen`, software
renderer), writes a 1280×800 PNG of the whole window — header, tool strip and
the image fitted and centred — and exits 0. `--dump` writes no clipboard or
auto-save files.

## Install

```sh
cmake --install build --prefix "$HOME/.local"   # installs ~/.local/bin/snip
```

The QML files are compiled into the binary, so `snip` has no runtime data files.

## Layout

- `src/main.cpp` — CLI parsing, image loading, clipboard and autosave I/O.
- `src/ImageDocument.{h,cpp}` — the base image, its image provider URL, and the
  undo/redo stack (API only, no tool uses it yet).
- `qml/Main.qml` — window, shortcuts, save dialog, layout.
- `qml/Canvas.qml` — fit-to-window canvas with `imagePoint(x, y)` /
  `itemPoint(ix, iy)` mapping between item and image pixels.
- `qml/ToolBar.qml`, `qml/ToolStrip.qml` — header and left tool shell.
- `testdata/sample.png` — 256×256 four-quadrant image for the dump test.
