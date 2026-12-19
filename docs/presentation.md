# Presentation

`civ3-window` owns the host window and presenters (`civ3_window::display`).
Its shaders are SPIR-V built in Rust (`civ3-spirv`) and Metal (`shaders/`).

## Overview

The game renders in software into 16-bit RGB555 surfaces (`civ3-render2d`).
Presenting converts the primary surface to XRGB8888 a row at a time and
compares it with the screen buffer. Only the bounding rectangle of pixels
that changed is marked with `display::damage()`. Pending rectangles accumulate
until the presenter accepts a frame. `display::present()` runs on the
game thread on every blit and message pump, uploading only the damaged rows and
scaling the screen into the window:

```
game blits ─> screen buffer (XRGB8888) ─damage─> present() on game thread
                                                   │ Presenter
                    ┌──────────────────────────────┴─────────────────────┐
                    │ SDL_GPU (Vulkan / Metal, default)                   │ SDL_Renderer (fallback)
                    │  cycled transfer buffer -> upload damaged rows      │  SDL_UpdateTexture(damage)
                    │  render pass: clear black, 1 fullscreen triangle    │  SDL_RenderTexture(layout)
                    └────────────────────────────────────────────────────┘
```

Both backends share `layout()` and mouse coordinate conversion
(`window_to_screen` / `screen_to_window`), so rendering and input never
disagree.

### iPhone

