// SDL event translation, keyboard, mouse, touch bridge, cursor, clipboard, and input queries.

#include "window_internal.h"

#include "platform/clipboard.h"
#include "platform/clock.h"
#include "platform/cp1252.h"
#include "platform/feedback.h"
#include "platform/host/autotest.h"
#include "platform/host/display.h"
#include "platform/host/guest.h"
#include "platform/host/overlay.h"
#include "platform/host/process.h"
#include "platform/host/rounds.h"
#include "platform/host/sound.h"
#include "platform/host/timers.h"
#include "platform/input.h"
#include "platform/keyboard.h"
#include "platform/log.h"
#include "platform/net.h"
#include "platform/touch.h"
#include "platform/vfs.h"
#include "platform/window.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <vector>

namespace platform::host::user {

int32_t g_mouse_x = 0, g_mouse_y = 0;
Msg g_last_keydown{};

namespace {

uint8_t g_keys[256] = {};       // synchronous key state (GetKeyState)
uint8_t g_async_keys[256] = {}; // physical key state: 0x80 while held
// Tracks mouse vs touch holders per mouse button VK (1..4) so either can keep it down.
enum : uint8_t { kFromMouse = 1, kFromTouch = 2 };
uint8_t g_button_holders[5] = {};
uint32_t g_last_click_time = 0, g_last_click_msg = 0;
int32_t g_last_click_x = 0, g_last_click_y = 0;
float g_wheel_accum = 0;
int32_t g_cursor_count = 0;
uint32_t g_cursor = 0;

uint32_t key_mask() {
	uint32_t k = 0;
	if (g_async_keys[0x01] & 0x80) k |= MK_LBUTTON;
	if (g_async_keys[0x02] & 0x80) k |= MK_RBUTTON;
	if (g_async_keys[0x04] & 0x80) k |= MK_MBUTTON;
	if (g_async_keys[0x10] & 0x80) k |= MK_SHIFT;
	if (g_async_keys[0x11] & 0x80) k |= MK_CONTROL;
	return k;
}

SDL_Keymod key_state_mod() {
	SDL_Keymod m = 0;
	if (g_keys[0x10] & 0x80) m |= SDL_KMOD_SHIFT;
	if (g_keys[0x11] & 0x80) m |= SDL_KMOD_CTRL;
	if (g_keys[0x12] & 0x80) m |= SDL_KMOD_ALT;
	if (g_keys[0x14] & 1) m |= SDL_KMOD_CAPS;
	return m;
}

// Punctuation keys: VK_OEM_* code, US character, and physical scancode.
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
	// ISO-only keys.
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
	// Fall back to the US physical position so non-US characters still yield WM_CHAR.
	if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return 'A' + static_cast<uint32_t>(sc - SDL_SCANCODE_A);
	if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return '1' + static_cast<uint32_t>(sc - SDL_SCANCODE_1);
	if (sc == SDL_SCANCODE_0) return '0';
	for (const OemKey& o : kOemKeys)
		if (o.pos == sc) return o.vk;
	return 0;
}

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

// Translates a key-down to a Windows-1252 character for WM_CHAR, or 0 for none.
uint32_t char_for(uint32_t vk, SDL_Scancode sc, SDL_Keymod mod) {
	const bool ctrl = mod & SDL_KMOD_CTRL, alt = mod & SDL_KMOD_ALT;
	switch (vk) {
	case 0x08: case 0x09: case 0x0D: case 0x1B: return vk;
	case 0x20: return ' ';
	}
	if (vk >= 0x60 && vk <= 0x69) return '0' + (vk - 0x60);
	if (ctrl && !alt) return vk >= 'A' && vk <= 'Z' ? vk - 'A' + 1 : 0;
	const SDL_Keycode k = SDL_GetKeyFromScancode(sc, mod & (SDL_KMOD_SHIFT | SDL_KMOD_CAPS | SDL_KMOD_MODE), false);
	if (k < 0x20 || k == SDLK_DELETE || (k & SDLK_SCANCODE_MASK)) return 0;
	uint32_t ch = static_cast<uint32_t>(k);
	if ((mod & SDL_KMOD_CAPS) && ch >= 'a' && ch <= 'z' && !(mod & SDL_KMOD_SHIFT)) ch -= 32;
	return platform::cp1252::from_unicode(ch).value_or(0);
}

void on_key(const SDL_KeyboardEvent& e) {
	bool ext = false;
	const uint32_t vk = vk_from_sdl(e, &ext);
	if (!vk) return;
	const bool down = e.down;
	const bool alt = (e.mod & SDL_KMOD_ALT) || vk == 0xA4 || vk == 0xA5;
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
	if ((held != 0) == (g_button_holders[vk] != 0)) return;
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

void touch_mouse(const std::vector<SDL_Event>& evs) {
	for (const SDL_Event& e : evs) {
		if (overlay::handle_event(e)) continue;
		if (e.type == SDL_EVENT_MOUSE_MOTION) on_motion(e.motion);
		else on_button(e.button, kFromTouch);
	}
}

// Converts an SDL event timestamp to platform::clock microseconds so pumping
// stalls do not distort tap vs. long-press duration.
uint64_t touch_event_us(const SDL_Event& ev) {
	const uint64_t now = platform::clock::now_us();
	if (platform::clock::deterministic() || !ev.common.timestamp) return now;
	const uint64_t host = SDL_GetTicksNS();
	const uint64_t age = host > ev.common.timestamp ? (host - ev.common.timestamp) / 1000 : 0;
	return now > age ? now - age : 0;
}

void on_close() {
	if (!g_close_handler || !post_close()) {
		PLATFORM_INFO("window closed; exiting");
		platform::host::process_exit(0);
	}
}

void on_focus(bool gained, bool host = true) {
	if (gained && host) sync_lock_keys();
	if (gained == g_focus) return;
	g_focus = gained;
	if (!gained) {
		std::vector<SDL_Event> out;
		platform::touch::cancel(out);
		touch_mouse(out);
		std::memset(g_async_keys, 0, sizeof g_async_keys);
		std::memset(g_button_holders, 0, sizeof g_button_holders);
	}
	g_sent.emplace_back(WM_ACTIVATEAPP, gained ? 1 : 0);
	g_sent.emplace_back(WM_ACTIVATE, gained ? 1 : 0);
}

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
	if (autotest::save_screenshot(host.string())) platform::vfs::written(guest);
}

// Watched replays ignore host input so only scripted input reaches the game.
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

SDL_Cursor* system_cursor(uint32_t id) {
	static std::map<uint32_t, SDL_Cursor*> cache;
	if (auto it = cache.find(id); it != cache.end()) return it->second;
	SDL_SystemCursor sc = SDL_SYSTEM_CURSOR_DEFAULT;
	switch (id) {
	case 32514: sc = SDL_SYSTEM_CURSOR_WAIT; break;
	case 32513: sc = SDL_SYSTEM_CURSOR_TEXT; break;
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

uint32_t asynchronous_key_state(uint32_t key) {
	pump_host_events();
	return (g_async_keys[key & 0xFF] & 0x80) ? 0xFFFF8000u : 0;
}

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

bool confine_cursor(bool confined) {
	display::set_cursor_clip(confined);
	return true;
}

// System cursors only; encode the IDC_ id in the handle.
uint32_t load_cursor(uint32_t, uint32_t name) { return 0x00CC0000 + (name < 0x10000 ? name : 32512); }

uint32_t set_cursor(uint32_t cursor) {
	const uint32_t prev = g_cursor;
	g_cursor = cursor;
	update_cursor();
	return prev;
}

int32_t show_cursor(bool visible) {
	g_cursor_count += visible ? 1 : -1;
	update_cursor();
	return g_cursor_count;
}

} // namespace

// ------------------------------------------------ internal helpers

void apply_key_state(const Msg& m) {
	auto set = [](uint32_t vk, bool down) {
		vk &= 0xFF;
		if (down && !(g_keys[vk] & 0x80)) g_keys[vk] ^= 1;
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

void sync_lock_keys() {
	const SDL_Keymod mod = SDL_GetModState();
	auto set = [](uint32_t vk, bool on) { g_keys[vk] = static_cast<uint8_t>((g_keys[vk] & 0x80) | (on ? 1 : 0)); };
	set(0x14, mod & SDL_KMOD_CAPS);   // VK_CAPITAL
	set(0x90, mod & SDL_KMOD_NUM);    // VK_NUMLOCK
	set(0x91, mod & SDL_KMOD_SCROLL); // VK_SCROLL
}

void touch_tick() {
	if (platform::touch::deadline_us() == UINT64_MAX) return;
	// Let queued touch lifts decide before firing a long press.
	if (SDL_HasEvents(SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_CANCELED)) return;
	std::vector<SDL_Event> out;
	platform::touch::tick(platform::clock::now_us(), out);
	touch_mouse(out);
}

void handle_event(const SDL_Event& in) {
	SDL_Event ev = in;
	if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) platform::keyboard::translate(ev.key);
	if (display::handle_event(ev)) return;
	if (overlay::handle_event(ev)) return;
	if (platform::clock::watching() && host_input(ev)) return;
	switch (ev.type) {
	case SDL_EVENT_KEY_DOWN:
		if (ev.key.key == SDLK_F12) {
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
		if (platform::clock::watching()) {
			PLATFORM_INFO("window closed; exiting");
			platform::host::process_exit(0);
		}
		on_close();
		break;
	default:
		if (platform::touch::is_input(ev)) {
			std::vector<SDL_Event> out;
			platform::touch::handle(ev, touch_event_us(ev), out);
			touch_mouse(out);
		}
		break;
	}
}

void pump_host_events() {
	if (!display::ready()) return;
	timers::run_due();
	platform::net::dispatch();
	snd::advance_virtual_time();
	autotest::tick();
	SDL_Event ev;
	while (SDL_PollEvent(&ev)) handle_event(ev);
	touch_tick();
}

uint32_t metric(uint32_t index) {
	if (!display::ready() && (index == 0 || index == 1)) display::init();
	switch (index) {
	case 0: return display::current_mode().width;  // SM_CXSCREEN
	case 1: return display::current_mode().height; // SM_CYSCREEN
	case 3: return 17;                             // SM_CYHSCROLL
	case 13: case 14: return 32;                   // SM_CXCURSOR / SM_CYCURSOR
	case 23: return 0;                             // SM_SWAPBUTTON
	}
	platform::fatal("GetSystemMetrics(%u) not implemented", index);
}

uint32_t foreground_window() { return g_focus ? g_main : 0; }

// -------------------------------------------------- host::user API

uint32_t cursor_id() { return g_cursor_count >= 0 && g_cursor ? g_cursor - 0x00CC0000 : 0; }

void queue_focus(bool gained) { on_focus(gained, false); }
void queue_close() { on_close(); }

} // namespace platform::host::user

namespace platform::window {

bool translate(const Message& m) {
	using namespace platform::host::user;
	const uint32_t msg = m.message, vk = m.wparam, lp = m.lparam, time = m.time;
	if (msg == WM_KEYUP || msg == WM_SYSKEYUP) return true;
	if (msg != WM_KEYDOWN && msg != WM_SYSKEYDOWN) return false;
	// Host key-downs use their original scancode/modifiers; game-posted keys fall back to VK.
	const Msg& k = g_last_keydown;
	const bool host = k.scancode != SDL_SCANCODE_UNKNOWN && k.message == msg && k.wparam == vk && k.lparam == lp &&
	                  k.time == time;
	const uint32_t ch = host ? char_for(vk, k.scancode, k.mod) : char_for(vk, scancode_for_vk(vk), key_state_mod());
	if (!ch) return true;
	std::lock_guard lk(g_lock);
	g_queues[platform::host::current_thread_id()].posted.push_back(
	    Msg{m.window, msg == WM_KEYDOWN ? WM_CHAR : WM_SYSCHAR, ch, lp, time});
	return true;
}

} // namespace platform::window

namespace platform::input {

uint32_t cursor() { return platform::host::user::g_cursor; }

uint32_t key_state(uint32_t key) {
	const uint8_t s = platform::host::user::g_keys[key & 0xff];
	return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>((s & 0x80 ? 0xff80 : 0) | (s & 1))));
}

uint32_t asynchronous_key_state(uint32_t key) { return platform::host::user::asynchronous_key_state(key); }
uint32_t virtual_key(uint32_t code, uint32_t type) { return platform::host::user::virtual_key(code, type); }
uint32_t metric(uint32_t index) { return platform::host::user::metric(index); }
uint32_t foreground_window() { return platform::host::user::foreground_window(); }

uint32_t confine_cursor(bool confined) {
	platform::host::rounds::effect("input::confine_cursor");
	return platform::host::user::confine_cursor(confined);
}

int32_t show_cursor(bool visible) {
	platform::host::rounds::effect("input::show_cursor");
	return platform::host::user::show_cursor(visible);
}

uint32_t load_cursor(uint32_t module, uint32_t name) { return platform::host::user::load_cursor(module, name); }

uint32_t set_cursor(uint32_t cursor) {
	platform::host::rounds::effect("input::set_cursor");
	return platform::host::user::set_cursor(cursor);
}

bool release_capture() { return true; }

} // namespace platform::input

namespace platform::keyboard {

void translate([[maybe_unused]] SDL_KeyboardEvent& e) {
#ifdef SDL_PLATFORM_IOS
	static bool held[12];
	int n = -1;
	if (e.scancode >= SDL_SCANCODE_1 && e.scancode <= SDL_SCANCODE_0) n = e.scancode - SDL_SCANCODE_1;
	else if (e.scancode == SDL_SCANCODE_MINUS) n = 10;
	else if (e.scancode == SDL_SCANCODE_EQUALS) n = 11;
	if (n < 0) return;
	if (e.down) {
		if (!(e.mod & SDL_KMOD_GUI)) return;
		held[n] = true;
	} else {
		if (!held[n]) return;
		held[n] = false;
	}
	e.scancode = static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + n);
	e.key = SDLK_F1 + static_cast<SDL_Keycode>(n);
	e.raw = static_cast<Uint16>(e.scancode); // iOS reports HID usages, which match SDL scancodes
	e.mod &= static_cast<SDL_Keymod>(~SDL_KMOD_GUI);
#endif
}

} // namespace platform::keyboard

namespace platform::clipboard {

bool set(std::string_view text) {
	platform::host::rounds::effect("clipboard::set");
	if (SDL_SetClipboardText(cp1252::to_utf8(text).c_str())) return true;
	PLATFORM_WARN("SetClipboardData: %s", SDL_GetError());
	return false;
}

bool read(const std::function<void(std::string_view)>& receive) {
	if (SDL_HasClipboardText()) {
		char* text = SDL_GetClipboardText();
		if (text) receive(cp1252::from_utf8(text));
		SDL_free(text);
	}
	return true;
}

} // namespace platform::clipboard

namespace platform::feedback {

// No force-feedback driver is exposed.
uint32_t create_device(uint32_t, uint32_t) { return 0; }

} // namespace platform::feedback
