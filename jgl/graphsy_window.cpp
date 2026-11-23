// The window procedure of jgl.dll's window (0x1003c730) and its handlers
// (0x1003cc10 to 0x1003cec0): Windows' messages turned into calls of the exe's
// event sink (jgl/include/jgl/graphsy.h's sink_slot, Init's first argument,
// civ3/engine/event_sink.cpp), the window's palette realized, its painting,
// and what the procedure leaves to Windows (platform::window).
//
// The procedure is guest code to the platform, which calls it at its
// address (jgl::entries::graphsy_window_procedure) as Windows did.

#include "civ3/guest/jgl_override.h"
#include "jgl/graphsy.h"
#include "jgl/palette.h"
#include "jgl/surface.h"
#include "platform/window.h"

JGL_HAND_WRITTEN(graphsy_realize_palette);
JGL_HAND_WRITTEN(graphsy_on_palette_changed);
JGL_HAND_WRITTEN(graphsy_on_paint);
JGL_HAND_WRITTEN(graphsy_on_activate);
JGL_HAND_WRITTEN(graphsy_on_key);
JGL_HAND_WRITTEN(graphsy_on_char);
JGL_HAND_WRITTEN(graphsy_on_size);
JGL_HAND_WRITTEN(graphsy_on_hit_test);
JGL_HAND_WRITTEN(graphsy_on_wheel);
JGL_HAND_WRITTEN(graphsy_on_mouse_move);
JGL_HAND_WRITTEN(graphsy_on_left_down);
JGL_HAND_WRITTEN(graphsy_on_left_up);
JGL_HAND_WRITTEN(graphsy_on_right_down);
JGL_HAND_WRITTEN(graphsy_on_right_up);
JGL_HAND_WRITTEN(graphsy_on_copy_data);

namespace {

namespace message = jgl::message;
namespace sink_slot = jgl::sink_slot;

uint32_t sink(const rc::Cpu& c) { return rc::rd32(c.mem, jgl::globals::event_sink); }

uint32_t to_sink(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, sink(c), slot, args);
}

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

JGL_STDCALL(graphsy_window_procedure, 4) {
	const uint32_t window = A(0), msg = A(1), wparam = A(2), lparam = A(3);
	switch (msg) {
	case message::size:
		civ3::call(c, jgl_graphsy_on_size, {window, wparam, low_signed(lparam), high_signed(lparam)});
		return 0;
	case message::activate:
		civ3::call(c, jgl_graphsy_on_activate, {window, wparam & 0xffff, lparam, wparam >> 16});
		return 0;
	case message::paint:
		civ3::call(c, jgl_graphsy_on_paint, {window});
		return 0;
	case message::copy_data: return civ3::call(c, jgl_graphsy_on_copy_data, {window, wparam, lparam});
	case message::hit_test: return civ3::call(c, jgl_graphsy_on_hit_test, {window, low_signed(lparam), high_signed(lparam)});
	case message::key_down:
	case message::sys_key_down:
		civ3::call(c, jgl_graphsy_on_key, {window, wparam, 1, low_signed(lparam), lparam >> 16});
		return 0;
	case message::key_up:
	case message::sys_key_up:
		civ3::call(c, jgl_graphsy_on_key, {window, wparam, 0, low_signed(lparam), lparam >> 16});
		return 0;
	case message::character:
		civ3::call(c, jgl_graphsy_on_char, {window, wparam, low_signed(lparam)});
		return 0;
	case message::mouse_move:
		civ3::call(c, jgl_graphsy_on_mouse_move, {window, low_signed(lparam), high_signed(lparam), wparam});
		return 0;
	case message::left_down:
	case message::left_double:
		civ3::call(c, jgl_graphsy_on_left_down,
		           {window, msg == message::left_double ? 1u : 0u, low_signed(lparam), high_signed(lparam), wparam});
		return 0;
	case message::left_up:
		civ3::call(c, jgl_graphsy_on_left_up, {window, low_signed(lparam), high_signed(lparam), wparam});
		return 0;
	case message::right_down:
	case message::right_double:
		civ3::call(c, jgl_graphsy_on_right_down,
		           {window, msg == message::right_double ? 1u : 0u, low_signed(lparam), high_signed(lparam), wparam});
		return 0;
	case message::right_up:
		civ3::call(c, jgl_graphsy_on_right_up, {window, low_signed(lparam), high_signed(lparam), wparam});
		return 0;
	case message::wheel:
		civ3::call(c, jgl_graphsy_on_wheel,
		           {window, high_signed(wparam), low_signed(lparam), high_signed(lparam), wparam & 0xffff});
		break;
	case message::power:
		if (wparam == query_suspend) return deny;
		[[fallthrough]];
	case message::sys_command:
		if (wparam == screen_save || wparam == monitor_power) return 0;
		break;
	case message::query_new_palette: return civ3::call(c, jgl_graphsy_realize_palette, {window}) & 0xffff;
	case message::palette_changed:
		civ3::call(c, jgl_graphsy_on_palette_changed, {window, wparam});
		return 0;
	case message::timer: to_sink(c, sink_slot::timer, {wparam}); break;
	default: break;
	}
	return platform::window::default_procedure(c, window, msg, wparam, lparam);
}

