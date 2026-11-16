// USER32: windows, message queues, input, display settings, cursor,
// clipboard and rectangle helpers.
//
// The game has one real window (jgl's full-screen popup). It is backed by the
// SDL window from display.cpp; SDL input is translated into the Win32
// messages jgl's window procedure forwards to the game.
//
// Threads: window, input and mouse state belong to the main thread, which
// creates the window and runs jgl's message pump. The only other thread that
// calls in is the winmm timer thread, which only posts messages; the message
// queues are guarded by g_lock.

#include "hle/user.h"

#include "hle/autotest.h"
#include "hle/clock.h"
#include "platform/cp1252.h"
#include "platform/keyboard.h"
#include "platform/touch.h"
#include "platform/timer.h"
#include "platform/input.h"
#include "platform/dialog.h"
#include "platform/display.h"
#include "platform/window.h"
#include "hle/display.h"
#include "hle/gdi.h"
#include "hle/hle.h"
#include "hle/overlay.h"
#include "hle/sound.h"
#include "hle/timers.h"
#include "platform/vfs.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <vector>

namespace hle::user {

using gdi::Rect;

namespace {

// ------------------------------------------------------------- constants

enum : uint32_t {
	WM_CREATE = 0x0001, WM_DESTROY = 0x0002, WM_MOVE = 0x0003, WM_SIZE = 0x0005, WM_ACTIVATE = 0x0006, WM_SETFOCUS = 0x0007,
	WM_PAINT = 0x000F, WM_CLOSE = 0x0010, WM_ERASEBKGND = 0x0014, WM_SHOWWINDOW = 0x0018, WM_ACTIVATEAPP = 0x001C,
	WM_NCCREATE = 0x0081, WM_NCDESTROY = 0x0082, WM_NCHITTEST = 0x0084, WM_NCACTIVATE = 0x0086,
	WM_KEYDOWN = 0x0100, WM_KEYUP = 0x0101, WM_CHAR = 0x0102, WM_SYSKEYDOWN = 0x0104, WM_SYSKEYUP = 0x0105,
	WM_SYSCHAR = 0x0106, WM_SYSCOMMAND = 0x0112, WM_TIMER = 0x0113, WM_MOUSEMOVE = 0x0200, WM_LBUTTONDOWN = 0x0201,
	WM_LBUTTONUP = 0x0202, WM_LBUTTONDBLCLK = 0x0203, WM_RBUTTONDOWN = 0x0204, WM_RBUTTONUP = 0x0205,
	WM_RBUTTONDBLCLK = 0x0206, WM_MBUTTONDOWN = 0x0207, WM_MBUTTONUP = 0x0208, WM_MBUTTONDBLCLK = 0x0209,
	WM_MOUSEWHEEL = 0x020A,
};
constexpr uint32_t MK_LBUTTON = 1, MK_RBUTTON = 2, MK_SHIFT = 4, MK_CONTROL = 8, MK_MBUTTON = 0x10;
constexpr uint32_t PM_REMOVE = 1;
constexpr uint32_t CS_DBLCLKS = 8;
constexpr uint32_t WS_VISIBLE = 0x10000000;
constexpr uint32_t HWND_BROADCAST = 0xFFFF;

// ------------------------------------------------------------- objects

struct WndClass {
	std::string name;
	uint32_t style = 0, wndproc = 0, brush = 0, icon = 0;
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
	Rect update;
};

struct Msg {
	uint32_t hwnd = 0, message = 0, wparam = 0, lparam = 0, time = 0;
	int32_t ptx = 0, pty = 0;
	// Key downs from the host: the key and modifiers TranslateMessage uses.
	SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN;
	SDL_Keymod mod = 0;
};

struct Queue {
	std::deque<Msg> posted, input;
};

struct Timer {
	uint32_t hwnd = 0, id = 0, period = 0, proc = 0, tid = 0;
	uint64_t due = 0;
};

std::recursive_mutex g_lock;
std::map<std::string, std::shared_ptr<WndClass>> g_classes;
std::map<uint32_t, std::shared_ptr<Window>> g_windows;
std::map<uint32_t, Queue> g_queues; // by guest thread id
std::vector<Timer> g_timers;
uint32_t g_next_hwnd = 0x00010010;
uint32_t g_next_timer_id = 0x7000;
uint32_t g_main = 0;
bool g_focus = true;
// Activation messages for the main window, sent from PeekMessage and
// WaitMessage like the messages Windows sends from another thread.
std::deque<std::pair<uint32_t, uint32_t>> g_sent; // message, wParam

// Input state
uint8_t g_keys[256] = {};       // as seen by GetKeyState (updated on retrieval)
uint8_t g_async_keys[256] = {}; // physical: 0x80 while held
// The inputs that hold each mouse button down (by its VK, 1 to 4), as both a
// mouse and a touch screen may: the button is down while either holds it.
enum : uint8_t { kFromMouse = 1, kFromTouch = 2 };
uint8_t g_button_holders[5] = {};
int32_t g_mouse_x = 0, g_mouse_y = 0; // screen coordinates
uint32_t g_last_click_time = 0, g_last_click_msg = 0;
int32_t g_last_click_x = 0, g_last_click_y = 0;
float g_wheel_accum = 0;
int32_t g_cursor_count = 0;
uint32_t g_cursor = 0;
Msg g_last_keydown{};

uint32_t g_clipboard = 0; // text handed out by GetClipboardData (owned by the "system")

std::shared_ptr<Window> win(uint32_t hwnd) {
	std::lock_guard lk(g_lock);
	auto it = g_windows.find(hwnd);
	return it == g_windows.end() || it->second->destroyed ? nullptr : it->second;
}

uint32_t lparam_xy(int32_t x, int32_t y) { return (static_cast<uint32_t>(static_cast<uint16_t>(x))) | (static_cast<uint32_t>(static_cast<uint16_t>(y)) << 16); }

// Wakes the main thread if it is waiting for host events.
void wake() {
	SDL_Event ev{};
	ev.type = SDL_EVENT_USER;
	SDL_PushEvent(&ev);
}

uint32_t call_wndproc(Window& w, uint32_t msg, uint32_t wp, uint32_t lp);
uint32_t def_window_proc(uint32_t hwnd, uint32_t msg, uint32_t wp, uint32_t lp);

uint32_t send(uint32_t hwnd, uint32_t msg, uint32_t wp, uint32_t lp) {
	auto w = win(hwnd);
	return w ? call_wndproc(*w, msg, wp, lp) : 0;
}

uint32_t call_wndproc(Window& w, uint32_t msg, uint32_t wp, uint32_t lp) {
	if (w.cls->system) return def_window_proc(w.hwnd, msg, wp, lp);
	return rc::guest_call(w.cls->wndproc, {w.hwnd, msg, wp, lp});
}

void deliver_sent() {
	while (!g_sent.empty()) {
		const auto [msg, wp] = g_sent.front();
		g_sent.pop_front();
		send(g_main, msg, wp, 0);
	}
}

void destroy_window(Window& w) {
	send(w.hwnd, WM_DESTROY, 0, 0);
	send(w.hwnd, WM_NCDESTROY, 0, 0);
	std::lock_guard lk(g_lock);
	w.destroyed = true;
	gdi::release_window(w.hwnd);
	std::erase_if(g_timers, [&](const Timer& t) { return t.hwnd == w.hwnd; });
}

void invalidate(Window& w, const Rect* r, bool erase) {
	const Rect full{0, 0, w.w, w.h};
	const Rect add = r ? r->intersect(full) : full;
	if (add.empty()) return;
	if (!w.has_update) w.update = add;
	else
		w.update = {std::min(w.update.left, add.left), std::min(w.update.top, add.top),
		            std::max(w.update.right, add.right), std::max(w.update.bottom, add.bottom)};
	w.has_update = true;
	w.erase = w.erase || erase;
	wake();
}

void enqueue_input(Msg m) {
	std::lock_guard lk(g_lock);
	if (!g_main) return;
	auto w = win(g_main);
	if (!w) return;
	m.hwnd = g_main;
	m.time = tick_count();
	m.ptx = g_mouse_x;
	m.pty = g_mouse_y;
	auto& q = g_queues[w->owner_tid].input;
	// Windows coalesces mouse moves.
	if (m.message == WM_MOUSEMOVE && !q.empty() && q.back().message == WM_MOUSEMOVE) q.back() = m;
	else q.push_back(m);
	wake();
}

void post_message(const Window& w, uint32_t msg, uint32_t wp, uint32_t lp) {
	std::lock_guard lk(g_lock);
	g_queues[w.owner_tid].posted.push_back(Msg{w.hwnd, msg, wp, lp, tick_count()});
	wake();
}

uint32_t key_mask() {
	uint32_t k = 0;
	if (g_async_keys[0x01] & 0x80) k |= MK_LBUTTON;
	if (g_async_keys[0x02] & 0x80) k |= MK_RBUTTON;
	if (g_async_keys[0x04] & 0x80) k |= MK_MBUTTON;
	if (g_async_keys[0x10] & 0x80) k |= MK_SHIFT;
	if (g_async_keys[0x11] & 0x80) k |= MK_CONTROL;
	return k;
}

// Record of what retrieving an input message does to the synchronous key state.
void apply_key_state(const Msg& m) {
	auto set = [](uint32_t vk, bool down) {
		vk &= 0xFF;
		if (down && !(g_keys[vk] & 0x80)) g_keys[vk] ^= 1; // toggle on press
		g_keys[vk] = static_cast<uint8_t>((g_keys[vk] & 1) | (down ? 0x80 : 0));
	};
	switch (m.message) {
	case WM_KEYDOWN:
	case WM_SYSKEYDOWN: set(m.wparam, true); break;
	case WM_KEYUP:
	case WM_SYSKEYUP: set(m.wparam, false); break;
	case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: set(0x01, true); break;
	case WM_LBUTTONUP: set(0x01, false); break;
	case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: set(0x02, true); break;
	case WM_RBUTTONUP: set(0x02, false); break;
	case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: set(0x04, true); break;
	case WM_MBUTTONUP: set(0x04, false); break;
	}
}

// The lock keys' toggle state comes from the host: it may be on at startup
// and may change while another application has the focus.
void sync_lock_keys() {
	const SDL_Keymod mod = SDL_GetModState();
	auto set = [](uint32_t vk, bool on) { g_keys[vk] = static_cast<uint8_t>((g_keys[vk] & 0x80) | (on ? 1 : 0)); };
	set(0x14, mod & SDL_KMOD_CAPS);   // VK_CAPITAL
	set(0x90, mod & SDL_KMOD_NUM);    // VK_NUMLOCK
	set(0x91, mod & SDL_KMOD_SCROLL); // VK_SCROLL
}

// Modifiers in effect for the game (GetKeyState).
SDL_Keymod key_state_mod() {
	SDL_Keymod m = 0;
	if (g_keys[0x10] & 0x80) m |= SDL_KMOD_SHIFT;
	if (g_keys[0x11] & 0x80) m |= SDL_KMOD_CTRL;
	if (g_keys[0x12] & 0x80) m |= SDL_KMOD_ALT;
	if (g_keys[0x14] & 1) m |= SDL_KMOD_CAPS;
	return m;
}

// ----------------------------------------------------- key translation

// Punctuation keys: their VK_OEM_* code, character and position on a US keyboard.
struct OemKey {
	uint32_t vk;
	SDL_Keycode us;
	SDL_Scancode pos;
};
constexpr OemKey kOemKeys[] = {
	{0xBA, ';', SDL_SCANCODE_SEMICOLON},    {0xBB, '=', SDL_SCANCODE_EQUALS},
	{0xBC, ',', SDL_SCANCODE_COMMA},        {0xBD, '-', SDL_SCANCODE_MINUS},
	{0xBE, '.', SDL_SCANCODE_PERIOD},       {0xBF, '/', SDL_SCANCODE_SLASH},
	{0xC0, '`', SDL_SCANCODE_GRAVE},        {0xDB, '[', SDL_SCANCODE_LEFTBRACKET},
	{0xDC, '\\', SDL_SCANCODE_BACKSLASH},   {0xDD, ']', SDL_SCANCODE_RIGHTBRACKET},
	{0xDE, '\'', SDL_SCANCODE_APOSTROPHE},
	// Keys a US keyboard lacks (ISO keyboards).
	{0xDC, SDLK_UNKNOWN, SDL_SCANCODE_NONUSHASH}, {0xE2, SDLK_UNKNOWN, SDL_SCANCODE_NONUSBACKSLASH},
};

uint32_t vk_from_sdl(const SDL_KeyboardEvent& e, bool* extended) {
	*extended = false;
	const SDL_Scancode sc = e.scancode;
	const bool numlock = (e.mod & SDL_KMOD_NUM) != 0;
	switch (sc) {
	case SDL_SCANCODE_KP_0: return numlock ? 0x60 : 0x2D; // VK_NUMPAD0 / VK_INSERT
	case SDL_SCANCODE_KP_1: return numlock ? 0x61 : 0x23;
	case SDL_SCANCODE_KP_2: return numlock ? 0x62 : 0x28;
	case SDL_SCANCODE_KP_3: return numlock ? 0x63 : 0x22;
	case SDL_SCANCODE_KP_4: return numlock ? 0x64 : 0x25;
	case SDL_SCANCODE_KP_5: return numlock ? 0x65 : 0x0C; // VK_CLEAR
	case SDL_SCANCODE_KP_6: return numlock ? 0x66 : 0x27;
	case SDL_SCANCODE_KP_7: return numlock ? 0x67 : 0x24;
	case SDL_SCANCODE_KP_8: return numlock ? 0x68 : 0x26;
	case SDL_SCANCODE_KP_9: return numlock ? 0x69 : 0x21;
	case SDL_SCANCODE_KP_PERIOD: return numlock ? 0x6E : 0x2E;
	case SDL_SCANCODE_KP_MULTIPLY: return 0x6A;
	case SDL_SCANCODE_KP_PLUS: return 0x6B;
	case SDL_SCANCODE_KP_MINUS: return 0x6D;
	case SDL_SCANCODE_KP_DIVIDE: *extended = true; return 0x6F;
	case SDL_SCANCODE_KP_ENTER: *extended = true; return 0x0D;
	case SDL_SCANCODE_NUMLOCKCLEAR: return 0x90;
	case SDL_SCANCODE_LSHIFT: return 0xA0;
	case SDL_SCANCODE_RSHIFT: return 0xA1;
	case SDL_SCANCODE_LCTRL: return 0xA2;
	case SDL_SCANCODE_RCTRL: *extended = true; return 0xA3;
	case SDL_SCANCODE_LALT: return 0xA4;
	case SDL_SCANCODE_RALT: *extended = true; return 0xA5;
	case SDL_SCANCODE_LGUI: *extended = true; return 0x5B;
	case SDL_SCANCODE_RGUI: *extended = true; return 0x5C;
	case SDL_SCANCODE_APPLICATION: *extended = true; return 0x5D;
	default: break;
	}
	const SDL_Keycode k = e.key;
	if (k >= 'a' && k <= 'z') return static_cast<uint32_t>(k - 32);
	if (k >= '0' && k <= '9') return static_cast<uint32_t>(k);
	if (k >= SDLK_F1 && k <= SDLK_F12) return 0x70 + static_cast<uint32_t>(k - SDLK_F1);
	switch (k) {
	case SDLK_BACKSPACE: return 0x08;
	case SDLK_TAB: return 0x09;
	case SDLK_RETURN: return 0x0D;
	case SDLK_PAUSE: return 0x13;
	case SDLK_CAPSLOCK: return 0x14;
	case SDLK_ESCAPE: return 0x1B;
	case SDLK_SPACE: return 0x20;
	case SDLK_PAGEUP: *extended = true; return 0x21;
	case SDLK_PAGEDOWN: *extended = true; return 0x22;
	case SDLK_END: *extended = true; return 0x23;
	case SDLK_HOME: *extended = true; return 0x24;
	case SDLK_LEFT: *extended = true; return 0x25;
	case SDLK_UP: *extended = true; return 0x26;
	case SDLK_RIGHT: *extended = true; return 0x27;
	case SDLK_DOWN: *extended = true; return 0x28;
	case SDLK_PRINTSCREEN: *extended = true; return 0x2C;
	case SDLK_INSERT: *extended = true; return 0x2D;
	case SDLK_DELETE: *extended = true; return 0x2E;
	case SDLK_SCROLLLOCK: return 0x91;
	default: break;
	}
	for (const OemKey& o : kOemKeys)
		if (o.us != SDLK_UNKNOWN && o.us == k) return o.vk;
	// Other characters (ö, é, ß, + on European layouts) get the VK of the key's
	// US position, so they still produce a WM_CHAR.
	if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return 'A' + static_cast<uint32_t>(sc - SDL_SCANCODE_A);
	if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return '1' + static_cast<uint32_t>(sc - SDL_SCANCODE_1);
	if (sc == SDL_SCANCODE_0) return '0';
	for (const OemKey& o : kOemKeys)
		if (o.pos == sc) return o.vk;
	return 0;
}

// The key for a VK the game posted itself: the one that types the VK's US
// character on the current layout, else the VK's US position.
SDL_Scancode scancode_for_vk(uint32_t vk) {
	SDL_Keycode us = SDLK_UNKNOWN;
	SDL_Scancode pos = SDL_SCANCODE_UNKNOWN;
	if (vk >= 'A' && vk <= 'Z') {
		us = vk + 32;
		pos = static_cast<SDL_Scancode>(SDL_SCANCODE_A + (vk - 'A'));
	} else if (vk >= '1' && vk <= '9') {
		us = vk;
		pos = static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (vk - '1'));
	} else if (vk == '0') {
		us = vk;
		pos = SDL_SCANCODE_0;
	} else {
		for (const OemKey& o : kOemKeys)
			if (o.vk == vk) {
				us = o.us;
				pos = o.pos;
				break;
			}
	}
	const SDL_Scancode sc = us != SDLK_UNKNOWN ? SDL_GetScancodeFromKey(us, nullptr) : SDL_SCANCODE_UNKNOWN;
	return sc != SDL_SCANCODE_UNKNOWN ? sc : pos;
}

// The character (code page 1252) TranslateMessage makes of a key down, 0 for none.
uint32_t char_for(uint32_t vk, SDL_Scancode sc, SDL_Keymod mod) {
	const bool ctrl = mod & SDL_KMOD_CTRL, alt = mod & SDL_KMOD_ALT;
	switch (vk) {
	case 0x08: case 0x09: case 0x0D: case 0x1B: return vk; // backspace, tab, return, escape
	case 0x20: return ' ';
	}
	if (vk >= 0x60 && vk <= 0x69) return '0' + (vk - 0x60);
	if (ctrl && !alt) return vk >= 'A' && vk <= 'Z' ? vk - 'A' + 1 : 0;
	const SDL_Keycode k = SDL_GetKeyFromScancode(sc, mod & (SDL_KMOD_SHIFT | SDL_KMOD_CAPS | SDL_KMOD_MODE), false);
	// Delete (0x7F) types nothing on Windows.
	if (k < 0x20 || k == SDLK_DELETE || (k & SDLK_SCANCODE_MASK)) return 0;
	uint32_t ch = static_cast<uint32_t>(k);
	if ((mod & SDL_KMOD_CAPS) && ch >= 'a' && ch <= 'z' && !(mod & SDL_KMOD_SHIFT)) ch -= 32;
	return platform::cp1252::from_unicode(ch).value_or(0);
}

void on_key(const SDL_KeyboardEvent& e) {
	bool ext = false;
	uint32_t vk = vk_from_sdl(e, &ext);
	if (!vk) return;
	const bool down = e.down;
	const bool alt = (e.mod & SDL_KMOD_ALT) || vk == 0xA4 || vk == 0xA5;
	// Windows reports generic VK codes for modifiers in messages.
	uint32_t msg_vk = vk;
	if (vk == 0xA0 || vk == 0xA1) msg_vk = 0x10;
	else if (vk == 0xA2 || vk == 0xA3) msg_vk = 0x11;
	else if (vk == 0xA4 || vk == 0xA5) msg_vk = 0x12;
	const bool was_down = g_async_keys[vk] & 0x80;
	g_async_keys[vk] = down ? 0x80 : 0;
	if (msg_vk != vk) {
		const uint32_t l = msg_vk == 0x10 ? 0xA0 : (msg_vk == 0x11 ? 0xA2 : 0xA4);
		g_async_keys[msg_vk] = (g_async_keys[l] | g_async_keys[l + 1]) & 0x80;
	}
	Msg m;
	const bool sys = (alt && !(e.mod & SDL_KMOD_CTRL)) || vk == 0x79; // F10
	m.message = down ? (sys ? WM_SYSKEYDOWN : WM_KEYDOWN) : (sys ? WM_SYSKEYUP : WM_KEYUP);
	m.wparam = msg_vk;
	const uint32_t scan = static_cast<uint32_t>(e.raw) & 0xFF;
	m.lparam = 1 | (scan << 16) | (ext ? 1u << 24 : 0) | (alt ? 1u << 29 : 0);
	if (!down) m.lparam |= 0xC0000000u;
	else if (was_down) m.lparam |= 0x40000000u;
	if (down) {
		m.scancode = e.scancode;
		m.mod = e.mod;
	}
	enqueue_input(m);
}

void on_button(const SDL_MouseButtonEvent& e, uint8_t from = kFromMouse) {
	int32_t sx, sy;
	display::window_to_screen(e.x, e.y, &sx, &sy);
	g_mouse_x = sx;
	g_mouse_y = sy;
	uint32_t vk, down_msg, up_msg, dbl_msg;
	switch (e.button) {
	case SDL_BUTTON_LEFT: vk = 1; down_msg = WM_LBUTTONDOWN; up_msg = WM_LBUTTONUP; dbl_msg = WM_LBUTTONDBLCLK; break;
	case SDL_BUTTON_RIGHT: vk = 2; down_msg = WM_RBUTTONDOWN; up_msg = WM_RBUTTONUP; dbl_msg = WM_RBUTTONDBLCLK; break;
	case SDL_BUTTON_MIDDLE: vk = 4; down_msg = WM_MBUTTONDOWN; up_msg = WM_MBUTTONUP; dbl_msg = WM_MBUTTONDBLCLK; break;
	default: return;
	}
	const uint8_t held = g_button_holders[vk];
	g_button_holders[vk] = e.down ? held | from : held & ~from;
	if ((held != 0) == (g_button_holders[vk] != 0)) return; // the other input holds it too
	g_async_keys[vk] = e.down ? 0x80 : 0;
	auto w = win(g_main);
	if (!w) return;
	Msg m;
	if (e.down) {
		const uint32_t t = tick_count();
		const bool dbl = (w->cls->style & CS_DBLCLKS) && g_last_click_msg == down_msg && t - g_last_click_time <= 500 &&
		                 std::abs(sx - g_last_click_x) <= 2 && std::abs(sy - g_last_click_y) <= 2;
		m.message = dbl ? dbl_msg : down_msg;
		g_last_click_msg = dbl ? 0 : down_msg;
		g_last_click_time = t;
		g_last_click_x = sx;
		g_last_click_y = sy;
	} else {
		m.message = up_msg;
	}
	m.wparam = key_mask();
	m.lparam = lparam_xy(sx - w->x, sy - w->y);
	enqueue_input(m);
}

void on_motion(const SDL_MouseMotionEvent& e) {
	int32_t sx, sy;
	display::window_to_screen(e.x, e.y, &sx, &sy);
	g_mouse_x = sx;
	g_mouse_y = sy;
	auto w = win(g_main);
	if (!w) return;
	Msg m;
	m.message = WM_MOUSEMOVE;
	m.wparam = key_mask();
	m.lparam = lparam_xy(sx - w->x, sy - w->y);
	enqueue_input(m);
}

void on_wheel(const SDL_MouseWheelEvent& e) {
	g_wheel_accum += e.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.y : e.y;
	const int notches = static_cast<int>(g_wheel_accum);
	if (!notches) return;
	g_wheel_accum -= static_cast<float>(notches);
	Msg m;
	m.message = WM_MOUSEWHEEL;
	m.wparam = (static_cast<uint32_t>(static_cast<uint16_t>(static_cast<int16_t>(notches * 120))) << 16) | key_mask();
	m.lparam = lparam_xy(g_mouse_x, g_mouse_y); // screen coordinates
	enqueue_input(m);
}

// Touch and pen input, as the mouse platform/touch.h makes of it. SDL's own
// mouse made of touches is off, so the overlay sees this one here.
void touch_mouse(const std::vector<SDL_Event>& evs) {
	for (const SDL_Event& e : evs) {
		if (overlay::handle_event(e)) continue;
		if (e.type == SDL_EVENT_MOUSE_MOTION) on_motion(e.motion);
		else on_button(e.button, kFromTouch);
	}
}

// When a touch event happened, on hle::clock: a stall in the game's pumping
// must not make a quick tap a long press, nor a long press a tap. In
// deterministic mode the virtual clock's now, so that host timing stays out of
// the session (scripted touches are handled as they are pushed).
uint64_t touch_event_us(const SDL_Event& ev) {
	const uint64_t now = clock::now_us();
	if (clock::deterministic() || !ev.common.timestamp) return now;
	const uint64_t host = SDL_GetTicksNS();
	const uint64_t age = host > ev.common.timestamp ? (host - ev.common.timestamp) / 1000 : 0;
	return now > age ? now - age : 0;
}

void touch_tick() {
	if (platform::touch::deadline_us() == UINT64_MAX) return;
	// A touch event SDL left for its next poll cycle may have come before the
	// deadline (a lift that makes this a tap): it decides at its own time first.
	if (SDL_HasEvents(SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_CANCELED)) return;
	std::vector<SDL_Event> out;
	platform::touch::tick(clock::now_us(), out);
	touch_mouse(out);
}

void on_focus(bool gained, bool host = true) {
	// Every gain: on Wayland the lock keys' state only arrives once focused.
	if (gained && host) sync_lock_keys();
	if (gained == g_focus) return;
	g_focus = gained;
	if (!gained) {
		std::vector<SDL_Event> out;
		platform::touch::cancel(out); // its buttons come up as the game knows them, then all are forgotten
		touch_mouse(out);
		std::memset(g_async_keys, 0, sizeof g_async_keys); // keys released elsewhere never come up here
		std::memset(g_button_holders, 0, sizeof g_button_holders);
	}
	g_sent.emplace_back(WM_ACTIVATEAPP, gained ? 1 : 0);
	g_sent.emplace_back(WM_ACTIVATE, gained ? 1 : 0);
}

// F12: a screenshot in the Conquests folder (the overlay's, if there is one).
void save_screenshot() {
	std::string guest;
	for (int n = 1;; ++n) {
		char name[32];
		std::snprintf(name, sizeof name, "\\Conquests\\civ3-%04d.png", n);
		guest = std::string(platform::vfs::kInstallRoot) + name;
		std::error_code ec;
		if (!std::filesystem::exists(platform::vfs::to_host(guest).value(), ec)) break;
	}
	const std::filesystem::path host = platform::vfs::to_host_write(guest, false).value();
	if (autotest::save_screenshot(host.string())) platform::vfs::written(guest); // it reports failures itself
}

// A watched session (clock::watching) takes its input from its script alone,
// so it stays the session it replays.
bool host_input(const SDL_Event& ev) {
	switch (ev.type) {
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP: return ev.key.which != autotest::kScriptDevice;
	case SDL_EVENT_MOUSE_MOTION: return ev.motion.which != autotest::kScriptDevice;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP: return ev.button.which != autotest::kScriptDevice;
	case SDL_EVENT_MOUSE_WHEEL: return ev.wheel.which != autotest::kScriptDevice;
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
	case SDL_EVENT_WINDOW_FOCUS_LOST: return true;
	case SDL_EVENT_FINGER_DOWN:
	case SDL_EVENT_FINGER_MOTION:
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED: return ev.tfinger.touchID != autotest::kScriptDevice;
	default: return false;
	}
}

void handle_event(const SDL_Event& in) {
	SDL_Event ev = in;
	if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) platform::keyboard::translate(ev.key);
	if (display::handle_event(ev)) return; // Alt+Enter
	if (overlay::handle_event(ev)) return;
	if (clock::watching() && host_input(ev)) return;
	switch (ev.type) {
	case SDL_EVENT_KEY_DOWN:
		if (ev.key.key == SDLK_F12) { // the screenshot key never reaches the game
			if (!ev.key.repeat) save_screenshot();
			break;
		}
		on_key(ev.key);
		break;
	case SDL_EVENT_KEY_UP:
		if (ev.key.key == SDLK_F12) break;
		on_key(ev.key);
		break;
	case SDL_EVENT_MOUSE_MOTION: on_motion(ev.motion); break;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP: on_button(ev.button); break;
	case SDL_EVENT_MOUSE_WHEEL: on_wheel(ev.wheel); break;
	case SDL_EVENT_WINDOW_FOCUS_GAINED: on_focus(true); break;
	case SDL_EVENT_WINDOW_FOCUS_LOST: on_focus(false); break;
	case SDL_EVENT_WINDOW_RESIZED:
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
	case SDL_EVENT_WINDOW_EXPOSED: display::present(true); break;
	case SDL_EVENT_QUIT:
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
		RC_INFO("window closed; exiting");
		rc::process_exit(0);
	default:
		if (platform::touch::is_input(ev)) {
			std::vector<SDL_Event> out;
			platform::touch::handle(ev, touch_event_us(ev), out);
			touch_mouse(out);
		}
		break;
	}
}

