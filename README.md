# snip

A small Wayland screenshot editor: `snip` opens an image in a Qt Quick window,
keeps a copy on the clipboard, and renders itself offscreen for testing.

## Requirements

- C++17 compiler, CMake ≥ 3.21
- Qt 6.5 or newer: base, declarative, wayland (Arch: `qt6-base qt6-declarative qt6-wayland`)
- `wl-clipboard` (`wl-copy`, `wl-paste`)
- a running Wayland session
- for OCR: `tesseract` and `tesseract-data-eng`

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

## Keyboard

| key | action |
|-----|--------|
| P / H / S / B / T | pen, highlighter, shape, blur, text tool |
| Esc | close the settings dialog, cancel a stroke, close the OCR panel, then the window (first that applies) |
| Ctrl+Z | undo (one step per stroke, shape or redaction) |
| Ctrl+Shift+Z, Ctrl+Y | redo (multi-step; any new action clears it) |
| Ctrl+C | copy the current image |
| Ctrl+S | save as PNG |
| Ctrl+Q | quit |

Tool letters and the editing shortcuts are ignored while the settings
dialog is open, and while the OCR panel's selectable text has focus: there
Ctrl+C copies the selected text and the document keys stay quiet.

## Drawing tools

The tool strip has the pen, highlighter, shape, blur and text tools.

- **Pen** — freehand, opaque, round caps, 8 preset colours plus a custom
  colour dialog, width 1–64 image pixels.
- **Highlighter** — same geometry, flat caps, composited with *multiply* at
  35 % alpha, so text under it stays readable.
- **Blur / Scramble** — redaction brush, 8–200 image px, mode and strength
  from the settings store. Scramble pixelates in blocks (the strong option),
  blur smears with a kernel that widens with the brush. Committing a stroke
  bakes the current composite into the new base before redacting it, so a pen
  stroke or highlight above the secret cannot survive.

The colour and width of the pen/highlighter come from the settings store (the
options bar edits the same values as the settings dialog). Sizes and stroke
points are stored in **image** pixels, so a stroke looks the same however the
window is scaled. One finished stroke is one undo step
(Undo/Redo in the header, Ctrl+Z / Ctrl+Shift+Z); Esc cancels a stroke in
progress and only closes the window when none is active.

Missing files, unreadable files and an empty clipboard give a message on
stderr and a non-zero exit status.

## Headless render (test hook)

```sh
./build/snip --dump out.png image.png
```

Renders the window content offscreen (`QT_QPA_PLATFORM=offscreen`, software
renderer), writes a 1280×800 PNG of the whole window — header, tool strip and
the image fitted and centred, never enlarged past 1:1 — and exits 0. Dumps are
always rendered at scale factor 1, so `QT_SCALE_FACTOR` does not change their
size. `--dump` writes no clipboard or auto-save files.

## OCR (text extraction)

```sh
./build/snip --ocr image.png                        # text on stdout
./build/snip --ocr image.png --ocr-region 10,20,400,120
./build/snip --ocr image.png --ocr-boxes            # x y w h conf text
```

`--ocr-region` takes X,Y,W,H in image pixels; `--ocr-boxes` prints one word per
line and uses source-image coordinates. Recognition runs tesseract 5 with
`--psm 3 -l eng`; images narrower than 800 px are greyscaled and doubled before
recognition (both steps are switchable in `OcrEngine::Settings`). A mostly empty
page (under 20 words per megapixel) is retried with sparse text (`--psm 11`) and
Otsu thresholding on a 1.5× image, which is what makes a full editor dump
(toolbar plus settings dialog) readable. Exit codes:
0 success, 2 bad arguments, 3 tesseract missing, 4 unreadable image. OCR writes
nothing but a short-lived file under `$XDG_RUNTIME_DIR/snip/`.

`testdata/ocr/` holds the fixtures and the exact text each one contains
(`*.expected.txt`); `tools/make_ocr_fixtures.cpp` regenerates them
(`cmake -DSNIP_BUILD_FIXTURES=ON`).

