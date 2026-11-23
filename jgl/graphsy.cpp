// jgl.dll's library object (jgl/include/jgl/graphsy.h): its making and
// destruction, Init and Shutdown, the window's queries and moves, the
// display's modes, Present, the making and deleting of jgl's other objects,
// the fonts' measuring context and the global palette. Its window procedure
// is jgl/graphsy_window.cpp's, its message pumps jgl/graphsy_pump.cpp's.
//
// What the original does through Windows is the platform's here
// (platform/window.h, display.h, text.h), whose calls give what its calls of
// the Win32 functions gave, in the same order where they take in the host's
// events or advance the virtual clock.

#include "civ3/guest/jgl_override.h"
#include "jgl/graphsy.h"
#include "jgl/surface.h"
#include "platform/display.h"
#include "platform/module.h"
#include "platform/text.h"
#include "platform/window.h"

JGL_HAND_WRITTEN(crt_operator_new);
JGL_HAND_WRITTEN(crt_operator_delete);
JGL_HAND_WRITTEN(crt_malloc);
JGL_HAND_WRITTEN(crt_free);
JGL_HAND_WRITTEN(object_list_delete_all);
JGL_HAND_WRITTEN(jgl_surface_construct);
JGL_HAND_WRITTEN(sprite_object_construct);
JGL_HAND_WRITTEN(palette_object_construct);
JGL_HAND_WRITTEN(font_object_construct);
JGL_HAND_WRITTEN(graphsy_construct);
JGL_HAND_WRITTEN(graphsy_destruct);
JGL_HAND_WRITTEN(copy_data_callback_clear);
JGL_HAND_WRITTEN(measuring_dc_close);
JGL_HAND_WRITTEN(global_palette_set);
JGL_HAND_WRITTEN(global_palette_release);

namespace {

using jgl::Graphsy;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

uint32_t virtual_call(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, self, slot, args);
}

platform::Rect read_rect(const rc::Cpu& c, uint32_t at) {
	const jgl::Rect r(c, at);
	return {r.left(), r.top(), r.right(), r.bottom()};
}

// The class and window styles of the window: its own DC, double clicks, and
// redrawn whole when sized (CS_OWNDC, CS_DBLCLKS, CS_HREDRAW, CS_VREDRAW); a
// popup that clips its children and siblings (WS_POPUP, WS_CLIPSIBLINGS,
// WS_CLIPCHILDREN), on the taskbar (WS_EX_APPWINDOW).
constexpr uint32_t class_style = 0x2b, window_style = 0x86000000, window_ex_style = 0x40000;

// The bits of the screen surface that Init makes (its third argument's).
constexpr int32_t screen_bits = 8;

// Init's and Shutdown's failures, and the display slots'.
constexpr uint32_t failed = 1, mode_failed = 2, bad_index = 3;

// The objects that slots 0x74 to 0x80 make, and their sizes.
constexpr uint32_t font_size = 0x24, palette_size = 0x820, surface_size = 0x4d4, sprite_size = 0x50;

// How far below their entries the display slots' records are (one DEVMODEA,
// as their originals' frames have it), which their calls go below.
constexpr uint32_t frame_depth = 0xa0;

// The refresh rate that slot 0x58 takes at most where a lower one is offered.
constexpr int32_t highest_frequency = 75;

} // namespace

// The export (0x1003b290): the library object, made once, which both globals
// hold.
JGL_CDECL(get_graphsy_object_ptr) {
	const uint32_t memory = civ3::call(c, jgl_crt_operator_new, {sizeof(jgl::GraphsyLayout)});
	const uint32_t object = memory ? civ3::call_method(c, jgl_graphsy_construct, memory) : 0;
	rc::wr32(c.mem, jgl::globals::graphsy_owned, object);
	rc::wr32(c.mem, jgl::globals::graphsy, object);
	return object;
}

// The constructor (0x1003b2e0): no window and no screen yet, and no
// copy-data callback. +0x13c it leaves.
JGL_THISCALL(graphsy_construct, 0) {
	const Graphsy g(c, c.ecx);
	g.vtable() = jgl::globals::graphsy_base_vtable;
	civ3::call_method(c, jgl_copy_data_callback_clear, g.addr + 4);
	g.width() = 0;
	g.height() = 0;
	g.bits() = 0;
	g.window_dc() = 0;
	g.instance() = 0;
	g.window() = 0;
	g.screen() = 0;
	g.vtable() = jgl::globals::graphsy_vtable;
	return g.addr;
}