// Processes host events: input, focus and window changes are recorded, and
// due timers and script steps run. No window procedure is called from here.
void pump_host_events() {
	if (!display::ready()) return;
	timers::run_due();
	snd::advance_virtual_time();
	autotest::tick();
	SDL_Event ev;
	while (SDL_PollEvent(&ev)) handle_event(ev);
	touch_tick();
}

// --------------------------------------------------------------- queues

bool in_range(uint32_t msg, uint32_t lo, uint32_t hi) { return (lo == 0 && hi == 0) || (msg >= lo && msg <= hi); }

bool matches(const Msg& m, uint32_t hwnd, uint32_t lo, uint32_t hi) {
	return (!hwnd || m.hwnd == hwnd) && in_range(m.message, lo, hi);
}

// Finds the next message for the calling thread, in Windows priority order:
// posted messages, input, WM_PAINT, WM_TIMER.
bool find_message(uint32_t tid, uint32_t hwnd, uint32_t lo, uint32_t hi, bool remove, Msg* out) {
	std::lock_guard lk(g_lock);
	Queue& q = g_queues[tid];
	for (auto* dq : {&q.posted, &q.input}) {
		for (auto it = dq->begin(); it != dq->end(); ++it) {
			if (!matches(*it, hwnd, lo, hi)) continue;
			*out = *it;
			if (dq == &q.posted) {
				// The poster may be another thread; jgl never reads pt.
				out->ptx = g_mouse_x;
				out->pty = g_mouse_y;
			}
			if (remove) {
				if (dq == &q.input) apply_key_state(*it);
				dq->erase(it);
			}
			return true;
		}
	}
	if (in_range(WM_PAINT, lo, hi)) {
		for (auto& [h, w] : g_windows) {
			if (w->destroyed || !w->has_update || w->owner_tid != tid || !w->visible) continue;
			if (hwnd && h != hwnd) continue;
			*out = Msg{h, WM_PAINT, 0, 0, tick_count(), g_mouse_x, g_mouse_y};
			return true; // WM_PAINT stays until the window is validated
		}
	}
	if (in_range(WM_TIMER, lo, hi)) {
		const uint64_t t = ticks_ms();
		for (auto& tm : g_timers) {
			if (tm.tid != tid || tm.due > t) continue;
			if (hwnd && tm.hwnd != hwnd) continue;
			*out = Msg{tm.hwnd, WM_TIMER, tm.id, tm.proc, tick_count(), g_mouse_x, g_mouse_y};
			if (remove) tm.due = t + std::max<uint32_t>(tm.period, 10);
			return true;
		}
	}
	return false;
}

