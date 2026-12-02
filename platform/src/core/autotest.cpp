#include "platform/host/autotest.h"
#include "civ3-autotest/src/bridge.rs.h"
#include "civ3-core/src/bridge.rs.h"
#include "profile.h"

#include "platform/dialog.h"
#include "platform/host/display.h"
#include "platform/host/game_window.h"
#include "platform/host/net.h"
#include "platform/host/process.h"
#include "platform/host/rounds.h"
#include "platform/log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string_view>

#ifdef __linux__
#include "instance_lock.h"
#include "platform/file.h"
#include "platform/host/config.h"
#include "platform/stream.h"
#include "platform/vfs.h"
#include <cerrno>
extern "C" {
#include "civ3_slot.h"
}
#endif

namespace {
using namespace platform::host;

rust::Slice<const uint8_t> bytes(std::string_view text) {
	return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}

std::string text(rust::Slice<const uint8_t> payload) {
	return {reinterpret_cast<const char*>(payload.data()), payload.size()};
}

void copy_bytes(rust::Vec<uint8_t>& dest, std::string_view src) {
	dest.reserve(src.size());
	for (const uint8_t b : bytes(src)) dest.push_back(b);
}

std::array<uint32_t, 4> wait_sites() {
	std::array<uint32_t, 4> sites{};
	const auto* scope = autotest::WaitSite::current;
	for (auto& site : sites) {
		if (!scope) break;
		site = scope->function;
		scope = scope->caller;
	}
	return sites;
}

autotest::ValueHash g_value_hash = nullptr;
autotest::RandState g_rand_state = nullptr;

void push_mouse(int x, int y, Uint8 button, bool down) {
	float wx, wy;
	display::screen_to_window(x, y, &wx, &wy);
	SDL_Event ev{};
	const auto window = SDL_GetWindowID(display::window());
	if (button == 0) {
		ev.type = SDL_EVENT_MOUSE_MOTION;
		ev.motion.windowID = window;
		ev.motion.which = autotest::kScriptDevice;
		ev.motion.x = wx;
		ev.motion.y = wy;
	} else {
		ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
		ev.button.windowID = window;
		ev.button.which = autotest::kScriptDevice;
		ev.button.button = button;
		ev.button.down = down;
		ev.button.clicks = 1;
		ev.button.x = wx;
		ev.button.y = wy;
	}
	SDL_PushEvent(&ev);
}

SDL_Keymod modifier_for(SDL_Keycode key) {
	switch (key) {
	case SDLK_LSHIFT: return SDL_KMOD_LSHIFT;
	case SDLK_RSHIFT: return SDL_KMOD_RSHIFT;
	case SDLK_LCTRL: return SDL_KMOD_LCTRL;
	case SDLK_RCTRL: return SDL_KMOD_RCTRL;
	case SDLK_LALT: return SDL_KMOD_LALT;
	case SDLK_RALT: return SDL_KMOD_RALT;
	case SDLK_LGUI: return SDL_KMOD_LGUI;
	case SDLK_RGUI: return SDL_KMOD_RGUI;
	default: return SDL_KMOD_NONE;
	}
}

} // namespace