// The constructor of its member at +0x04 (0x1003c720): the window's
// copy-data callback (WM_COPYDATA's, which slot 0x154 sets) cleared.
JGL_THISCALL(copy_data_callback_clear, 0) {
	rc::wr32(c.mem, jgl::globals::copy_data_callback, 0);
	return c.ecx;
}

// The destructor (0x1003b380) and slot 0x00, which frees it for bit 0 of
// `flags` (0x1003b360).
JGL_THISCALL(graphsy_destruct, 0) {
	rc::wr32(c.mem, c.ecx, jgl::globals::graphsy_base_vtable);
	return c.eax;
}

JGL_THISCALL(graphsy_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, jgl_graphsy_destruct, self);
	if (A(0) & 1) civ3::call(c, jgl_crt_operator_delete, {self});
	return self;
}

// Slot 0x0c, Release (0x1003b2c0): every jgl object still made deleted, then
// the library object.
JGL_THISCALL(graphsy_release, 0) {
	civ3::call(c, jgl_object_list_delete_all);
	if (const uint32_t g = rd(c, jgl::globals::graphsy_owned)) virtual_call(c, g, jgl::graphsy_slot::release, {1});
	return c.eax;
}

// Slot 0x04, Init (0x1003b400): the window, of the exe's event sink, titled
// `title`, with the icon `icon` of the exe's resources; then the exe's screen
// surface made its size. 0, or 1 where the window was not made.
JGL_THISCALL(graphsy_init, 4) {
	const Graphsy g(c, c.ecx);
	const uint32_t sink = A(0), title = A(1), screen = A(2), icon = A(3) & 0xffff;
	g.instance() = platform::module::game(c);
	rc::wr32(c.mem, jgl::globals::event_sink, sink);
	g.screen() = screen;
	platform::window::Spec spec;
	spec.class_name = jgl::globals::window_class_name;
	spec.class_style = class_style;
	spec.procedure = jgl::entries::graphsy_window_procedure;
	spec.instance = g.instance();
	spec.icon = icon;
	spec.title = title;
	spec.style = window_style;
	spec.ex_style = window_ex_style;
	const platform::window::Opened opened = platform::window::open(c, spec);
	if (!opened.registered) return failed;
	g.window() = opened.window;
	if (!opened.window) return failed;
	g.width() = opened.width;
	g.height() = opened.height;
	g.bits() = screen_bits;
	g.window_dc() = opened.dc;
	virtual_call(c, screen, jgl::screen_slot::make,
	             {static_cast<uint32_t>(g.width().get()), static_cast<uint32_t>(g.height().get()),
	              static_cast<uint32_t>(g.bits().get()), 1});
	return 0;
}

// Slot 0x08, Shutdown (0x1003b390): the display back in the mode saved at
// +0x04, the window destroyed, the screen surface released and the class
// forgotten. Only slot 0x64 (0x1003b9e0) writes +0x04, with the mode the
// display was in before the one change of mode it makes, WinMain's (slots
// 0x58 and 0x5c): the desktop's. Where it never ran (an Init that failed, or
// slot 0x60's kept mode), +0x04 holds what jgl's debug heap filled it with
// (0xcd), which declares no DEVMODEA's size, and the display takes the
// desktop's mode back for that too.
JGL_THISCALL(graphsy_shutdown, 0) {
	const Graphsy g(c, c.ecx);
	platform::display::change(c, g.desktop_mode().addr, 0);
	if (g.window()) {
		platform::window::destroy(c, g.window());
		g.window() = 0;
	}
	if (const uint32_t screen = g.screen()) {
		virtual_call(c, screen, jgl::screen_slot::release);
		g.screen() = 0;
	}
	const bool forgotten = platform::window::unregister(c, jgl::globals::window_class_name, g.instance());
	g.instance() = 0;
	return forgotten ? 1 : 0;
}