uint64_t next_timer_due(uint32_t tid) {
	std::lock_guard lk(g_lock);
	uint64_t due = UINT64_MAX;
	for (auto& tm : g_timers)
		if (tm.tid == tid) due = std::min(due, tm.due);
	return due;
}

void write_msg(uint32_t p, const Msg& m) {
	wr32(p, m.hwnd);
	wr32(p + 4, m.message);
	wr32(p + 8, m.wparam);
	wr32(p + 12, m.lparam);
	wr32(p + 16, m.time);
	wr32(p + 20, static_cast<uint32_t>(m.ptx));
	wr32(p + 24, static_cast<uint32_t>(m.pty));
}

// Blocks the main thread until a message may be available.
void wait_for_input(const rc::Cpu& c, uint32_t tid) {
	autotest::wait_begin(c);
	if (clock::deterministic()) {
		// Nothing to do until the next timer or scripted input: jump there.
		const uint64_t now = clock::now_us();
		uint64_t next = now + 16000;
		const uint64_t user_due = next_timer_due(tid);
		if (user_due != UINT64_MAX) next = std::min(next, user_due * 1000);
		next = std::min({next, timers::next_due_us(), autotest::next_due_us(), platform::touch::deadline_us()});
		clock::advance_us(next > now ? next - now : 1000);
		pump_host_events();
		display::present();
		autotest::wait_end();
		return;
	}
	display::present();
	const uint64_t t = ticks_ms(), due = next_timer_due(tid);
	int32_t wait = due <= t ? 0 : static_cast<int32_t>(std::min<uint64_t>(due - t, 16));
	// A long press comes due with the finger still, so with no event to wake for.
	if (const uint64_t touch_due = platform::touch::deadline_us(); touch_due != UINT64_MAX) {
		const uint64_t now = clock::now_us();
		wait = std::min<int32_t>(wait, touch_due <= now ? 0 : static_cast<int32_t>((touch_due - now + 999) / 1000));
	}
	SDL_Event ev;
	if (SDL_WaitEventTimeout(&ev, wait)) {
		handle_event(ev);
		pump_host_events();
	} else {
		touch_tick();
	}
	display::present();
	autotest::wait_end();
}

