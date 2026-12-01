# Presentation

How the game's screen gets into the host window: `platform/src/video/display.cpp`,
`platform/include/platform/host/display.h`, the shaders in `shaders/` and their build in
`cmake/Shaders.cmake`.

## Overview

The game renders in software into 16-bit surfaces
(`platform/include/platform/surface.h`, standing for jgl's DIB sections). When
it presents one in its window, `platform/src/video/surface.cpp` writes into the display's screen buffer (XRGB8888,
display-mode sized) and marks the changed rectangle with `display::damage()`.
`display::present()` is called from the game's thread whenever it blits to
the window or pumps messages. It uploads the damaged rectangle and draws the
screen scaled into the window.

```
 game blits ─> screen buffer (XRGB8888) ──damage──> present() on the game thread
                                                      │ Presenter
                     ┌────────────────────────────────┴───────────────────┐
                     │ SDL_GPU (Vulkan; Metal on macOS)                    │ SDL_Renderer (fallback)
                     │  map transfer buffer (cycled), copy damaged rows    │  SDL_UpdateTexture(damage)
                     │  copy pass: upload into the screen texture          │  SDL_RenderTexture(layout)
                     │  render pass on the swapchain image:                │  SDL_RenderPresent (no vsync)
                     │    clear black, viewport = layout, 1 triangle       │
                     └─────────────────────────────────────────────────────┘
```

A small `Presenter` interface hides the backend: `GpuPresenter` (SDL_GPU) is
the default, `RendererPresenter` (SDL_Renderer) the fallback. Both share
`layout()`, the rectangle the screen occupies in the window, and the mouse
mapping (`window_to_screen`/`screen_to_window`) is computed from the same
function, so they cannot disagree.

## Keeping the game thread moving

The display never makes the game wait: `present()` does not wait for vblank
or for frames in flight; the stalls that remain are listed at the end of this
section. The game's blit to its window does take time, a modelled cost that
some of its loops need (next section).

- **Non-blocking acquire.** `SDL_AcquireGPUSwapchainTexture` (not the `Wait`
  variant). When the GPU still has the allowed frames in flight, or the
  window is minimized or its swapchain out of date, SDL returns a null
  texture. The command buffer is then cancelled before anything is recorded,
  and the damage stays pending for the next `present()` call. The game calls
  `present()` on every blit and message-pump iteration, and at least every
  16 ms while idle in `wait_for_input` (`platform/src/window/window.cpp`).
- **Uploads.** The transfer buffer is mapped with `cycle = true`, so an
  upload still in flight gets a fresh buffer instead of a wait. Only the
  damaged rows are copied. The texture upload itself is not cycled (the rest
  of the texture must stay); SDL orders it on the GPU, without a CPU wait.
  A failed map means the device is out of memory or lost, and is fatal.
- **Present modes.** SDL's Vulkan backend calls `vkAcquireNextImageKHR` with
  an infinite timeout, so the acquire waits whenever the presentation engine
  holds every swapchain image. With FIFO (`SDL_GPU_PRESENTMODE_VSYNC`)
  images come back at the compositor's pace, which can be much slower than
  the display's refresh rate: compositors throttle windows, a window can sit
  on a slower monitor than the one used for pacing, or the compositor can be
  busy. Mailbox never holds images back (SDL gives it at least 3) and never
  tears, so it is used for vsync, paced to the refresh rate:

  | Setting | Present mode |
  |---|---|
  | `PresentMode=auto` (default) | mailbox; FIFO if the window has no mailbox |
  | `PresentMode=vsync` | FIFO |
  | `PresentMode=mailbox` | mailbox; else FIFO |
  | `PresentMode=immediate` | immediate (can tear); else mailbox |

  Every mode is paced to at most one frame per display refresh.

  FIFO is always paced. Pacing uses the refresh rate of the window's current
  display (`SDL_EVENT_WINDOW_DISPLAY_CHANGED` updates it). With FIFO it
  keeps the queue from filling as long as the compositor keeps up.
