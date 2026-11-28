// The game window: its state, its event queue and pumps, its queued timers,
// and its painting. Window and input state belong to the window's thread;
// threaded timers only post events, guarded by g_lock.

#include "window_internal.h"

#include "platform/clock.h"
#include "platform/display.h"
#include "platform/host/autotest.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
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

namespace platform::host::game_window {

std::recursive_mutex g_lock;
Queue g_queue;
Window g_window;
bool g_focus = true;
CloseHandler g_close_handler = nullptr;
std::deque<bool> g_activations;

namespace {

using Type = Event::Type;
using platform::window::Filter;

struct Timer {
	uint32_t id = 0, period = 0;
	uint64_t due = 0;
	timer::Callback callback{};
};

std::vector<Timer> g_timers;
uint32_t g_next_timer_id = 0x7000;

// The event given to the game's handler.
void deliver(const Event& e) {
	if (!g_window.open || !g_window.handler) return;
	rounds::game_code_ran();
	g_window.handler(e);
}

void deliver_activations() {
	while (!g_activations.empty()) {
		Event e{Type::activate};
		e.active = g_activations.front();
		g_activations.pop_front();
		deliver(e);
	}
}

void deliver_size() {
	Event e{Type::size};
	e.width = static_cast<int16_t>(g_window.frame.width());
	e.height = static_cast<int16_t>(g_window.frame.height());
	deliver(e);
}

void invalidate(const Rect* r, bool erase) {
	const Rect full{0, 0, g_window.frame.width(), g_window.frame.height()};
	const Rect add = r ? r->intersect(full) : full;
	if (add.empty()) return;
	const Rect before = g_window.update;
	const bool had = g_window.has_update, erased = g_window.erase;
	if (!g_window.has_update) g_window.update = add;
	else
		g_window.update = {std::min(g_window.update.left, add.left), std::min(g_window.update.top, add.top),
		                   std::max(g_window.update.right, add.right), std::max(g_window.update.bottom, add.bottom)};
	g_window.has_update = true;
	g_window.erase = g_window.erase || erase;
	// Redundant invalidations change nothing; refresh loops invalidate every round.
	if (!had || g_window.erase != erased || g_window.update != before) rounds::effect("window::invalidate");
	wake();
}

bool post(const Event& e) {
	std::lock_guard lk(g_lock);
	if (!g_window.open) return false;
	g_queue.posted.push_back(e);
	wake();
	return true;
}

// Finds the next event in Windows' priority order: posted, input, painting,
// queued timers.
bool find_event(Filter filter, bool remove, Event* out) {
	std::lock_guard lk(g_lock);
	for (auto* dq : {&g_queue.posted, &g_queue.input}) {
		for (auto it = dq->begin(); it != dq->end(); ++it) {
			if (!filter.has(it->type)) continue;
			*out = *it;
			if (remove) {
				if (dq == &g_queue.input) apply_key_state(*it);
				dq->erase(it);
			}
			return true;
		}
	}
	if (filter.has(Type::paint) && g_window.open && g_window.visible && g_window.has_update) {
		*out = Event{Type::paint};
		out->area = g_window.update;
		return true; // painting stays until the paint is dispatched
	}
	if (filter.has(Type::scheduled)) {
		const uint64_t t = ticks_ms();
		for (auto& tm : g_timers) {
			if (tm.due > t) continue;
			*out = Event{Type::scheduled};
			out->timer = tm.callback;
			out->timer_id = tm.id;
			if (remove) tm.due = t + std::max<uint32_t>(tm.period, 10);
			return true;
		}
	}
	return false;
}

uint64_t next_timer_due() {
	std::lock_guard lk(g_lock);
	uint64_t due = UINT64_MAX;
	for (auto& tm : g_timers) due = std::min(due, tm.due);
	return due;
}

void wait_for_input() {
	autotest::wait_begin();
	if (platform::clock::deterministic()) {
		const uint64_t now = platform::clock::now_us();
		uint64_t next = now + 16000;
		const uint64_t user_due = next_timer_due();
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
	const uint64_t t = ticks_ms(), due = next_timer_due();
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
uint64_t g_last_empty_poll_us = 0;

bool pace_empty_poll() {
	if (platform::clock::deterministic() || platform::clock::now_us() - g_last_empty_poll_us >= kSpinUs) return false;
	SDL_Event ev;
	if (!SDL_WaitEventTimeout(&ev, 1)) return false;
	handle_event(ev);
	pump_host_events();
	deliver_activations();
	return true;
}

bool is_input(Type t) {
	switch (t) {
	case Type::key_down:
	case Type::key_up:
	case Type::character:
	case Type::system_character:
	case Type::mouse_move:
	case Type::button_down:
	case Type::button_up:
	case Type::double_click:
	case Type::wheel:
	case Type::close: return true;
	default: return false;
	}
}

// Input waiting for the pumps (keys, mouse, posted characters and keys, a
// close, or pending activations); painting and timers are not.
bool input_pending() {
	std::lock_guard lk(g_lock);
	return !g_queue.input.empty() || !g_activations.empty() ||
	       std::any_of(g_queue.posted.begin(), g_queue.posted.end(), [](const Event& e) { return is_input(e.type); });
}

// Sleeps until `until`, a touch long press, a host event, or a timer callback.
void sleep_out(uint32_t until) {
	rounds::sleeping(true);
	if (rounds::game_code_ran_since_take()) {
		rounds::sleeping(false);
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
	rounds::sleeping(false);
}

void close_window() {
	std::lock_guard lk(g_lock);
	g_window.open = false;
	g_timers.clear();
}

// The area to be painted erased black, as far as it is on the screen.
void erase_black() {
	const display::Mode mode = display::current_mode();
	const Rect frame = g_window.frame;
	const int32_t screen_w = static_cast<int32_t>(mode.width), screen_h = static_cast<int32_t>(mode.height);
	const Rect on_screen = Rect{0, 0, frame.width(), frame.height()}.intersect(
	    Rect{-frame.left, -frame.top, screen_w - frame.left, screen_h - frame.top});
	const Rect r = (g_window.has_update ? g_window.update : Rect{0, 0, frame.width(), frame.height()}).intersect(on_screen);
	for (int32_t y = r.top; y < r.bottom; ++y) {
		uint32_t* row = display::screen() + static_cast<size_t>(y + frame.top) * display::screen_pitch() + frame.left;
		std::fill(row + r.left, row + r.right, 0u);
	}
	if (!r.empty()) display::damage(r.left + frame.left, r.top + frame.top, r.width(), r.height());
}

// The close's default: the game's handler asked, or the window closed.
void run_close() {
	if (!g_close_handler) {
		close_window();
		return;
	}
	if (!g_close_handler()) {
		PLATFORM_INFO("window closed; exiting");
		platform::host::process_exit(0);
	}
}

} // namespace

void wake() {
	SDL_Event ev{};
	ev.type = SDL_EVENT_USER;
	SDL_PushEvent(&ev);
}

void enqueue_input(Event e) {
	std::lock_guard lk(g_lock);
	if (!g_window.open) return;
	auto& q = g_queue.input;
	// Coalesce consecutive mouse moves, matching Windows.
	if (e.type == Type::mouse_move && !q.empty() && q.back().type == Type::mouse_move) q.back() = e;
	else q.push_back(e);
	wake();
}

bool post_close() {
	std::lock_guard lk(g_lock);
	if (!g_window.open) return false;
	auto& posted = g_queue.posted;
	// SDL emits both WINDOW_CLOSE_REQUESTED and QUIT for a single close button click.
	if (std::none_of(posted.begin(), posted.end(), [](const Event& e) { return e.type == Type::close; })) {
		posted.push_back(Event{Type::close});
		wake();
	}
	return true;
}

void post_display_change() {
	std::lock_guard lk(g_lock);
	if (!g_window.open) return;
	auto& posted = g_queue.posted;
	if (std::any_of(posted.begin(), posted.end(), [](const Event& e) { return e.type == Type::display_change; })) return;
	posted.push_back(Event{Type::display_change});
	wake();
}

void set_close_handler(CloseHandler handler) { g_close_handler = handler; }

std::optional<Placement> placement() {
	if (!g_window.open) return std::nullopt;
	Placement out{g_window.frame, std::nullopt};
	if (g_window.painting) out.painting = g_window.paint_area;
	return out;
}

} // namespace platform::host::game_window

namespace platform::timer {

uint32_t start(Firing firing, uint32_t interval, bool periodic, Callback callback) {
	platform::host::rounds::effect("timer::start");
	if (firing == Firing::threaded) return platform::host::start_threaded_timer(interval, periodic, callback);
	using namespace platform::host::game_window;
	std::lock_guard lk(g_lock);
	for (auto& t : g_timers) {
		if (t.callback.user == callback.user) {
			t.period = interval;
			t.callback = callback;
			t.due = platform::host::ticks_ms() + interval;
			return t.id;
		}
	}
	const uint32_t id = g_next_timer_id++;
	g_timers.push_back(Timer{id, interval, platform::host::ticks_ms() + interval, callback});
	wake();
	return id;
}

bool cancel(Firing firing, uint32_t id) {
	platform::host::rounds::effect("timer::cancel");
	if (firing == Firing::threaded) return platform::host::cancel_threaded_timer(id);
	using namespace platform::host::game_window;
	std::lock_guard lk(g_lock);
	return std::erase_if(g_timers, [&](const Timer& t) { return t.id == id; }) != 0;
}

} // namespace platform::timer

namespace platform::window {

Opened open(const char* title, Handler handler) {
	using namespace platform::host::game_window;
	const platform::display::Size size = platform::display::screen_size();
	const int32_t width = static_cast<int32_t>(size.width), height = static_cast<int32_t>(size.height);
	{
		std::lock_guard lk(g_lock);
		g_window = Window{};
		g_window.open = true;
		g_window.frame = Rect{0, 0, width, height};
		g_window.handler = handler;
	}
	PLATFORM_INFO("window '%s', %dx%d", title, width, height);
	platform::host::display::init();
	platform::host::display::set_title(title);
	if (!platform::clock::watching()) sync_lock_keys();
	deliver_size();
	return Opened{width, height};
}

void close() {
	platform::host::rounds::effect("window::close");
	if (platform::host::game_window::g_window.open) platform::host::game_window::close_window();
}

bool show() {
	using namespace platform::host::game_window;
	platform::host::rounds::effect("window::show");
	if (!g_window.open) return false;
	if (g_window.visible) return true;
	g_window.visible = true;
	platform::host::display::show();
	Event activate{Event::Type::activate};
	activate.active = true;
	deliver(activate);
	platform::host::game_window::invalidate(nullptr, true);
	return false;
}

bool set_bounds(const Rect& bounds) {
	using namespace platform::host::game_window;
	platform::host::rounds::effect("window::set_bounds");
	if (!g_window.open) return false;
	const Rect was = g_window.frame;
	const bool sized = bounds.width() != was.width() || bounds.height() != was.height();
	const bool moved = bounds.left != was.left || bounds.top != was.top;
	g_window.frame = bounds;
	PLATFORM_DEBUG("window at %d,%d %dx%d", bounds.left, bounds.top, bounds.width(), bounds.height());
	if (sized) deliver_size();
	if (sized || moved) platform::host::game_window::invalidate(nullptr, true);
	return true;
}

std::optional<Rect> bounds() {
	using namespace platform::host::game_window;
	if (!g_window.open) return std::nullopt;
	return g_window.frame;
}

void invalidate(const Rect* area) {
	using namespace platform::host::game_window;
	std::lock_guard lk(g_lock);
	if (g_window.open) platform::host::game_window::invalidate(area, false);
}

Point pointer() {
	using namespace platform::host::game_window;
	pump_host_events();
	Point p{g_mouse_x, g_mouse_y};
	if (g_window.open) {
		p.x = static_cast<int32_t>(static_cast<uint32_t>(p.x) - static_cast<uint32_t>(g_window.frame.left));
		p.y = static_cast<int32_t>(static_cast<uint32_t>(p.y) - static_cast<uint32_t>(g_window.frame.top));
	}
	return p;
}

bool has_focus() {
	using namespace platform::host::game_window;
	return g_focus && g_window.open;
}

bool peek(Event& out, Filter filter, bool remove) {
	using namespace platform::host::game_window;
	pump_host_events();
	deliver_activations();
	platform::host::display::present();
	Event e;
	const bool input = filter.has(Event::Type::key_down) || filter.has(Event::Type::button_down);
	bool found = find_event(filter, remove, &e);
	if (!found && input && pace_empty_poll()) found = find_event(filter, remove, &e);
	if (!found) {
		if (input) {
			platform::host::autotest::polled();
			g_last_empty_poll_us = platform::clock::now_us();
		}
		// Polling loops need virtual time to advance so their timers can fire.
		platform::clock::advance_us(100);
		return false;
	}
	out = e;
	return true;
}

bool wait() {
	using namespace platform::host::game_window;
	for (;;) {
		pump_host_events();
		if (!g_activations.empty()) {
			deliver_activations();
			return true;
		}
		Event e;
		if (find_event(Filter::any, false, &e)) return true;
		wait_for_input();
	}
}

void dispatch(const Event& e) {
	using namespace platform::host::game_window;
	switch (e.type) {
	case Event::Type::scheduled:
		platform::host::rounds::game_code_ran();
		e.timer.tick(e.timer_id, e.timer.user);
		return;
	case Event::Type::close:
		if (!g_window.open) return;
		platform::host::rounds::game_code_ran();
		run_close();
		return;
	case Event::Type::display_change:
		if (g_window.open) platform::host::rounds::game_code_ran();
		return;
	case Event::Type::paint: {
		if (!g_window.open) return;
		// The area to be painted, erased first where that was asked for, no
		// longer is; what is presented in the window is clipped to it while
		// the handler paints.
		Event paint{Event::Type::paint};
		paint.area = g_window.has_update ? g_window.update : Rect{};
		if (g_window.erase) erase_black();
		g_window.has_update = false;
		g_window.erase = false;
		g_window.painting = true;
		g_window.paint_area = paint.area;
		deliver(paint);
		g_window.painting = false;
		return;
	}
	default: deliver(e); return;
	}
}

bool post_key_down(platform::input::Key key) {
	platform::host::rounds::effect("window::post_key_down");
	Event e{Event::Type::key_down};
	e.key = key;
	return platform::host::game_window::post(e);
}

bool post_timer_tick(void* timer_object) {
	platform::host::rounds::effect("window::post_timer_tick");
	Event e{Event::Type::timer_tick};
	e.tick_object = timer_object;
	return platform::host::game_window::post(e);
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
	using namespace platform::host::game_window;
	namespace hr = platform::host::rounds;
	namespace pr = platform::rounds;
	const pr::Seen seen = hr::take(round.address(), invocation);
	const bool deterministic = platform::clock::deterministic();
	if (waits_spin() && !deterministic) return;
	const uint32_t now = platform::host::tick_count();
	const std::optional<uint32_t> until = seen.readings ? still(seen.first) : std::nullopt;
	const bool sleep = pr::would_sleep(seen, until, now, input_pending());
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

} // namespace platform::window

namespace platform::display {

Size screen_size() {
	namespace display = platform::host::display;
	if (!display::ready()) display::init();
	const auto mode = display::current_mode();
	return {mode.width, mode.height};
}

bool fit_wanted() { return platform::host::display::fit_wanted(); }

std::optional<Size> refit() {
	using namespace platform::host::game_window;
	platform::host::rounds::effect("display::refit");
	const auto size = platform::host::display::refit();
	if (!size) return std::nullopt;
	g_mouse_x = std::clamp<int32_t>(g_mouse_x, 0, static_cast<int32_t>(size->first) - 1);
	g_mouse_y = std::clamp<int32_t>(g_mouse_y, 0, static_cast<int32_t>(size->second) - 1);
	return Size{size->first, size->second};
}

} // namespace platform::display