// The main menu waits for input by polling PeekMessage back to back, about a
// quarter of a million times a second. Windows makes an empty poll cheap; here
// each one pumps the host's events and presents, and the loop keeps a core
// busy. An empty poll for input that comes within kSpinUs of the previous
// one, so with no work in between, first waits a millisecond for host events.
// Loops that work between polls are left alone (AI turns poll for other
// messages anyway). Returns whether a host event arrived, so the caller can
// look for a message again.
constexpr uint64_t kSpinUs = 100;
thread_local uint64_t g_last_empty_poll_us = 0;

bool pace_empty_poll() {
	if (clock::deterministic() || clock::now_us() - g_last_empty_poll_us >= kSpinUs) return false;
	SDL_Event ev;
	if (!SDL_WaitEventTimeout(&ev, 1)) return false;
	handle_event(ev);
	pump_host_events();
	deliver_sent();
	return true;
}

} // namespace

// ------------------------------------------------------- public helpers

uint32_t cursor_id() {
	return g_cursor_count >= 0 && g_cursor ? g_cursor - 0x00CC0000 : 0;
}

// A watched replay keeps its lock keys, independent of the watcher's keyboard.
void queue_focus(bool gained) { on_focus(gained, false); }

bool window_info(uint32_t hwnd, WindowInfo* out) {
	auto w = win(hwnd);
	if (!w) return false;
	*out = {w->x, w->y, w->w, w->h, w->visible, w->owner_tid};
	return true;
}

// --------------------------------------------------------------- classes

namespace {

uint32_t register_class(std::string name, uint32_t style, uint32_t procedure, uint32_t brush, uint32_t icon) {
	auto cls = std::make_shared<WndClass>();
	cls->style = style;
	cls->wndproc = procedure;
	cls->brush = brush;
	cls->icon = icon;
	cls->name = std::move(name);
	std::lock_guard lk(g_lock);
	g_classes[platform::cp1252::to_lower(cls->name)] = cls;
	return 0xC000 + static_cast<uint32_t>(g_classes.size());
}

std::string class_name(uint32_t p) { return p < 0x10000 ? "#" + std::to_string(p) : cstr(p); }

} // namespace

HLE_API("user32", RegisterClassA, 1) {
	const uint32_t p = A(0);
	return register_class(class_name(rd32(p + 36)), rd32(p), rd32(p + 4), rd32(p + 28), rd32(p + 20));
}

HLE_API("user32", UnregisterClassA, 2) { return platform::window::unregister(c, A(0), A(1)) ? 1 : 0; }

// ---------------------------------------------------------------- windows

namespace {

uint32_t create_window(uint32_t exstyle, uint32_t cls_p, uint32_t title_p, uint32_t style, int32_t x, int32_t y,
                       int32_t w, int32_t h, uint32_t parent, uint32_t menu, uint32_t instance, uint32_t param) {
	const std::string cname = class_name(cls_p);
	std::shared_ptr<WndClass> cls;
	{
		std::lock_guard lk(g_lock);
		auto it = g_classes.find(platform::cp1252::to_lower(cname));
		if (it != g_classes.end()) cls = it->second;
	}
	if (!cls) {
		// Built-in classes (the game creates an invisible LISTBOX).
		cls = std::make_shared<WndClass>();
		cls->name = cname;
		cls->system = true;
	}
	auto wnd = std::make_shared<Window>();
	wnd->cls = cls;
	wnd->instance = instance;
	wnd->x = x == static_cast<int32_t>(0x80000000) ? 0 : x;
	wnd->y = y == static_cast<int32_t>(0x80000000) ? 0 : y;
	wnd->w = w == static_cast<int32_t>(0x80000000) ? 640 : w;
	wnd->h = h == static_cast<int32_t>(0x80000000) ? 480 : h;
	const std::string title = title_p ? cstr(title_p) : "";
	wnd->owner_tid = rc::current_thread_id();
	{
		std::lock_guard lk(g_lock);
		wnd->hwnd = g_next_hwnd;
		g_next_hwnd += 2;
		g_windows[wnd->hwnd] = wnd;
		if (!g_main && !cls->system && !parent) g_main = wnd->hwnd;
	}
	const uint32_t hwnd = wnd->hwnd;
	RC_INFO("CreateWindowExA(class '%s', '%s', %dx%d at %d,%d) -> %08x", cname.c_str(), title.c_str(), wnd->w,
	        wnd->h, wnd->x, wnd->y, hwnd);
	if (hwnd == g_main) {
		display::init();
		display::set_title(title.c_str());
		// Not the watcher's Num Lock: a headless run has none on.
		if (!clock::watching()) sync_lock_keys();
	}
	// CREATESTRUCTA for WM_NCCREATE/WM_CREATE.
	const uint32_t cs = galloc(48);
	wr32(cs + 0, param);
	wr32(cs + 4, instance);
	wr32(cs + 8, menu);
	wr32(cs + 12, parent);
	wr32(cs + 16, static_cast<uint32_t>(wnd->h));
	wr32(cs + 20, static_cast<uint32_t>(wnd->w));
	wr32(cs + 24, static_cast<uint32_t>(wnd->y));
	wr32(cs + 28, static_cast<uint32_t>(wnd->x));
	wr32(cs + 32, style);
	wr32(cs + 36, title_p);
	wr32(cs + 40, cls_p);
	wr32(cs + 44, exstyle);
	if (!send(hwnd, WM_NCCREATE, 0, cs)) {
		gfree(cs);
		return 0;
	}
	if (static_cast<int32_t>(send(hwnd, WM_CREATE, 0, cs)) == -1) {
		gfree(cs);
		return 0;
	}
	gfree(cs);
	send(hwnd, WM_SIZE, 0, lparam_xy(wnd->w, wnd->h));
	send(hwnd, WM_MOVE, 0, lparam_xy(wnd->x, wnd->y));
	if (style & WS_VISIBLE) {
		wnd->visible = true;
		invalidate(*wnd, nullptr, true);
	}
	return hwnd;
}

uint32_t load_icon(uint32_t id) { return 0x00CD0000 + (id & 0xFFFF); }

} // namespace