// Slot 0x10 (0x1003bea0): the window shown; whether it was.
JGL_THISCALL(graphsy_show, 0) {
	return platform::window::show(c, Graphsy(c, c.ecx).window(), platform::window::Show::normal) ? 1 : 0;
}

// Slots 0x20 and 0x24 (0x1003be80, 0x1003be90): the window, and the exe's
// module.
JGL_THISCALL(graphsy_window, 0) { return Graphsy(c, c.ecx).window(); }
JGL_THISCALL(graphsy_instance, 0) { return Graphsy(c, c.ecx).instance(); }

// Slot 0x28 (0x1003bc10): the window moved to (x, y) and sized.
JGL_THISCALL(graphsy_place_window, 4) {
	const int32_t x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1));
	const int32_t width = static_cast<int32_t>(A(2)), height = static_cast<int32_t>(A(3));
	return platform::window::place(c, Graphsy(c, c.ecx).window(), x, y, width, height, 0) ? 1 : 0;
}

// Slot 0x2c (0x1003bbd0): the pointer in the window's coordinates, written
// to `x` and `y`; the original leaves y in eax.
JGL_THISCALL(graphsy_pointer, 2) {
	const platform::window::Point p = platform::window::pointer(c, Graphsy(c, c.ecx).window());
	rc::wr32(c.mem, A(0), static_cast<uint32_t>(p.x));
	rc::wr32(c.mem, A(1), static_cast<uint32_t>(p.y));
	return static_cast<uint32_t>(p.y);
}

// Slot 0x30 (0x1003bbb0): the RECT of the window (all of it for null) to be
// painted, not erased.
JGL_THISCALL(graphsy_invalidate, 1) {
	return platform::window::invalidate(c, Graphsy(c, c.ecx).window(), A(0), false) ? 1 : 0;
}

// Slot 0x38 (0x1003bb70): the window's rectangle in screen coordinates,
// written to `rect`; 0 for no window.
JGL_THISCALL(graphsy_window_rect, 1) { return platform::window::frame(c, Graphsy(c, c.ecx).window(), A(0)) ? 1 : 0; }

// Slot 0x58 (0x1003b870): the display in the listed mode of the size and
// bits with the highest refresh rate, but the first one found where a
// higher one is above 75 Hz; 1 where none is listed.
JGL_THISCALL(graphsy_set_mode, 3) {
	const uint32_t self = c.ecx;
	const int32_t width = static_cast<int32_t>(A(0)), height = static_cast<int32_t>(A(1)), bits = static_cast<int32_t>(A(2));
	const jgl::GrowingArray list(c, virtual_call(c, self, jgl::graphsy_slot::modes));
	int32_t best = -1, best_frequency = -1;
	for (int32_t i = 0, n = list.count(); i < n; ++i) {
		const jgl::Mode m = jgl::mode_at(list, static_cast<uint32_t>(i));
		if (m.width() != width || m.height() != height || m.bits() != bits) continue;
		const int32_t frequency = m.frequency();
		if (frequency <= best_frequency) continue;
		if (frequency > highest_frequency && best > -1) break;
		best_frequency = frequency;
		best = i;
	}
	if (best < 0) return failed;
	return virtual_call(c, self, jgl::graphsy_slot::change_mode, {static_cast<uint32_t>(best)});
}

// Slot 0x5c (0x1003b900): where `keep`, slot 0x60's; else the display in the
// listed mode of the size and bits at the refresh rate, or the highest one
// listed where that is not; 1 where none is listed.
JGL_THISCALL(graphsy_set_mode_refresh, 5) {
	const uint32_t self = c.ecx;
	if (A(3) & 0xff) return virtual_call(c, self, jgl::graphsy_slot::keep_mode, {A(0), A(1), A(2), A(3)});
	const int32_t width = static_cast<int32_t>(A(0)), height = static_cast<int32_t>(A(1)), bits = static_cast<int32_t>(A(2));
	const int32_t wanted = static_cast<int32_t>(A(4));
	const jgl::GrowingArray list(c, virtual_call(c, self, jgl::graphsy_slot::modes));
	int32_t best = -1, best_frequency = -1;
	for (int32_t i = 0, n = list.count(); i < n; ++i) {
		const jgl::Mode m = jgl::mode_at(list, static_cast<uint32_t>(i));
		if (m.width() != width || m.height() != height || m.bits() != bits) continue;
		const int32_t frequency = m.frequency();
		if (frequency == wanted) {
			best = i;
			break;
		}
		if (frequency <= best_frequency) continue;
		best_frequency = frequency;
		best = i;
	}
	if (best < 0) return failed;
	return virtual_call(c, self, jgl::graphsy_slot::change_mode, {static_cast<uint32_t>(best)});
}

