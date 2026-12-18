<img width="1571" height="671" alt="image" src="https://github.com/user-attachments/assets/74837564-8cd1-41e7-891f-4778488ab571" />


# snip

A small Wayland screenshot editor. `snip` opens an image in a Qt Quick window,
keeps it on the clipboard, and lets you annotate it: pen, highlighter, shapes,
blur/scramble redaction and text extraction with tesseract. The editor renders
itself offscreen, so every tool can be checked headlessly.

## Requirements

- C++17 compiler, CMake ≥ 3.21
- Qt 6.5 or newer: base, declarative, wayland (Arch: `qt6-base qt6-declarative qt6-wayland`)
- `grim` and `slurp` for captures, `wl-clipboard` (`wl-copy`, `wl-paste`)
- a running Wayland session
- for OCR: `tesseract` and `tesseract-data-eng`

## Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

## Install

```sh
./install.sh                    # into ~/.local, builds first if needed
PREFIX=/usr/local ./install.sh  # somewhere else
./install.sh --uninstall        # removes exactly what it installed
```

`install.sh` installs four files and records them in
`$PREFIX/share/snip/manifest`:

- `$PREFIX/bin/snip`
- `$PREFIX/bin/snip-capture`
- `$PREFIX/share/applications/snip.desktop`
- `$PREFIX/share/icons/hicolor/scalable/apps/snip.svg`

It is idempotent — a second run rewrites only files whose content changed —
and it refuses to replace a file it did not install. `--force` replaces such
files anyway. `--uninstall` checks each recorded hash first: files that still
match are removed and printed, while a file whose content changed since the
install is kept with a message and the manifest stays for a later attempt.
Everything else is left alone. The desktop entry and icon make **Snip** appear
in application menus; the QML is compiled into the binary, so there are no
runtime data files.

At the end it prints the two Hyprland bindings. Add them to
`~/.config/hypr/hyprland.lua` and reload Hyprland:

```lua
hl.bind(mainMod .. " + P",         hl.dsp.exec_cmd("$HOME/.local/bin/snip-capture area"))
hl.bind(mainMod .. " + SHIFT + P", hl.dsp.exec_cmd("$HOME/.local/bin/snip-capture output"))
```

`SUPER+P` is the area selection, `SUPER+SHIFT+P` all outputs. Change the key
combination by editing the `mainMod .. " + P"` / `" + SHIFT + P"` part; the full
path to `snip-capture` matters because Hyprland's `exec` environment usually
does not have `~/.local/bin` in `PATH`.

## Using it

The commands below use the installed `snip`; from a checkout use
`./build/snip` (and `./bin/snip-capture`) instead.

```sh
snip image.png              # open a file
snip                        # open the image currently on the clipboard
snip --captured temp.png    # what snip-capture runs
```

Esc closes the settings dialog, cancels a stroke or shape in progress, closes
the text panel, and only then closes the window.

| Key | Action |
|-----|--------|
| P / H / S / B / T | pen, highlighter, shape, blur, text tool |
| Esc | close the settings dialog, cancel a stroke or shape, close the OCR panel, then the window (first that applies) |
| Ctrl+Z | undo (one step per stroke, shape or redaction) |
| Ctrl+Shift+Z, Ctrl+Y | redo (multi-step; any new action clears it) |
| Ctrl+C | copy the current image; with focus in the OCR panel, the selected text |
| Ctrl+S | save as PNG |
| Ctrl+Q | quit |

Tool letters and the editing shortcuts are ignored while the settings dialog
is open, and while the OCR panel's selectable text has focus: there Ctrl+C
copies the selection and the document keys stay quiet.

A **capture** is an image started with `--captured` (`snip-capture` passes it).
Only a capture has side effects: it is written back to the clipboard with
`wl-copy --type image/png`; it is auto-saved to the save folder (default
`~/Pictures/Screenshots`, name `snip-YYYYMMDD-HHMMSS.png`); and its temp file
under `$XDG_RUNTIME_DIR/snip/` is deleted when the window closes. A file outside
that folder is never deleted. Opening `snip image.png` without the flag writes
nothing.