// The global palette realized in the window (WM_QUERYNEWPALETTE's): 1.
JGL_CDECL(graphsy_realize_palette) {
	platform::window::realize_palette(c, A(0), jgl::global_hpalette(c));
	return 1;
}

// WM_PALETTECHANGED: the palette realized again where another window changed
// it.
JGL_CDECL(graphsy_on_palette_changed) {
	const uint32_t window = A(0), changer = A(1);
	if (window == changer) return window;
	return civ3::call(c, jgl_graphsy_realize_palette, {window});
}

// WM_PAINT: the area to paint given to the sink as a RECT, which stays where
// the original's frame has it (0x50 bytes below the entry), as the sink
// reads it through its address.
JGL_CDECL(graphsy_on_paint) {
	const uint32_t window = A(0);
	const platform::window::Paint paint = platform::window::begin_paint(c, window);
	if (!paint.dc) return 0;
	constexpr uint32_t rect_depth = 0x50, call_depth = 0x54;
	const jgl::Rect rect(c, c.esp - rect_depth);
	rect.left() = paint.area.left;
	rect.top() = paint.area.top;
	rect.right() = paint.area.right;
	rect.bottom() = paint.area.bottom;
	civ3::virtual_at(c, call_depth, sink(c), sink_slot::paint, {rect.addr});
	platform::window::end_paint(c, window, paint.dc);
	return 1;
}

// WM_ACTIVATE: the window to be painted whole; the palette realized where it
// is activated and not minimized; the sink told, and Windows.
JGL_CDECL(graphsy_on_activate) {
	const uint32_t window = A(0), state = A(1), lparam = A(2), minimized = A(3);
	platform::window::invalidate(c, window, 0, false);
	if (state && !minimized) civ3::call(c, jgl_graphsy_realize_palette, {window});
	to_sink(c, sink_slot::activate, {state, minimized});
	return platform::window::default_procedure(c, window, message::activate, (minimized & 0xffff) << 16 | (state & 0xffff),
	                                           lparam);
}

// A key's message, to the sink; then, for a key down, the characters it
// made: those of the numeric keypad's keys discarded, the others handled
// at once (graphsy slot 0x138, each one until none is left).
JGL_CDECL(graphsy_on_key) {
	const uint32_t window = A(0), key = A(1), down = A(2);
	const uint32_t told = to_sink(c, sink_slot::key, {key, down});
	if (!down) return told;
	if (key >= first_pad_key && key <= last_pad_key) {
		platform::window::Message m;
		while (platform::window::peek(c, m, window, message::character, message::character, true)) {}
		return 0;
	}
	const uint32_t graphsy = rc::rd32(c.mem, jgl::globals::graphsy);
	while (civ3::call_virtual(c, graphsy, jgl::graphsy_slot::pump_char)) {}
	return 0;
}

// The other messages, each to its slot of the sink.
JGL_CDECL(graphsy_on_char) { return to_sink(c, sink_slot::character, {A(1)}); }
JGL_CDECL(graphsy_on_size) { return to_sink(c, sink_slot::size, {A(2), A(3)}); }
JGL_CDECL(graphsy_on_hit_test) { return to_sink(c, sink_slot::hit_test, {A(1), A(2)}); }
JGL_CDECL(graphsy_on_wheel) { return to_sink(c, sink_slot::wheel, {A(1), A(2), A(3)}); }
JGL_CDECL(graphsy_on_mouse_move) { return to_sink(c, sink_slot::mouse_move, {A(1), A(2)}); }
JGL_CDECL(graphsy_on_left_down) { return to_sink(c, sink_slot::left_down, {A(1), A(2), A(3)}); }
JGL_CDECL(graphsy_on_left_up) { return to_sink(c, sink_slot::left_up, {A(1), A(2)}); }
JGL_CDECL(graphsy_on_right_down) { return to_sink(c, sink_slot::right_down, {A(1), A(2), A(3)}); }
JGL_CDECL(graphsy_on_right_up) { return to_sink(c, sink_slot::right_up, {A(1), A(2)}); }

// WM_COPYDATA: 0. The original calls the callback at 0x10070f38 where there
// is one, which only graphsy slot 0x154 (0x1003c180) sets, and no code calls
// that slot; the constructor of graphsy's member at +0x04 (0x1003c720)
// clears it.
JGL_CDECL(graphsy_on_copy_data) {
	static_cast<void>(c);
	return 0;
}
