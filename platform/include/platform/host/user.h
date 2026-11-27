// USER32 internals shared with GDI and the other HLE modules.
#pragma once

#include "platform/timer.h"

#include <cstdint>
#include <functional>
#include <string>

namespace rc { struct Cpu; }

namespace platform::window { struct Message; }

namespace platform::host::user {

struct WindowInfo {
	int32_t x = 0, y = 0, width = 0, height = 0;
	bool visible = false;
	uint32_t owner_thread = 0;
};
bool window_info(uint32_t hwnd, WindowInfo* out);
// The IDC_ id of the system cursor the game shows, 0 if it shows none.
uint32_t cursor_id();
// Queue the same activation messages as a host focus change, for replays.
void queue_focus(bool gained);
// A message posted to the window's queue (PostMessageA's): HWND_BROADCAST
// (0xffff) reaches no window of the game's.
bool post_to_window(uint32_t hwnd, uint32_t message, uint32_t wparam, uint32_t lparam, void* timer_object = nullptr);

#ifdef CIV3_SHADOW
// What the shadow check (civ3/state/shadow.cpp) compares of USER32's state, a
// line per item: the windows with what they must paint, the queued messages,
// the timers, the focus, the cursor, the mouse and the keys.
std::string describe();
#endif

uint32_t start_message_timer(uint32_t hwnd, uint32_t period,
                             timer::Callback callback);
using WindowProcedure = std::function<uint32_t(const window::Message&)>;
uint32_t register_class(std::string name, uint32_t style, WindowProcedure procedure, uint32_t brush, uint32_t icon);
uint32_t create_window(uint32_t exstyle, const char* cls, const char* title, uint32_t style, int32_t x, int32_t y,
                       int32_t width, int32_t height, uint32_t parent, uint32_t menu, uint32_t instance, void* param);
} // namespace platform::host::user