### Tools

The left strip holds the pen, highlighter, shape, blur and text tools. Colours
and widths are in image pixels, so a stroke looks the same however the window
is scaled. A finished stroke or shape is one undo step; the undo history is bounded by
memory (`history/maxBytes`, default 512 MiB) and drops the oldest steps first.

- **Pen** — freehand, opaque, round caps. Eight preset colours plus a custom
  colour dialog; width 1–64 px.
- **Highlighter** — same geometry, flat caps, multiplied at the strength from
  the settings store (`highlight/opacity`, default 75 %), so it reads as a
  marker while text underneath stays readable. Each stroke keeps the strength
  it was drawn with; changing the setting affects the next stroke.
- **Shape** — rectangle, ellipse, arrow or line. Outline or filled, separate
  outline and fill colours (six presets plus a custom dialog each), outline
  width 1–16 px; a filled shape can have no outline (width 0). Drag from corner
  to corner; **Shift** keeps rectangles/ellipses square and snaps lines and
  arrows to 45°; **Alt** grows the shape from the press point as its centre.
- **Blur / Scramble** — redaction brush, 8–200 px, mode and strength from the
  settings store. Scramble pixelates in blocks (the strong option); blur smears
  with a kernel that widens with the brush. Committing a stroke bakes the
  current image below it first, so ink or a highlight above the secret cannot
  preserve it.
- **Text (T)** — drag a rectangle over the image. The crop is recognised on a
  worker thread, so the window keeps drawing, and the text appears in the panel
  on the right: click a line to copy it, **Copy all** copies everything,
  **Boxes** outlines each word (hidden by default), the footer counts words and
  lines, **Close** (or Esc) closes the panel. The selection rectangle is not an
  annotation: it never reaches the saved image, the dump or the undo stack.
  If tesseract is missing the panel shows the install hint and the rest of the
  editor keeps working.

The gear button in the header opens the settings dialog. Undo/Redo are in the
header as well.

## Window behaviour

The editor sizes itself to the image and to the output it opens on. The image
is fitted into the output's usable area minus the editor chrome and a margin,
and is never enlarged past 1:1: a 100×100 capture opens in the 640×420 minimum
window, while a 7680×1440 full-desktop capture is fitted to one 2560×1440
output (a 2560×582 window here) instead of spanning three. The window never
exceeds the output's usable area and keeps the image aspect ratio.

`snip-capture` passes the capture's layout origin (`--origin X,Y`). The editor
picks the output whose physical layout rectangle contains that point and opens
there. Wayland clients cannot position themselves, so on Hyprland the editor
asks the compositor through `hyprctl` to float, resize, move and centre its own
window after it maps; other compositors keep their own placement. Opening a
file directly, without a capture origin, leaves placement to the compositor.
The title reads `snip — <file> (<w>x<h>)`, or `clipboard` when the image came
from the clipboard.

`QT_SCALE_FACTOR` 1.5 and 2: pointer positions are mapped to image pixels in
logical coordinates, so strokes, shape edges and OCR regions land on the same
image pixels at any scale factor. `--dump` always renders at 1×, so its
1280×800 output is stable.

## Settings

Stored in `~/.config/snip/snip.ini` (QSettings INI). Changes from the dialog
apply to the next capture without a restart.

| key | default | meaning |
|-----|---------|---------|
| `save/autosave` | `true` | copy every capture into the save folder |
| `save/directory` | `~/Pictures/Screenshots` | where captures are auto-saved |
| `pen/color` | `#ff453a` | pen colour |
| `pen/width` | `4` | pen width, 1–64 |
| `highlight/color` | `#ffd60a` | highlighter colour |
| `highlight/width` | `18` | highlighter width, 1–64 |
| `highlight/opacity` | `0.75` | highlighter multiply strength, 0.2–0.9 |
| `blur/mode` | `scramble` | `blur` or `scramble` |
| `blur/strength` | `12` | blur radius or scramble block size, 1–64 |
| `history/maxBytes` | `536870912` | undo history budget in bytes, floor 64 MiB; oldest steps go first |

