# OpenGL: software line rendering

Civ3 uses Microsoft's generic (software) OpenGL 1.1 for one job: drawing 2-D
lines into the 16-bit RGB555 DIB section of a jgl surface. The HLE implements
exactly the calls and arguments the game uses. The lines are rasterised with
FreeType and written straight into the DIB.

| File | Contents |
|---|---|
| `hle/src/opengl32.cpp` | `ChoosePixelFormat`, `SetPixelFormat`, WGL contexts, GL state and transform |
| `hle/src/gl_raster.h`, `gl_raster.cpp` | View-volume clipping, coverage of a smooth (optionally stippled) line through FreeType's antialiasing rasteriser, blending and dithering into RGB555 |
| `hle/test/gl_raster_test.cpp` | Unit test of `gl_raster.cpp` (`ctest --test-dir build`) |

## What the game does

Every GL and WGL call in the game is in its line object at exe
0x0064e220..0x0064e6c0 (`docs/re/exe-os.md` §6). Each import has one to three
call sites there, and jgl.dll and sound.dll make no GL calls.

- `FUN_0064e130` (constructor): `GetVersionExA`; sets the flag at `this+4`
  when `dwMajorVersion >= 5`. Our `GetVersionExA` reports XP 5.1, so the flag is set.
- `FUN_0064e220(surface)` (init): takes the surface's memory DC (surface
  vtbl+0x28). The first time for each surface (a flag at +0x28 of the exe's own
  surface object, not the jgl surface):
  `ChoosePixelFormat` with `PFD_DRAW_TO_BITMAP | PFD_SUPPORT_OPENGL`, RGBA,
  16 colour bits, then `SetPixelFormat`. Then `wglCreateContext`,
  `wglMakeCurrent`, the state below (`FUN_0064e4a0`) and the projection:
  - flag set (2000/XP): `glOrtho(0, w, 0, h, -1, 1)` (falls through at 0x0064e3a5);
  - flag clear (9x): `glOrtho(0, w, h, 0, -1, 1)` (the branch at 0x0064e3ed).

  `w` and `h` come from surface vtbl+0xd8/+0xdc. The six doubles are pushed
  stdcall as 48 bytes, `left` lowest. Then `glMatrixMode(GL_MODELVIEW)` and
  `glLoadIdentity`. If a context already exists, it is first released with
  `wglMakeCurrent(0, 0)` and deleted (`FUN_0064e450`). The return value is
  ignored by every caller.
- `FUN_0064e4a0`: `glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_FASTEST)`,
  `glEnable(GL_LINE_SMOOTH)`, `glHint(GL_LINE_SMOOTH_HINT, GL_NICEST)`,
  `glEnable(GL_BLEND)`, `glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)`.
  Nothing disables smoothing or blending, so every line is antialiased and blended.
- `FUN_0064e510(x1, y1, x2, y2)`: `glBegin(GL_LINES)`, two `glVertex2i`,
  `glEnd`, `glFlush`. This is the only primitive the game draws.
- `FUN_0064e560(color16)` / `FUN_0064e600(alpha)`: `glColor4f` with each RGB555
  component as `(c5 << 3) / 255.0` (so 31 is 0.973, not 1.0) and alpha
  0x80, 0xc0 or 0xff divided by 255. Never called between `glBegin` and `glEnd`.
- `FUN_0064e660(w)`: `glLineWidth`. All 34 call sites push a constant: 1, 2, 3, 4 or 6.
- `FUN_0064e690` / `FUN_0064e6c0`: `glEnable(GL_LINE_STIPPLE)` followed by
  `glLineStipple(5, 0xAAAA)` (5 pixels off, 5 on, starting off), and
  `glDisable(GL_LINE_STIPPLE)`.

Observed users (with `CIV3R_LOG=trace`, every line is logged as `gl line ...`):

