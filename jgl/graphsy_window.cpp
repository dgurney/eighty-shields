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
uint32_t realize_palette(rc::Cpu& c, uint32_t window);
uint32_t on_paint(rc::Cpu& c, uint32_t window);
uint32_t on_activate(rc::Cpu& c, uint32_t window, uint32_t state, uint32_t lparam, uint32_t minimized);
uint32_t on_key(rc::Cpu& c, uint32_t window, uint32_t key, uint32_t down, uint32_t, uint32_t);
uint32_t on_char(rc::Cpu& c, uint32_t, uint32_t character, uint32_t);
uint32_t on_size(rc::Cpu& c, uint32_t, uint32_t, uint32_t width, uint32_t height);
uint32_t on_hit_test(rc::Cpu& c, uint32_t, int32_t x, int32_t y);
uint32_t on_wheel(rc::Cpu& c, uint32_t, int32_t delta, int32_t x, int32_t y, uint32_t);
uint32_t on_mouse_move(rc::Cpu& c, uint32_t, int32_t x, int32_t y, uint32_t);
uint32_t on_left_down(rc::Cpu& c, uint32_t, uint32_t double_click, int32_t x, int32_t y, uint32_t);
uint32_t on_left_up(rc::Cpu& c, uint32_t, int32_t x, int32_t y, uint32_t);
uint32_t on_right_down(rc::Cpu& c, uint32_t, uint32_t double_click, int32_t x, int32_t y, uint32_t);
uint32_t on_right_up(rc::Cpu& c, uint32_t, int32_t x, int32_t y, uint32_t);
uint32_t on_copy_data(rc::Cpu&, uint32_t, uint32_t, civ3::gaddr<const void>);
}

JGL_NATIVE(cdecl, jgl::window::realize_palette, graphsy_realize_palette);
JGL_NATIVE(cdecl, jgl::window::on_paint, graphsy_on_paint);
JGL_NATIVE(cdecl, jgl::window::on_activate, graphsy_on_activate);
JGL_NATIVE(cdecl, jgl::window::on_key, graphsy_on_key);
JGL_NATIVE(cdecl, jgl::window::on_char, graphsy_on_char);
JGL_NATIVE(cdecl, jgl::window::on_size, graphsy_on_size);
JGL_NATIVE(cdecl, jgl::window::on_hit_test, graphsy_on_hit_test);
JGL_NATIVE(cdecl, jgl::window::on_wheel, graphsy_on_wheel);
JGL_NATIVE(cdecl, jgl::window::on_mouse_move, graphsy_on_mouse_move);
JGL_NATIVE(cdecl, jgl::window::on_left_down, graphsy_on_left_down);
JGL_NATIVE(cdecl, jgl::window::on_left_up, graphsy_on_left_up);
JGL_NATIVE(cdecl, jgl::window::on_right_down, graphsy_on_right_down);
JGL_NATIVE(cdecl, jgl::window::on_right_up, graphsy_on_right_up);
JGL_NATIVE(cdecl, jgl::window::on_copy_data, graphsy_on_copy_data);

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

uint32_t jgl::window::dispatch(rc::Cpu& c, const platform::window::Message& m) {
	if (m.message == message::timer) {
		event_sink(c)->timer(c, civ3::pointer_from_host<void>(c, m.timer_object));
		return platform::window::default_procedure(c, m.window, m.message, 0, 0);
	}
	if (m.message == message::copy_data)
		return on_copy_data(c, m.window, m.wparam, civ3::pointer_from_host<const void>(c, m.copy_data));
	return procedure(c, m.window, m.message, m.wparam, m.lparam);
}