On iPhone, the game screen stays at 1024×768. The phone layout takes
live views of it and puts the controls inside the safe area reported by
SDL. Touches use the same rectangles in reverse. The phone draws changed
parts of the controls at two pixels per point. Each presentation combines
them with the current views and uploads the complete result. The presenter
scales it to the device. See [iPhone presentation](ARCHITECTURE.md#iphone-presentation).

## Pointer cursors

The window uses SDL colour cursors for the static sprites in the scenario's
`Art/Cursor.pcx`. Each image keeps its transparent margins, RGB555 colours,
and hotspot. SDL cursors are cached at the current image scale in window
points. A resize also updates the active cursor while the mouse is still.
Moving a native cursor leaves the game framebuffer untouched, so it is absent
from game screenshots, like the system arrow.

The phone layout hides the pointer. Elsewhere, deterministic replays, touch
input, and unsupported cursor sizes or drivers use the software sprite. Repeated motion over the same pixel still reaches
the window's input handler. When the sprite, hotspot, and position are
unchanged and no tooltip or pending redraw needs work, the window skips the
cursor copy. Both paths retain the simulated blit cost.

## Non-blocking presentation

`present()` avoids stalling the game thread on vblank or in-flight GPU work:

- **Non-blocking acquire:** uses `SDL_AcquireGPUSwapchainTexture` (not the
  waiting variant). If no swapchain image is free, the command buffer is
  cancelled and damage stays pending for the next `present()` (called on every
  blit, pump, and at least every 16 ms while idle).
- **Cycled uploads:** the transfer buffer maps with `cycle = true`; only
  damaged rows are copied.
- **Present modes:** SDL's Vulkan FIFO (`vsync`) can block in
  `vkAcquireNextImageKHR` when a compositor throttles frames, so `auto` prefers
  mailbox (tear-free, non-blocking) paced to the window's current display
  refresh rate:

  | `PresentMode` | Behaviour |
  |---|---|
  | `auto` (default) | Mailbox, else FIFO |
  | `vsync` | FIFO |
  | `mailbox` | Mailbox, else FIFO |
  | `immediate` | Immediate (can tear), else mailbox |

  All modes pace to at most one frame per display refresh, with
  `FramesInFlight=3` by default. `SDL_Renderer` fallback runs with vsync off
  and display-rate pacing.
- **Idle / occluded:** hidden, minimized, or undamaged windows do not present.
  `present()` from non-main threads only marks a frame pending.

Remaining stalls: swapchain recreation on resize/out-of-date, FIFO when the
compositor runs slower than refresh, and `nextDrawable` stalls on macOS.

## Simulated window-blit cost

Several map and unit animation loops count iterations rather than clock time
(for example, the unit animation loop gives up after 400 passes, and unit
movement truncates per-pass pixel deltas). On modern hosts where blitting is
nearly free, those loops run far too fast and cut animations short.

To keep animations at their intended pace, `present_surface`
(`charge_window_blit` in `platform/render2d/src/present.rs`) charges each
window blit `1/60` s for a full-window copy, scaled by area for partial blits.
Elapsed work since the previous blit counts toward the charge, and
sub-millisecond remainders accumulate.

- Independent of display refresh rate and `PresentMode`; charged even when
  hidden or offscreen so tests match real play.
- Surface-to-surface copies, Bink frames, and pump-only `present()` calls cost
  nothing.
- A window blit is charged for its entire clipped area, including pixels
  that match the screen and need no upload.
- In deterministic mode the charge advances the virtual clock without counting
  as busy work for `wait idle`.
- Idle redraw screens (Victory, Historical Ranking) use `frame_wait` instead
  (`docs/ARCHITECTURE.md`). `CIV3R_WAITS=spin` disables waiting.

## Scaling and HiDPI

`layout(ow, oh)` computes the destination rectangle in whole output pixels:

- `KeepAspect=1`: largest centered rectangle matching aspect ratio (letterboxed
  in black).
- `IntegerScale=1`: round scale down to whole multiples (falls back to
  fractional below 1×).
- `KeepAspect=0` without integer scaling: stretch to fill the window.

The GPU shader draws one triangle covering the viewport/scissor rectangle using
**sharp bilinear** filtering computed from `gl_FragCoord`: texel interiors stay
crisp and only the 1-output-pixel boundary between texels blends (exact nearest
at integer scales, even stroke widths at 1.5×, plain bilinear when
downscaling).

The browser uses `SDL_Renderer` with GLES2 (WebGL) or software. SDL's
GLES2 pixel-art mode falls back to nearest sampling, which makes lettering
uneven at fractional display scales. For fractional enlargement the browser
build first enlarges to the nearest whole multiple, then scales linearly
to the window. At 1.5× this blends the same pixel boundaries as the GPU
shader. If the intermediate texture would be too large, it uses linear
sampling directly.

With `HighDPI=1` (default), the window uses `SDL_WINDOW_HIGH_PIXEL_DENSITY`
and defaults game resolution to `window_pixels / desktop_scale`.

## Window and dynamic resolution

- **Remembered size:** non-fullscreen/maximized/minimized window size is saved
  to `[Window] Width`/`Height` on exit (defaulting to 85% of desktop).
- **Resolution bounds:** at least 1024×768 with an **even** width (JGL's masked
  sprite draw steps by width rather than dword-aligned pitch, so odd widths
  shear sprites).
- **Live resize:** resizing, DPI changes, or toggling fullscreen update the
  target resolution unless both `GameWidth` and `GameHeight` are pinned,
  `CIV3R_GAME_DISPLAY=1` is set, or the game requested a temporary mode (e.g.
  640×480 intro). The game applies the new size at safe idle points
  (`docs/ARCHITECTURE.md`).
- **Fullscreen:** borderless desktop fullscreen; **Alt+Enter** toggles at
  runtime (swallowed before reaching the game). Cursor confinement only grabs
  while fullscreen.

## Shaders

- `platform/spirv` (`civ3-spirv`): the Vulkan shaders, presentation's and the
  debug overlay's, assembled as SPIR-V 1.0 with `rspirv` by the build scripts
  of `civ3-window` and `civ3-overlay`, which embed them.
- `shaders/present.metal`, `shaders/overlay.metal`: MSL compiled by SDL_GPU at
  runtime on macOS/iOS.
- Device creation prefers the low-power GPU. macOS defaults to Metal (avoiding
  MoltenVK).

## Settings (`eightyshields.ini`)

`Science`, `Luxuries`, `Fullscreen`, `Scale`, `SkipIntro`, `MuteOnFocusLoss`,
`SaveMessages`, `MenuMusic`, `EdgeScroll`, and `conquests.ini`'s `WindowsFileBox` can also be
changed in **Preferences → Remaster Settings**. On iOS and iPadOS, the popup
omits Fullscreen, Native Load/Save Dialog, and Mute on focus loss. The iPhone
layout also omits UI Scale and Edge Scroll. On iPad, Edge Scroll appears
only if SDL detects a mouse or trackpad when the popup opens. Its choices
are `Always` and `Off` because the game always runs fullscreen.
Menu Music lists installed tracks and appears only when there are at least
two. As on the domestic advisor screen, raising one starting rate beyond
the combined 100% limit lowers the other.

| Key | Default | Meaning |
|---|---|---|
| `[General] SkipIntro` | `0` | Skip the intro movie |
| `[General] MuteOnFocusLoss` | `0` | Silence music, sound effects, and movies while the game window is out of focus |
| `[General] SaveMessages` | `0` | Show a message on the map after each successful manual save or autosave |
| `[General] MenuMusic` | `conquests` | Main menu music (`conquests`, `ptw`, or `civ3`) |
| `[General] EdgeScroll` | `always` | Map edge scrolling (`always`, `fullscreen`, or `off`) |
| `[NewGame] Science`, `Luxuries` | `50`, `0` | Starting rates of this machine's player in a new single-player or network game, not hotseat or play by email (`0`–`100` in steps of `10`, together at most `100`; taxes take the rest; the starting government's limit holds each, science and then luxury taking what taxes cannot) |
| `[Display] Fullscreen` | `0` | Borderless fullscreen (`Alt+Enter` toggles) |
| `HighDPI` | `1` | Present at native pixel density |
| `GameWidth`, `GameHeight` | `0` | Game resolution (≥ 1024×768, even width; `0` = follow window) |
| `Scale` | `0` | UI scale (`0` = desktop scale) |
| `IntegerScale` | `0` | Integer scaling multiples only |
| `KeepAspect` | `1` | Letterbox (`1`) or stretch (`0`) |
| `[Presentation] Backend` | `auto` | `auto`, `gpu`, or `renderer` |
| `GpuDriver` | *(empty)* | `vulkan`, `metal`, or `direct3d12` |
| `PresentMode` | `auto` | `auto`, `vsync`, `mailbox`, or `immediate` |
| `FramesInFlight` | `3` | `1`–`3` |
| `[Window] Width`, `Height` | `0` | Last windowed size (rewritten on exit) |

Unknown keys or sections log a warning and are ignored. Invalid `[NewGame]`
rates reset both to their defaults and rewrite the file; other invalid values
or malformed lines are fatal on startup.

## Debugging and known gaps

- Startup logs print backend, driver, GPU, present mode, and pacing rate.
- `CIV3R_LOG=debug` reports frame/retry stats every 5 s and any present > 4 ms.
- `CIV3R_GPU_DEBUG=1` enables SDL_GPU validation layers.
- Script step `pshot <file.png> [w h]` renders the exact presenter output
  offscreen (`shot` captures the raw game screen buffer).
- Known gaps: macOS Metal lacks mailbox (uses paced FIFO); downscaling below
  ~0.5× aliases (no mipmaps); native `SDL_Renderer` fallback uses SDL's pixel-art scale
  mode.