| Screen | Lines |
|---|---|
| Main map | The outline of each city's name label: black, alpha 1, width 1. Call site 0x004e6b8b loops over the 4 corners from the tables at 0x0068d600/0x0068d610. The GoTo path is *not* drawn with GL (it renders the same with GL stubbed out). |
| Foreign Advisor (F4) | Relation lines between leaders, and the treaty legend, with the stippled "With" military-alliance line: width 3, plus width-1 end ticks in the legend, alpha 0.5. |
| Wonders (F7) | Dark frames around the wonder pictures. |
| Cultural Advisor (F5) | Cyan crosshair on the mini-map (alpha 0xc0). |
| Top 5 Cities (F11) | City label outlines, as on the map. |

The Histograph (F8, Score/Power/Culture) uses no GL. The replay screen
(0x0059a4b8) was not reached in testing.

## Design

Only what the game does is implemented. Anything else traps with the caller's
address, because it would mean the analysis above is wrong:
- another `glBegin` mode, capability, blend function, stipple pattern or
  matrix mode;
- an unknown context handle, or deleting the current context (the game
  releases it first);
- a DC that is not a top-down 16-bpp DIB;
- `glMatrixMode`, `glLoadIdentity` or `glOrtho` without a current context
  (the game calls them only right after a successful `wglMakeCurrent`).

The arguments of `glHint`, `glLineWidth`, `glColor4f`, `glOrtho`,
`glVertex2i` and `SetPixelFormat` are not checked. The game passes only
values that are handled: widths 1 to 6, colours in [0, 1], and an orthographic
box the size of the surface.

### Pixel format and contexts

There is one pixel format, number 1. `ChoosePixelFormat` returns it for the
DC of a top-down 16-bpp DIB, and `SetPixelFormat` stores it in
`gdi::DC::pixel_format`. `wglCreateContext` on a DC without a pixel format
fails as on Windows: it logs a warning and returns 0. That can happen if jgl
recreated a surface's DC after the game set the surface's format flag. The
game then draws no lines: its later `gl*` calls, made without a current
context, do nothing, as on Windows.

`wglMakeCurrent` binds a context to the calling thread (`thread_local`) and the
given DC, and sets the viewport to the DIB's size. GL does that the first time
a context is made current, which is the only time for each of the game's
contexts. `wglMakeCurrent(0, 0)` releases it. Without a current context, "all
OpenGL calls are ignored" (Microsoft's wglMakeCurrent documentation).

### Transform and clipping

`glMatrixMode`, `glLoadIdentity` and `glOrtho` act on the projection and
modelview matrices. Only the x and y rows are kept: with identities and
orthographic projections, z and w never affect x and y. `glVertex2i` stores
normalised device coordinates. At `glEnd` each segment is clipped to the view
volume, the square `-1 <= x, y <= 1` (Liang-Barsky), and mapped through the
viewport to window coordinates.

### Window rows and DIB scanlines

GL window coordinates have `y` up from the bottom of the drawable. The HLE
puts window row `y` in the DIB's `y`th scanline in memory, which in a top-down
DIB is display row `y`. This is inferred from the game itself: on 2000/XP it
uses `glOrtho(0, w, 0, h)` with top-down screen coordinates. That only lands
lines in the right place if NT's generic implementation addresses a DIB's
scanlines in memory order. On 9x the game flips the projection instead, which
implies that implementation honoured the top-down orientation. The HLE
reports XP, so only the NT behaviour is modelled.

With integer vertices, a game coordinate `y` is the boundary between display
rows `y - 1` and `y`. A width-1 horizontal line therefore covers both rows at 50%.

### Rasterisation (`gl_raster.cpp`)

A smooth line, as defined in OpenGL 1.1 §3.4.2, is a rectangle of the line
width, centred on the segment, with its ends on the end points and no caps.
A pixel's coverage is the area of the rectangle inside it. FreeType's
antialiasing rasteriser computes exactly that for an outline. So the rectangle
becomes an `FT_Outline` (26.6 fixed point), rendered with `FT_Outline_Render`
in direct mode. A callback receives spans with 8-bit coverage, clipped to the
DIB. Hints have no effect.

Stippling: the GL stipple counter restarts for every `GL_LINES` segment. For
smooth lines it steps once per pixel of length along the segment (§3.4.2). With
the game's pattern, that keeps the stretches `[5, 10)`, `[15, 20)` and so on,
each as its own contour.

### Fragment operations (`blend_span` in `gl_raster.cpp`)

