// The game window's state, shared by window.cpp and window_input.cpp.
#pragma once

#include "platform/host/game_window.h"
#include "platform/rect.h"
#include "platform/window.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <deque>
#include <mutex>

namespace platform::host::game_window {

using platform::window::Event;

// The game posts its events to the queue; the host's input waits apart, as
// a Windows thread's posted and input messages do.
struct Queue {
	std::deque<Event> posted, input;
};

struct Window {
	bool open = false, visible = false;
	Rect frame; // in screen coordinates
	// The area to be painted, and whether it is erased black first.
	bool has_update = false, erase = false;
	Rect update;
	// While a paint is handled, with the area painted.
	bool painting = false;
	Rect paint_area;
	platform::window::Handler handler = nullptr;
};

extern std::recursive_mutex g_lock;
extern Queue g_queue;
extern Window g_window;
extern bool g_focus;
extern CloseHandler g_close_handler;
// Activations for the handler, delivered at the next pump.
extern std::deque<bool> g_activations;
extern int32_t g_mouse_x, g_mouse_y; // screen coordinates

void wake();
void enqueue_input(Event e);
bool post_close();

void apply_key_state(const Event& e);
void sync_lock_keys();
void handle_event(const SDL_Event& in);
void pump_host_events();
void touch_tick();

} // namespace platform::host::game_window