// Slot 0x60 (0x1003b810): where `keep`, the display kept as it is and the
// screen surface made of the size and bits given; else slot 0x58's mode of
// the size, at the screen's bits.
JGL_THISCALL(graphsy_keep_mode, 4) {
	const Graphsy g(c, c.ecx);
	if (!(A(3) & 0xff))
		return virtual_call(c, g.addr, jgl::graphsy_slot::set_mode, {A(0), A(1), static_cast<uint32_t>(g.bits().get())});
	g.width() = static_cast<int32_t>(A(0));
	g.height() = static_cast<int32_t>(A(1));
	g.bits() = static_cast<int32_t>(A(2));
	return virtual_call(c, g.screen(), jgl::screen_slot::make, {A(0), A(1), A(2), 1});
}

// Appends an element of `size` bytes to the array, which grows by its growth
// when full, as the original's code grows it (into a new block from jgl's
// heap, the old one copied and deleted, null or not), its calls `depth`
// bytes below the entry: the element's address.
uint32_t append(rc::Cpu& c, const jgl::GrowingArray& a, uint32_t size, uint32_t depth) {
	const int32_t count = a.count();
	if (count < a.capacity()) {
		a.count() = count + 1;
		return a.elements().get() + static_cast<uint32_t>(count) * size;
	}
	const int32_t growth = a.growth();
	const uint32_t grown =
		civ3::call_at(c, depth, jgl_crt_operator_new, {static_cast<uint32_t>(growth + a.capacity()) * size});
	a.capacity() = a.capacity() + growth;
	const uint32_t old = a.elements().get();
	if (old) civ3::copy_forward(c, grown, old, static_cast<uint32_t>(count) * size);
	a.count() = count + 1;
	civ3::call_at(c, depth, jgl_crt_operator_delete, {old});
	a.elements().set(grown);
	return grown + static_cast<uint32_t>(count) * size;
}

// Slot 0x68 (0x1003b560): the display's modes listed afresh, each with its
// DEVMODEA record, of the size jgl declares, as the display describes it:
// the list of the modes.
JGL_THISCALL(graphsy_modes, 0) {
	// The record each mode is described in, where the original's frame has
	// it, which the calls go below.
	constexpr uint32_t record_depth = 0x128, call_depth = 0x150;
	const uint32_t entry = c.esp;
	const jgl::DevMode record(c, entry - record_depth);
	c.esp = entry - call_depth;
	record.size() = jgl::devmode_size;
	record.fields() = 0;
	record.driver_extra() = 0;
	const jgl::GrowingArray modes(c, jgl::globals::display_modes), records(c, jgl::globals::display_mode_records);
	modes.count() = 0;
	records.count() = 0;
	for (uint32_t i = 0; platform::display::describe(c, i, record.addr); ++i) {
		const jgl::Mode mode(c, append(c, modes, sizeof(jgl::ModeLayout), 0));
		mode.width() = static_cast<int32_t>(record.width().get());
		mode.height() = static_cast<int32_t>(record.height().get());
		mode.width_again() = static_cast<int32_t>(record.width().get());
		mode.bits() = static_cast<int32_t>(record.bits().get());
		mode.frequency() = static_cast<int32_t>(record.frequency().get());
		civ3::copy_forward(c, append(c, records, jgl::devmode_size, 0), record.addr, jgl::devmode_size);
	}
	c.esp = entry;
	return jgl::globals::display_modes;
}

