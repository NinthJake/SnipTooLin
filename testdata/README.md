# Test data and headless checks

Everything here drives the offscreen render (`snip --dump`), so the tools can
be checked without looking at a screen.

## Images

- `sample.png` — 256×256, four solid quadrants: red (198,40,40) top-left,
  green (46,125,50) top-right, blue (21,101,192) bottom-left,
  yellow (249,168,37) bottom-right. Drawn-in marks are easy to see and every
  quadrant has a known colour.
- `text-fixture.png` — 480×160, black text on white, two lines. The
  highlighter is checked against it.

## Scripted operations (`ops/*.json`)

`snip --script ops/<file>.json --dump out.png image.png` applies the ops to
the loaded image before rendering. The file is a JSON array, one object per
operation:

```json
{"tool": "pen", "color": "#ff0000", "width": 8,
 "points": [[20, 20], [50, 50], [200, 200]]}
```

- `tool`: `pen`, `highlight`, `shape`, `blur`, `undo` (undoes the previous op)
  or `redo`; unknown tools are an error.
- `color`: any `#rgb`/`#rrggbb` value. Pen strokes are opaque; the
  highlighter is multiplied over the image at the settings' strength
  (`highlight/opacity`, default 0.75).
- `width`: stroke width in **image** pixels. Omitted `color`/`width` use the
  settings store's pen/highlighter values (`snip.ini`), not a literal here.
- `blur` ops: `mode` (`blur` or `scramble`), `radius` (brush radius in image
  px, the brush is twice as wide) and `strength` (gaussian radius or scramble
  block size). All three are optional; mode and strength fall back to the
  settings store, radius to 24.
- `points`: array of `[x, y]` image pixel coordinates, at least one.
  A single point draws a dot, more points get the same smoothing as the UI.

Coordinates are in the loaded image's pixels, never the window's.

### Shape operations

```json
{"tool": "shape", "kind": "rect", "x0": 20, "y0": 20, "x1": 120, "y1": 80,
 "stroke": "#ff0000", "strokeWidth": 3, "fill": "#00ff00"}
```

- `kind`: `rect`, `ellipse`, `arrow` or `line`. `x0,y0` and `x1,y1` are
  opposite corners for rectangles/ellipses and the two ends for lines/arrows.
- `stroke`: outline colour, required. `strokeWidth`: outline width in image
  pixels, default 3, allowed 0–16; lines and arrows need a positive width,
  while a filled rectangle/ellipse with width 0 has no border.
- `fill`: fill colour, or `null`/absent for a transparent shape. Lines and
  arrows ignore it.

The shipped ops:

- `shape-filled-rect.json` — green filled rectangle with no border,
  (20,20)→(120,80).
- `shape-outline-rect.json` — 3 px blue outline, same bounds, transparent
  inside.
- `shape-ellipse.json` — cyan filled ellipse inside (140,20)→(240,120).
- `shape-arrow.json` — 4 px magenta arrow (30,150)→(230,150).
- `shape-line.json` — 3 px yellow line (30,200)→(230,200).
- `shape-undo.json` — a filled rectangle followed by `{"tool":"undo"}`.

The shipped ops:

- `pen-red.json` — red 8 px pen along (20,20)→(200,200) on `sample.png`.
- `undo.json` — a red stroke, a blue stroke, then `{"tool":"undo"}`; only the
  red one must remain.
- `highlight.json` — two highlighter bands over the text fixture.
- `width24.json` — a white 24 px pen stroke through the green quadrant, for
  measuring the width in image pixels.
- `blur-ui-light-scramble.json`, `blur-ui-light-blur.json` — redact both text
  lines of `ocr/ui-light.png`, one with each blur mode.
- `highlight-over-text.json` — only a highlight over the first line; the
  checker uses it to prove a highlight does not hide text by itself.
- `ink-over-text.json` — a highlighter and a pen stroke over the first line.
- `blur-over-ink.json` — the same ink, then a scramble stroke over it; proves
  the bake rule (the text must disappear although ink was above it).
- `blur-undo.json` — a scramble stroke, then undo.
- `redact-40.json` — forty scramble strokes across a 3840×2160 image, used by
  the history-memory check.

