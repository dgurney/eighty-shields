# Software line rendering (OpenGL replacement)

The original game used Microsoft's software OpenGL 1.1 solely to draw
antialiased 2D lines onto 16-bit RGB555 JGL surfaces (via `LineRenderer` in
`crates/engine/src/graphics/lines.rs`). `civ3_render2d::lines`
(`platform/render2d/src/lines.rs`) replaces those GL/WGL calls with software
line pens rasterised via `zeno`.

## Users

Every line drawn is logged under `CIV3R_LOG=trace` (`gl line ...`):

- **Main map & Top 5 Cities (F11):** city label outlines (black, width 1).
- **Foreign Advisor (F4):** leader relation lines and treaty legend (including
  the stippled military-alliance line, width 3, alpha 0.5).
- **Cultural Advisor (F5):** cyan minimap crosshair (alpha `0xc0`).
- **Wonders (F7):** dark frames around wonder pictures.

## Design

### Pens

A pen replaces a GL context bound to a surface (`0` is a no-op; handles count
from `0x00010000`):

- `prepare(surface)` marks a 16-bit surface as pen-capable (fatal on non-16-bit
  surfaces).
- `open(surface)` opens a pen initialized to white, alpha 1, width 1, solid.
  Returns `0` with a warning if the surface was not prepared.
- `close(pen)` releases the pen.
- `color`, `width`, `dashed`, `line` set state and immediately draw one
  antialiased, alpha-blended segment. Only the game's stipple pattern
  (`5` pixels off, `5` on) is supported.

Closing or drawing with an unknown nonzero pen or a destroyed surface is fatal.

### Coordinate system and rasterisation

- **Projection & clipping:** matches `glOrtho(0, w, 0, h, -1, 1)` with
  Liang-Barsky clipping in NDC (`-1 <= x, y <= 1`) mapped back to viewport
  coordinates so clipped endpoints and coverage match GL 1.1 arithmetic.
- **Scanline order:** row `0` is at the top of the top-down DIB (matching
  Windows 2000/XP behaviour; `LineRenderer` always sets `nt_dib_order = 1`).
  Integer `y` lies on the boundary between rows `y - 1` and `y`, so a width-1
  horizontal line covers both rows at 50%.
- **Coverage & stippling:** each smooth line is an uncapped rectangle of width
  `w` centred on the segment, rasterised by `zeno` into an 8-bit coverage mask.
  Stippling restarts per segment and keeps stretches `[5, 10)`, `[15, 20)`, etc.
- **Blending & dithering:** `alpha = color.a * coverage`, standard
  `SRC_ALPHA / ONE_MINUS_SRC_ALPHA` blend against the RGB555 destination, then
  4×4 ordered Bayer dithering (`floor(v * 31 + d)`) before writing RGB555.
- **Clipping scope:** clips to the surface bounds only (GDI clip regions did
  not restrict WGL rendering contexts).

## Testing and known gaps

- `cargo test -p civ3-render2d` checks line coverage against a 64×64
  supersampled reference for all game widths (1, 2, 3, 4, 6), stipple phase,
  clipping, and 4×4 dithering.
- Microsoft's exact software GL rasteriser is not public, so edge pixels may
  differ slightly from Windows; Windows 9x flipped scanline order is not
  modelled.