// Slot 0x64 (0x1003b9e0): the display's mode saved at +0x04, then the display
// in the listed mode of the index, all four of its fields, and the screen
// surface made its size: the surface's result, 3 for an index past the
// list, 2 where the display has no such mode. The change is of a copy of the
// listed record, where the original's frame has it, that declares its size.
JGL_THISCALL(graphsy_change_mode, 1) {
	const Graphsy g(c, c.ecx);
	const int32_t index = static_cast<int32_t>(A(0));
	platform::display::describe(c, platform::display::current_mode, g.desktop_mode().addr);
	const jgl::GrowingArray records(c, jgl::globals::display_mode_records);
	if (index >= records.count()) return bad_index;
	const uint32_t entry = c.esp;
	const jgl::DevMode change(c, entry - jgl::devmode_size);
	civ3::copy_forward(c, change.addr, records.elements().get() + static_cast<uint32_t>(index) * jgl::devmode_size,
	                   jgl::devmode_size);
	change.size() = jgl::devmode_size;
	change.fields() = jgl::devmode_field::bits | jgl::devmode_field::width | jgl::devmode_field::height |
	                  jgl::devmode_field::frequency;
	c.esp = entry - frame_depth;
	const int32_t changed = platform::display::change(c, change.addr, jgl::change_for_run);
	c.esp = entry;
	if (changed) return mode_failed;
	const uint32_t width = change.width(), height = change.height(), bits = change.bits();
	g.width() = static_cast<int32_t>(width);
	g.height() = static_cast<int32_t>(height);
	g.bits() = static_cast<int32_t>(bits);
	return virtual_call(c, g.screen(), jgl::screen_slot::make, {width, height, bits, 1});
}

// Slot 0x6c (0x1003bc40): the display's mode saved at +0x98, then the
// display at the size, in the saved mode's depth: 0, or 2 where it offers no
// such mode. The change is of a copy of the saved record, where the
// original's frame has it, with the size, DM_BITSPERPEL, DM_PELSWIDTH and
// DM_PELSHEIGHT.
JGL_THISCALL(graphsy_switch_mode, 2) {
	const Graphsy g(c, c.ecx);
	const uint32_t width = A(0), height = A(1), entry = c.esp;
	platform::display::describe(c, platform::display::current_mode, g.saved_mode().addr);
	const jgl::DevMode change(c, entry - jgl::devmode_size);
	civ3::copy_forward(c, change.addr, g.saved_mode().addr, jgl::devmode_size);
	change.width() = width;
	change.height() = height;
	change.fields() = jgl::devmode_field::bits | jgl::devmode_field::width | jgl::devmode_field::height;
	c.esp = entry - frame_depth;
	const int32_t changed = platform::display::change(c, change.addr, jgl::change_for_run);
	c.esp = entry;
	return changed ? mode_failed : 0;
}

// Slot 0x70 (0x1003bcb0): the mode saved at +0x98 back: 0, or 2.
JGL_THISCALL(graphsy_restore_mode, 0) {
	return platform::display::change(c, Graphsy(c, c.ecx).saved_mode().addr, jgl::change_for_run) ? mode_failed : 0;
}

// Slots 0x74 to 0x80 (0x1003bf20, 0x1003bf80, 0x1003bff0, 0x1003c060): a
// new font, palette, surface or sprite of `holder`, or null where the heap
// has no room. The surface's and the sprite's second argument nothing reads.
JGL_THISCALL(graphsy_new_font, 1) {
	const uint32_t memory = civ3::call(c, jgl_crt_operator_new, {font_size});
	return memory ? civ3::call_method(c, jgl_font_object_construct, memory, {A(0)}) : 0;
}

JGL_THISCALL(graphsy_new_palette, 1) {
	const uint32_t memory = civ3::call(c, jgl_crt_operator_new, {palette_size});
	return memory ? civ3::call_method(c, jgl_palette_object_construct, memory, {A(0)}) : 0;
}

JGL_THISCALL(graphsy_new_surface, 2) {
	const uint32_t memory = civ3::call(c, jgl_crt_operator_new, {surface_size});
	return memory ? civ3::call_method(c, jgl_jgl_surface_construct, memory, {A(0)}) : 0;
}

JGL_THISCALL(graphsy_new_sprite, 2) {
	const uint32_t memory = civ3::call(c, jgl_crt_operator_new, {sprite_size});
	return memory ? civ3::call_method(c, jgl_sprite_object_construct, memory, {A(0)}) : 0;
}

