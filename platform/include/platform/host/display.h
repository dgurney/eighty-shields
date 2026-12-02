// The virtual display the game sees, and its presentation on the host.
//
// The game believes it owns a monitor whose mode it can change (it asks for
// 1024x768x16, or the desktop size with KeepRes). That monitor is a
// host-side XRGB8888 "screen" buffer; what the game presents in its window
// lands in it, and it is presented in an SDL window, scaled to fit.
#pragma once

#include "platform/display.h"

#include <cstdint>
#include <vector>

namespace platform::host::display {

using Mode = platform::display::Mode;

void init();      // called once SDL video is up (on the main thread)

Mode current_mode();
const std::vector<Mode>& modes();
// Returns false if the mode is not offered.
bool set_mode(const Mode& m);
void restore_desktop_mode();

// The screen buffer, current_mode() sized, 0x00RRGGBB pixels, with every
// frame presented so far in it.
uint32_t* screen();
uint32_t screen_pitch(); // in pixels
// The screen buffer without the 16-bit rows that wait for a reader
// (civ3-render2d), for the presents that put them there.
std::span<uint32_t> screen_without_waiting();
// Whether a presenter shows the screen in a window, which reads it each frame.
bool shows_screen();
// Marks part of the screen as changed; presentation happens later.
void damage(int x, int y, int w, int h);
// Presents if anything changed (at most once per display refresh).
// Does not wait for vblank or for frames in flight: a frame that cannot go out
// yet stays pending for a later call. Cheap when idle. Only the main thread
// presents; calls from other threads leave the frame pending.
void present();

// Borderless desktop fullscreen. Where the host has only fullscreen (iOS),
// turning it off does nothing.
bool fullscreen();
bool fullscreen_only();
void set_fullscreen(bool on);

// Re-applies display settings changed in config() (Scale): requests a redraw
// and queues a resolution refit if the window now fits a different game
// resolution.
void apply_settings();

// Mapping from screen coordinates to host window pixels.
void screen_to_window(int sx, int sy, float* wx, float* wy);

} // namespace platform::host::display
