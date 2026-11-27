// The window procedure of jgl.dll's window (0x1003c730) and its handlers
// (0x1003cc10 to 0x1003cec0): Windows' messages turned into calls of the exe's
// event sink (jgl/include/jgl/graphsy.h's sink_slot, Init's first argument,
// civ3/engine/event_sink.cpp), the window's palette realized, its painting,
// and what the procedure leaves to Windows (platform::window).
//
// The queued WM_USER+1 carries an EngineTimer pointer to sink slot 0x30.
// Its pointer travels separately from keyboard and mouse message words.

#include "civ3/guest/jgl_override.h"
#include "jgl/graphsy.h"
#include "jgl/palette.h"
#include "jgl/surface.h"
#include "platform/window.h"

namespace jgl::window {
uint32_t realize_palette(uint32_t window);
uint32_t on_paint(uint32_t window);
uint32_t on_activate(uint32_t window, uint32_t state, uint32_t lparam, uint32_t minimized);
uint32_t on_key(uint32_t window, uint32_t key, uint32_t down, uint32_t, uint32_t);
uint32_t on_char(uint32_t, uint32_t character, uint32_t);
uint32_t on_size(uint32_t, uint32_t, uint32_t width, uint32_t height);
uint32_t on_hit_test(uint32_t, int32_t x, int32_t y);
uint32_t on_wheel(uint32_t, int32_t delta, int32_t x, int32_t y, uint32_t);
uint32_t on_mouse_move(uint32_t, int32_t x, int32_t y, uint32_t);
uint32_t on_left_down(uint32_t, uint32_t double_click, int32_t x, int32_t y, uint32_t);
uint32_t on_left_up(uint32_t, int32_t x, int32_t y, uint32_t);
uint32_t on_right_down(uint32_t, uint32_t double_click, int32_t x, int32_t y, uint32_t);
uint32_t on_right_up(uint32_t, int32_t x, int32_t y, uint32_t);
uint32_t on_copy_data(uint32_t, uint32_t, civ3::gaddr<const void>);
}

namespace {

namespace message = jgl::message;
// A coordinate of an lparam as the original takes it: its low or high half,
// signed (movsx), or the high half unsigned (shr), as the key messages' is.
uint32_t low_signed(uint32_t v) { return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v))); }
uint32_t high_signed(uint32_t v) { return low_signed(v >> 16); }

// WM_SYSCOMMAND's screen saver and monitor power-off, which the window
// refuses (SC_SCREENSAVE, SC_MONITORPOWER).
constexpr uint32_t screen_save = 0xf140, monitor_power = 0xf170;
// WM_POWERBROADCAST's query of a suspension (PBT_APMQUERYSUSPEND), which it
// denies (BROADCAST_QUERY_DENY).
constexpr uint32_t query_suspend = 0, deny = 0x424d5144;

// The numeric keypad's keys (VK_NUMPAD0 to VK_DIVIDE), whose characters a
// key down discards.
constexpr uint32_t first_pad_key = 0x60, last_pad_key = 0x6f;

} // namespace

uint32_t jgl::window::dispatch(const platform::window::Message& m) {
	if (m.message == message::timer) {
		event_sink()->timer(civ3::pointer_from_host<void>(m.timer_object));
		return platform::window::default_procedure(m.window, m.message, 0, 0);
	}
	if (m.message == message::copy_data)
		return on_copy_data(m.window, m.wparam, civ3::pointer_from_host<const void>(m.copy_data));
	return procedure(m.window, m.message, m.wparam, m.lparam);
}

