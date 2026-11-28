// Window internals shared with the rest of the platform.
#pragma once

#include "platform/rect.h"
#include "platform/timer.h"

#include <cstdint>
#include <functional>
#include <string>

namespace platform::window { struct Message; }

namespace platform::host::user {

// A window's place on the screen and size, and while it is painted
// (window::begin_paint to end_paint) the area painted, in its coordinates.
struct WindowInfo {
	int32_t x = 0, y = 0, width = 0, height = 0;
	bool visible = false;
	uint32_t owner_thread = 0;
	bool painting = false;
	platform::Rect paint_area;
};
bool window_info(uint32_t hwnd, WindowInfo* out);
// The IDC_ id of the system cursor the game shows, 0 if it shows none.
uint32_t cursor_id();
// Queue the same activation messages as a host focus change, for replays.
void queue_focus(bool gained);
// Queue the same close request as the window's close button or Alt+F4, for replays.
void queue_close();
// A WM_DISPLAYCHANGE posted to the main window, unless one is already
// queued: it wakes a game waiting for input to take a new resolution.
void post_display_change();
// Main-window WM_CLOSE callback. Returns true if the game handled or ignored
// the close; returns false to exit the process at once.
using CloseHandler = bool (*)();
void set_close_handler(CloseHandler handler);
// A message posted to the window's queue (PostMessageA's): HWND_BROADCAST
// (0xffff) reaches no window of the game's.
bool post_to_window(uint32_t hwnd, uint32_t message, uint32_t wparam, uint32_t lparam, void* timer_object = nullptr);


uint32_t start_message_timer(uint32_t hwnd, uint32_t period,
                             timer::Callback callback);
using WindowProcedure = std::function<uint32_t(const window::Message&)>;
// A class whose windows are erased black where `erase_black`, else not at all.
uint32_t register_class(std::string name, uint32_t style, WindowProcedure procedure, bool erase_black, uint32_t icon);
uint32_t create_window(uint32_t exstyle, const char* cls, const char* title, uint32_t style, int32_t x, int32_t y,
                       int32_t width, int32_t height, uint32_t parent, uint32_t menu, uint32_t instance, void* param);
} // namespace platform::host::user