HLE_API("user32", CreateWindowExA, 12) {
	return create_window(A(0), A(1), A(2), A(3), static_cast<int32_t>(A(4)), static_cast<int32_t>(A(5)),
	                     static_cast<int32_t>(A(6)), static_cast<int32_t>(A(7)), A(8), A(9), A(10), A(11));
}

HLE_API("user32", DestroyWindow, 1) { return platform::window::destroy(c, A(0)) ? 1 : 0; }

HLE_API("user32", ShowWindow, 2) { return platform::window::show(c, A(0), static_cast<platform::window::Show>(A(1))) ? 1 : 0; }

HLE_API("user32", SetWindowPos, 7) {
	return platform::window::place(c, A(0), static_cast<int32_t>(A(2)), static_cast<int32_t>(A(3)),
	                               static_cast<int32_t>(A(4)), static_cast<int32_t>(A(5)), A(6))
	           ? 1
	           : 0;
}

HLE_API("user32", GetWindowRect, 2) {
	const std::optional<Rect> r = platform::window::frame(c, A(0));
	if (!r) return 0;
	gdi::write_rect(A(1), *r);
	return 1;
}

HLE_API("user32", GetWindowLongA, 2) {
	// The game only asks for GWL_HINSTANCE (of the focus window).
	const int32_t index = static_cast<int32_t>(A(1));
	if (index != -6) rc::fatal("GetWindowLongA(%d) not implemented", index);
	auto w = win(A(0));
	return w ? w->instance : 0;
}

HLE_API("user32", GetFocus, 0) { return g_focus ? g_main : 0; }
uint32_t foreground_window() { return g_focus ? g_main : 0; }
HLE_API("user32", GetForegroundWindow, 0) { return platform::input::foreground_window(c); }
HLE_API("user32", GetActiveWindow, 0) { return g_focus ? g_main : 0; }
HLE_API("user32", GetLastActivePopup, 1) { return A(0); }

namespace {
uint32_t def_window_proc(uint32_t hwnd, uint32_t msg, uint32_t wp, uint32_t lp) {
	auto w = win(hwnd);
	switch (msg) {
	case WM_NCCREATE: return 1;
	case WM_CLOSE:
		if (w) destroy_window(*w);
		return 0;
	case WM_ERASEBKGND: {
		if (!w) return 0;
		auto brush = gdi::get<gdi::Brush>(w->cls->brush);
		if (!brush) return 0;
		auto dc = gdi::get<gdi::DC>(gdi::window_dc(hwnd));
		gdi::Surface s;
		if (!dc || !gdi::surface_of(*dc, &s)) return 0;
		const uint32_t c = gdi::colorref_to_rgb(brush->color);
		const Rect r = (w->has_update ? w->update : Rect{0, 0, w->w, w->h}).intersect(s.clip);
		for (int32_t y = r.top; y < r.bottom; ++y)
			for (int32_t x = r.left; x < r.right; ++x) gdi::write_pixel(s, x, y, c);
		gdi::screen_damage(s, r);
		return 1;
	}
	case WM_PAINT: {
		if (w) {
			w->has_update = false;
			w->erase = false;
		}
		return 0;
	}
	case WM_NCHITTEST: return 1; // HTCLIENT
	case WM_SYSCOMMAND:
		if ((wp & 0xFFF0) == 0xF060) return send(hwnd, WM_CLOSE, 0, 0); // SC_CLOSE
		return 0;
	case WM_NCACTIVATE: return 1;
	default: return 0;
	}
}
} // namespace

HLE_API("user32", DefWindowProcA, 4) { return platform::window::default_procedure(c, A(0), A(1), A(2), A(3)); }

// ------------------------------------------------------------ painting

HLE_API("user32", GetDC, 1) { return win(A(0)) ? gdi::window_dc(A(0)) : 0; }

HLE_API("user32", ReleaseDC, 2) { return 1; }

HLE_API("user32", BeginPaint, 2) {
	const uint32_t ps = A(1);
	const platform::window::Paint paint = platform::window::begin_paint(c, A(0));
	if (!paint.dc) return 0;
	std::memset(gw(ps, 64), 0, 64);
	wr32(ps, paint.dc);
	wr32(ps + 4, paint.erase ? 1 : 0);
	gdi::write_rect(ps + 8, paint.area);
	return paint.dc;
}

HLE_API("user32", EndPaint, 2) {
	platform::window::end_paint(c, A(0), rd32(A(1)));
	return 1;
}

HLE_API("user32", InvalidateRect, 3) {
	const Rect r = A(1) ? gdi::read_rect(A(1)) : Rect{};
	return platform::window::invalidate(c, A(0), A(1) ? &r : nullptr, A(2) != 0) ? 1 : 0;
}

// ------------------------------------------------------------ messages

namespace {

Msg msg_of(const platform::window::Message& m) { return Msg{m.window, m.message, m.wparam, m.lparam, m.time, m.x, m.y}; }
platform::window::Message message_of(const Msg& m) { return {m.hwnd, m.message, m.wparam, m.lparam, m.time, m.ptx, m.pty}; }

platform::window::Message read_msg(uint32_t p) {
	return {rd32(p), rd32(p + 4), rd32(p + 8), rd32(p + 12), rd32(p + 16), static_cast<int32_t>(rd32(p + 20)),
	        static_cast<int32_t>(rd32(p + 24))};
}

} // namespace

HLE_API("user32", PeekMessageA, 5) {
	platform::window::Message m;
	if (!platform::window::peek(c, m, A(1), A(2), A(3), A(4) & PM_REMOVE)) return 0;
	write_msg(A(0), msg_of(m));
	return 1;
}

HLE_API("user32", WaitMessage, 0) { return platform::window::wait(c) ? 1 : 0; }

HLE_API("user32", TranslateMessage, 1) { return platform::window::translate(c, read_msg(A(0))) ? 1 : 0; }

HLE_API("user32", DispatchMessageA, 1) { return platform::window::dispatch(c, read_msg(A(0))); }

bool post_to_window(uint32_t hwnd, uint32_t message, uint32_t wparam, uint32_t lparam) {
	// jgl broadcasts WM_FONTCHANGE after each of its 296 AddFontResourceA calls; no window cares.
	if (hwnd == HWND_BROADCAST) return true;
	auto w = win(hwnd);
	if (!w) return 0;
	post_message(*w, message, wparam, lparam);
	return true;
}

HLE_API("user32", PostMessageA, 4) { return platform::timer::post(c, A(0), A(1), A(2), A(3)); }

// --------------------------------------------------------------- timers

uint32_t start_message_timer(uint32_t hwnd, uint32_t id, uint32_t period, uint32_t proc) {
	std::lock_guard lk(g_lock);
	uint32_t tid = rc::current_thread_id();
	if (auto w = win(hwnd)) tid = w->owner_tid;
	const uint32_t real_id = hwnd ? id : g_next_timer_id++;
	for (auto& t : g_timers) {
		if (t.hwnd == hwnd && t.id == real_id) {
			t.period = period;
			t.proc = proc;
			t.due = ticks_ms() + period;
			return real_id ? real_id : 1;
		}
	}
	g_timers.push_back(Timer{hwnd, real_id, period, proc, tid, ticks_ms() + period});
	wake();
	return real_id ? real_id : 1;
}

bool cancel_message_timer(uint32_t hwnd, uint32_t id) {
	std::lock_guard lk(g_lock);
	const auto n = g_timers.size();
	g_timers.erase(std::remove_if(g_timers.begin(), g_timers.end(),
	                              [&](const Timer& t) { return t.hwnd == hwnd && t.id == id; }),
	               g_timers.end());
	return n != g_timers.size();
}

HLE_API("user32", SetTimer, 4) { return platform::timer::start_message(c, A(0), A(1), A(2), A(3)); }
HLE_API("user32", KillTimer, 2) { return platform::timer::cancel_message(c, A(0), A(1)); }

// ---------------------------------------------------------------- input

HLE_API("user32", GetKeyState, 1) {
	const uint8_t s = g_keys[A(0) & 0xFF];
	return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>((s & 0x80 ? 0xFF80 : 0) | (s & 1))));
}

uint32_t asynchronous_key_state(uint32_t key) {
	pump_host_events();
	return (g_async_keys[key & 0xFF] & 0x80) ? 0xFFFF8000u : 0;
}
HLE_API("user32", GetAsyncKeyState, 1) { return platform::input::asynchronous_key_state(c, A(0)); }

uint32_t virtual_key(uint32_t code, uint32_t type) {
	if (type == 2) { // MAPVK_VK_TO_CHAR
		if (code >= 'A' && code <= 'Z') return code;
		if (code >= '0' && code <= '9') return code;
		switch (code) {
		case 0x20: return ' ';
		case 0xBA: return ';';
		case 0xBB: return '=';
		case 0xBC: return ',';
		case 0xBD: return '-';
		case 0xBE: return '.';
		case 0xBF: return '/';
		case 0xC0: return '`';
		case 0xDB: return '[';
		case 0xDC: return '\\';
		case 0xDD: return ']';
		case 0xDE: return '\'';
		case 0x08: return 8;
		case 0x09: return 9;
		case 0x0D: return 13;
		case 0x1B: return 27;
		}
		return 0;
	}
	return 0;
}

HLE_API("user32", MapVirtualKeyA, 2) { return platform::input::virtual_key(c, A(0), A(1)); }