namespace platform::autotest_bridge {
bool display_ready() { return host::display::ready(); }
ScreenView screen_view() {
	const auto mode = host::display::current_mode();
	return {mode.width, mode.height, host::display::screen_pitch(), host::display::screen()};
}
uint64_t digest_row(rust::Slice<const uint32_t> row, uint64_t seed) {
	return host::rounds::digest(row.data(), row.size() * sizeof(uint32_t), seed);
}
bool presented_shot(rust::Slice<const uint8_t> path, int32_t width, int32_t height) {
	return host::display::save_presented(text(path), width, height);
}
uint32_t cursor() { return static_cast<uint32_t>(game_window::shown_cursor()); }

KeyBinding key_from_name(rust::Slice<const uint8_t> name) {
	const auto key_name = text(name);
	const auto key = key_name == "shift" ? SDLK_LSHIFT : key_name == "ctrl" ? SDLK_LCTRL :
	                 key_name == "alt" ? SDLK_LALT : SDL_GetKeyFromName(key_name.c_str());
	return {key, modifier_for(key)};
}
void move_pointer(int32_t x, int32_t y) { push_mouse(x, y, 0, false); }
void mouse_button(int32_t x, int32_t y, MouseButton button, bool down) {
	const auto id = button == MouseButton::Left ? SDL_BUTTON_LEFT :
	                button == MouseButton::Middle ? SDL_BUTTON_MIDDLE : SDL_BUTTON_RIGHT;
	push_mouse(x, y, id, down);
}
void wheel(int32_t notches) {
	SDL_Event ev{};
	ev.type = SDL_EVENT_MOUSE_WHEEL;
	ev.wheel.windowID = SDL_GetWindowID(host::display::window());
	ev.wheel.which = autotest::kScriptDevice;
	ev.wheel.y = static_cast<float>(notches);
	SDL_PushEvent(&ev);
}
void touch(TouchPhase phase, uint64_t finger, int32_t x, int32_t y) {
	float wx, wy;
	host::display::screen_to_window(x, y, &wx, &wy);
	const auto window = host::display::window();
	int w = 1, h = 1;
	SDL_GetWindowSize(window, &w, &h);
	SDL_Event ev{};
	ev.type = phase == TouchPhase::Down ? SDL_EVENT_FINGER_DOWN :
	          phase == TouchPhase::Up ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION;
	ev.tfinger.windowID = SDL_GetWindowID(window);
	ev.tfinger.touchID = autotest::kScriptDevice;
	ev.tfinger.fingerID = finger;
	ev.tfinger.x = wx / static_cast<float>(std::max(w, 1));
	ev.tfinger.y = wy / static_cast<float>(std::max(h, 1));
	ev.tfinger.pressure = phase == TouchPhase::Up ? 0.0f : 1.0f;
	SDL_PushEvent(&ev);
}
void focus(bool gained) { game_window::queue_focus(gained); }
void close_window() { game_window::queue_close(); }
void resize(uint32_t width, uint32_t height) { host::display::request_fit(width, height); }
void key_event(uint32_t code, bool down, uint16_t modifiers) {
	SDL_Event ev{};
	ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	ev.key.windowID = SDL_GetWindowID(host::display::window());
	ev.key.which = autotest::kScriptDevice;
	ev.key.key = code;
	ev.key.scancode = SDL_GetScancodeFromKey(code, nullptr);
	ev.key.mod = modifiers;
	ev.key.down = down;
	SDL_PushEvent(&ev);
}
#ifndef _WIN32
bool window_quit_requested() {
	SDL_PumpEvents();
	SDL_Event event;
	return SDL_PeepEvents(&event, 1, SDL_PEEKEVENT, SDL_EVENT_QUIT, SDL_EVENT_QUIT) > 0;
}
#endif
void answer_dialog(rust::Slice<const uint8_t> path, bool cancel) {
	dialog::answer(cancel ? std::nullopt : std::optional(text(path)));
}

void net_take() { host::net::take(); }
bool net_flush(uint64_t timeout, rust::Vec<uint8_t>& error) {
	std::string message;
	if (host::net::flush(timeout, message)) return true;
	copy_bytes(error, message);
	return false;
}
bool net_wait(uint32_t players, uint64_t timeout, rust::Vec<uint8_t>& error) {
	std::string message;
	if (host::net::wait_players(players, timeout, message)) return true;
	copy_bytes(error, message);
	return false;
}
void net_leave() { host::net::leave(); }

uint64_t profile_stamp() { return profile::stamp(); }
void profile_interval(Interval phase, uint64_t start) {
	const auto native = phase == Interval::Startup ? profile::Phase::Startup :
	                    phase == Interval::Wait ? profile::Phase::Wait : profile::Phase::Input;
	profile::interval(native, start);
}
uint64_t profile_begin_screen_hash(uint64_t& outer_children) {
	return core_bridge::profile_begin_span(outer_children);
}
void profile_end_screen_hash(uint64_t start, uint64_t outer_children) {
	core_bridge::profile_end_span(static_cast<uint8_t>(profile::Phase::ScreenHash), start, outer_children);
}
void register_exit(bool profile_on, bool control) {
	if (profile_on) at_process_exit(profile::write);
	if (control) at_process_exit(close_control);
}
void process_exit(uint32_t code) { host::process_exit(code); }
void immediate_exit(int32_t code) { std::_Exit(code); }

ValueDigest value_digest(rust::Slice<const uint8_t> path, bool writing) {
	if (!g_value_hash) return {};
	profile::Span measured(profile::Phase::ValueHash);
	std::FILE* dump = nullptr;
	const auto name = text(path);
	if (writing && !(dump = std::fopen(name.c_str(), "w"))) {
		PLATFORM_ERROR("value dump: cannot write %s", name.c_str());
		host::process_exit(1);
	}
	uint64_t elsewhere = 0;
	const auto hash = g_value_hash(dump, elsewhere);
	if (dump && std::fclose(dump) != 0) {
		PLATFORM_ERROR("value dump: cannot write %s", name.c_str());
		host::process_exit(1);
	}
	return {true, hash, elsewhere};
}

#ifdef __linux__
void flush_native_streams() { stream::flush_all(); std::fflush(nullptr); }
rust::Vec<int32_t> guest_descriptors() {
	rust::Vec<int32_t> descriptors;
	for (const auto fd : file::descriptors()) descriptors.push_back(fd);
	return descriptors;
}
rust::Vec<uint8_t> overlay_path() {
	rust::Vec<uint8_t> path;
	if (vfs::overlay_active()) copy_bytes(path, vfs::overlay_dir().string());
	return path;
}
void move_overlay(rust::Slice<const uint8_t> from, rust::Slice<const uint8_t> to) {
	const auto destination = text(to);
	vfs::move_overlay(destination);
	host::move_config_path(text(from), destination);
	process::move_instance_lock();
}
int32_t instance_lock_descriptor() { return process::instance_lock_descriptor(); }
void release_instance_lock() { process::release_instance_lock_for_exit(); }
Slot::~Slot() { civ3_slots_release(slots_); }
rust::Slice<const int32_t> Slot::descriptors() const {
	size_t count = 0;
	const auto* fds = civ3_slots_fds(slots_, &count);
	return {fds, count};
}
std::unique_ptr<Slot> acquire_slot() {
	if (auto* slots = civ3_slots_acquire_first(root_slot_free)) return std::make_unique<Slot>(slots);
	if (errno == ECANCELED) return {};
	platform::fatal("prefix: cannot take a slot for a suffix");
}
#endif
} // namespace platform::autotest_bridge

namespace platform::host::autotest {
void init() { autotest_bridge::init(); }
void load_script(const std::string& script, const std::string& where) {
	autotest_bridge::load_script(bytes(script), bytes(where));
}
bool discard_steps() { return autotest_bridge::discard_steps(); }
void tick() { autotest_bridge::tick(); }
uint64_t next_due_us() { return autotest_bridge::next_due_us(); }
void wait_begin() { autotest_bridge::wait_begin(wait_sites()); }
void wait_end() { autotest_bridge::wait_end(); }
void polled() { autotest_bridge::polled(wait_sites()); }
void charged(uint64_t us) { autotest_bridge::charged(us); }
void set_value_hash(ValueHash fn) { g_value_hash = fn; }
ValueHash value_hash() { return g_value_hash; }
void set_rand_state(RandState fn) { g_rand_state = fn; }
RandState rand_state() { return g_rand_state; }
uint64_t screen_digest() { return autotest_bridge::screen_digest(); }
std::string state_report() { return std::string(autotest_bridge::state_report()); }
bool save_screenshot(const std::string& path) { return autotest_bridge::save_screenshot(bytes(path)); }
} // namespace platform::host::autotest
