// Internal types and state shared between window.cpp and window_input.cpp.
#pragma once

#include "platform/host/user.h"
#include "platform/rect.h"
#include "platform/timer.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace platform::host::user {

enum : uint32_t {
	WM_CREATE = 0x0001, WM_DESTROY = 0x0002, WM_MOVE = 0x0003, WM_SIZE = 0x0005, WM_ACTIVATE = 0x0006, WM_SETFOCUS = 0x0007,
	WM_PAINT = 0x000F, WM_CLOSE = 0x0010, WM_ERASEBKGND = 0x0014, WM_SHOWWINDOW = 0x0018, WM_ACTIVATEAPP = 0x001C,
	WM_DISPLAYCHANGE = 0x007E, WM_NCCREATE = 0x0081, WM_NCDESTROY = 0x0082, WM_NCHITTEST = 0x0084, WM_NCACTIVATE = 0x0086,
	WM_KEYDOWN = 0x0100, WM_KEYUP = 0x0101, WM_CHAR = 0x0102, WM_SYSKEYDOWN = 0x0104, WM_SYSKEYUP = 0x0105,
	WM_SYSCHAR = 0x0106, WM_SYSCOMMAND = 0x0112, WM_TIMER = 0x0113, WM_MOUSEMOVE = 0x0200, WM_LBUTTONDOWN = 0x0201,
	WM_LBUTTONUP = 0x0202, WM_LBUTTONDBLCLK = 0x0203, WM_RBUTTONDOWN = 0x0204, WM_RBUTTONUP = 0x0205,
	WM_RBUTTONDBLCLK = 0x0206, WM_MBUTTONDOWN = 0x0207, WM_MBUTTONUP = 0x0208, WM_MBUTTONDBLCLK = 0x0209,
	WM_MOUSEWHEEL = 0x020A,
};
inline constexpr uint32_t MK_LBUTTON = 1, MK_RBUTTON = 2, MK_SHIFT = 4, MK_CONTROL = 8, MK_MBUTTON = 0x10;
inline constexpr uint32_t CS_DBLCLKS = 8;
inline constexpr uint32_t SC_CLOSE = 0xF060;
inline constexpr uint32_t WS_VISIBLE = 0x10000000;
inline constexpr uint32_t HWND_BROADCAST = 0xFFFF;

struct WndClass {
	std::string name;
	uint32_t style = 0, icon = 0;
	bool erase_black = false; // WM_ERASEBKGND's default fills the area black
	WindowProcedure wndproc;
	bool system = false; // built-in class with a host default procedure
};

struct Window {
	uint32_t hwnd = 0;
	std::shared_ptr<WndClass> cls;
	uint32_t instance = 0;
	int32_t x = 0, y = 0, w = 0, h = 0;
	bool visible = false, destroyed = false;
	uint32_t owner_tid = 0;
	bool has_update = false, erase = false;
	platform::Rect update;
	// Between begin_paint and end_paint, with the area painted.
	bool painting = false;
	platform::Rect paint_area;
};

struct Msg {
	uint32_t hwnd = 0, message = 0, wparam = 0, lparam = 0, time = 0;
	int32_t ptx = 0, pty = 0;
	// Key downs from the host keep the scancode and modifiers for TranslateMessage.
	SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN;
	SDL_Keymod mod = 0;
	timer::Callback timer{};
	void* timer_object = nullptr;
};

struct Queue {
	std::deque<Msg> posted, input;
};

extern std::recursive_mutex g_lock;
extern std::map<uint32_t, Queue> g_queues; // keyed by thread id
extern uint32_t g_main;
extern bool g_focus;
extern CloseHandler g_close_handler;
// Activation messages for the main window, delivered during message pumps.
extern std::deque<std::pair<uint32_t, uint32_t>> g_sent; // message, wParam

extern int32_t g_mouse_x, g_mouse_y; // screen coordinates
extern Msg g_last_keydown;

std::shared_ptr<Window> win(uint32_t hwnd);
uint32_t lparam_xy(int32_t x, int32_t y);
void wake();
void enqueue_input(Msg m);
bool post_close();

void apply_key_state(const Msg& m);
void sync_lock_keys();
void handle_event(const SDL_Event& in);
void pump_host_events();
void touch_tick();
uint32_t metric(uint32_t index);
uint32_t foreground_window();

} // namespace platform::host::user