HLE_API("user32", GetCursorPos, 1) {
	pump_host_events();
	wr32(A(0), static_cast<uint32_t>(g_mouse_x));
	wr32(A(0) + 4, static_cast<uint32_t>(g_mouse_y));
	return 1;
}

HLE_API("user32", ScreenToClient, 2) {
	auto w = win(A(0));
	if (!w) return 0;
	wr32(A(1), rd32(A(1)) - static_cast<uint32_t>(w->x));
	wr32(A(1) + 4, rd32(A(1) + 4) - static_cast<uint32_t>(w->y));
	return 1;
}

bool confine_cursor(uint32_t rectangle) {
	display::set_cursor_clip(rectangle != 0); // grabbed only while fullscreen
	return true;
}
HLE_API("user32", ClipCursor, 1) { return platform::input::confine_cursor(c, A(0)); }

HLE_API("user32", ReleaseCapture, 0) { return 1; }

// --------------------------------------------------------------- cursor

namespace {
SDL_Cursor* system_cursor(uint32_t id) {
	static std::map<uint32_t, SDL_Cursor*> cache;
	if (auto it = cache.find(id); it != cache.end()) return it->second;
	SDL_SystemCursor sc = SDL_SYSTEM_CURSOR_DEFAULT;
	switch (id) {
	case 32514: sc = SDL_SYSTEM_CURSOR_WAIT; break;     // IDC_WAIT
	case 32513: sc = SDL_SYSTEM_CURSOR_TEXT; break;     // IDC_IBEAM
	case 32515: sc = SDL_SYSTEM_CURSOR_CROSSHAIR; break;
	case 32642: sc = SDL_SYSTEM_CURSOR_NWSE_RESIZE; break;
	case 32643: sc = SDL_SYSTEM_CURSOR_NESW_RESIZE; break;
	case 32644: sc = SDL_SYSTEM_CURSOR_EW_RESIZE; break;
	case 32645: sc = SDL_SYSTEM_CURSOR_NS_RESIZE; break;
	case 32648: sc = SDL_SYSTEM_CURSOR_NOT_ALLOWED; break;
	case 32649: sc = SDL_SYSTEM_CURSOR_POINTER; break;
	case 32650: sc = SDL_SYSTEM_CURSOR_PROGRESS; break;
	}
	return cache[id] = SDL_CreateSystemCursor(sc);
}

void update_cursor() {
	if (!display::ready()) return;
	const bool visible = g_cursor_count >= 0 && g_cursor != 0;
	if (visible) {
		if (SDL_Cursor* c = system_cursor(g_cursor - 0x00CC0000)) SDL_SetCursor(c);
	}
	display::set_cursor_visible(visible);
}
} // namespace

// System cursors only (hInstance NULL); encode the IDC_ id in the handle.
uint32_t load_cursor(uint32_t, uint32_t name) { return 0x00CC0000 + (name < 0x10000 ? name : 32512); }
HLE_API("user32", LoadCursorA, 2) { return platform::input::load_cursor(c, A(0), A(1)); }

uint32_t set_cursor(uint32_t cursor) {
	const uint32_t prev = g_cursor;
	g_cursor = cursor;
	update_cursor();
	return prev;
}
HLE_API("user32", SetCursor, 1) { return platform::input::set_cursor(c, A(0)); }

HLE_API("user32", GetCursor, 0) { return g_cursor; }

int32_t show_cursor(bool visible) {
	g_cursor_count += visible ? 1 : -1;
	update_cursor();
	return g_cursor_count;
}
HLE_API("user32", ShowCursor, 1) { return static_cast<uint32_t>(platform::input::show_cursor(c, A(0) != 0)); }

HLE_API("user32", LoadIconA, 2) { return load_icon(A(1)); }

// ------------------------------------------------------------- metrics

uint32_t metric(uint32_t index) {
	// The game reads the screen size before it creates its window.
	if (!display::ready() && (index == 0 || index == 1)) display::init();
	switch (index) {
	case 0: return display::current_mode().width;  // SM_CXSCREEN
	case 1: return display::current_mode().height; // SM_CYSCREEN
	case 3: return 17;                             // SM_CYHSCROLL
	case 13: case 14: return 32;                   // SM_CXCURSOR / SM_CYCURSOR
	case 23: return 0;                             // SM_SWAPBUTTON
	}
	rc::fatal("GetSystemMetrics(%u) not implemented", index);
}

HLE_API("user32", GetSystemMetrics, 1) { return platform::input::metric(c, A(0)); }

// ---------------------------------------------------- display settings

namespace {
// sizeof(DEVMODEA): 156; 148 in headers before Windows 2000 (without the
// panning fields), which jgl.dll (2004) uses; and 124 in those of Windows 95
// and NT 4.0, which end at dmDisplayFrequency. Windows accepts each.
constexpr uint16_t kDevModeSize = 156, kDevModeSizeOld = 148, kDevModeSizeNt4 = 124;
// The fields up to dmDisplayFrequency, all that is filled in here.
constexpr uint32_t kDevModeFilled = kDevModeSizeNt4;

bool declares_devmode(uint16_t size) {
	return size == kDevModeSize || size == kDevModeSizeOld || size == kDevModeSizeNt4;
}

// Writes no further than the size the caller declares, and where it declares
// none of a DEVMODEA's, the fields to dmDisplayFrequency, declaring that
// much: so no later write covers more than the record held. jgl.dll saves
// the current mode into a 148-byte DEVMODEA without setting dmSize (graphsy
// slot 0x6c, at its +0x98), and the screen width and height it reports to the
// exe follow it in its object: declaring 156 there had the second save write
// them over with the panning fields' zeros.
void write_devmode(uint32_t p, const display::Mode& m) {
	const uint16_t declared = rd16(p + 36);
	const uint32_t n = declares_devmode(declared) ? declared : kDevModeFilled;
	std::memset(gw(p, n), 0, n);
	rc::write_cstr(p, "Civ3 Remaster Display");
	wr16(p + 32, 0x0401);
	wr16(p + 36, static_cast<uint16_t>(n));
	wr32(p + 40, 0x5C0000); // DM_BITSPERPEL|DM_PELSWIDTH|DM_PELSHEIGHT|DM_DISPLAYFREQUENCY
	wr32(p + 104, m.bpp);
	wr32(p + 108, m.width);
	wr32(p + 112, m.height);
	wr32(p + 120, m.hz);
}
} // namespace

HLE_API("user32", EnumDisplaySettingsA, 3) {
	const uint32_t i = A(1), p = A(2);
	std::optional<platform::display::Mode> m;
	if (i == 0xFFFFFFFF) m = platform::display::current(c);      // ENUM_CURRENT_SETTINGS
	else if (i == 0xFFFFFFFE) m = platform::display::desktop(c); // ENUM_REGISTRY_SETTINGS
	else m = platform::display::offered(c, i);
	if (!m) return 0;
	platform::display::write_record(c, p, *m);
	return 1;
}

HLE_API("user32", ChangeDisplaySettingsA, 2) {
	const std::optional<platform::display::Mode> m = A(0) ? platform::display::read_record(c, A(0)) : std::nullopt;
	if (!m) {
		platform::display::restore(c);
		return 0;
	}
	return platform::display::set(c, *m) ? 0 : static_cast<uint32_t>(-2); // DISP_CHANGE_BADMODE
}

// ---------------------------------------------------------- message box

uint32_t message_box(uint32_t, uint32_t text_address, uint32_t caption_address, uint32_t style) {
	const std::string text = text_address ? cstr(text_address) : "", caption = caption_address ? cstr(caption_address) : "";
	RC_WARN("MessageBox \"%s\": %s", caption.c_str(), text.c_str());
	// Buttons of the MB_OK .. MB_CANCELTRYCONTINUE styles, with the IDs they return.
	static const std::vector<SDL_MessageBoxButtonData> kButtons[] = {
		{{0, 1, "OK"}},
		{{0, 1, "OK"}, {0, 2, "Cancel"}},
		{{0, 3, "Abort"}, {0, 4, "Retry"}, {0, 5, "Ignore"}},
		{{0, 6, "Yes"}, {0, 7, "No"}, {0, 2, "Cancel"}},
		{{0, 6, "Yes"}, {0, 7, "No"}},
		{{0, 4, "Retry"}, {0, 2, "Cancel"}},
		{{0, 2, "Cancel"}, {0, 10, "Try Again"}, {0, 11, "Continue"}},
	};
	const uint32_t type = style & 0xF, def = (style >> 8) & 0xF;
	if (type >= std::size(kButtons)) rc::fatal("MessageBoxA style %08x not implemented", style);
	std::vector<SDL_MessageBoxButtonData> buttons = kButtons[type];
	const int def_id = buttons[def < buttons.size() ? def : 0].buttonID;
	// Escape (and closing the box) picks Cancel, or OK in a box that has
	// nothing else; Windows offers neither in the other styles.
	int esc_id = def_id;
	for (auto& b : buttons) {
		if (b.buttonID == def_id) b.flags |= SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;
		if (b.buttonID == 2 || type == 0) {
			b.flags |= SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
			esc_id = b.buttonID;
		}
	}
	SDL_MessageBoxFlags flags = SDL_MESSAGEBOX_INFORMATION;
	if ((style & 0xF0) == 0x10) flags = SDL_MESSAGEBOX_ERROR;        // MB_ICONHAND
	else if ((style & 0xF0) == 0x30) flags = SDL_MESSAGEBOX_WARNING; // MB_ICONEXCLAMATION
	const SDL_MessageBoxData box{flags, display::window(), caption.c_str(), text.c_str(),
	                             static_cast<int>(buttons.size()), buttons.data(), nullptr};
	int id = -1;
	if (!SDL_ShowMessageBox(&box, &id)) {
		RC_WARN("cannot show the message box (%s); answering %d", SDL_GetError(), def_id);
		return static_cast<uint32_t>(def_id);
	}
	return static_cast<uint32_t>(id < 0 ? esc_id : id);
}