uint32_t jgl::window::procedure(uint32_t window, uint32_t msg, uint32_t wparam, uint32_t lparam) {
	switch (msg) {
	case message::size:
		jgl::window::on_size(window, wparam, low_signed(lparam), high_signed(lparam));
		return 0;
	case message::activate:
		jgl::window::on_activate(window, wparam & 0xffff, lparam, wparam >> 16);
		return 0;
	case message::paint:
		jgl::window::on_paint(window);
		return 0;
	case message::copy_data: return jgl::window::on_copy_data(window, wparam, nullptr);
	case message::hit_test: return jgl::window::on_hit_test(window, low_signed(lparam), high_signed(lparam));
	case message::key_down:
	case message::sys_key_down:
		jgl::window::on_key(window, wparam, 1, low_signed(lparam), lparam >> 16);
		return 0;
	case message::key_up:
	case message::sys_key_up:
		jgl::window::on_key(window, wparam, 0, low_signed(lparam), lparam >> 16);
		return 0;
	case message::character:
		jgl::window::on_char(window, wparam, low_signed(lparam));
		return 0;
	case message::mouse_move:
		jgl::window::on_mouse_move(window, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::left_down:
	case message::left_double:
		jgl::window::on_left_down(window, msg == message::left_double ? 1u : 0u, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::left_up:
		jgl::window::on_left_up(window, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::right_down:
	case message::right_double:
		jgl::window::on_right_down(window, msg == message::right_double ? 1u : 0u, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::right_up:
		jgl::window::on_right_up(window, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::wheel:
		jgl::window::on_wheel(window, high_signed(wparam), low_signed(lparam), high_signed(lparam), wparam & 0xffff);
		break;
	case message::power:
		if (wparam == query_suspend) return deny;
		[[fallthrough]];
	case message::sys_command:
		if (wparam == screen_save || wparam == monitor_power) return 0;
		break;
	case message::query_new_palette: return jgl::window::realize_palette(window) & 0xffff;
	case message::palette_changed:
		jgl::window::on_palette_changed(window, wparam);
		return 0;
	case message::timer: event_sink()->timer(nullptr); break;
	default: break;
	}
	return platform::window::default_procedure(window, msg, wparam, lparam);
}

// The global palette realized in the window (WM_QUERYNEWPALETTE's): 1.
uint32_t jgl::window::realize_palette(uint32_t window) {
	platform::window::realize_palette(window, jgl::global_hpalette());
	return 1;
}

// WM_PALETTECHANGED: the palette realized again where another window changed
// it.
uint32_t jgl::window::on_palette_changed(uint32_t window, uint32_t changer) {
	if (window == changer) return window;
	return jgl::window::realize_palette(window);
}

// WM_PAINT: the area to paint given to the sink as a RECT, which stays where
// the original's frame has it (0x50 bytes below the entry), as the sink
// reads it through its address.
uint32_t jgl::window::on_paint(uint32_t window) {
	const platform::window::Paint paint = platform::window::begin_paint(window);
	if (!paint.dc) return 0;
	civ3::storage_t<Rect> rect_storage{};
	const jgl::Rect rect = civ3::local_view<Rect>(rect_storage);
	rect.left() = paint.area.left;
	rect.top() = paint.area.top;
	rect.right() = paint.area.right;
	rect.bottom() = paint.area.bottom;
	event_sink()->paint(rect);
	platform::window::end_paint(window, paint.dc);
	return 1;
}

// WM_ACTIVATE: the window to be painted whole; the palette realized where it
// is activated and not minimized; the sink told, and Windows.
uint32_t jgl::window::on_activate(uint32_t window, uint32_t state, uint32_t lparam, uint32_t minimized) {
	platform::window::invalidate(window, 0, false);
	if (state && !minimized) jgl::window::realize_palette(window);
	event_sink()->activate(state, minimized);
	return platform::window::default_procedure(window, message::activate, (minimized & 0xffff) << 16 | (state & 0xffff), lparam);
}

// A key's message, to the sink; then, for a key down, the characters it
// made: those of the numeric keypad's keys discarded, the others handled
// at once (graphsy slot 0x138, each one until none is left).
uint32_t jgl::window::on_key(uint32_t window, uint32_t key, uint32_t down, uint32_t, uint32_t) {
	const uint32_t told = event_sink()->key(key, down);
	if (!down) return told;
	if (key >= first_pad_key && key <= last_pad_key) {
		platform::window::Message m;
		while (platform::window::peek(m, window, message::character, message::character, true)) {}
		return 0;
	}
	const Graphsy graphsy = *graphsy_object();
	while (graphsy.pump_char()) {}
	return 0;
}

// The other messages, each to its slot of the sink.
uint32_t jgl::window::on_char(uint32_t, uint32_t character, uint32_t) { return event_sink()->character(character); }
uint32_t jgl::window::on_size(uint32_t, uint32_t, uint32_t width, uint32_t height) { return event_sink()->size(width, height); }
uint32_t jgl::window::on_hit_test(uint32_t, int32_t x, int32_t y) { return event_sink()->hit_test(x, y); }
uint32_t jgl::window::on_wheel(uint32_t, int32_t delta, int32_t x, int32_t y, uint32_t) { return event_sink()->wheel(delta, x, y); }
uint32_t jgl::window::on_mouse_move(uint32_t, int32_t x, int32_t y, uint32_t) { return event_sink()->mouse_move(x, y); }
uint32_t jgl::window::on_left_down(uint32_t, uint32_t double_click, int32_t x, int32_t y, uint32_t) { return event_sink()->left_down(double_click, x, y); }
uint32_t jgl::window::on_left_up(uint32_t, int32_t x, int32_t y, uint32_t) { return event_sink()->left_up(x, y); }
uint32_t jgl::window::on_right_down(uint32_t, uint32_t double_click, int32_t x, int32_t y, uint32_t) { return event_sink()->right_down(double_click, x, y); }
uint32_t jgl::window::on_right_up(uint32_t, int32_t x, int32_t y, uint32_t) { return event_sink()->right_up(x, y); }

// WM_COPYDATA: 0. The original calls the callback at 0x10070f38 where there
// is one, which only graphsy slot 0x154 (0x1003c180) sets, and no code calls
// that slot; the constructor of graphsy's member at +0x04 (0x1003c720)
// clears it.
uint32_t jgl::window::on_copy_data(uint32_t, uint32_t, civ3::gaddr<const void>) {
	return 0;
}