No file is written until a setting changes; missing keys use the defaults. A
file that is not valid INI gets a warning, the defaults are used and the file
is left untouched.

From the command line:

```sh
snip --config-get save/autosave          # true
snip --config-set save/autosave false
snip --config-set save/directory ~/Pictures/Snips
snip --config-set pen/width 9
snip --config-set blur/mode scramble
snip --config-set history/maxBytes 268435456
```

`--config-get` prints the canonical value (`true`/`false`, decimal for
numbers). Unknown keys and invalid values exit 2 and change nothing.

## Scripted operations

`--script FILE` applies annotations before the window is shown, for tests and
repeatable edits:

```sh
snip --script testdata/ops/pen-red.json --dump out.png testdata/sample.png
```

The file is a JSON array of operations:

```json
[
  {"tool": "pen", "color": "#ff0000", "width": 8,
   "points": [[20, 20], [50, 50], [200, 200]]},
  {"tool": "highlight", "width": 18, "points": [[20, 50], [460, 50]]},
  {"tool": "shape", "kind": "rect", "x0": 20, "y0": 20, "x1": 120, "y1": 80,
   "stroke": "#0000ff", "strokeWidth": 3, "fill": null},
  {"tool": "blur", "mode": "scramble", "radius": 24, "strength": 12,
   "points": [[20, 67], [680, 67]]},
  {"tool": "undo"}
]
```

Tools are `pen`, `highlight`, `shape`, `blur`, `undo` and `redo`. Coordinates
are image pixels. `blur` takes `mode`, `radius` (brush radius; the brush is
twice as wide) and `strength`; omitted colour/width/mode/strength use the
settings store. `testdata/README.md` documents every field; the shipped ops
are under `testdata/ops/`.

## Headless hooks

Everything below works without a display; `--dump`, `--ocr` and `--settings`
select the offscreen platform themselves.

```sh
snip --dump out.png image.png                     # 1280x800 window render
snip --dump out.png --settings image.png          # with the settings dialog open
snip --dump out.png --zoom 4 --center 100,80 image.png   # zoomed view (1 = 100%)
snip --ocr image.png                              # text on stdout
snip --ocr image.png --ocr-region 10,20,400,120   # text of a crop
snip --ocr image.png --ocr-boxes                  # x y w h conf text
snip --captured --ocr-panel 60,30,640,100 --dump panel.png image.png
```

`--dump` writes no clipboard or auto-save files. The render fits the image and
never enlarges it past 1:1, and always uses scale factor 1, so `QT_SCALE_FACTOR`
does not change the dump size. `--ocr-boxes` uses
source-image coordinates; OCR exits 3 when tesseract is missing, 4 for an
unreadable image and 2 for bad arguments. `--ocr-panel` opens the window with
the text panel already filled for that rectangle (the same region as
`--ocr --ocr-region`) and `--dump` waits for the result before grabbing.

## Tests

```sh
tests/run-all.sh                 # every suite, builds snip if needed
tests/run-all.sh /tmp/snip-build
```

`run-all.sh` runs the capture/install checks, OCR checks, settings checks, the
tool checks (`testdata/check-t4.sh` … `check-t6.sh`, `check-t9.sh`), the window
checks, the end-to-end suite and the in-process UI test. It needs ImageMagick,
tesseract, jq, and either GNU time (`/usr/bin/time -v`) or python3 for the RSS
probe in `check-t9.sh`; `desktop-file-validate` is used when present. On this
machine it takes under a minute.

Individual suites and hooks:

```sh
tests/capture/test.sh            # snip-capture and install.sh with fakes
tests/ocr/test.sh [snip]         # fixtures, OCR CLI, panel round trip, timings
tests/settings/test.sh [snip]    # config keys and the settings dialog
tests/window/test.sh [snip]      # dump size, scale invariance, aspect
tests/e2e/test.sh [snip]         # capture hook -> tools -> OCR -> clipboard -> autosave
tests/ui/test.sh [build-dir]     # QTest input straight into the window
testdata/check-t4.sh [snip]      # pen/highlighter pixels
testdata/check-t5.sh [snip]      # shapes
testdata/check-t6.sh [snip]      # redaction and the bake rule
testdata/check-t9.sh [snip]      # undo budget, multi-step redo
```