HLE_API("user32", MessageBoxA, 4) { return platform::dialog::message(c, A(0), A(1), A(2), A(3)); }

HLE_API("user32", MessageBeep, 1) { return 1; }

// jgl's debug CRT formats its "second chance assertion" report with this.
// Format language: printf's flags '-', '#' and '0', width, precision, the
// 'h' and 'l' size prefixes and the types c d i u x X s; at most 1023
// characters of output (Windows' 1024-byte buffer limit).
HLE_CDECL("user32", wsprintfA) {
	const std::string fmt = cstr(A(1));
	std::string out;
	int arg = 2;
	for (size_t i = 0; i < fmt.size(); ++i) {
		if (fmt[i] != '%') {
			out += fmt[i];
			continue;
		}
		std::string spec = "%";
		while (++i < fmt.size() && std::strchr("-#0123456789.", fmt[i])) spec += fmt[i];
		bool half = false;
		if (i < fmt.size() && (fmt[i] == 'h' || fmt[i] == 'l')) half = fmt[i++] == 'h';
		const char type = i < fmt.size() ? fmt[i] : '\0';
		spec += type;
		char buf[1100];
		switch (type) {
		case '%': out += '%'; continue;
		case 's': {
			const uint32_t s = A(arg++);
			std::snprintf(buf, sizeof buf, spec.c_str(), s ? cstr(s).c_str() : "(null)");
			break;
		}
		case 'c': std::snprintf(buf, sizeof buf, spec.c_str(), static_cast<int>(A(arg++) & 0xFF)); break;
		case 'd':
		case 'i': {
			const uint32_t v = A(arg++);
			std::snprintf(buf, sizeof buf, spec.c_str(), half ? static_cast<int16_t>(v) : static_cast<int32_t>(v));
			break;
		}
		case 'u':
		case 'x':
		case 'X': {
			const uint32_t v = A(arg++);
			std::snprintf(buf, sizeof buf, spec.c_str(), half ? static_cast<uint16_t>(v) : v);
			break;
		}
		default: rc::fatal("wsprintfA: unsupported format \"%s\"", fmt.c_str());
		}
		out += buf;
	}
	out.resize(std::min<size_t>(out.size(), 1023));
	rc::write_cstr(A(0), out);
	return static_cast<uint32_t>(out.size());
}

// ------------------------------------------------------------ clipboard
//
// The game only exchanges CF_TEXT, which is code page 1252; the host's
// clipboard is UTF-8.

HLE_API("user32", OpenClipboard, 1) { return 1; }
HLE_API("user32", CloseClipboard, 0) { return 1; }
HLE_API("user32", EmptyClipboard, 0) { return 1; }

HLE_API("user32", SetClipboardData, 2) {
	const uint32_t h = A(1);
	if (!SDL_SetClipboardText(platform::cp1252::to_utf8(rc::read_cstr(h, gsize(h))).c_str())) {
		RC_WARN("SetClipboardData: %s", SDL_GetError());
		return 0;
	}
	gfree(h); // the system owns the block once it is on the clipboard
	return h;
}

HLE_API("user32", GetClipboardData, 1) {
	// The previous text is the system's to free: the game copies it at once.
	gfree(g_clipboard);
	g_clipboard = 0;
	if (!SDL_HasClipboardText()) return 0;
	char* t = SDL_GetClipboardText();
	g_clipboard = gstrdup(platform::cp1252::from_utf8(t));
	SDL_free(t);
	return g_clipboard;
}

// ---------------------------------------------------------------- rects

HLE_API("user32", SetRectEmpty, 1) {
	gdi::write_rect(A(0), {});
	return 1;
}
HLE_API("user32", IsRectEmpty, 1) { return gdi::read_rect(A(0)).empty() ? 1 : 0; }
HLE_API("user32", EqualRect, 2) {
	const Rect a = gdi::read_rect(A(0)), b = gdi::read_rect(A(1));
	return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}
HLE_API("user32", IntersectRect, 3) {
	const Rect a = gdi::read_rect(A(1)), b = gdi::read_rect(A(2));
	const Rect r = a.intersect(b);
	gdi::write_rect(A(0), r);
	return r.empty() ? 0 : 1;
}
HLE_API("user32", UnionRect, 3) {
	const Rect a = gdi::read_rect(A(1)), b = gdi::read_rect(A(2));
	Rect r;
	if (a.empty()) r = b.empty() ? Rect{} : b;
	else if (b.empty()) r = a;
	else r = {std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom)};
	gdi::write_rect(A(0), r);
	return r.empty() ? 0 : 1;
}
HLE_API("user32", OffsetRect, 3) {
	Rect r = gdi::read_rect(A(0));
	const int32_t dx = static_cast<int32_t>(A(1)), dy = static_cast<int32_t>(A(2));
	r = {r.left + dx, r.top + dy, r.right + dx, r.bottom + dy};
	gdi::write_rect(A(0), r);
	return 1;
}
HLE_API("user32", InflateRect, 3) {
	Rect r = gdi::read_rect(A(0));
	const int32_t dx = static_cast<int32_t>(A(1)), dy = static_cast<int32_t>(A(2));
	r = {r.left - dx, r.top - dy, r.right + dx, r.bottom + dy};
	gdi::write_rect(A(0), r);
	return 1;
}
HLE_API("user32", PtInRect, 3) {
	const Rect r = gdi::read_rect(A(0));
	const int32_t x = static_cast<int32_t>(A(1)), y = static_cast<int32_t>(A(2));
	return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

#ifdef CIV3_SHADOW
std::string describe() {
	std::lock_guard lk(g_lock);
	std::string out;
	char b[192];
	for (const auto& [h, w] : g_windows) {
		std::snprintf(b, sizeof b, "window %08x %d,%d %dx%d visible %d destroyed %d update %d (%d,%d)-(%d,%d) erase %d\n", h,
		              w->x, w->y, w->w, w->h, w->visible, w->destroyed, w->has_update, w->update.left, w->update.top,
		              w->update.right, w->update.bottom, w->erase);
		out += b;
	}
	for (const auto& [tid, q] : g_queues)
		for (const auto* dq : {&q.posted, &q.input})
			for (const Msg& m : *dq) {
				std::snprintf(b, sizeof b, "%s %u %08x %04x %08x %08x at %u (%d,%d)\n", dq == &q.posted ? "posted" : "input",
				              tid, m.hwnd, m.message, m.wparam, m.lparam, m.time, m.ptx, m.pty);
				out += b;
			}
	for (const Timer& t : g_timers) {
		std::snprintf(b, sizeof b, "timer %08x %08x every %u by %08x on %u due %llu\n", t.hwnd, t.id, t.period, t.proc,
		              t.tid, static_cast<unsigned long long>(t.due));
		out += b;
	}
	for (const auto& [msg, wp] : g_sent) {
		std::snprintf(b, sizeof b, "sent %04x %08x\n", msg, wp);
		out += b;
	}
	std::snprintf(b, sizeof b, "focus %d cursor %08x shown %d mouse %d,%d\n", g_focus, g_cursor, g_cursor_count, g_mouse_x,
	              g_mouse_y);
	out += b;
	for (int k = 0; k < 256; ++k)
		if (g_keys[k] || g_async_keys[k]) {
			std::snprintf(b, sizeof b, "key %02x %02x %02x\n", k, g_keys[k], g_async_keys[k]);
			out += b;
		}
	return out;
}
#endif

} // namespace hle::user

namespace platform::timer {

uint32_t start_message(rc::Cpu&, uint32_t window, uint32_t id, uint32_t interval, uint32_t callback) {
	return hle::user::start_message_timer(window, id, interval, callback);
}

bool cancel_message(rc::Cpu&, uint32_t window, uint32_t id) {
	return hle::user::cancel_message_timer(window, id);
}

bool post(rc::Cpu&, uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam) {
	return hle::user::post_to_window(window, message, wparam, lparam);
}

} // namespace platform::timer

namespace platform::input {
uint32_t asynchronous_key_state(rc::Cpu&, uint32_t key) { return hle::user::asynchronous_key_state(key); }
uint32_t virtual_key(rc::Cpu&, uint32_t code, uint32_t type) { return hle::user::virtual_key(code, type); }
uint32_t metric(rc::Cpu&, uint32_t index) { return hle::user::metric(index); }
uint32_t foreground_window(rc::Cpu&) { return hle::user::foreground_window(); }
bool confine_cursor(rc::Cpu&, uint32_t rectangle) { return hle::user::confine_cursor(rectangle); }
int32_t show_cursor(rc::Cpu&, bool visible) { return hle::user::show_cursor(visible); }
uint32_t load_cursor(rc::Cpu&, uint32_t module, uint32_t name) { return hle::user::load_cursor(module, name); }
uint32_t set_cursor(rc::Cpu&, uint32_t cursor) { return hle::user::set_cursor(cursor); }
} // namespace platform::input

namespace platform::dialog {
uint32_t message(rc::Cpu&, uint32_t owner, uint32_t text, uint32_t caption, uint32_t style) {
	return hle::user::message_box(owner, text, caption, style);
}
} // namespace platform::dialog

// ------------------------------------------------------ the platform's window
//
// What the Win32 functions above are adapters on (platform/window.h), each
// as the function it stands for did it.