## `check-t4.sh`

Run from the repository root with the binary to test:

```sh
testdata/check-t4.sh ./build/snip
```

It dumps unedited and edited images, derives the image rectangle from a known
image colour in the dump (images are centred and never enlarged past 1:1, so
the canvas alone no longer shows where the image sits), and checks:

- the pen stroke is red along the diagonal and three areas away from it are
  pixel-identical to the unedited dump;
- undo leaves the first stroke and removes the second one;
- the highlighter lowers the band's luminance, keeps the text dark, reduces
  blue, and never paints an opaque #ffeb3b pixel;
- a 24 px stroke measures 24 image pixels.

### Why the multiply check looks like that

The ops file paints `#FFEB3B` at 35 % with `CompositionMode_Multiply` (the
UI's default highlighter colour comes from the settings store instead).
Over pure white that gives (255, 248, 187): green and blue drop, red stays
255 because the source red is 255 and `white × yellow = yellow`. So the check
is "no pixel equals the fully yellow (255,235,59)" and "blue drops", not
"every channel drops".

## `check-t5.sh`

```sh
testdata/check-t5.sh ./build/snip
```

It makes a 714×714 grey base image in its temp directory (the dump window fits
that 1:1 below the header and options bar, so edge pixels are not resampled),
then runs the six shape ops and checks: filled rectangle corners and the four
1-px-outside edges, solid fill interior, outline rectangle interior untouched,
ellipse bounding-box corners untouched, arrow shaft and head, straight line,
undo, and invalid ops (bad kind, zero-width line, bad fill, missing
coordinates/stroke) failing with a message.

## `check-t9.sh`

```sh
testdata/check-t9.sh ./build/snip
```

Undo history under memory pressure, on a 3840×2160 image it generates in its
temp directory:

- forty scramble redactions must finish with a peak RSS under 700 MB (measured
  with `/usr/bin/time -v`, or `getrusage` through python3 when GNU time is not
  installed);
- fifteen undos must land exactly on the twenty-five-redaction image, and ten
  undos on the thirty-redaction image (ImageMagick AE 0 on the image area);
- undo 3 followed by redo 3 must return to the ten-redaction image.

The keyboard map and multi-step redo keys are checked by `tests/ui/test.sh`.

## `check-t6.sh`

```sh
testdata/check-t6.sh ./build/snip
```

Redaction checks on `ocr/ui-light.png`, using ImageMagick and `snip --ocr`:

- the unredacted dump is readable; scramble and blur dumps return none of the
  original words to OCR;
- a highlight alone leaves the text readable, so the bake check means
  something; after redacting over highlight and pen, line 1 is gone and line 2
  is still readable;
- the image above, below and beside the stroke is pixel-identical to the
  unedited dump; the options bar and tool strip are unchanged;
- undo after a redaction restores the image rectangle exactly (the header
  differs because Redo becomes enabled; only the image is compared).

## `tests/window/test.sh`

No compositor needed: it dumps `sample.png` at scale factors 1, 1.5 and 2,
checks the PNGs are 1280x800 and pixel-identical (including a scripted stroke),
then dumps a 100x100 and a 7680x1440 image and checks the fitted image in the
dump keeps its aspect within one image pixel. The window size rules are checked
in `tests/ui` through `src/WindowGeometry.h`.

## Interactive checks

The dump path cannot see the mouse, but `tests/ui` drives QTest input straight
at the window (no compositor): it covers the text-tool drag and the shape drag,
preview-vs-release, the Shift/Alt bounds and Esc cancelling a shape. For a
real-compositor check, drag in the window and compare a screen capture with the
pointer path; the mapping is `imagePoint()/itemPoint()` in `qml/Canvas.qml`, and
stroke widths are stored in image pixels. `ydotool` at window scales 2.4× and
the 24 px slider were used during development to confirm the stroke sits
exactly under the pointer.

For shapes, a drag with Shift gives a square/circle (or a 45° line), Alt grows
from the press point as centre, and a dump after release must equal `--script`
with the same final bounds (0 AE).