The e2e suite stubs `wl-copy` (it saves the PNG stream to a file) and uses
`SNIP_CAPTURE_SOURCE=file:<path>` instead of grim, so it does not touch the
real clipboard or need a compositor. It applies pen, highlight, shape and
scramble, checks with OCR that the scrambled line is gone while the highlighted
line survives, and runs the same script without the redaction to prove that
assertion is meaningful. It also compares the clipboard pixels with the source
and checks autosave on and off under an isolated `HOME`.

`tests/ui/test.sh` uses `QTest::mouse*` on the window directly (no ydotool):
it clicks the text and shape tools, drags regions, and checks the panel text,
shape preview and Esc handling.

## Capture details

`snip-capture area` runs `slurp`, then `grim -g`, then `snip --captured <png>`;
`snip-capture output` captures every output. Both pass the capture's layout
origin as `--origin X,Y`, so the editor opens on the output that was captured
rather than wherever focus happens to be. Cancelling the selection exits
quietly. The script never calls `wl-copy`; snip owns the clipboard write.

`slurp` prints layout coordinates (`<x>,<y> <w>x<h>`), the same system `grim -g`
takes, so negative origins (a monitor left of or above the primary) work. The
script passes `grim -s 1`, which keeps the PNG the size of the selected region
in layout coordinates; without it grim uses the largest output scale, which
would enlarge 1x areas on a mixed-DPI layout. On a scale-2 output that means
the capture is downsampled to logical pixels; pass the output's scale as `-s`
instead if you would rather keep physical pixels.

For tests, `SNIP_CAPTURE_SOURCE=file:/path/to/image.png` makes `snip-capture`
skip slurp/grim and use that file, then hand it to `snip --captured` exactly as
a real capture would.

## Layout

- `src/main.cpp` — CLI parsing, image loading, clipboard and autosave I/O.
- `src/ImageDocument.{h,cpp}` — base image, image provider URL, undo/redo and
  the redaction bake.
- `src/Annotation.h`, `src/AnnotationModel.{h,cpp}` — annotation stack
  (strokes and shapes), compositor and blur/scramble effect.
- `src/OcrEngine.{h,cpp}` — tesseract via QProcess: text, word boxes,
  preprocessing and the sparse retry.
- `src/OcrController.{h,cpp}` — runs OCR off the GUI thread for the panel.
- `src/Settings.{h,cpp}` — settings store behind the dialog and `--config-*`.
- `qml/Main.qml` — window, shortcuts, dialogs, layout.
- `qml/Canvas.qml` — fit-to-window canvas, pointer-to-image mapping, strokes,
  shape preview, OCR drag and word boxes.
- `qml/ToolBar.qml`, `qml/ToolStrip.qml`, `qml/ToolOptions.qml` — header, tool
  strip and context options.
- `qml/OcrPanel.qml`, `qml/SettingsDialog.qml` — text panel and settings.
- `src/AnnotationModel.cpp`, `src/ImageDocument.cpp` — also used by the
  in-process UI test.
- `bin/snip-capture` — grim/slurp wrapper.
- `share/` — desktop entry and icon.
- `testdata/` — fixtures, scripted ops and the headless tool checks.
- `tests/` — the suites above and `run-all.sh`.

## Licence

MIT — see `LICENSE`.

## Zoom and pan

The plain mouse wheel zooms around the cursor (touchpad scrolling zooms
smoothly), from the fit size up to 32×; above 100% pixels stay sharp. Pan by
dragging with the middle button, at any zoom (also at fit): the image can be
dragged past its edges into empty canvas, as long as 64 px of it (or all of it,
if smaller) stay in view. Zooming keeps the point under the cursor fixed; only
reaching the fit size by wheel, or Ctrl+0, re-centres. Ctrl+0 or a double
middle click returns to fit, as does a double left click when no tool is
selected. Tools, the OCR region and the saved/copied image all work in image
pixels, so they are unaffected by the zoom.