uint32_t jgl::window::procedure(rc::Cpu& c, uint32_t window, uint32_t msg, uint32_t wparam, uint32_t lparam) {
	switch (msg) {
	case message::size:
		civ3::direct<jgl::window::on_size>(c, window, wparam, low_signed(lparam), high_signed(lparam));
		return 0;
	case message::activate:
		civ3::direct<jgl::window::on_activate>(c, window, wparam & 0xffff, lparam, wparam >> 16);
		return 0;
	case message::paint:
		civ3::direct<jgl::window::on_paint>(c, window);
		return 0;
	case message::copy_data: return civ3::direct<jgl::window::on_copy_data>(c, window, wparam, nullptr);
	case message::hit_test: return civ3::direct<jgl::window::on_hit_test>(c, window, low_signed(lparam), high_signed(lparam));
	case message::key_down:
	case message::sys_key_down:
		civ3::direct<jgl::window::on_key>(c, window, wparam, 1, low_signed(lparam), lparam >> 16);
		return 0;
	case message::key_up:
	case message::sys_key_up:
		civ3::direct<jgl::window::on_key>(c, window, wparam, 0, low_signed(lparam), lparam >> 16);
		return 0;
	case message::character:
		civ3::direct<jgl::window::on_char>(c, window, wparam, low_signed(lparam));
		return 0;
	case message::mouse_move:
		civ3::direct<jgl::window::on_mouse_move>(c, window, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::left_down:
	case message::left_double:
		civ3::direct<jgl::window::on_left_down>(c, window, msg == message::left_double ? 1u : 0u, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::left_up:
		civ3::direct<jgl::window::on_left_up>(c, window, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::right_down:
	case message::right_double:
		civ3::direct<jgl::window::on_right_down>(c, window, msg == message::right_double ? 1u : 0u, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::right_up:
		civ3::direct<jgl::window::on_right_up>(c, window, low_signed(lparam), high_signed(lparam), wparam);
		return 0;
	case message::wheel:
		civ3::direct<jgl::window::on_wheel>(c, window, high_signed(wparam), low_signed(lparam), high_signed(lparam), wparam & 0xffff);
		break;
	case message::power:
		if (wparam == query_suspend) return deny;
		[[fallthrough]];
	case message::sys_command:
		if (wparam == screen_save || wparam == monitor_power) return 0;
		break;
	case message::query_new_palette: return civ3::direct<jgl::window::realize_palette>(c, window) & 0xffff;
	case message::palette_changed:
		civ3::direct<jgl::window::on_palette_changed>(c, window, wparam);
		return 0;
	case message::timer: event_sink(c)->timer(c, nullptr); break;
	default: break;
	}
	return platform::window::default_procedure(c, window, msg, wparam, lparam);
}

// The global palette realized in the window (WM_QUERYNEWPALETTE's): 1.
uint32_t jgl::window::realize_palette(rc::Cpu& c, uint32_t window) {
	platform::window::realize_palette(c, window, jgl::global_hpalette(c));
	return 1;
}

// WM_PALETTECHANGED: the palette realized again where another window changed
// it.
uint32_t jgl::window::on_palette_changed(rc::Cpu& c, uint32_t window, uint32_t changer) {
	if (window == changer) return window;
	return civ3::direct<jgl::window::realize_palette>(c, window);
}

// WM_PAINT: the area to paint given to the sink as a RECT, which stays where
// the original's frame has it (0x50 bytes below the entry), as the sink
// reads it through its address.
uint32_t jgl::window::on_paint(rc::Cpu& c, uint32_t window) {
	const platform::window::Paint paint = platform::window::begin_paint(c, window);
	if (!paint.dc) return 0;
	constexpr uint32_t call_depth = 0x54;
	civ3::storage_t<Rect> rect_storage{};
	const jgl::Rect rect = civ3::local_view<Rect>(rect_storage);
	rect.left() = paint.area.left;
	rect.top() = paint.area.top;
	rect.right() = paint.area.right;
	rect.bottom() = paint.area.bottom;
	event_sink(c)->paint_at(c, call_depth, rect);
	platform::window::end_paint(c, window, paint.dc);
	return 1;
}

// WM_ACTIVATE: the window to be painted whole; the palette realized where it
// is activated and not minimized; the sink told, and Windows.
uint32_t jgl::window::on_activate(rc::Cpu& c, uint32_t window, uint32_t state, uint32_t lparam, uint32_t minimized) {
	platform::window::invalidate(c, window, 0, false);
	if (state && !minimized) civ3::direct<jgl::window::realize_palette>(c, window);
	event_sink(c)->activate(c, state, minimized);
	return platform::window::default_procedure(c, window, message::activate, (minimized & 0xffff) << 16 | (state & 0xffff),
	                                           lparam);
}

// A key's message, to the sink; then, for a key down, the characters it
// made: those of the numeric keypad's keys discarded, the others handled
// at once (graphsy slot 0x138, each one until none is left).
uint32_t jgl::window::on_key(rc::Cpu& c, uint32_t window, uint32_t key, uint32_t down, uint32_t, uint32_t) {
	const uint32_t told = event_sink(c)->key(c, key, down);
	if (!down) return told;
	if (key >= first_pad_key && key <= last_pad_key) {
		platform::window::Message m;
		while (platform::window::peek(c, m, window, message::character, message::character, true)) {}
		return 0;
	}
	const Graphsy graphsy = *graphsy_object(c);
	while (graphsy.pump_char(c)) {}
	return 0;
}

// The other messages, each to its slot of the sink.
uint32_t jgl::window::on_char(rc::Cpu& c, uint32_t, uint32_t character, uint32_t) { return event_sink(c)->character(c, character); }
uint32_t jgl::window::on_size(rc::Cpu& c, uint32_t, uint32_t, uint32_t width, uint32_t height) { return event_sink(c)->size(c, width, height); }
uint32_t jgl::window::on_hit_test(rc::Cpu& c, uint32_t, int32_t x, int32_t y) { return event_sink(c)->hit_test(c, x, y); }
uint32_t jgl::window::on_wheel(rc::Cpu& c, uint32_t, int32_t delta, int32_t x, int32_t y, uint32_t) { return event_sink(c)->wheel(c, delta, x, y); }
uint32_t jgl::window::on_mouse_move(rc::Cpu& c, uint32_t, int32_t x, int32_t y, uint32_t) { return event_sink(c)->mouse_move(c, x, y); }
uint32_t jgl::window::on_left_down(rc::Cpu& c, uint32_t, uint32_t double_click, int32_t x, int32_t y, uint32_t) { return event_sink(c)->left_down(c, double_click, x, y); }
uint32_t jgl::window::on_left_up(rc::Cpu& c, uint32_t, int32_t x, int32_t y, uint32_t) { return event_sink(c)->left_up(c, x, y); }
uint32_t jgl::window::on_right_down(rc::Cpu& c, uint32_t, uint32_t double_click, int32_t x, int32_t y, uint32_t) { return event_sink(c)->right_down(c, double_click, x, y); }
uint32_t jgl::window::on_right_up(rc::Cpu& c, uint32_t, int32_t x, int32_t y, uint32_t) { return event_sink(c)->right_up(c, x, y); }

// WM_COPYDATA: 0. The original calls the callback at 0x10070f38 where there
// is one, which only graphsy slot 0x154 (0x1003c180) sets, and no code calls
// that slot; the constructor of graphsy's member at +0x04 (0x1003c720)
// clears it.
uint32_t jgl::window::on_copy_data(rc::Cpu&, uint32_t, uint32_t, civ3::gaddr<const void>) {
	return 0;
}

JGL_ADAPTER(graphsy_window_procedure, jgl::window::procedure);
JGL_ADAPTER(graphsy_realize_palette, jgl::window::realize_palette);
JGL_ADAPTER(graphsy_on_palette_changed, jgl::window::on_palette_changed);
JGL_ADAPTER(graphsy_on_paint, jgl::window::on_paint);
JGL_ADAPTER(graphsy_on_activate, jgl::window::on_activate);
JGL_ADAPTER(graphsy_on_key, jgl::window::on_key);
JGL_ADAPTER(graphsy_on_char, jgl::window::on_char);
JGL_ADAPTER(graphsy_on_size, jgl::window::on_size);
JGL_ADAPTER(graphsy_on_hit_test, jgl::window::on_hit_test);
JGL_ADAPTER(graphsy_on_wheel, jgl::window::on_wheel);
JGL_ADAPTER(graphsy_on_mouse_move, jgl::window::on_mouse_move);
JGL_ADAPTER(graphsy_on_left_down, jgl::window::on_left_down);
JGL_ADAPTER(graphsy_on_left_up, jgl::window::on_left_up);
JGL_ADAPTER(graphsy_on_right_down, jgl::window::on_right_down);
JGL_ADAPTER(graphsy_on_right_up, jgl::window::on_right_up);
JGL_ADAPTER(graphsy_on_copy_data, jgl::window::on_copy_data);