namespace platform::window {

using hle::user::Msg;
using hle::user::Window;

Opened open(rc::Cpu&, const Spec& spec) {
	using namespace hle::user;
	Opened out;
	const uint32_t icon = load_icon(spec.icon);
	const uint32_t brush = hle::gdi::stock_object(4); // BLACK_BRUSH
	out.registered = register_class(class_name(spec.class_name), spec.class_style, spec.procedure, brush, icon) != 0;
	if (!out.registered) return out;
	// The height asked for first, as jgl.dll asks.
	const int32_t h = static_cast<int32_t>(metric(1));
	const int32_t w = static_cast<int32_t>(metric(0));
	out.window = create_window(spec.ex_style, spec.class_name, spec.title, spec.style, 0, 0, w, h, 0, 0, spec.instance, 0);
	if (!out.window) return out;
	out.width = static_cast<int32_t>(metric(0));
	out.height = static_cast<int32_t>(metric(1));
	out.dc = win(out.window) ? hle::gdi::window_dc(out.window) : 0;
	hle::gdi::set_bk_mode(out.dc, 1); // TRANSPARENT
	return out;
}

bool destroy(rc::Cpu&, uint32_t window) {
	auto w = hle::user::win(window);
	if (!w) return false;
	hle::user::destroy_window(*w);
	return true;
}

bool unregister(rc::Cpu&, uint32_t, uint32_t) { return true; }

bool show(rc::Cpu&, uint32_t window, Show command) {
	using namespace hle::user;
	auto w = win(window);
	if (!w) return false;
	const uint32_t cmd = static_cast<uint32_t>(command);
	const bool was = w->visible;
	const bool shown = cmd != 0; // SW_HIDE
	if (shown == was) return was;
	w->visible = shown;
	send(w->hwnd, WM_SHOWWINDOW, shown ? 1 : 0, 0);
	if (shown) {
		if (w->hwnd == g_main) hle::display::show();
		if (cmd != 4 && cmd != 8 && cmd != 7 && cmd != 6 && cmd != 2) { // activating commands
			send(w->hwnd, WM_ACTIVATEAPP, 1, 0);
			send(w->hwnd, WM_NCACTIVATE, 1, 0);
			send(w->hwnd, WM_ACTIVATE, 1, 0);
			send(w->hwnd, WM_SETFOCUS, 0, 0);
		}
		hle::user::invalidate(*w, nullptr, true);
	}
	return was;
}

bool place(rc::Cpu&, uint32_t window, int32_t x, int32_t y, int32_t cx, int32_t cy, uint32_t flags) {
	using namespace hle::user;
	auto w = win(window);
	if (!w) return false;
	const bool moved = !(flags & 2) && (x != w->x || y != w->y);
	const bool sized = !(flags & 1) && (cx != w->w || cy != w->h);
	if (!(flags & 2)) {
		w->x = x;
		w->y = y;
	}
	if (!(flags & 1)) {
		w->w = cx;
		w->h = cy;
	}
	RC_DEBUG("SetWindowPos(%08x, %d,%d %dx%d, flags %x)", w->hwnd, w->x, w->y, w->w, w->h, flags);
	if (sized) send(w->hwnd, WM_SIZE, 0, lparam_xy(w->w, w->h));
	if (moved) send(w->hwnd, WM_MOVE, 0, lparam_xy(w->x, w->y));
	if (flags & 0x40) {
		w->visible = true;
		if (w->hwnd == g_main) hle::display::show();
	}
	if (flags & 0x80) w->visible = false;
	if (sized || moved) hle::user::invalidate(*w, nullptr, true);
	return true;
}

std::optional<Rect> frame(rc::Cpu&, uint32_t window) {
	auto w = hle::user::win(window);
	if (!w) return std::nullopt;
	return Rect{w->x, w->y, w->x + w->w, w->y + w->h};
}

bool invalidate(rc::Cpu&, uint32_t window, const Rect* area, bool erase) {
	using namespace hle::user;
	std::lock_guard lk(g_lock);
	for (auto& [h, w] : g_windows) {
		if (w->destroyed || (window && h != window)) continue;
		hle::user::invalidate(*w, area, erase);
	}
	return true;
}

Point pointer(rc::Cpu&, uint32_t window) {
	using namespace hle::user;
	pump_host_events();
	Point p{g_mouse_x, g_mouse_y};
	if (auto w = win(window)) {
		p.x = static_cast<int32_t>(static_cast<uint32_t>(p.x) - static_cast<uint32_t>(w->x));
		p.y = static_cast<int32_t>(static_cast<uint32_t>(p.y) - static_cast<uint32_t>(w->y));
	}
	return p;
}

bool peek(rc::Cpu& c, Message& out, uint32_t window, uint32_t first, uint32_t last, bool remove) {
	using namespace hle::user;
	pump_host_events();
	deliver_sent();
	hle::display::present();
	Msg m;
	const uint32_t tid = rc::current_thread_id();
	const bool input = in_range(WM_KEYDOWN, first, last) || in_range(WM_LBUTTONDOWN, first, last);
	bool found = find_message(tid, window, first, last, remove, &m);
	if (!found && input && pace_empty_poll()) found = find_message(tid, window, first, last, remove, &m);
	if (!found) {
		// The main menu waits for input like this, not in WaitMessage, and the
		// animated end-of-game screens poll keys and mouse separately.
		if (input) {
			hle::autotest::polled(c);
			g_last_empty_poll_us = hle::clock::now_us();
		}
		// Polling loops must see time pass for their timers to ever fire.
		hle::clock::advance_us(100);
		return false;
	}
	if (remove && (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN)) g_last_keydown = m;
	out = message_of(m);
	return true;
}

bool wait(rc::Cpu& c) {
	using namespace hle::user;
	const uint32_t tid = rc::current_thread_id();
	for (;;) {
		pump_host_events();
		if (!g_sent.empty()) {
			deliver_sent();
			return true;
		}
		Msg m;
		if (find_message(tid, 0, 0, 0, false, &m)) return true;
		wait_for_input(c, tid);
	}
}

bool translate(rc::Cpu&, const Message& m) {
	using namespace hle::user;
	const uint32_t msg = m.message, vk = m.wparam, lp = m.lparam, time = m.time;
	if (msg == WM_KEYUP || msg == WM_SYSKEYUP) return true;
	if (msg != WM_KEYDOWN && msg != WM_SYSKEYDOWN) return false;
	// A key down from the host is translated with its own key and modifiers.
	// One the game posted itself (it re-posts the key that closed a screen)
	// is translated from its VK and the key state, as Windows does.
	const Msg& k = g_last_keydown;
	const bool host = k.scancode != SDL_SCANCODE_UNKNOWN && k.message == msg && k.wparam == vk && k.lparam == lp &&
	                  k.time == time;
	const uint32_t ch = host ? char_for(vk, k.scancode, k.mod) : char_for(vk, scancode_for_vk(vk), key_state_mod());
	if (!ch) return true;
	std::lock_guard lk(g_lock);
	g_queues[rc::current_thread_id()].posted.push_back(Msg{m.window, msg == WM_KEYDOWN ? WM_CHAR : WM_SYSCHAR, ch, lp, time});
	return true;
}

uint32_t dispatch(rc::Cpu&, const Message& m) {
	using namespace hle::user;
	if (m.message == WM_TIMER && m.lparam) return rc::guest_call(m.lparam, {m.window, m.message, m.wparam, m.time});
	auto w = win(m.window);
	if (!w) return 0;
	return call_wndproc(*w, m.message, m.wparam, m.lparam);
}

uint32_t default_procedure(rc::Cpu&, uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam) {
	return hle::user::def_window_proc(window, message, wparam, lparam);
}

Paint begin_paint(rc::Cpu&, uint32_t window) {
	using namespace hle::user;
	auto w = win(window);
	if (!w) return {};
	Paint out;
	out.dc = hle::gdi::window_dc(w->hwnd);
	out.area = w->has_update ? w->update : Rect{};
	bool erased = false;
	if (w->erase) erased = send(w->hwnd, WM_ERASEBKGND, out.dc, 0) != 0;
	out.erase = w->erase && !erased;
	w->has_update = false;
	w->erase = false;
	if (auto dc = hle::gdi::get<hle::gdi::DC>(out.dc)) {
		dc->paint_clip = true;
		dc->paint_rect = out.area;
	}
	return out;
}

void end_paint(rc::Cpu&, uint32_t, uint32_t dc) {
	if (auto d = hle::gdi::get<hle::gdi::DC>(dc)) d->paint_clip = false;
}

void realize_palette(rc::Cpu&, uint32_t window, uint32_t palette) {
	// GetDC's, SelectPalette's; RealizePalette and ReleaseDC change nothing.
	const uint32_t dc = hle::user::win(window) ? hle::gdi::window_dc(window) : 0;
	hle::gdi::select_palette(dc, palette);
}

} // namespace platform::window

// ----------------------------------------------------- the platform's display

namespace platform::display {

namespace {
Mode of(const hle::display::Mode& m) { return {m.width, m.height, m.bpp, m.hz}; }

void ready() {
	if (!hle::display::ready()) hle::display::init();
}
} // namespace

Mode current(rc::Cpu&) {
	ready();
	return of(hle::display::current_mode());
}

Mode desktop(rc::Cpu&) {
	ready();
	return of(hle::display::desktop_mode());
}

std::optional<Mode> offered(rc::Cpu&, uint32_t index) {
	ready();
	const auto& modes = hle::display::modes();
	if (index >= modes.size()) return std::nullopt;
	return of(modes[index]);
}

bool set(rc::Cpu&, const Mode& m) { return hle::display::set_mode({m.width, m.height, m.bits, m.frequency}); }
void restore(rc::Cpu&) { hle::display::restore_desktop_mode(); }

void write_record(rc::Cpu&, uint32_t record, const Mode& m) {
	hle::user::write_devmode(record, {m.width, m.height, m.bits, m.frequency});
}

std::optional<Mode> read_record(rc::Cpu&, uint32_t p) {
	using hle::rd16;
	using hle::rd32;
	if (!hle::user::declares_devmode(rd16(p + 36))) return std::nullopt;
	const uint32_t fields = rd32(p + 40);
	// ChangeDisplaySettingsA's: the display as it is, not made first.
	Mode m = of(hle::display::current_mode());
	if (fields & 0x40000) m.bits = rd32(p + 104);
	if (fields & 0x80000) m.width = rd32(p + 108);
	if (fields & 0x100000) m.height = rd32(p + 112);
	if (fields & 0x400000) m.frequency = rd32(p + 120);
	return m;
}

Mode record_mode(rc::Cpu&, uint32_t p) { return {hle::rd32(p + 108), hle::rd32(p + 112), hle::rd32(p + 104), hle::rd32(p + 120)}; }

} // namespace platform::display