- **Frames in flight.** `FramesInFlight=3` (default). SDL sizes the
  swapchain to at least this many images, so with one image on screen and
  one queued there is still a free one to acquire. The GPU work per frame is
  a single triangle, so the extra frame adds no meaningful latency.
  `SDL_SetGPUAllowedFramesInFlight` flushes the queue, so it is called once,
  before the window is claimed.
- **Nothing to show, nothing presented.** While the window is hidden,
  minimized or occluded, frames stay pending (some drivers wait for a hidden
  window's frame callbacks). Without new damage there is no present at all.
  Resizes, exposes and display changes request one redraw.
- **One thread.** SDL requires swapchains (and renderers) to be used on the
  window's thread. `present()` from any other thread only leaves the frame
  pending for the main thread.
- **SDL_Renderer fallback.** Its vsync blocks in `SDL_RenderPresent`, so it
  runs with vsync off and is paced to the refresh rate.

Stalls that remain:

- SDL recreates the swapchain inside the acquire when the window's pixel
  size changes, or when the compositor reports the swapchain as suboptimal
  or out of date. That waits for the device to go idle (our GPU work only).
- FIFO (`PresentMode=vsync`, or where mailbox is missing) waits in the
  acquire when the compositor takes frames more slowly than the pacing rate.
- On macOS, `nextDrawable` can wait when the window server stalls.

## The cost of a blit to the window

On Windows a `BitBlt` to the game's window took milliseconds, and some of the
game's loops count passes instead of time with that cost in them. The unit
animation loop (`0x004f00f0`) ticks the map, which
blits the whole window, once per pass, and gives up after 400 passes. A
host where the blit is free runs a pass in about 1 ms and cuts the
animation off: the Settler's 1.16 s build animation stopped at frame 5 of 14
on macOS and frame 9 on Linux (#62). The longest animation the game's data
can give that loop is 2.74 s (34 frames of 83 ms), so a pass needs at least
6.85 ms.

So a copy to the window (`platform::surface::present`, standing for the
original's `BitBlt`; `charge_window_blit` in
`platform/src/video/surface.cpp`) presents the frame and then waits: a full-window blit costs
1/`UpdateRate` seconds (60 by default, 120 at most so the floor holds),
smaller ones in proportion to their area. The work done since the previous
blit counts towards the cost, so a pass takes the longer of its work and the
cost, and small charges are carried until they add up to a millisecond.

- The rate is fixed, not the display's refresh rate: at 240 Hz the 400 passes
  would take 1.7 s again. `PresentMode` and the pacing of presents don't
  change it.
- The cost is charged whether or not the frame is shown (hidden window,
  offscreen driver), so tests run as play does.
- Copies between surfaces (the game's software rendering), Bink's frames and
  `present()` itself (called from the message pump) cost nothing. No host
  events are handled during the wait, as the real `BitBlt` dispatched none.
- In deterministic mode the wait advances the virtual clock instead.
  `autotest` doesn't count the wait as work, so the game still counts as idle
  while it animates the map between looks for input.
- The loops that redraw a screen until the input ends it, the victory screen's
  and the Historical Ranking's, no longer rest on the charge for their pace:
  each round ends in `platform::window::frame_wait`, which in real time sleeps
  out the rounds that would repeat it, and holds every other round to a slot
  of its own of 1/`UpdateRate` seconds, which with the charge in place costs
  about nothing (`docs/ARCHITECTURE.md`, "Repeated rounds waited out").
  `CIV3R_WAITS=spin` turns both off, for comparing the processor time.

Effects measured on the benchmark save (macOS, offscreen):

- Loading is unchanged (2.1 to 2.3 s).
- The AI turn takes 18.4 to 19.0 s instead of 15.5 to 15.9 s. Nearly all of
  its drawing is the loop that waits for pending unit moves
  (`0x005bae60`): 41 moves, each about 100 to 300 ms longer than before.
  `UpdateRate=120` makes the turn longer still (20.3 to 20.6 s), not
  shorter. One of the player's Settler moves takes 0.70 s instead of 0.60 s.
- A move's length depends on the pass rate because each pass moves a whole
  number of pixels and drops the rest (`animation_step_move`, `0x00402990`,
  `civ3/engine/graphics/animation_step.cpp`): an axis adds the pass's seconds to its
  own count, moves the truncated share of the distance those seconds cover,
  and clears the count whenever that share is not 0. At the benchmark's 225
  pixels a second a tile east (128 pixels, 569 ms at full pace) moves 3
  pixels of the 3.75 a 1/60 s pass covers and takes 0.72 s; at 1/120 s it
  moves 1 of 1.9 and takes 1.07 s; a tile north (64 pixels of half the
  pace) takes 1.07 s at either rate. Passes of under a millisecond lose
  little: without the charge the same moves take 0.58 s (Linux, measured for
  #427). So the pass rate is part of how the map's animations look, and the
  loops that play them stay as the original's, paced by the charge (#427).
- In the unit animation loop, input is pumped every 10th pass, about every
  167 ms. In multiplayer the pass caps of #59 (200, 500 and 400 passes)
  become timeouts of 3.3 to 8.3 s.

## Scaling

`layout(ow, oh)` gives the destination rectangle in whole output pixels:

- `KeepAspect=1`: the largest rectangle of the screen's aspect ratio,
  centred, with black bars (the render pass clears to black).
- `IntegerScale=1`: the scale is rounded down to a whole multiple (per axis
  without `KeepAspect`). Below 1x it falls back to fractional downscaling.
- `KeepAspect=0` without integer scaling: stretch to the whole window.

The shaders draw one triangle covering a viewport set to that rectangle,
with the scissor set to the same rectangle. Texel positions come from the
pixel's position in the rectangle (`gl_FragCoord`), not from interpolated
texture coordinates, so they are exact:

- **nearest**: computed in integers,
  `texel = ((2p + 1) * size) / (2 * dest)`. At 1.5x, pixel centres fall
  exactly on texel edges, and interpolated coordinates would break those
  ties inconsistently, giving irregular column widths.
- **linear**: plain bilinear through a linear, clamp-to-edge sampler.
- **pixelart** (default): sharp bilinear. With `s` = output pixels per texel
  (at least 1), `d` = offset from the texel centre in -0.5..0.5 and
  `r = 0.5 - 0.5/s`, the sample position is `base + (d - clamp(d, -r, r)) * s + 0.5`
  through the linear sampler. A pixel more than half an output pixel from a
  texel edge takes its texel unblended, and the edge is blended over exactly
  one output pixel. At integer scales the output equals nearest; at 1.5x it
  is crisp with even stroke widths. When downscaling it is plain bilinear.

HiDPI: with `HighDPI=1` (default) the window is created with
`SDL_WINDOW_HIGH_PIXEL_DENSITY` and the swapchain has the window's real
pixel size (3264x1836 for a 2176x1224-point window at 150%). With
`HighDPI=0` the desktop scales the window up instead. The game resolution
defaults to the window's pixel size divided by the desktop scale factor, so
the 2D art keeps its intended physical size, and follows the window's size
and scale as they change (see "Window"). The mouse mapping converts
window points to pixels per axis (`pixel_size / window_size`) and then
through `layout()`.

## Window

- The window opens at the size it had when the game last closed, kept in
  `[Window] Width` and `Height`: on exit the game rewrites the settings file
  with the last size it had while neither fullscreen, maximized nor
  minimized. Deterministic runs and runs that show nothing keep no size.
  With no size kept, or one larger than the desktop, the window is 85% of
  the desktop in desktop units. Scaled desktops (Wayland, macOS) report
  their logical size plus a pixel density.
- The window is created without a graphics API
  (`SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN`), and the
  presenter sets it up for its own: on macOS SDL would otherwise give it
  OpenGL, which the offscreen driver makes through EGL, absent there.
- The game resolution is at least 1024x768, which the game's screens are
  laid out for. A smaller `GameWidth`/`GameHeight` is raised, with a
  warning.
- The game width is even: an odd one, from the window or `GameWidth`, is
  rounded down. jgl rounds a 16-bit surface's rows up to whole dwords, and
  its masked sprite draw (sprite slot 0x58) steps rows by the surface's
  width, not its pitch, so on an odd-width screen it shears what it draws by
  a pixel a row (the multiplayer players' list's arrow). The original's
  modes all had even widths.
- **The resolution follows the window.** Resizing the window, changing the
  display scale or toggling fullscreen changes the game resolution by the
  same rule as at startup, unless both `GameWidth` and `GameHeight` are
  set, `CIV3R_GAME_DISPLAY=1`, or the game has set a mode of its own (the intro's
  640x480). The game takes the new size at the main menu or on the main map
  with nothing open (`docs/ARCHITECTURE.md`, "The screen following the
  window"); until then, other screens keep the old size, scaled with bars
  around it. A window dragged through many sizes is taken at the size it
  has then, once.
- **Fullscreen** is borderless at the desktop mode (`SDL_SetWindowFullscreen`
  with no fullscreen mode). `Fullscreen=1` starts that way: the window is
  created at its windowed size with `SDL_WINDOW_FULLSCREEN`, so leaving
  fullscreen returns to a normal window, and the game resolution is derived
  from the desktop size (and follows the window from then on). **Alt+Enter** toggles it at runtime;
  `display::handle_event()` consumes the Enter (and its release) so the game
  never sees it. The game's cursor confinement (`platform::input::confine_cursor`,
  originally `ClipCursor`) grabs the mouse only while fullscreen. The runtime
  state is not written back to the ini.
- **The game's own display mode.** The game's preferences (`conquests.ini`'s
  `KeepRes`, `Video Mode` and `Refresh`) are answered with the remaster's
  resolution, so the game never asks for a mode of its own. Tests of the
  game's logic for them set `CIV3R_GAME_DISPLAY=1` (golden's `display=game`),
  which lets those values through and stops the resolution from following
  the window.
- **Display mode changes** from the game (`platform::display::set_mode` /
  `restore_desktop_mode`, originally `ChangeDisplaySettings`, such as the
  640×480 intro and back) and new resolutions taken from the window recreate
  the screen texture and the full-size upload buffer. The whole screen is then
  damaged.

## Shaders and their build

- `shaders/present.vert`, `shaders/present.frag`: GLSL 450, written for
  SDL_GPU's conventions (fragment texture in set 2, uniforms in set 3, NDC
  +Y up; SDL flips Vulkan's viewport). Uniforms: the destination rectangle
  and `(screen width, screen height, filter)` as `ivec4`s.
- `shaders/present.metal`: the same in MSL (`present_vs`, `present_fs`).
  SDL_GPU compiles MSL source at runtime, so a macOS build needs no extra
  tool.
- `cmake/Shaders.cmake` compiles the GLSL to SPIR-V (Vulkan 1.0) with
  `glslang` and embeds both SPIR-V files and the MSL source as byte arrays
  in `build/gen/shaders/present_shaders.h` (`present_vert_spv`, `_size`,
  ...). It uses an installed `glslang`/`glslangValidator` if there is one.
  Otherwise it builds glslang `vulkan-sdk-1.4.350.0` from its release
  archive (SHA-256 pinned) as a host tool: front end and SPIR-V output only,
  no optimizer, HLSL or tests, which takes about 30 s, once. The same file is
  the embedding script, run in CMake script mode.
- The device is created with SPIR-V and MSL support, preferring the
  low-power GPU (one triangle per frame; on hybrid laptops the integrated
  GPU usually drives the display). The shader format follows what the
  driver accepts. On macOS the driver is Metal unless `GpuDriver` says
  otherwise: SDL would take Vulkan when MoltenVK is installed, a layer over
  the same Metal, whose swapchain on the offscreen driver's surface asks
  Metal for a texture 4294967295 pixels wide (a failed assertion).

## Settings (`civ3remaster.ini`)

The four settings most players change (`Fullscreen`, `Scale`, `Filter`, and
`SkipIntro`) can also be edited from **Remaster Settings** on the Preferences
screen (reachable from both the main menu and in-game).

| Key | Default | Meaning |
|---|---|---|
| `[General] SkipIntro` | 0 | skip the intro movie on startup (migrated from `[Debug]` in older files) |
| `[Display] Fullscreen` | 0 | borderless desktop fullscreen (Alt+Enter toggles) |
| `HighDPI` | 1 | present at the display's full pixel density |
| `GameWidth`, `GameHeight` | 0 | game resolution, at least 1024x768, the width even; 0 = window pixels / `Scale`, following the window; both set: fixed |
| `Scale` | 0 | UI scale; 0 = the desktop's |
| `Filter` | pixelart | `pixelart`, `nearest`, `linear` |
| `IntegerScale` | 0 | whole multiples only |
| `KeepAspect` | 1 | letterbox instead of stretching |
| `[Presentation] Backend` | auto | `auto` (SDL_GPU, else SDL_Renderer), `gpu` (fail without SDL_GPU), `renderer` |
| `GpuDriver` | (empty) | SDL_GPU driver: `vulkan`, `metal`, `direct3d12`; empty = SDL's choice, Metal on macOS |
| `PresentMode` | auto | `auto`, `vsync` (FIFO), `mailbox`, `immediate` (see above) |
| `FramesInFlight` | 3 | 1 to 3 |
| `[Debug] UpdateRate` | 60 | full-window blits per second the game is charged for, 60 to 120 (see above) |
| `[Window] Width`, `Height` | 0 | kept by the game: the windowed size when it last closed (see "Window") |

The file is rewritten whole when the game keeps the window's size, when settings
are saved from the Remaster Settings popup, and when it still has settings the
remaster no longer has (`WindowWidth`, `WindowHeight` and `ForceKeepRes` in
`[Display]`, `VSync` and `FpsCap` in `[Presentation]`, `[Audio] MasterVolume`,
and `[Debug] SkipIntro`), which are dropped or migrated; a
`WindowWidth`/`WindowHeight` set there becomes the kept size. Comments added to
the file are not kept.

## Debugging aids

- The startup log names the backend, driver, device, present mode, frames
  in flight and pacing, for example:
  `presentation: SDL_GPU vulkan on AMD Radeon RX 7900 XTX (RADV NAVI31) radv 26.2.4, mailbox, 3 frames in flight`
  and `presentation paced to 160.00 Hz`.
- `CIV3R_LOG=debug`: every 5 s, frames presented, retries (no free image)
  and the average and maximum time of `present()`. Every present over 4 ms
  is logged with its acquire, upload and submit times. Hidden and occluded
  transitions are logged too.
- `CIV3R_GPU_DEBUG=1`: SDL_GPU debug mode (validation layers if installed).
- Script command `pshot <file.png> [w h]` (`CIV3R_SCRIPT`): draws exactly
  what `present()` draws (same pipeline, layout and filter) into an
  offscreen texture of the swapchain's format, at the window's pixel size or
  `w x h`, reads it back and saves a PNG. Swapchain images themselves are
  write-only in SDL_GPU. `shot` saves the game's screen buffer instead.

## Known gaps

- Metal has been tried on Apple silicon only (an M5 at 2x: the menus and
  the map, seen through `pshot`). SDL's Metal backend has no mailbox, so macOS gets FIFO
  with pacing.
- The stalls listed under "Keeping the game thread moving": FIFO, swapchain
  recreation and `nextDrawable`. SDL_GPU offers no acquire timeout.
- Downscaling below about 0.5x aliases (bilinear, no mipmaps). That only
  happens in windows smaller than half the 1024x768 minimum game
  resolution.
- The SDL_Renderer fallback keeps SDL's filters: its nearest is not
  tie-exact at 1.5x, and its pixel-art mode is SDL's own algorithm.