`--script ops.json` applies drawing operations before showing or dumping the
image, with coordinates in image pixels:

```sh
./build/snip --script testdata/ops/pen-red.json --dump out.png testdata/sample.png
```

```json
[
  {"tool": "pen", "color": "#ff0000", "width": 8,
   "points": [[20, 20], [50, 50], [200, 200]]},
  {"tool": "highlight", "width": 18, "points": [[20, 50], [460, 50]]},
  {"tool": "blur", "mode": "scramble", "radius": 24, "strength": 12,
   "points": [[20, 67], [680, 67]]},
  {"tool": "undo"}
]
```

For `blur`, `radius` is the brush radius in image pixels (the brush is twice
that wide) and `strength` the gaussian radius or scramble block size; omitted
fields fall back to the settings store (`blur/strength`, `blur/mode`).

`testdata/README.md` documents the format and `testdata/check-t4.sh` runs the
headless checks for the drawing tools.

## Text extraction in the editor

Pick the **T** button in the left strip, then drag a rectangle over the image.
The crop is recognised on a worker thread, so the window keeps drawing, and the
text appears in the panel on the right:

- click a line to copy just that line; **Copy all** copies the whole text;
- **Boxes** outlines each recognised word on the image, hidden by default;
- the footer says how many words and lines were found; long text scrolls;
- **Close** (or Esc) closes the panel, Esc again closes the window.

The selection rectangle only exists while dragging. It is not an annotation: it
never reaches the saved image, the dump or the undo stack.

When tesseract is missing the panel shows the install hint and the rest of the
editor keeps working.

### Headless panel test hook

```sh
./build/snip --captured --ocr-panel 60,30,640,100 \
    --dump panel.png testdata/ocr/sample1.png
./build/snip --ocr panel.png | grep "Read the text inside the box."
```

`--ocr-panel X,Y,W,H` opens the window with the panel already holding that
region's text (the same region as `--ocr --ocr-region`), and `--dump` waits for
the result before grabbing. On `sample1.png` the rectangle covers only the first
line. `tests/ocr/test.sh [path-to-snip]` repeats this round trip plus the
fixture, timing and error checks.

`tests/ui/test.sh [build-dir]` builds and runs an in-process input test: it
clicks the Text tool and drags a region with `QTest::mouse*` straight into the
Qt Quick window, so it needs no compositor and no `ydotool`.

## Install

```sh
cmake --install build --prefix "$HOME/.local"   # installs ~/.local/bin/snip
```

The QML files are compiled into the binary, so `snip` has no runtime data files.

## Layout

- `src/main.cpp` — CLI parsing, image loading, clipboard and autosave I/O.
- `src/ImageDocument.{h,cpp}` — the base image, the image provider URL, the
  undo/redo history and the redaction bake (see `commitAnnotation`).
- `src/OcrEngine.{h,cpp}` — tesseract via QProcess: plain text, word boxes,
  preprocessing.
- `src/OcrController.{h,cpp}` — runs OCR off the GUI thread for the QML panel.
- `qml/Main.qml` — window, shortcuts, save dialog, layout.
- `qml/Canvas.qml` — fit-to-window canvas with `imagePoint(x, y)` /
  `itemPoint(ix, iy)` mapping between item and image pixels, the pen strokes,
  the OCR region drag and the word-box overlay.
- `src/Annotation.h`, `src/AnnotationModel.{h,cpp}` — the annotation stack
  (pen/highlighter strokes, shapes), the compositor and the blur/scramble
  effect.
- `src/Settings.{h,cpp}` — the settings store behind the dialog and `--config-*`.
- `qml/OcrPanel.qml` — the text panel on the right.
- `qml/ToolBar.qml`, `qml/ToolStrip.qml` — header and left tool strip.
- `qml/ToolOptions.qml` — colour/width, shape and blur controls.
- `testdata/sample.png` — 256×256 four-quadrant image for the dump test.
- `testdata/ops/`, `testdata/check-t4.sh`, `testdata/check-t5.sh`,
  `testdata/check-t6.sh` — scripted operations and the headless checks for the
  tools, shapes and redaction.