For each pixel of a span:

1. Alpha is the colour's alpha times the coverage.
2. Blending (`GL_SRC_ALPHA`, `GL_ONE_MINUS_SRC_ALPHA`) against the stored
   5-bit channel value divided by 31.
3. Dithering: `GL_DITHER` is on by default and the game leaves it on. Each
   channel becomes `floor(v * 31 + d)`, where `d` is a 4x4 ordered (Bayer)
   threshold `(i + 0.5) / 16`, indexed by window `x & 3` and `y & 3`.
4. The RGB555 pixel is written into the DIB.

Everything is drawn at `glEnd`; `glFlush` does nothing.

Pixel ownership is the DIB only. A GDI clip region selected into the DC
(jgl's `SetClip`) does not limit GL. Microsoft's wglMakeCurrent documentation
says: "GDI transformation and clipping in *hdc* are not supported by the
rendering context." In testing, no GL line was ever drawn while a clip region
was selected: 365 lines across the map, a GoTo and the F1-F5, F7, F8, F10 and
F11 screens, all with jgl's clip reset (`SelectClipRgn(hdc, NULL)`). So the
choice does not show on the screens tested.

## Test evidence

Unit test (`hle/test/gl_raster_test.cpp`, run by `ctest --test-dir build`):
all checks pass.

- A width-1 horizontal line on a pixel edge gives two rows at 0.5 (within
  8-bit coverage). A width-3 vertical line gives columns at 0.5, 1, 1, 0.5.
- For 300 random segments at the game's widths (1, 2, 3, 4, 6), the summed
  coverage is `length x width` within 1%, and no pixel is reported twice. For
  40 of them, each pixel matches a 64x64 supersampled reference within 0.03.
- Stipple: pixels 5..9 and 15..19 of a 23-pixel line are drawn, counted from
  the first vertex in either direction. A line of 5 pixels or less draws
  nothing. On 40 random stippled lines at any angle, each pixel matches the
  supersampled reference with only the stretches `[5, 10)`, `[15, 20)`...
  of length kept.
- Clipping to the DIB keeps its edge pixels and nothing outside. A
  zero-length line draws nothing. `clip_segment` leaves inside segments
  exactly alone, keeps one lying on an edge, cuts at each edge in vertex order,
  and rejects segments outside or past a corner.
- Blending: zero alpha or coverage leaves every stored value unchanged in all
  16 dither cells. The game's white (0.973) gives 30 in 14 cells and 31 in 2.
  For 1000 random colours, alphas and coverages, the dithered mean over a
  4x4 cell is within 1/32 of the exact blend.
- Altering the stipple phase, the dither matrix or the destination scaling
  makes the test fail.

In game: headless runs, each with its own `CIV3R_OVERLAY`, with the same
`CIV3R_SCRIPT`. The script loads `saves/benchmark_civ3complete.SAV`, then visits the
map, F4, F7, F5 and F11, and starts a GoTo. Three builds ran it: this one, the
previous, more general implementation, and the GL stub.

- The traced lines (205: coordinates, colour, width, stipple) are identical
  between this build and the previous implementation. On GL-drawn pixels, the
  two images are equal or differ by one step of a 5-bit channel, from
  FreeType's 8-bit coverage. All larger differences are unit animations and
  the randomly chosen advisor sentence.
- Against the stub, lines appear only where GL draws, in the right places.
  Legend lines sit level with their labels, relation lines join the leader
  portraits, and label boxes enclose the labels. The width-3 War legend line
  covers 4 rows at 0.5, 1, 1, 0.5 of an alpha-0.5 red blend. The "With"
  legend line is dashed, 5 pixels off and 5 on.
- No traps and no `wglCreateContext` failures. Every context is bound to a
  1024x768 RGB555 jgl surface with `glOrtho(0, 1024, 0, 768, -1, 1)`.

## Known gaps

- Microsoft's rasterisation algorithms are not public. The coverage, the
  stipple on smooth lines and the dither matrix follow the OpenGL 1.1
  specification and a standard ordered dither, so edge pixels can differ
  slightly from real Windows output.
- The 9x scanline order is not modelled. `GetVersionExA` reports XP.
