// The virtual display the game sees, and its presentation on the host.
//
// The guest believes it owns a monitor whose mode it can change (the game
// asks for 1024x768x16, or the desktop size with KeepRes). That monitor is a
// host-side XRGB8888 "screen" buffer; anything the guest blits to a window DC
// lands in it, and it is presented in an SDL window, scaled to fit.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct SDL_Window;
union SDL_Event;

namespace platform::host::display {

struct Mode {
	uint32_t width = 0, height = 0, bpp = 0, hz = 0;
};

void init();      // called once SDL video is up (on the main thread)
bool ready();

Mode desktop_mode();          // the mode the "desktop" is in before any switch
Mode current_mode();
const std::vector<Mode>& modes(); // what EnumDisplaySettings lists
// ChangeDisplaySettings. Returns false if the mode is not offered.
bool set_mode(const Mode& m);
void restore_desktop_mode();

// The screen buffer, current_mode() sized, 0x00RRGGBB pixels.
uint32_t* screen();
uint32_t screen_pitch(); // in pixels
// Marks part of the screen as changed; presentation happens later.
void damage(int x, int y, int w, int h);
// Presents if anything changed (respecting the fps cap and vsync pacing).
// Does not wait for vblank or for frames in flight: a frame that cannot go out
// yet stays pending for a later call (docs/presentation.md lists the stalls
// that remain). Cheap when idle. Only the main thread presents; calls from
// other threads leave the frame pending. `force` redraws the window even if
// the screen did not change (resize, expose).
void present(bool force = false);
// The most frames a second present() shows (the refresh rate with vsync, or
// FpsCap if lower); 0 when unpaced.
double paced_rate();

// Window events the display handles itself: Alt+Enter (fullscreen toggle),
// resizes, exposes and display changes. Returns true if the event is
// consumed and must not reach the game.
bool handle_event(const SDL_Event& ev);

// Borderless desktop fullscreen.
bool fullscreen();
void set_fullscreen(bool on);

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