- `tests/ocr/test.sh` — OCR CLI, panel round trip and timing checks.

## Capture

`bin/snip-capture` wraps grim and slurp (both needed; `grim` and `slurp` packages):

- `snip-capture area` — `slurp` selection, `grim -g`, then `snip --captured <png>`
- `snip-capture output` — `grim` of all outputs, then `snip --captured <png>`

It also passes the capture's layout origin (`--origin X,Y`), so the editor
opens on the output that was captured rather than wherever focus happens to be
(see "Window behaviour").

`snip --captured` puts the image on the clipboard itself and auto-saves a copy
when enabled; the script does not call `wl-copy`. Cancelling the selection (Esc,
slurp exits non-zero) exits quietly: no window, no notification. Errors (grim
failing, snip missing) go to stderr only.

Each capture writes a temp PNG into `$XDG_RUNTIME_DIR/snip/` and execs
`snip --captured <png>`. That flag makes snip own the temp file: it removes it
when the window exits and on its error path. As a backstop, every capture sweeps
files older than a day, so a killed snip leaves at most a day of captures.

Geometry: `slurp` prints layout coordinates (`<x>,<y> <w>x<h>`), the same
coordinate system `grim -g` expects. The script passes the string through
untouched, so outputs left of or above the primary (negative `x`/`y`) crop
correctly. A plain `grim -g "<same geometry>"` produced a byte-identical PNG in
testing.

HiDPI: `grim`'s default `-s` is the largest scale of *any* output, so on a
mixed-DPI layout an area on a 1x monitor would come out at 2x size. The script
passes `-s 1`, which keeps the PNG exactly the size of the selected region in
layout coordinates (what slurp showed). On a scale-2 output that means the
capture is downsampled to logical pixels; if you would rather keep physical
pixels, read the output's scale from `hyprctl monitors -j` and pass it as `-s`,
or drop the flag to get grim's default.

### Installing the capture path

`./install.sh` installs `snip` and `snip-capture` into `~/.local/bin` (it builds
`snip` first if `build/snip` does not exist) and prints the Hyprland bindings:

```lua
hl.bind(mainMod .. " + P",         hl.dsp.exec_cmd("$HOME/.local/bin/snip-capture area"))
hl.bind(mainMod .. " + SHIFT + P", hl.dsp.exec_cmd("$HOME/.local/bin/snip-capture output"))
```

The full path matters: Hyprland's exec environment here does not have
`~/.local/bin` in `PATH`, so a bare `snip-capture` would not be found (the
`$HOME` is expanded by the shell Hyprland runs the command in). Reload or
restart Hyprland afterwards. The script never edits `hyprland.lua`.

`tests/capture/test.sh` exercises the script and the installer with fake
grim/slurp/snip, no compositor needed.

## Settings

Preferences are stored in `~/.config/snip/snip.ini` (QSettings INI). The gear
button in the header opens the settings dialog; Esc closes it. Changes are
written as you make them and apply to the next capture, no restart needed.

| key | default | meaning |
|-----|---------|---------|
| `save/autosave` | `true` | copy every capture into the save folder |
| `save/directory` | `~/Pictures/Screenshots` | where captures are auto-saved |
| `pen/color` | `#ff453a` | pen colour |
| `pen/width` | `4` | pen width, 1-64 |
| `highlight/color` | `#ffd60a` | highlighter colour |
| `highlight/width` | `18` | highlighter width, 1-64 |
| `blur/mode` | `scramble` | `blur` or `scramble` |
| `blur/strength` | `12` | blur strength, 1-64 |
| `history/maxBytes` | `536870912` | undo history budget in bytes (floor 64 MiB); oldest steps are dropped first |

No file is written until a setting changes. Missing keys use the defaults; a
file that is not INI at all is reported as a warning and left as it is, with
the defaults in use.

