// Window registry, message queues, timers, painting, display modes, and dispatch.
// Window and input state belong to the main thread; callback timer threads only
// post messages, guarded by g_lock.

#include "window_internal.h"

#include "platform/clock.h"
#include "platform/cp1252.h"
#include "platform/dialog.h"
#include "platform/display.h"
#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/host/gdi.h"
#include "platform/host/guest.h"
#include "platform/host/process.h"
#include "platform/host/rounds.h"
#include "platform/host/timers.h"
#include "platform/log.h"
#include "platform/net.h"
#include "platform/timer.h"
#include "platform/touch.h"
#include "platform/window.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

namespace platform::host::user {

using gdi::Rect;

std::recursive_mutex g_lock;
std::map<uint32_t, Queue> g_queues;
uint32_t g_main = 0;
bool g_focus = true;
CloseHandler g_close_handler = nullptr;
std::deque<std::pair<uint32_t, uint32_t>> g_sent;

namespace {

struct Timer {
	uint32_t hwnd = 0, id = 0, period = 0, lparam = 0, tid = 0;
	uint64_t due = 0;
	timer::Callback callback{};
};

std::map<std::string, std::shared_ptr<WndClass>> g_classes;
std::map<uint32_t, std::shared_ptr<Window>> g_windows;
std::vector<Timer> g_timers;
uint32_t g_next_hwnd = 0x00010010;
uint32_t g_next_timer_id = 0x7000;

uint32_t call_wndproc(Window& w, uint32_t msg, uint32_t wp, uint32_t lp, void* timer_object = nullptr,
                      const window::Creation* creation = nullptr, const window::CopyData* copy_data = nullptr);
uint32_t def_window_proc(uint32_t hwnd, uint32_t msg, uint32_t wp, uint32_t lp);

uint32_t send(uint32_t hwnd, uint32_t msg, uint32_t wp, uint32_t lp) {
	auto w = win(hwnd);
	return w ? call_wndproc(*w, msg, wp, lp) : 0;
}

uint32_t call_wndproc(Window& w, uint32_t msg, uint32_t wp, uint32_t lp, void* timer_object,
                      const window::Creation* creation, const window::CopyData* copy_data) {
	if (w.cls->system) return def_window_proc(w.hwnd, msg, wp, lp);
	rounds::guest_ran();
	window::Message delivered{w.hwnd, msg, wp, lp};
	delivered.timer_object = timer_object;
	delivered.creation = creation;
	delivered.copy_data = copy_data;
	return w.cls->wndproc(delivered);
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
	const Rect before = w.update;
	const bool had = w.has_update, erased = w.erase;
	if (!w.has_update) w.update = add;
	else
		w.update = {std::min(w.update.left, add.left), std::min(w.update.top, add.top),
		            std::max(w.update.right, add.right), std::max(w.update.bottom, add.bottom)};
	w.has_update = true;
	w.erase = w.erase || erase;
	// Redundant invalidations change nothing; refresh loops invalidate every round.
	if (!had || w.erase != erased || w.update.left != before.left || w.update.top != before.top ||
	    w.update.right != before.right || w.update.bottom != before.bottom)
		rounds::effect("window::invalidate");
	wake();
}

void post_message(const Window& w, uint32_t msg, uint32_t wp, uint32_t lp, void* timer_object) {
	std::lock_guard lk(g_lock);
	Msg posted{w.hwnd, msg, wp, lp, tick_count()};
	posted.timer_object = timer_object;
	g_queues[w.owner_tid].posted.push_back(posted);
	wake();
}

bool in_range(uint32_t msg, uint32_t lo, uint32_t hi) { return (lo == 0 && hi == 0) || (msg >= lo && msg <= hi); }

bool matches(const Msg& m, uint32_t hwnd, uint32_t lo, uint32_t hi) {
	return (!hwnd || m.hwnd == hwnd) && in_range(m.message, lo, hi);
}

// Finds the next message in Windows priority order: posted, input, WM_PAINT, WM_TIMER.
bool find_message(uint32_t tid, uint32_t hwnd, uint32_t lo, uint32_t hi, bool remove, Msg* out) {
	std::lock_guard lk(g_lock);
	Queue& q = g_queues[tid];
	for (auto* dq : {&q.posted, &q.input}) {
		for (auto it = dq->begin(); it != dq->end(); ++it) {
			if (!matches(*it, hwnd, lo, hi)) continue;
			*out = *it;
			if (dq == &q.posted) {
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
			return true; // WM_PAINT stays until validated
		}
	}
	if (in_range(WM_TIMER, lo, hi)) {
		const uint64_t t = ticks_ms();
		for (auto& tm : g_timers) {
			if (tm.tid != tid || tm.due > t) continue;
			if (hwnd && tm.hwnd != hwnd) continue;
			*out = Msg{tm.hwnd, WM_TIMER, tm.id, tm.lparam, tick_count(), g_mouse_x, g_mouse_y};
			out->timer = tm.callback;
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

void wait_for_input(uint32_t tid) {
	autotest::wait_begin();
	if (platform::clock::deterministic()) {
		const uint64_t now = platform::clock::now_us();
		uint64_t next = now + 16000;
		const uint64_t user_due = next_timer_due(tid);
		if (user_due != UINT64_MAX) next = std::min(next, user_due * 1000);
		next = std::min({next, timers::next_due_us(), platform::net::next_due_us(), autotest::next_due_us(),
		                 platform::touch::deadline_us()});
		platform::clock::advance_us(next > now ? next - now : 1000);
		pump_host_events();
		display::present();
		autotest::wait_end();
		return;
	}
	display::present();
	const uint64_t t = ticks_ms(), due = next_timer_due(tid);
	int32_t wait = due <= t ? 0 : static_cast<int32_t>(std::min<uint64_t>(due - t, 16));
	// A long press comes due with the finger still, with no event to wake for.
	if (const uint64_t touch_due = platform::touch::deadline_us(); touch_due != UINT64_MAX) {
		const uint64_t now = platform::clock::now_us();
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

// Back-to-back empty input polls (within kSpinUs) wait up to 1 ms for host
// events so idle menus do not spin a core; loops doing work between polls are untouched.
constexpr uint64_t kSpinUs = 100;
thread_local uint64_t g_last_empty_poll_us = 0;

bool pace_empty_poll() {
	if (platform::clock::deterministic() || platform::clock::now_us() - g_last_empty_poll_us >= kSpinUs) return false;
	SDL_Event ev;
	if (!SDL_WaitEventTimeout(&ev, 1)) return false;
	handle_event(ev);
	pump_host_events();
	deliver_sent();
	return true;
}

// Input messages waiting for the thread's pumps (keys, mouse, posted chars, or
// pending focus changes). WM_PAINT and WM_TIMER are excluded.
bool input_pending(uint32_t tid) {
	std::lock_guard lk(g_lock);
	const Queue& q = g_queues[tid];
	const auto input = [](const Msg& m) {
		return (m.message >= WM_KEYDOWN && m.message <= 0x109) || (m.message >= WM_MOUSEMOVE && m.message <= 0x20e) ||
		       m.message == WM_SYSCOMMAND;
	};
	return !q.input.empty() || !g_sent.empty() || std::any_of(q.posted.begin(), q.posted.end(), input);
}

// Sleeps until `until`, a touch long press, a host event, or a timer callback.
void sleep_out(uint32_t until) {
	platform::host::rounds::sleeping(true);
	if (platform::host::rounds::guest_ran_since_take()) {
		platform::host::rounds::sleeping(false);
		return;
	}
	for (;;) {
		const int32_t ahead = static_cast<int32_t>(until - tick_count());
		if (ahead <= 0) break;
		uint64_t ms = static_cast<uint64_t>(ahead);
		if (const uint64_t touch_due = platform::touch::deadline_us(); touch_due != UINT64_MAX) {
			const uint64_t now = platform::clock::now_us();
			ms = std::min<uint64_t>(ms, touch_due <= now ? 0 : (touch_due - now + 999) / 1000);
		}
		if (ms == 0) break;
		SDL_Event ev;
		if (SDL_WaitEventTimeout(&ev, static_cast<int32_t>(std::min<uint64_t>(ms, 1000)))) {
			handle_event(ev);
			pump_host_events();
			break;
		}
	}
	platform::host::rounds::sleeping(false);
}

uint32_t load_icon(uint32_t id) { return 0x00CD0000 + (id & 0xFFFF); }

uint32_t def_window_proc(uint32_t hwnd, uint32_t msg, uint32_t wp, uint32_t) {
	auto w = win(hwnd);
	switch (msg) {
	case WM_NCCREATE: return 1;
	case WM_CLOSE:
		if (hwnd == g_main && g_close_handler) {
			if (!g_close_handler()) {
				PLATFORM_INFO("window closed; exiting");
				platform::host::process_exit(0);
			}
			return 0;
		}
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
	case WM_PAINT:
		if (w) {
			w->has_update = false;
			w->erase = false;
		}
		return 0;
	case WM_NCHITTEST: return 1; // HTCLIENT
	case WM_SYSCOMMAND:
		if ((wp & 0xFFF0) == SC_CLOSE) return send(hwnd, WM_CLOSE, 0, 0);
		return 0;
	case WM_NCACTIVATE: return 1;
	default: return 0;
	}
}

platform::window::Message message_of(const Msg& m) {
	return {m.hwnd, m.message, m.wparam, m.lparam, m.time, m.ptx, m.pty, m.timer, m.timer_object};
}

// DEVMODEA sizes accepted by Windows (NT 4.0, pre-Win2000 used by jgl, and Win2000+).
constexpr uint16_t kDevModeSize = 156, kDevModeSizeOld = 148, kDevModeSizeNt4 = 124;
constexpr uint32_t kDevModeFilled = kDevModeSizeNt4;

bool declares_devmode(uint16_t size) {
	return size == kDevModeSize || size == kDevModeSizeOld || size == kDevModeSizeNt4;
}

// Writes at most the caller's declared size (or kDevModeFilled when unset,
// avoiding overwriting adjacent fields in jgl's 148-byte DEVMODEA).
void write_devmode(platform::display::ModeRecord* record, const display::Mode& m) {
	const uint16_t declared = record->size;
	const uint16_t n = declares_devmode(declared) ? declared : kDevModeFilled;
	std::memset(static_cast<void*>(record), 0, n);
	std::memcpy(record->device_name, "Civ3 Remaster Display", sizeof("Civ3 Remaster Display"));
	record->spec_version = 0x0401;
	record->size = n;
	record->fields = 0x5c0000;
	record->bits = m.bpp;
	record->width = m.width;
	record->height = m.height;
	record->frequency = m.hz;
}

uint32_t message_box(uint32_t, const char* text_address, const char* caption_address, uint32_t style) {
	const std::string text = text_address ? text_address : "", caption = caption_address ? caption_address : "";
	PLATFORM_WARN("MessageBox \"%s\": %s", caption.c_str(), text.c_str());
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
	if (type >= std::size(kButtons)) platform::fatal("MessageBoxA style %08x not implemented", style);
	std::vector<SDL_MessageBoxButtonData> buttons = kButtons[type];
	const int def_id = buttons[def < buttons.size() ? def : 0].buttonID;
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
		PLATFORM_WARN("cannot show the message box (%s); answering %d", SDL_GetError(), def_id);
		return static_cast<uint32_t>(def_id);
	}
	return static_cast<uint32_t>(id < 0 ? esc_id : id);
}

bool cancel_message_timer(uint32_t hwnd, uint32_t id) {
	std::lock_guard lk(g_lock);
	const auto n = g_timers.size();
	g_timers.erase(std::remove_if(g_timers.begin(), g_timers.end(),
	                              [&](const Timer& t) { return t.hwnd == hwnd && t.id == id; }),
	               g_timers.end());
	return n != g_timers.size();
}

} // namespace

// ------------------------------------------------ internal helpers

std::shared_ptr<Window> win(uint32_t hwnd) {
	std::lock_guard lk(g_lock);
	auto it = g_windows.find(hwnd);
	return it == g_windows.end() || it->second->destroyed ? nullptr : it->second;
}

uint32_t lparam_xy(int32_t x, int32_t y) {
	return (static_cast<uint32_t>(static_cast<uint16_t>(x))) | (static_cast<uint32_t>(static_cast<uint16_t>(y)) << 16);
}

void wake() {
	SDL_Event ev{};
	ev.type = SDL_EVENT_USER;
	SDL_PushEvent(&ev);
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
	// Coalesce consecutive mouse moves, matching Windows.
	if (m.message == WM_MOUSEMOVE && !q.empty() && q.back().message == WM_MOUSEMOVE) q.back() = m;
	else q.push_back(m);
	wake();
}

bool post_close() {
	std::lock_guard lk(g_lock);
	if (!g_main) return false;
	auto w = win(g_main);
	if (!w) return false;
	auto& posted = g_queues[w->owner_tid].posted;
	// SDL emits both WINDOW_CLOSE_REQUESTED and QUIT for a single close button click.
	const bool pending = std::any_of(posted.begin(), posted.end(), [&](const Msg& m) {
		return m.hwnd == w->hwnd && m.message == WM_SYSCOMMAND && (m.wparam & 0xFFF0) == SC_CLOSE;
	});
	if (!pending) {
		posted.push_back(Msg{w->hwnd, WM_SYSCOMMAND, SC_CLOSE, 0, tick_count()});
		wake();
	}
	return true;
}

void post_display_change() {
	std::lock_guard lk(g_lock);
	auto w = win(g_main);
	if (!w) return;
	auto& posted = g_queues[w->owner_tid].posted;
	if (std::any_of(posted.begin(), posted.end(), [&](const Msg& m) { return m.message == WM_DISPLAYCHANGE; })) return;
	posted.push_back(Msg{w->hwnd, WM_DISPLAYCHANGE, 0, 0, tick_count()});
	wake();
}

void set_close_handler(CloseHandler handler) { g_close_handler = handler; }

// -------------------------------------------------- host::user API

bool window_info(uint32_t hwnd, WindowInfo* out) {
	auto w = win(hwnd);
	if (!w) return false;
	*out = {w->x, w->y, w->w, w->h, w->visible, w->owner_tid};
	return true;
}

uint32_t register_class(std::string name, uint32_t style, WindowProcedure procedure, uint32_t brush, uint32_t icon) {
	auto cls = std::make_shared<WndClass>();
	cls->style = style;
	cls->wndproc = std::move(procedure);
	cls->brush = brush;
	cls->icon = icon;
	cls->name = std::move(name);
	std::lock_guard lk(g_lock);
	g_classes[platform::cp1252::to_lower(cls->name)] = cls;
	return 0xC000 + static_cast<uint32_t>(g_classes.size());
}

uint32_t create_window(uint32_t exstyle, const char* cls_p, const char* title_p, uint32_t style, int32_t x, int32_t y,
                       int32_t w, int32_t h, uint32_t parent, uint32_t menu, uint32_t instance, void* param) {
	const std::string cname = cls_p;
	std::shared_ptr<WndClass> cls;
	{
		std::lock_guard lk(g_lock);
		auto it = g_classes.find(platform::cp1252::to_lower(cname));
		if (it != g_classes.end()) cls = it->second;
	}
	if (!cls) {
		// Built-in control classes (e.g. invisible LISTBOX).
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
	const std::string title = title_p ? title_p : "";
	wnd->owner_tid = platform::host::current_thread_id();
	{
		std::lock_guard lk(g_lock);
		wnd->hwnd = g_next_hwnd;
		g_next_hwnd += 2;
		g_windows[wnd->hwnd] = wnd;
		if (!g_main && !cls->system && !parent) g_main = wnd->hwnd;
	}
	const uint32_t hwnd = wnd->hwnd;
	PLATFORM_INFO("CreateWindowExA(class '%s', '%s', %dx%d at %d,%d) -> %08x", cname.c_str(), title.c_str(), wnd->w,
	              wnd->h, wnd->x, wnd->y, hwnd);
	if (hwnd == g_main) {
		display::init();
		display::set_title(title.c_str());
		if (!platform::clock::watching()) sync_lock_keys();
	}
	const window::Creation creation{param, instance, menu, parent, wnd->h, wnd->w, wnd->y, wnd->x,
	                                style, title_p, cls_p, exstyle};
	if (!call_wndproc(*wnd, WM_NCCREATE, 0, 0, nullptr, &creation)) return 0;
	if (static_cast<int32_t>(call_wndproc(*wnd, WM_CREATE, 0, 0, nullptr, &creation)) == -1) return 0;
	send(hwnd, WM_SIZE, 0, lparam_xy(wnd->w, wnd->h));
	send(hwnd, WM_MOVE, 0, lparam_xy(wnd->x, wnd->y));
	if (style & WS_VISIBLE) {
		wnd->visible = true;
		invalidate(*wnd, nullptr, true);
	}
	return hwnd;
}

bool post_to_window(uint32_t hwnd, uint32_t message, uint32_t wparam, uint32_t lparam, void* timer_object) {
	if (hwnd == HWND_BROADCAST) return true;
	auto w = win(hwnd);
	if (!w) return false;
	post_message(*w, message, wparam, lparam, timer_object);
	return true;
}

uint32_t start_message_timer(uint32_t hwnd, uint32_t period, timer::Callback callback) {
	std::lock_guard lk(g_lock);
	uint32_t tid = platform::host::current_thread_id();
	if (auto w = win(hwnd)) tid = w->owner_tid;
	for (auto& t : g_timers) {
		if (hwnd && t.hwnd == hwnd && t.callback.user == callback.user) {
			t.period = period;
			t.callback = callback;
			t.due = ticks_ms() + period;
			return t.id;
		}
	}
	const uint32_t real_id = g_next_timer_id++;
	g_timers.push_back(Timer{hwnd, real_id, period, 0, tid, ticks_ms() + period, callback});
	wake();
	return real_id;
}

} // namespace platform::host::user

namespace platform::timer {

uint32_t start_message(uint32_t window, uint32_t interval, Callback callback) {
	platform::host::rounds::effect("timer::start_message");
	return platform::host::user::start_message_timer(window, interval, callback);
}

bool cancel_message(uint32_t window, uint32_t id) {
	platform::host::rounds::effect("timer::cancel_message");
	return platform::host::user::cancel_message_timer(window, id);
}

bool post_tick(uint32_t window, void* timer_object) {
	platform::host::rounds::effect("timer::post");
	return platform::host::user::post_to_window(window, 0x401, 0, 0, timer_object);
}

bool post(uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam) {
	platform::host::rounds::effect("timer::post");
	return platform::host::user::post_to_window(window, message, wparam, lparam);
}

} // namespace platform::timer

namespace platform::dialog {

uint32_t message(uint32_t owner, const char* text, const char* caption, uint32_t style) {
	platform::host::rounds::effect("dialog::message");
	return platform::host::user::message_box(owner, text, caption, style);
}

bool beep(uint32_t) { return true; }

} // namespace platform::dialog

namespace platform::window {

uint32_t icon(uint32_t, uint32_t name) { return platform::host::user::load_icon(name); }

uint32_t drawing_context(uint32_t window) {
	return platform::host::user::win(window) ? platform::host::gdi::window_dc(window) : 0;
}

uint32_t instance(uint32_t window) {
	const auto w = platform::host::user::win(window);
	return w ? w->instance : 0;
}

uint32_t focus() { return platform::host::user::foreground_window(); }

Opened open(const Spec& spec) {
	using namespace platform::host::user;
	Opened out;
	const uint32_t ic = load_icon(spec.icon);
	const uint32_t brush = platform::host::gdi::stock_object(4); // BLACK_BRUSH
	out.registered = register_class(spec.class_name, spec.class_style,
	                                [proc = spec.procedure](const Message& m) { return proc(m); }, brush, ic) != 0;
	if (!out.registered) return out;
	const int32_t h = static_cast<int32_t>(metric(1));
	const int32_t w = static_cast<int32_t>(metric(0));
	out.window = create_window(spec.ex_style, spec.class_name, spec.title, spec.style, 0, 0, w, h, 0, 0, spec.instance, 0);
	if (!out.window) return out;
	out.width = static_cast<int32_t>(metric(0));
	out.height = static_cast<int32_t>(metric(1));
	out.dc = win(out.window) ? platform::host::gdi::window_dc(out.window) : 0;
	platform::host::gdi::set_bk_mode(out.dc, 1); // TRANSPARENT
	return out;
}

uint32_t create(uint32_t ex_style, const char* class_name, const char* title, uint32_t style, int32_t x, int32_t y,
                int32_t width, int32_t height, uint32_t parent, uint32_t menu, uint32_t instance, void* param) {
	platform::host::rounds::effect("window::create");
	return platform::host::user::create_window(ex_style, class_name, title, style, x, y, width, height, parent, menu,
	                                           instance, param);
}

bool destroy(uint32_t window) {
	platform::host::rounds::effect("window::destroy");
	auto w = platform::host::user::win(window);
	if (!w) return false;
	platform::host::user::destroy_window(*w);
	return true;
}

bool unregister(const char*, uint32_t) { return true; }

bool show(uint32_t window, Show command) {
	platform::host::rounds::effect("window::show");
	using namespace platform::host::user;
	auto w = win(window);
	if (!w) return false;
	const uint32_t cmd = static_cast<uint32_t>(command);
	const bool was = w->visible;
	const bool shown = cmd != 0; // SW_HIDE
	if (shown == was) return was;
	w->visible = shown;
	send(w->hwnd, WM_SHOWWINDOW, shown ? 1 : 0, 0);
	if (shown) {
		if (w->hwnd == g_main) platform::host::display::show();
		if (cmd != 4 && cmd != 8 && cmd != 7 && cmd != 6 && cmd != 2) { // activating commands
			send(w->hwnd, WM_ACTIVATEAPP, 1, 0);
			send(w->hwnd, WM_NCACTIVATE, 1, 0);
			send(w->hwnd, WM_ACTIVATE, 1, 0);
			send(w->hwnd, WM_SETFOCUS, 0, 0);
		}
		platform::host::user::invalidate(*w, nullptr, true);
	}
	return was;
}

bool place(uint32_t window, int32_t x, int32_t y, int32_t cx, int32_t cy, uint32_t flags) {
	platform::host::rounds::effect("window::place");
	using namespace platform::host::user;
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
	PLATFORM_DEBUG("SetWindowPos(%08x, %d,%d %dx%d, flags %x)", w->hwnd, w->x, w->y, w->w, w->h, flags);
	if (sized) send(w->hwnd, WM_SIZE, 0, lparam_xy(w->w, w->h));
	if (moved) send(w->hwnd, WM_MOVE, 0, lparam_xy(w->x, w->y));
	if (flags & 0x40) {
		w->visible = true;
		if (w->hwnd == g_main) platform::host::display::show();
	}
	if (flags & 0x80) w->visible = false;
	if (sized || moved) platform::host::user::invalidate(*w, nullptr, true);
	return true;
}

bool frame(uint32_t window, Rect& rect) {
	auto w = platform::host::user::win(window);
	if (!w) return false;
	rect = {w->x, w->y, w->x + w->w, w->y + w->h};
	return true;
}

bool invalidate(uint32_t window, const Rect* area, bool erase) {
	using namespace platform::host::user;
	std::lock_guard lk(g_lock);
	for (auto& [h, w] : g_windows) {
		if (w->destroyed || (window && h != window)) continue;
		platform::host::user::invalidate(*w, area, erase);
	}
	return true;
}

bool to_client(uint32_t window, Point& p) {
	const auto w = platform::host::user::win(window);
	if (!w) return false;
	p.x = static_cast<int32_t>(static_cast<uint32_t>(p.x) - static_cast<uint32_t>(w->x));
	p.y = static_cast<int32_t>(static_cast<uint32_t>(p.y) - static_cast<uint32_t>(w->y));
	return true;
}

Point pointer(uint32_t window) {
	using namespace platform::host::user;
	pump_host_events();
	Point p{g_mouse_x, g_mouse_y};
	if (window) to_client(window, p);
	return p;
}

bool peek(Message& out, uint32_t window, uint32_t first, uint32_t last, bool remove) {
	using namespace platform::host::user;
	pump_host_events();
	deliver_sent();
	platform::host::display::present();
	Msg m;
	const uint32_t tid = platform::host::current_thread_id();
	const bool input = in_range(WM_KEYDOWN, first, last) || in_range(WM_LBUTTONDOWN, first, last);
	bool found = find_message(tid, window, first, last, remove, &m);
	if (!found && input && pace_empty_poll()) found = find_message(tid, window, first, last, remove, &m);
	if (!found) {
		if (input) {
			platform::host::autotest::polled();
			g_last_empty_poll_us = platform::clock::now_us();
		}
		// Polling loops need virtual time to advance so their timers can fire.
		platform::clock::advance_us(100);
		return false;
	}
	if (remove && (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN)) g_last_keydown = m;
	out = message_of(m);
	return true;
}

bool wait() {
	using namespace platform::host::user;
	const uint32_t tid = platform::host::current_thread_id();
	for (;;) {
		pump_host_events();
		if (!g_sent.empty()) {
			deliver_sent();
			return true;
		}
		Msg m;
		if (find_message(tid, 0, 0, 0, false, &m)) return true;
		wait_for_input(tid);
	}
}

namespace {

// Repeat-check snapshot of a round that real time would sleep after.
struct Armed {
	bool on = false;
	uint32_t token = 0;
	uint64_t invocation = 0;
	uint32_t until = 0;
	uint64_t memory = 0, screen = 0, effects = 0;
};
thread_local Armed t_armed;
thread_local uint64_t t_slot_end_us = 0;

bool waits_spin() {
	static const bool on = [] {
		const char* v = std::getenv("CIV3R_WAITS");
		const bool spin = v && std::strcmp(v, "spin") == 0;
		if (spin) PLATFORM_INFO("CIV3R_WAITS=spin: the frame waits return at once");
		return spin;
	}();
	return on;
}

bool rounds_log() {
	static const bool on = std::getenv("CIV3R_ROUNDS_LOG") != nullptr;
	return on;
}

} // namespace

uint64_t begin_round_loop() {
	static thread_local uint64_t sequence = 0;
	return ++sequence;
}

void frame_wait(Round round, uint64_t invocation, Still still) {
	using namespace platform::host::user;
	namespace hr = platform::host::rounds;
	namespace pr = platform::rounds;
	const pr::Seen seen = hr::take(round.address(), invocation);
	const bool deterministic = platform::clock::deterministic();
	if (waits_spin() && !deterministic) return;
	const uint32_t tid = platform::host::current_thread_id();
	const uint32_t now = platform::host::tick_count();
	const std::optional<uint32_t> until = seen.readings ? still(seen.first) : std::nullopt;
	const bool sleep = pr::would_sleep(seen, until, now, input_pending(tid));
	if (deterministic) {
		// In deterministic mode every round runs, and any round real time would drop
		// is verified to leave memory, screen, and effects unchanged.
		static uint64_t armed = 0, compared = 0, hash_us = 0, hashed_bytes = 0;
		uint64_t memory = 0, screen = 0;
		bool hashed = false;
		const auto hash = [&] {
			if (hashed) return;
			const auto t0 = std::chrono::steady_clock::now();
			memory = hr::memory_hash(&hashed_bytes);
			screen = platform::host::autotest::screen_digest();
			hash_us += static_cast<uint64_t>(
			    std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
			hashed = true;
		};
		Armed& a = t_armed;
		if (a.on && a.token == round.address() && a.invocation == invocation && pr::dropped(seen, a.until)) {
			hash();
			const uint64_t effects = hr::effects();
			if (memory != a.memory || screen != a.screen || effects != a.effects) {
				char what[256];
				std::snprintf(what, sizeof what,
				              "frame_wait: a round before %08x of the cycle at %08x changed%s%s%s%s%s, which real time would drop",
				              a.until, round.address(), memory != a.memory ? " game memory" : "",
				              screen != a.screen ? " the screen" : "", effects != a.effects ? " the effects (the last: " : "",
				              effects != a.effects ? hr::last_effect() : "", effects != a.effects ? ")" : "");
				platform::fatal("frame wait %#x: %s", round.address(), what);
			}
			++compared;
			if (rounds_log())
				PLATFORM_INFO("frame_wait %08x: round compared (%llu compared, %llu armed, %llu us hashing %llu MiB)",
				              round.address(), static_cast<unsigned long long>(compared),
				              static_cast<unsigned long long>(armed), static_cast<unsigned long long>(hash_us),
				              static_cast<unsigned long long>(hashed_bytes >> 20));
		}
		if (sleep) {
			hash();
			a = {true, round.address(), invocation, *until, memory, screen, hr::effects()};
			++armed;
			if (rounds_log())
				PLATFORM_INFO("frame_wait %08x: armed until %08x at %08x (%llu armed)", round.address(), *until, seen.last,
				              static_cast<unsigned long long>(armed));
		} else {
			a.on = false;
		}
		return;
	}
	if (sleep) {
		sleep_out(*until);
		t_slot_end_us = platform::clock::now_us();
		return;
	}
	const uint64_t now_us = platform::clock::now_us();
	t_slot_end_us = pr::slot_end(t_slot_end_us, now_us, pr::slot_us(platform::host::config().update_rate));
	if (t_slot_end_us - now_us >= 1000) std::this_thread::sleep_for(std::chrono::microseconds(t_slot_end_us - now_us));
}

uint32_t dispatch(const Message& m) {
	using namespace platform::host::user;
	if (m.timer.tick) {
		platform::host::rounds::guest_ran();
		m.timer.tick(m.wparam, m.timer.user);
		return 0;
	}
	auto w = win(m.window);
	if (!w) return 0;
	return call_wndproc(*w, m.message, m.wparam, m.lparam, m.timer_object, m.creation, m.copy_data);
}

uint32_t default_procedure(uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam) {
	return platform::host::user::def_window_proc(window, message, wparam, lparam);
}

Paint begin_paint(uint32_t window) {
	using namespace platform::host::user;
	auto w = win(window);
	if (!w) return {};
	Paint out;
	out.dc = platform::host::gdi::window_dc(w->hwnd);
	out.area = w->has_update ? w->update : Rect{};
	bool erased = false;
	if (w->erase) erased = send(w->hwnd, WM_ERASEBKGND, out.dc, 0) != 0;
	out.erase = w->erase && !erased;
	w->has_update = false;
	w->erase = false;
	if (auto dc = platform::host::gdi::get<platform::host::gdi::DC>(out.dc)) {
		dc->paint_clip = true;
		dc->paint_rect = out.area;
	}
	return out;
}

void end_paint(uint32_t, uint32_t dc) {
	if (auto d = platform::host::gdi::get<platform::host::gdi::DC>(dc)) d->paint_clip = false;
}

void realize_palette(uint32_t window, uint32_t palette) {
	platform::host::rounds::effect("window::realize_palette");
	const uint32_t dc = platform::host::user::win(window) ? platform::host::gdi::window_dc(window) : 0;
	platform::host::gdi::select_palette(dc, palette);
}

} // namespace platform::window

namespace platform::display {

bool describe(uint32_t index, ModeRecord* record) {
	if (!platform::host::display::ready()) platform::host::display::init();
	platform::host::display::Mode m;
	if (index == current_mode) {
		m = platform::host::display::current_mode();
	} else if (index == desktop_mode) {
		m = platform::host::display::desktop_mode();
	} else {
		const auto& modes = platform::host::display::modes();
		if (index >= modes.size()) return false;
		m = modes[index];
	}
	platform::host::user::write_devmode(record, m);
	return true;
}

int32_t change(const ModeRecord* p, uint32_t) {
	platform::host::rounds::effect("display::change");
	if (!p || !platform::host::user::declares_devmode(p->size)) {
		platform::host::display::restore_desktop_mode();
		return 0;
	}
	const uint32_t fields = p->fields;
	platform::host::display::Mode m = platform::host::display::current_mode();
	if (fields & 0x40000) m.bpp = p->bits;
	if (fields & 0x80000) m.width = p->width;
	if (fields & 0x100000) m.height = p->height;
	if (fields & 0x400000) m.hz = p->frequency;
	return platform::host::display::set_mode(m) ? 0 : -2; // DISP_CHANGE_BADMODE
}

bool fit_wanted() { return platform::host::display::fit_wanted(); }

std::optional<Size> refit() {
	using namespace platform::host::user;
	platform::host::rounds::effect("display::refit");
	const auto size = platform::host::display::refit();
	if (!size) return std::nullopt;
	g_mouse_x = std::clamp<int32_t>(g_mouse_x, 0, static_cast<int32_t>(size->first) - 1);
	g_mouse_y = std::clamp<int32_t>(g_mouse_y, 0, static_cast<int32_t>(size->second) - 1);
	return Size{size->first, size->second};
}

} // namespace platform::display
