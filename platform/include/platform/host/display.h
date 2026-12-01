// The virtual display the game sees, and its presentation on the host.
//
// The game believes it owns a monitor whose mode it can change (it asks for
// 1024x768x16, or the desktop size with KeepRes). That monitor is a
// host-side XRGB8888 "screen" buffer; what the game presents in its window
// lands in it, and it is presented in an SDL window, scaled to fit.
#pragma once

#include "platform/display.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct SDL_Window;
union SDL_Event;

namespace platform::host::display {

using Mode = platform::display::Mode;

void init();      // called once SDL video is up (on the main thread)
bool ready();

Mode desktop_mode();          // the mode the "desktop" is in before any switch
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
// (surface.cpp), for the presents that put them there.
uint32_t* screen_without_waiting();
// Whether a presenter shows the screen in a window, which reads it each frame.
bool shows_screen();
// Marks part of the screen as changed; presentation happens later.
void damage(int x, int y, int w, int h);
// Presents if anything changed (at most once per display refresh).
// Does not wait for vblank or for frames in flight: a frame that cannot go out
// yet stays pending for a later call. Cheap when idle. Only the main thread presents; calls from
// other threads leave the frame pending. `force` redraws the window even if
// the screen did not change (resize, expose).
void present(bool force = false);
// The most frames a second present() shows (the refresh rate); 0 when
// unpaced (nothing is shown).
double paced_rate();

// Window events the display handles itself: Alt+Enter (fullscreen toggle),
// resizes, exposes and display changes. Returns true if the event is
// consumed and must not reach the game. A resize, a change of display scale
// or of fullscreen marks a new resolution as wanted where the window has
// room for one, and wakes the game with a display change event.
bool handle_event(const SDL_Event& ev);

// Whether a new resolution is wanted (see platform/display.h).
bool fit_wanted();
// The resolution changed to the one wanted: the one asked for by
// request_fit, or the one the window has room for now. Changes the desktop
// and current modes (keeping their depth and rate), the mode list and the
// screen buffer. The new size, or nothing where it is unchanged.
std::optional<std::pair<uint32_t, uint32_t>> refit();
// A script's resolution (at least 1024x768, an odd width rounded down to
// even, as the window's is), which refit takes whatever the
// mode and settings; the window is resized to match where the settings
// leave its size to decide the resolution.
void request_fit(uint32_t width, uint32_t height);

// Borderless desktop fullscreen.
bool fullscreen();
void set_fullscreen(bool on);

// Re-applies display settings changed in config() (Scale, Filter): updates the
// presenter's scale filter, requests a redraw, and queues a resolution refit if
// the window now fits a different game resolution.
void apply_settings();

// Mapping from host window pixels to screen coordinates.
bool window_to_screen(float wx, float wy, int* sx, int* sy);
void screen_to_window(int sx, int sy, float* wx, float* wy);

SDL_Window* window();
void set_title(const char* title);
void show();
void set_cursor_visible(bool visible);
void set_cursor_clip(bool clip);

// Debugging: draws what present() shows into an offscreen image of
// width x height pixels (0 = the window's size in pixels), reads it back
// (waiting for the GPU) and saves it as PNG.
bool save_presented(const std::string& path, int width = 0, int height = 0);

} // namespace platform::host::display