### Changing settings from the CLI

```sh
./build/snip --config-get save/autosave          # true
./build/snip --config-set save/autosave false
./build/snip --config-set save/directory ~/Pictures/Snips
./build/snip --config-set pen/width 9
./build/snip --config-set blur/mode scramble
```

`--config-get` prints the canonical value (`true`/`false`, decimal for
numbers). Unknown keys and invalid values exit 2 and change nothing.

### Checking the dialog without a screen

```sh
./build/snip --dump /tmp/snip-settings.png --settings testdata/sample.png
./build/snip --ocr /tmp/snip-settings.png
```

The OCR output contains "Settings", "Autosave", "Save folder", "Pen colour",
"Pen width", "Highlight colour", "Highlight width", "Blur mode" and
"Blur strength". `tests/settings/test.sh` runs the config checks, the autosave
on/off runs against the offscreen platform, and the same dump, reading the
labels back with `snip --ocr` when it is available (or tesseract).

## Shapes

The shape tool (the diamond in the tool strip) draws rectangles, ellipses,
arrows and lines. The options bar picks the kind (the last one stays selected),
Outline or Filled, the outline and fill colours (six presets plus a custom
colour dialog each) and the outline width, 1–16 px; a filled shape can also
have no outline (width 0).

Drag from one corner to the other. **Shift** keeps rectangles and ellipses
square/circular and snaps lines and arrows to 45°; **Alt** grows the shape from
the press point as its centre. The drag is previewed live with the same
renderer as the released shape. Esc cancels the shape in progress, and one
finished shape is one undo step.

Arrows are a straight shaft with a filled head at the end point; the head is
four times the stroke width, at least 6 px. Lines and arrows use the outline
colour; their fill setting is ignored. All coordinates are image pixels, and
shape bounds snap to whole image pixels so a shape drawn live matches
`--script` with those integer bounds exactly.

Headless checks:

```sh
testdata/check-t5.sh ./build/snip
```

It covers a filled rectangle (corners and one pixel outside each edge), the
empty interior of an outline rectangle, an ellipse that leaves its bounding-box
corners untouched, a straight line, the arrow shaft and head, undo, and the
script op validation. The test base is 714×714: the dump window minus the 46 px
header and 40 px options bar fits it 1:1, so edge pixels are not resampled.

`tests/ui/test.sh` drives the window in-process with QTest (no compositor and
no ydotool): it clicks the shape tool, drags a filled rectangle on a 714×714
image, and checks preview == release, the Shift square/45° bounds, Alt from the
centre, and Esc cancelling the shape.

## Window behaviour

The editor sizes itself to the image and the output it opens on. Images are
fitted into the output's usable area with the editor chrome and a margin, and
never enlarged past 1:1: a 100x100 capture opens in the 640x420 minimum
window, and a 7680x1440 full-desktop capture is fitted to one 2560x1440
output (a 2560x582 window here) instead of spanning all three. The window
never exceeds the output's usable area and keeps the image aspect.

`snip-capture` passes the region's layout origin; the editor picks the output
whose physical layout rectangle contains it and opens there, floating and
centred. Wayland clients cannot position themselves, so on Hyprland the editor
asks the compositor through `hyprctl` to float, resize, move and centre its own
window after it maps; other compositors keep their own placement. Opening a
file directly (no capture origin) leaves placement to the compositor.

The title reads `snip — <file> (<w>x<h>)`, or `clipboard` when the image came
from the clipboard.

`QT_SCALE_FACTOR` 1.5 and 2: pointer positions are mapped to image pixels in
logical coordinates, so strokes, shape edges and OCR regions land on the same
image pixels at any scale factor; the in-process UI test runs at 1, 1.5 and 2.
`--dump` always renders at 1x, so its 1280x800 output is stable.

Checks:

```sh
tests/window/test.sh ./build/snip   # dump size, scale invariance, aspect
tests/ui/test.sh                    # window size rules + live input, at 1/1.5/2
```