// Slots 0x88 to 0x94 (0x1003c0c0): the object deleted, through its slot
// 0x00, to which the original jumps with its argument slot made 1; eax as
// the caller left it for null.
JGL_THISCALL(graphsy_delete_object, 1) {
	const uint32_t object = A(0);
	if (!object) return c.eax;
	rc::wr32(c.mem, c.esp + 4, 1);
	return virtual_call(c, object, 0, {1});
}

// Slot 0xa4, Present (0x1003baa0): the screen surface copied to the window,
// all of it for a null `rect`, else where `rect` meets its bounds, in the
// global palette. Each copy to the window pays its modelled cost
// (platform::window::present).
JGL_THISCALL(graphsy_present, 1) {
	const Graphsy g(c, c.ecx);
	const uint32_t surface = rd(c, g.screen() + 4);
	const uint32_t source = virtual_call(c, surface, jgl::present_slot::hold_dc);
	virtual_call(c, surface, jgl::present_slot::set_palette, {rd(c, rd(c, jgl::globals::global_palette_holder) + 4)});
	if (const uint32_t rect = A(0)) {
		const platform::Rect bounds = read_rect(c, virtual_call(c, surface, jgl::present_slot::bounds));
		const platform::Rect area = read_rect(c, rect).intersect(bounds);
		if (!area.empty()) platform::window::present(c, g.window_dc(), area, source, area.left, area.top);
	} else {
		// Its height from one call of the bounds' slot and its width from a
		// second, as the original's.
		const jgl::Rect first(c, virtual_call(c, surface, jgl::present_slot::bounds));
		const jgl::Rect second(c, virtual_call(c, surface, jgl::present_slot::bounds));
		const int32_t width = second.right() - second.left(), height = first.bottom() - first.top();
		platform::window::present(c, g.window_dc(), {0, 0, width, height}, source, 0, 0);
	}
	virtual_call(c, surface, jgl::present_slot::release_dc, {1});
	return 0;
}

// Slots 0xa8 and 0xac (0x1003bee0, 0x1003bef0): the screen's width and
// height.
JGL_THISCALL(graphsy_width, 0) { return static_cast<uint32_t>(Graphsy(c, c.ecx).width().get()); }
JGL_THISCALL(graphsy_height, 0) { return static_cast<uint32_t>(Graphsy(c, c.ecx).height().get()); }

// Slot 0xb0 (0x1003bf00): the screen's bits, which the surface's create asks
// for (0x10001868).
JGL_THISCALL(graphsy_bits, 0) { return static_cast<uint32_t>(Graphsy(c, c.ecx).bits().get()); }

// The vtables' stubs that are called (#378 drops the others): 0x1003be40,
// the surface's slots 0x88, 0x90, 0xa0 and 0xa4, which take four arguments
// and return 0x18; and 0x1003be50, the sprite's slot 0x24 and the surface's
// 0x30, which take one and leave eax as the caller had it.
JGL_THISCALL(unimplemented_4, 4) {
	static_cast<void>(c);
	return 0x18;
}

JGL_THISCALL(ignored_1, 1) { return c.eax; }

// Slot 0xb4, IsRGB565 (0x1003bf10), and slot 0x48, and the slots of the
// surface's and the library's base vtables that hold it: 0, as jgl.dll's 16-bit
// surfaces are RGB555 (0x1000198c).
JGL_THISCALL(is_rgb565, 0) {
	static_cast<void>(c);
	return 0;
}

// Slot 0xb8 (0x1003c130): the fonts' measuring context (0x10070f34) made
// afresh: 0, or 2 where none can be made.
JGL_THISCALL(graphsy_fonts_begin, 0) {
	civ3::call(c, jgl_measuring_dc_close);
	const uint32_t context = platform::text::open_context(c);
	rc::wr32(c.mem, jgl::globals::measuring_dc, context);
	return context ? 0 : 2;
}

// Slot 0xbc (0x1003c140), and slot 0xb8 first (0x1003c680): the measuring
// context closed, where there is one.
JGL_CDECL(measuring_dc_close) {
	const uint32_t context = rd(c, jgl::globals::measuring_dc);
	if (!context) return 0;
	const bool closed = platform::text::close_context(c, context);
	rc::wr32(c.mem, jgl::globals::measuring_dc, 0);
	return closed ? 1 : 0;
}

