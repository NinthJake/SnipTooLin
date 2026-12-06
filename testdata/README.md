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

- `tool`: `pen`, `highlight`, or `undo` (undoes the previous op); unknown
  tools are an error.
- `color`: any `#rgb`/`#rrggbb` value. Pen strokes are opaque; the
  highlighter is always 35 % alpha and multiplied over the image.
- `width`: stroke width in **image** pixels. Omitted `color`/`width` use the
  settings store's pen/highlighter values (`snip.ini`), not a literal here.
- `points`: array of `[x, y]` image pixel coordinates, at least one.
  A single point draws a dot, more points get the same smoothing as the UI.

Coordinates are in the loaded image's pixels, never the window's.

The shipped ops:

- `pen-red.json` — red 8 px pen along (20,20)→(200,200) on `sample.png`.
- `undo.json` — a red stroke, a blue stroke, then `{"tool":"undo"}`; only the
  red one must remain.
- `highlight.json` — two highlighter bands over the text fixture.
- `width24.json` — a white 24 px pen stroke through the green quadrant, for
  measuring the width in image pixels.

## `check-t4.sh`

Run from the repository root with the binary to test:

```sh
testdata/check-t4.sh ./build/snip
```

It dumps unedited and edited images, derives the image rectangle from the
dump the same way `Canvas.qml` lays it out, and checks:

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

## Interactive checks

The dump path cannot see the mouse. For a live check, drag in the window and
compare a screen capture with the pointer path; the mapping is
`imagePoint()/itemPoint()` in `qml/Canvas.qml`, and stroke widths are stored in
image pixels. `ydotool` at window scales 2.4× and the 24 px slider were used
during development to confirm the stroke sits exactly under the pointer.