JGL_THISCALL(graphsy_fonts_end, 0) { return civ3::call(c, jgl_measuring_dc_close); }

// Slots 0xc0 and 0xc4 (0x1003c150, 0x1003c170): the global palette made of
// the two palette holders, and deleted.
JGL_THISCALL(graphsy_set_palette, 2) { return civ3::call(c, jgl_global_palette_set, {A(0), A(1)}); }
JGL_THISCALL(graphsy_release_palette, 0) { return civ3::call(c, jgl_global_palette_release); }

// The global palette (0x1003d220) made afresh, of 256 entries: the Windows
// system palette's first and last ten colours at either end, the eight and
// ninth and their counterparts at the end naming system indices instead
// (PC_EXPLICIT), and the 236 between them reserved for animation
// (PC_RESERVED | PC_NOCOLLAPSE), whose colours the palette's animation gives
// (palette_animate): their bytes are what jgl's heap gave the LOGPALETTE.
// Then the palettes of the two holders made (their slot 0x00), and kept: the
// first's at +0x04 is the one a sprite or surface without its own draws in.
// 0, 4 where the heap has no room, 1 where no palette can be made.
JGL_CDECL(global_palette_set) {
	const uint32_t first = A(0), second = A(1);
	civ3::call(c, jgl_global_palette_release);
	constexpr uint32_t entries = 256, logpalette_size = 4 + 4 * entries;
	const uint32_t logpalette = civ3::call(c, jgl_crt_malloc, {logpalette_size});
	if (!logpalette) return 4;
	rc::wr16(c.mem, logpalette, 0x300);
	rc::wr16(c.mem, logpalette + 2, entries);
	const auto entry = [&](uint32_t i, uint8_t red, uint8_t green, uint8_t blue, uint8_t flags) {
		const uint32_t at = logpalette + 4 + 4 * i;
		rc::wr8(c.mem, at, red);
		rc::wr8(c.mem, at + 1, green);
		rc::wr8(c.mem, at + 2, blue);
		rc::wr8(c.mem, at + 3, flags);
	};
	// The system colours are RGBQUADs (blue, green, red).
	for (uint32_t k = 0; k < 10; ++k) {
		const uint32_t low = jgl::globals::system_colours_first + 4 * k, high = jgl::globals::system_colours_last + 4 * k;
		entry(k, rc::rd8(c.mem, low + 2), rc::rd8(c.mem, low + 1), rc::rd8(c.mem, low), 0);
		entry(246 + k, rc::rd8(c.mem, high + 2), rc::rd8(c.mem, high + 1), rc::rd8(c.mem, high), 0);
	}
	constexpr uint8_t reserved = 5, explicit_index = 2;
	for (uint32_t i = 10; i < 246; ++i) rc::wr8(c.mem, logpalette + 4 + 4 * i + 3, reserved);
	for (uint32_t k = 0; k < 2; ++k) {
		entry(8 + k, static_cast<uint8_t>(8 + k), 0, 0, explicit_index);
		entry(246 + k, static_cast<uint8_t>(k - 0xb), 0, 0, explicit_index);
	}
	const uint32_t palette = platform::display::make_palette(c, logpalette);
	rc::wr32(c.mem, jgl::globals::global_hpalette, palette);
	civ3::call(c, jgl_crt_free, {logpalette});
	if (!palette) return 1;
	virtual_call(c, first, 0);
	virtual_call(c, second, 0);
	rc::wr32(c.mem, jgl::globals::global_palette_second_holder, second);
	rc::wr32(c.mem, jgl::globals::global_palette_holder, first);
	return 0;
}

// The global palette deleted (0x1003d350), where there is one.
JGL_CDECL(global_palette_release) {
	const uint32_t palette = rd(c, jgl::globals::global_hpalette);
	if (!palette) return 0;
	const bool deleted = platform::display::delete_palette(c, palette);
	rc::wr32(c.mem, jgl::globals::global_hpalette, 0);
	return deleted ? 1 : 0;
}
