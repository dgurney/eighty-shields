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

#include "jgl/crt.h"
#include "jgl/object.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/font.h"
#include "jgl/graphsy.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"
#include "platform/display.h"
#include "platform/module.h"
#include "platform/text.h"
#include "platform/window.h"

namespace jgl::graphsy {
Graphsy get_object(rc::Cpu& c);
Graphsy construct(rc::Cpu& c, Graphsy self);
civ3::gaddr<void> clear_copy_data(rc::Cpu& c, civ3::gaddr<void> self);
void destruct(rc::Cpu&, Graphsy self);
Graphsy delete_object(rc::Cpu& c, Graphsy self, uint32_t flags);
void release(rc::Cpu& c, Graphsy);
uint32_t init(rc::Cpu& c, Graphsy self, EventSink sink, civ3::gaddr<const char> title, EngineSurface screen, uint32_t icon);
uint32_t shutdown(rc::Cpu& c, Graphsy self);
uint32_t show(rc::Cpu& c, Graphsy self);
uint32_t window(rc::Cpu&, Graphsy self);
uint32_t instance(rc::Cpu&, Graphsy self);
uint32_t place_window(rc::Cpu& c, Graphsy self, int32_t x, int32_t y, int32_t width, int32_t height);
int32_t pointer(rc::Cpu& c, Graphsy self, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y);
uint32_t invalidate(rc::Cpu& c, Graphsy self, Rect rect);
uint32_t window_rect(rc::Cpu& c, Graphsy self, Rect rect);
uint32_t set_mode(rc::Cpu& c, Graphsy self, int32_t width, int32_t height, int32_t bits);
uint32_t set_mode_refresh(rc::Cpu& c, Graphsy self, int32_t width, int32_t height, int32_t bits, uint32_t keep,
                          int32_t wanted);
uint32_t keep_mode(rc::Cpu& c, Graphsy self, int32_t width, int32_t height, int32_t bits, uint32_t keep);
GrowingArray modes(rc::Cpu& c, Graphsy);
uint32_t change_mode(rc::Cpu& c, Graphsy self, int32_t index);
uint32_t switch_mode(rc::Cpu& c, Graphsy self, uint32_t width, uint32_t height);
uint32_t restore_mode(rc::Cpu& c, Graphsy self);
Font new_font(rc::Cpu& c, Graphsy, FontHolder holder);
Palette new_palette(rc::Cpu& c, Graphsy, PaletteHolder holder);
Surface new_surface(rc::Cpu& c, Graphsy, EngineSurface holder, uint32_t);
Sprite new_sprite(rc::Cpu& c, Graphsy, civ3::gaddr<civ3::gaddr<struct Sprite>> holder, uint32_t);
void delete_graphics_object(rc::Cpu& c, Graphsy, Object object);
uint32_t present(rc::Cpu& c, Graphsy self, Rect rect);
int32_t width(rc::Cpu&, Graphsy self);
int32_t height(rc::Cpu&, Graphsy self);
int32_t bits(rc::Cpu&, Graphsy self);
uint32_t unimplemented_4(rc::Cpu&, civ3::gaddr<void>, uint32_t, uint32_t, uint32_t, uint32_t);
void ignored_1(rc::Cpu&, civ3::gaddr<void>, uint32_t);
uint32_t is_rgb565(rc::Cpu&, civ3::gaddr<void>);
uint32_t fonts_begin(rc::Cpu& c, Graphsy);
uint32_t close_measuring_dc(rc::Cpu& c);
uint32_t fonts_end(rc::Cpu& c, Graphsy);
uint32_t set_palette(rc::Cpu& c, Graphsy, PaletteHolder first, PaletteHolder second);
uint32_t release_palette(rc::Cpu& c, Graphsy);
uint32_t set_global_palette(rc::Cpu& c, PaletteHolder first, PaletteHolder second);
uint32_t release_global_palette(rc::Cpu& c);
}

JGL_NATIVE(cdecl, jgl::graphsy::get_object, get_graphsy_object_ptr);
JGL_NATIVE(thiscall, jgl::graphsy::construct, graphsy_construct);
JGL_NATIVE(thiscall, jgl::graphsy::clear_copy_data, copy_data_callback_clear);
JGL_NATIVE(thiscall, jgl::graphsy::destruct, graphsy_destruct);
JGL_NATIVE(thiscall, jgl::graphsy::delete_object, graphsy_delete);
JGL_NATIVE(thiscall, jgl::graphsy::release, graphsy_release);
JGL_NATIVE(thiscall, jgl::graphsy::init, graphsy_init);
JGL_NATIVE(thiscall, jgl::graphsy::shutdown, graphsy_shutdown);
JGL_NATIVE(thiscall, jgl::graphsy::show, graphsy_show);
JGL_NATIVE(thiscall, jgl::graphsy::window, graphsy_window);
JGL_NATIVE(thiscall, jgl::graphsy::instance, graphsy_instance);
JGL_NATIVE(thiscall, jgl::graphsy::place_window, graphsy_place_window);
JGL_NATIVE(thiscall, jgl::graphsy::pointer, graphsy_pointer);
JGL_NATIVE(thiscall, jgl::graphsy::invalidate, graphsy_invalidate);
JGL_NATIVE(thiscall, jgl::graphsy::window_rect, graphsy_window_rect);
JGL_NATIVE(thiscall, jgl::graphsy::set_mode, graphsy_set_mode);
JGL_NATIVE(thiscall, jgl::graphsy::set_mode_refresh, graphsy_set_mode_refresh);
JGL_NATIVE(thiscall, jgl::graphsy::keep_mode, graphsy_keep_mode);
JGL_NATIVE(thiscall, jgl::graphsy::modes, graphsy_modes);
JGL_NATIVE(thiscall, jgl::graphsy::change_mode, graphsy_change_mode);
JGL_NATIVE(thiscall, jgl::graphsy::switch_mode, graphsy_switch_mode);
JGL_NATIVE(thiscall, jgl::graphsy::restore_mode, graphsy_restore_mode);
JGL_NATIVE(thiscall, jgl::graphsy::new_font, graphsy_new_font);
JGL_NATIVE(thiscall, jgl::graphsy::new_palette, graphsy_new_palette);
JGL_NATIVE(thiscall, jgl::graphsy::new_surface, graphsy_new_surface);
JGL_NATIVE(thiscall, jgl::graphsy::new_sprite, graphsy_new_sprite);
JGL_NATIVE(thiscall, jgl::graphsy::delete_graphics_object, graphsy_delete_object);
JGL_NATIVE(thiscall, jgl::graphsy::present, graphsy_present);
JGL_NATIVE(thiscall, jgl::graphsy::width, graphsy_width);
JGL_NATIVE(thiscall, jgl::graphsy::height, graphsy_height);
JGL_NATIVE(thiscall, jgl::graphsy::bits, graphsy_bits);
JGL_NATIVE(thiscall, jgl::graphsy::unimplemented_4, unimplemented_4);
JGL_NATIVE(thiscall, jgl::graphsy::ignored_1, ignored_1);
JGL_NATIVE(thiscall, jgl::graphsy::is_rgb565, is_rgb565);
JGL_NATIVE(thiscall, jgl::graphsy::fonts_begin, graphsy_fonts_begin);
JGL_NATIVE(cdecl, jgl::graphsy::close_measuring_dc, measuring_dc_close);
JGL_NATIVE(thiscall, jgl::graphsy::fonts_end, graphsy_fonts_end);
JGL_NATIVE(thiscall, jgl::graphsy::set_palette, graphsy_set_palette);
JGL_NATIVE(thiscall, jgl::graphsy::release_palette, graphsy_release_palette);
JGL_NATIVE(cdecl, jgl::graphsy::set_global_palette, global_palette_set);
JGL_NATIVE(cdecl, jgl::graphsy::release_global_palette, global_palette_release);

namespace {

using jgl::Rect;

JGL_STRING(window_class_name, "JackalClass");
using CopyDataCallback = civ3::Code<void(uint32_t, civ3::gaddr<const void>)>;
JGL_GLOBAL(copy_data_callback, copy_data_callback, CopyDataCallback);

platform::Rect read_rect(Rect r) {
	return {r.left(), r.top(), r.right(), r.bottom()};
}

// LOGPALETTE as CreatePalette reads it (0x1003d220).
struct LogPaletteLayout {
	uint16_t version;
	uint16_t count;
	civ3::embed<jgl::PaletteEntry> entries[256];
};
static_assert(offsetof(LogPaletteLayout, entries) == 4);
struct LogPalette : civ3::View<LogPalette, LogPaletteLayout> {
	using View::View;
	CIV3_FIELDS(version, count, entries)
};

// The class and window styles of the window: its own DC, double clicks, and
// redrawn whole when sized (CS_OWNDC, CS_DBLCLKS, CS_HREDRAW, CS_VREDRAW); a
// popup that clips its children and siblings (WS_POPUP, WS_CLIPSIBLINGS,
// WS_CLIPCHILDREN), on the taskbar (WS_EX_APPWINDOW).
constexpr uint32_t class_style = 0x2b, window_style = 0x86000000, window_ex_style = 0x40000;

// The bits of the screen surface that Init makes (its third argument's).
constexpr int32_t screen_bits = 8;

// Init's and Shutdown's failures, and the display slots'.
constexpr uint32_t failed = 1, mode_failed = 2, bad_index = 3;

// How far below their entries the display slots' records are (one DEVMODEA,
// as their originals' frames have it), which their calls go below.
constexpr uint32_t frame_depth = 0xa0;

// The refresh rate that slot 0x58 takes at most where a lower one is offered.
constexpr int32_t highest_frequency = 75;

} // namespace

// The export (0x1003b290): the library object, made once, which both globals
// hold.
jgl::Graphsy jgl::open_graphics(rc::Cpu& c) {
	initialize_display_lists(c);
	return graphsy::get_object(c);
}

jgl::Graphsy jgl::graphsy::get_object(rc::Cpu& c) {
	const Graphsy memory = Graphsy(c, civ3::direct<jgl::crt::operator_new>(c, sizeof(GraphsyLayout)).as<Graphsy>());
	const Graphsy object = memory ? civ3::direct<construct>(c, memory) : memory;
	owned_graphsy(c) = object;
	graphsy_object(c) = object;
	return object;
}

// The constructor (0x1003b2e0): no window and no screen yet, and no
// copy-data callback. +0x13c it leaves.
jgl::Graphsy jgl::graphsy::construct(rc::Cpu& c, Graphsy self) {
	self.vtable() = JGL_VTABLE(graphsy_base_vtable);
	civ3::direct<jgl::graphsy::clear_copy_data>(c, self.desktop_mode().ptr());
	// The original debug heap fills dmSize with 0xcdcd (0x1004e1c0).
	// Neither record declares a mode until describe fills it.
	self.desktop_mode().size() = 0;
	self.saved_mode().size() = 0;
	self.width() = 0;
	self.height() = 0;
	self.bits() = 0;
	self.window_dc() = 0;
	self.instance() = 0;
	self.window() = 0;
	self.screen() = nullptr;
	self.vtable() = JGL_VTABLE(graphsy_vtable);
	return self;
}

// The constructor of its member at +0x04 (0x1003c720): the window's
// copy-data callback (WM_COPYDATA's, which slot 0x154 sets) cleared.
civ3::gaddr<void> jgl::graphsy::clear_copy_data(rc::Cpu& c, civ3::gaddr<void> self) {
	copy_data_callback(c) = nullptr;
	return self;
}

// The destructor (0x1003b380) and slot 0x00, which frees it for bit 0 of
// `flags` (0x1003b360).
void jgl::graphsy::destruct(rc::Cpu&, Graphsy self) {
	self.vtable() = JGL_VTABLE(graphsy_base_vtable);
}

jgl::Graphsy jgl::graphsy::delete_object(rc::Cpu& c, Graphsy self, uint32_t flags) {
	civ3::direct<jgl::graphsy::destruct>(c, self);
	if (flags & 1) civ3::direct<jgl::crt::operator_delete>(c, self.ptr());
	return self;
}

// Slot 0x0c, Release (0x1003b2c0): every jgl object still made deleted, then
// the library object.
void jgl::graphsy::release(rc::Cpu& c, Graphsy) {
	civ3::direct<jgl::object::list_delete_all>(c);
	if (const Graphsy g = *owned_graphsy(c)) g.delete_object(c, 1);
}

// Slot 0x04, Init (0x1003b400): the window, of the exe's event sink, titled
// `title`, with the icon `icon` of the exe's resources; then the exe's screen
// surface made its size. 0, or 1 where the window was not made.
uint32_t jgl::graphsy::init(rc::Cpu& c, Graphsy self, EventSink sink, civ3::gaddr<const char> title,
                            EngineSurface screen, uint32_t icon) {
	self.instance() = platform::module::game(c);
	event_sink(c) = sink;
	self.screen() = screen;
	platform::window::Spec spec;
	spec.class_name = civ3::host_text(window_class_name.ptr());
	spec.class_style = class_style;
	spec.procedure = jgl::window::dispatch;
	spec.instance = self.instance();
	spec.icon = icon & 0xffff;
	spec.title = civ3::host_text(title);
	spec.style = window_style;
	spec.ex_style = window_ex_style;
	const platform::window::Opened opened = platform::window::open(c, spec);
	if (!opened.registered) return failed;
	self.window() = opened.window;
	if (!opened.window) return failed;
	self.width() = opened.width;
	self.height() = opened.height;
	self.bits() = screen_bits;
	self.window_dc() = opened.dc;
	screen.make(c, self.width(), self.height(), self.bits(), 1);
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
uint32_t jgl::graphsy::shutdown(rc::Cpu& c, Graphsy self) {
	platform::display::change(c, &self.desktop_mode().native(), 0);
	if (self.window()) {
		platform::window::destroy(c, self.window());
		self.window() = 0;
	}
	if (const EngineSurface screen = *self.screen()) {
		screen.release(c);
		self.screen() = nullptr;
	}
	const bool forgotten = platform::window::unregister(c, civ3::host_text(window_class_name.ptr()), self.instance());
	self.instance() = 0;
	return forgotten ? 1 : 0;
}

// Slot 0x10 (0x1003bea0): the window shown; whether it was.
uint32_t jgl::graphsy::show(rc::Cpu& c, Graphsy self) {
	return platform::window::show(c, self.window(), platform::window::Show::normal) ? 1 : 0;
}

// Slots 0x20 and 0x24 (0x1003be80, 0x1003be90): the window, and the exe's
// module.
uint32_t jgl::graphsy::window(rc::Cpu&, Graphsy self) { return self.window(); }
uint32_t jgl::graphsy::instance(rc::Cpu&, Graphsy self) { return self.instance(); }

// Slot 0x28 (0x1003bc10): the window moved to (x, y) and sized.
uint32_t jgl::graphsy::place_window(rc::Cpu& c, Graphsy self, int32_t x, int32_t y, int32_t width, int32_t height) {
	return platform::window::place(c, self.window(), x, y, width, height, 0) ? 1 : 0;
}

// Slot 0x2c (0x1003bbd0): the pointer in the window's coordinates, written
// to `x` and `y`; the original leaves y in eax.
int32_t jgl::graphsy::pointer(rc::Cpu& c, Graphsy self, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y) {
	const platform::window::Point p = platform::window::pointer(c, self.window());
	civ3::deref(c, x) = p.x;
	civ3::deref(c, y) = p.y;
	return p.y;
}

// Slot 0x30 (0x1003bbb0): the RECT of the window (all of it for null) to be
// painted, not erased.
uint32_t jgl::graphsy::invalidate(rc::Cpu& c, Graphsy self, Rect rect) {
	const platform::Rect area = rect ? read_rect(rect) : platform::Rect{};
	return platform::window::invalidate(c, self.window(), rect ? &area : nullptr, false) ? 1 : 0;
}

// Slot 0x38 (0x1003bb70): the window's rectangle in screen coordinates,
// written to `rect`; 0 for no window.
uint32_t jgl::graphsy::window_rect(rc::Cpu& c, Graphsy self, Rect rect) {
	platform::Rect frame;
	if (!platform::window::frame(c, self.window(), frame)) return 0;
	rect.left() = frame.left;
	rect.top() = frame.top;
	rect.right() = frame.right;
	rect.bottom() = frame.bottom;
	return 1;
}

// Slot 0x58 (0x1003b870): the display in the listed mode of the size and
// bits with the highest refresh rate, but the first one found where a
// higher one is above 75 Hz; 1 where none is listed.
uint32_t jgl::graphsy::set_mode(rc::Cpu& c, Graphsy self, int32_t width, int32_t height, int32_t bits) {
	const GrowingArray list = self.modes(c);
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
	return self.change_mode(c, best);
}

// Slot 0x5c (0x1003b900): where `keep`, slot 0x60's; else the display in the
// listed mode of the size and bits at the refresh rate, or the highest one
// listed where that is not; 1 where none is listed.
uint32_t jgl::graphsy::set_mode_refresh(rc::Cpu& c, Graphsy self, int32_t width, int32_t height, int32_t bits,
                                        uint32_t keep, int32_t wanted) {
	if (keep & 0xff) return self.keep_mode(c, width, height, bits, keep);
	const GrowingArray list = self.modes(c);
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
	return self.change_mode(c, best);
}

// Slot 0x60 (0x1003b810): where `keep`, the display kept as it is and the
// screen surface made of the size and bits given; else slot 0x58's mode of
// the size, at the screen's bits.
uint32_t jgl::graphsy::keep_mode(rc::Cpu& c, Graphsy self, int32_t width, int32_t height, int32_t bits, uint32_t keep) {
	if (!(keep & 0xff))
		return self.set_mode(c, width, height, self.bits());
	self.width() = width;
	self.height() = height;
	self.bits() = bits;
	return self.screen()->make(c, width, height, bits, 1);
}

// Appends an element of `size` bytes to the array, which grows by its growth
// when full, as the original's code grows it (into a new block from jgl's
// heap, the old one copied and deleted, null or not), its calls `depth`
// bytes below the entry: the element's address.
civ3::gaddr<void> append(rc::Cpu& c, const jgl::GrowingArray& a, uint32_t size, uint32_t depth) {
	const int32_t count = a.count();
	if (count < a.capacity()) {
		a.count() = count + 1;
		return a.elements().get().as<uint8_t>() + static_cast<uint32_t>(count) * size;
	}
	const int32_t growth = a.growth();
	const civ3::gaddr<void> grown =
		civ3::direct_at<jgl::crt::operator_new>(c, depth, static_cast<uint32_t>(growth + a.capacity()) * size);
	a.capacity() = a.capacity() + growth;
	const civ3::gaddr<void> old = a.elements().get();
	if (old) civ3::Bytes(c, grown).copy_forward(c, civ3::Bytes(c, old), static_cast<uint32_t>(count) * size);
	a.count() = count + 1;
	civ3::direct_at<jgl::crt::operator_delete>(c, depth, old);
	a.elements().set(grown);
	return grown.as<uint8_t>() + static_cast<uint32_t>(count) * size;
}

// Slot 0x68 (0x1003b560): the display's modes listed afresh, each with its
// DEVMODEA record, of the size jgl declares, as the display describes it:
// the list of the modes.
jgl::GrowingArray jgl::graphsy::modes(rc::Cpu& c, Graphsy) {
	// The record each mode is described in, where the original's frame has
	// it, which the calls go below.
	constexpr uint32_t call_depth = 0x150;
	civ3::storage_t<DevMode> record_storage{};
	const DevMode record = civ3::local_view<DevMode>(record_storage);
	record.size() = jgl::devmode_size;
	record.fields() = 0;
	record.driver_extra() = 0;
	const GrowingArray modes = the_display_modes(c), records = the_display_mode_records(c);
	modes.count() = 0;
	records.count() = 0;
	for (uint32_t i = 0; civ3::platform_at<platform::display::describe>(c, call_depth, i, &record.native()); ++i) {
		const jgl::Mode mode(c, append(c, modes, sizeof(ModeLayout), call_depth).as<jgl::Mode>());
		mode.width() = static_cast<int32_t>(record.width().get());
		mode.height() = static_cast<int32_t>(record.height().get());
		mode.width_again() = static_cast<int32_t>(record.width().get());
		mode.bits() = static_cast<int32_t>(record.bits().get());
		mode.frequency() = static_cast<int32_t>(record.frequency().get());
		const civ3::Bytes target(c, append(c, records, devmode_size, call_depth));
		target.copy_forward(c, civ3::bytes_of(record), devmode_size);
	}
	return modes;
}

// Slot 0x64 (0x1003b9e0): the display's mode saved at +0x04, then the display
// in the listed mode of the index, all four of its fields, and the screen
// surface made its size: the surface's result, 3 for an index past the
// list, 2 where the display has no such mode. The change is of a copy of the
// listed record, where the original's frame has it, that declares its size.
uint32_t jgl::graphsy::change_mode(rc::Cpu& c, Graphsy self, int32_t index) {
	platform::display::describe(c, platform::display::current_mode, &self.desktop_mode().native());
	const GrowingArray records = the_display_mode_records(c);
	if (index >= records.count()) return bad_index;
	civ3::storage_t<DevMode> change_storage{};
	const DevMode change = civ3::local_view<DevMode>(change_storage);
	const civ3::Bytes saved = civ3::Bytes(records.elements()) + static_cast<uint32_t>(index) * devmode_size;
	civ3::bytes_of(change).copy_forward(c, saved, devmode_size);
	change.size() = jgl::devmode_size;
	change.fields() = jgl::devmode_field::bits | jgl::devmode_field::width | jgl::devmode_field::height |
	                  jgl::devmode_field::frequency;
	const int32_t changed = civ3::platform_at<platform::display::change>(c, frame_depth, &change.native(), change_for_run);
	if (changed) return mode_failed;
	const uint32_t width = change.width(), height = change.height(), bits = change.bits();
	self.width() = width;
	self.height() = height;
	self.bits() = bits;
	return self.screen()->make(c, width, height, bits, 1);
}

// Slot 0x6c (0x1003bc40): the display's mode saved at +0x98, then the
// display at the size, in the saved mode's depth: 0, or 2 where it offers no
// such mode. The change is of a copy of the saved record, where the
// original's frame has it, with the size, DM_BITSPERPEL, DM_PELSWIDTH and
// DM_PELSHEIGHT.
uint32_t jgl::graphsy::switch_mode(rc::Cpu& c, Graphsy self, uint32_t width, uint32_t height) {
	platform::display::describe(c, platform::display::current_mode, &self.saved_mode().native());
	civ3::storage_t<DevMode> change_storage{};
	const DevMode change = civ3::local_view<DevMode>(change_storage);
	civ3::bytes_of(change).copy_forward(c, civ3::bytes_of(self.saved_mode()), devmode_size);
	change.width() = width;
	change.height() = height;
	change.fields() = jgl::devmode_field::bits | jgl::devmode_field::width | jgl::devmode_field::height;
	const int32_t changed = civ3::platform_at<platform::display::change>(c, frame_depth, &change.native(), change_for_run);
	return changed ? mode_failed : 0;
}

// Slot 0x70 (0x1003bcb0): the mode saved at +0x98 back: 0, or 2.
uint32_t jgl::graphsy::restore_mode(rc::Cpu& c, Graphsy self) {
	return platform::display::change(c, &self.saved_mode().native(), jgl::change_for_run) ? mode_failed : 0;
}

// Slots 0x74 to 0x80 (0x1003bf20, 0x1003bf80, 0x1003bff0, 0x1003c060): a
// new font, palette, surface or sprite of `holder`, or null where the heap
// has no room. The surface's and the sprite's second argument nothing reads.
jgl::Font jgl::graphsy::new_font(rc::Cpu& c, Graphsy, FontHolder holder) {
	const Font memory = Font(c, civ3::direct<jgl::crt::operator_new>(c, sizeof(FontLayout)).as<Font>());
	return memory ? civ3::direct<jgl::font::construct>(c, memory, holder) : memory;
}

jgl::Palette jgl::graphsy::new_palette(rc::Cpu& c, Graphsy, PaletteHolder holder) {
	const Palette memory = Palette(c, civ3::direct<jgl::crt::operator_new>(c, sizeof(PaletteLayout)).as<Palette>());
	return memory ? civ3::direct<jgl::palette::construct>(c, memory, holder) : memory;
}

jgl::Surface jgl::graphsy::new_surface(rc::Cpu& c, Graphsy, EngineSurface holder, uint32_t) {
	const Surface memory = Surface(c, civ3::direct<jgl::crt::operator_new>(c, sizeof(SurfaceLayout)).as<Surface>());
	return memory ? civ3::direct<jgl::surface::construct>(c, memory, holder) : memory;
}

jgl::Sprite jgl::graphsy::new_sprite(rc::Cpu& c, Graphsy, civ3::gaddr<civ3::gaddr<struct Sprite>> holder, uint32_t) {
	const Sprite memory = Sprite(c, civ3::direct<jgl::crt::operator_new>(c, sizeof(SpriteLayout)).as<Sprite>());
	return memory ? civ3::direct<jgl::sprite::construct>(c, memory, holder) : memory;
}

// Slots 0x88 to 0x94 (0x1003c0c0): the object deleted, through its slot
// 0x00, to which the original jumps with its argument slot made 1; eax as
// the caller left it for null.
void jgl::graphsy::delete_graphics_object(rc::Cpu& c, Graphsy, Object object) {
	civ3::storage_t<uint32_t> result_storage{};
	if (!object) return;
	civ3::local_view<uint32_t>(result_storage) = 1;
	object.delete_object(c, 1);
}

// Slot 0xa4, Present (0x1003baa0): the screen surface copied to the window,
// all of it for a null `rect`, else where `rect` meets its bounds, in the
// global palette. Each copy to the window pays its modelled cost
// (platform::window::present).
uint32_t jgl::graphsy::present(rc::Cpu& c, Graphsy self, Rect rect) {
	const Surface surface = *self.screen()->surface();
	const uint32_t source = surface.hold_dc(c);
	surface.set_palette(c, *global_palette_holder(c)->palette());
	if (rect) {
		const platform::Rect bounds = read_rect(surface.bounds_rect(c));
		const platform::Rect area = read_rect(rect).intersect(bounds);
		if (!area.empty()) platform::window::present(c, self.window_dc(), area, source, area.left, area.top);
	} else {
		// Its height from one call of the bounds' slot and its width from a
		// second, as the original's.
		const Rect first = surface.bounds_rect(c);
		const Rect second = surface.bounds_rect(c);
		const int32_t width = second.right() - second.left(), height = first.bottom() - first.top();
		platform::window::present(c, self.window_dc(), {0, 0, width, height}, source, 0, 0);
	}
	surface.release_dc(c, 1);
	return 0;
}

// Slots 0xa8 and 0xac (0x1003bee0, 0x1003bef0): the screen's width and
// height.
int32_t jgl::graphsy::width(rc::Cpu&, Graphsy self) { return self.width(); }
int32_t jgl::graphsy::height(rc::Cpu&, Graphsy self) { return self.height(); }

// Slot 0xb0 (0x1003bf00): the screen's bits, which the surface's create asks
// for (0x10001868).
int32_t jgl::graphsy::bits(rc::Cpu&, Graphsy self) { return self.bits(); }

// The vtables' stubs that are called (#378 drops the others): 0x1003be40,
// the surface's slots 0x88, 0x90, 0xa0 and 0xa4, which take four arguments
// and return 0x18; and 0x1003be50, the sprite's slot 0x24 and the surface's
// 0x30, which take one and leave eax as the caller had it.
uint32_t jgl::graphsy::unimplemented_4(rc::Cpu&, civ3::gaddr<void>, uint32_t, uint32_t, uint32_t, uint32_t) {
	return 0x18;
}

void jgl::graphsy::ignored_1(rc::Cpu&, civ3::gaddr<void>, uint32_t) {}

// Slot 0xb4, IsRGB565 (0x1003bf10), and slot 0x48, and the slots of the
// surface's and the library's base vtables that hold it: 0, as jgl.dll's 16-bit
// surfaces are RGB555 (0x1000198c).
uint32_t jgl::graphsy::is_rgb565(rc::Cpu&, civ3::gaddr<void>) {
	return 0;
}

// Slot 0xb8 (0x1003c130): the fonts' measuring context (0x10070f34) made
// afresh: 0, or 2 where none can be made.
uint32_t jgl::graphsy::fonts_begin(rc::Cpu& c, Graphsy) {
	civ3::direct<jgl::graphsy::close_measuring_dc>(c);
	const uint32_t context = platform::text::open_context(c);
	measuring_dc(c) = context;
	return context ? 0 : 2;
}

// Slot 0xbc (0x1003c140), and slot 0xb8 first (0x1003c680): the measuring
// context closed, where there is one.
uint32_t jgl::graphsy::close_measuring_dc(rc::Cpu& c) {
	const uint32_t context = measuring_dc(c);
	if (!context) return 0;
	const bool closed = platform::text::close_context(c, context);
	measuring_dc(c) = 0;
	return closed ? 1 : 0;
}

uint32_t jgl::graphsy::fonts_end(rc::Cpu& c, Graphsy) { return civ3::direct<jgl::graphsy::close_measuring_dc>(c); }

// Slots 0xc0 and 0xc4 (0x1003c150, 0x1003c170): the global palette made of
// the two palette holders, and deleted.
uint32_t jgl::graphsy::set_palette(rc::Cpu& c, Graphsy, PaletteHolder first, PaletteHolder second) {
	return civ3::direct<jgl::graphsy::set_global_palette>(c, first, second);
}
uint32_t jgl::graphsy::release_palette(rc::Cpu& c, Graphsy) { return civ3::direct<jgl::graphsy::release_global_palette>(c); }

// The global palette (0x1003d220) made afresh, of 256 entries: the Windows
// system palette's first and last ten colours at either end, the eight and
// ninth and their counterparts at the end naming system indices instead
// (PC_EXPLICIT), and the 236 between them reserved for animation
// (PC_RESERVED | PC_NOCOLLAPSE), whose colours the palette's animation gives
// (palette_animate): their bytes are what jgl's heap gave the LOGPALETTE.
// Then the palettes of the two holders made (their slot 0x00), and kept: the
// first's at +0x04 is the one a sprite or surface without its own draws in.
// 0, 4 where the heap has no room, 1 where no palette can be made.
uint32_t jgl::graphsy::set_global_palette(rc::Cpu& c, PaletteHolder first, PaletteHolder second) {
	civ3::direct<jgl::graphsy::release_global_palette>(c);
	const LogPalette logpalette = LogPalette(c, civ3::direct<jgl::crt::malloc>(c, sizeof(LogPaletteLayout)).as<LogPalette>());
	if (!logpalette) return 4;
	logpalette.version() = 0x300;
	logpalette.count() = 256;
	const auto entry = [&](uint32_t i, uint8_t red, uint8_t green, uint8_t blue, uint8_t flags) {
		const PaletteEntry colour = logpalette.entries()[i];
		colour.red() = red;
		colour.green() = green;
		colour.blue() = blue;
		colour.flags() = flags;
	};
	// The system colours are RGBQUADs (blue, green, red).
	for (uint32_t k = 0; k < 10; ++k) {
		const jgl::Rgbquad low = jgl::system_colours_first.get()[k], high = jgl::system_colours_last.get()[k];
		entry(k, low.red, low.green, low.blue, 0);
		entry(246 + k, high.red, high.green, high.blue, 0);
	}
	constexpr uint8_t reserved = 5, explicit_index = 2;
	for (uint32_t i = 10; i < 246; ++i) logpalette.entries()[i].flags() = reserved;
	for (uint32_t k = 0; k < 2; ++k) {
		entry(8 + k, static_cast<uint8_t>(8 + k), 0, 0, explicit_index);
		entry(246 + k, static_cast<uint8_t>(k - 0xb), 0, 0, explicit_index);
	}
	const uint32_t palette = platform::display::make_palette(c, std::as_bytes(std::span(logpalette.native().entries).first(logpalette.count().get())));
	jgl::global_hpalette(c) = palette;
	civ3::direct<jgl::crt::free>(c, logpalette.ptr());
	if (!palette) return 1;
	first.create_palette(c);
	second.create_palette(c);
	global_palette_second_holder(c) = second;
	global_palette_holder(c) = first;
	return 0;
}

// The global palette deleted (0x1003d350), where there is one.
uint32_t jgl::graphsy::release_global_palette(rc::Cpu& c) {
	const uint32_t palette = jgl::global_hpalette(c);
	if (!palette) return 0;
	const bool deleted = platform::display::delete_palette(c, palette);
	jgl::global_hpalette(c) = 0;
	return deleted ? 1 : 0;
}

JGL_ADAPTER(get_graphsy_object_ptr, jgl::graphsy::get_object);
JGL_ADAPTER(graphsy_construct, jgl::graphsy::construct);
JGL_ADAPTER(copy_data_callback_clear, jgl::graphsy::clear_copy_data);
JGL_ADAPTER(graphsy_destruct, jgl::graphsy::destruct);
JGL_ADAPTER(graphsy_delete, jgl::graphsy::delete_object);
JGL_ADAPTER(graphsy_release, jgl::graphsy::release);
JGL_ADAPTER(graphsy_init, jgl::graphsy::init);
JGL_ADAPTER(graphsy_shutdown, jgl::graphsy::shutdown);
JGL_ADAPTER(graphsy_show, jgl::graphsy::show);
JGL_ADAPTER(graphsy_window, jgl::graphsy::window);
JGL_ADAPTER(graphsy_instance, jgl::graphsy::instance);
JGL_ADAPTER(graphsy_place_window, jgl::graphsy::place_window);
JGL_ADAPTER(graphsy_pointer, jgl::graphsy::pointer);
JGL_ADAPTER(graphsy_invalidate, jgl::graphsy::invalidate);
JGL_ADAPTER(graphsy_window_rect, jgl::graphsy::window_rect);
JGL_ADAPTER(graphsy_set_mode, jgl::graphsy::set_mode);
JGL_ADAPTER(graphsy_set_mode_refresh, jgl::graphsy::set_mode_refresh);
JGL_ADAPTER(graphsy_keep_mode, jgl::graphsy::keep_mode);
JGL_ADAPTER(graphsy_modes, jgl::graphsy::modes);
JGL_ADAPTER(graphsy_change_mode, jgl::graphsy::change_mode);
JGL_ADAPTER(graphsy_switch_mode, jgl::graphsy::switch_mode);
JGL_ADAPTER(graphsy_restore_mode, jgl::graphsy::restore_mode);
JGL_ADAPTER(graphsy_new_font, jgl::graphsy::new_font);
JGL_ADAPTER(graphsy_new_palette, jgl::graphsy::new_palette);
JGL_ADAPTER(graphsy_new_surface, jgl::graphsy::new_surface);
JGL_ADAPTER(graphsy_new_sprite, jgl::graphsy::new_sprite);
JGL_ADAPTER(graphsy_delete_object, jgl::graphsy::delete_graphics_object);
JGL_ADAPTER(graphsy_present, jgl::graphsy::present);
JGL_ADAPTER(graphsy_width, jgl::graphsy::width);
JGL_ADAPTER(graphsy_height, jgl::graphsy::height);
JGL_ADAPTER(graphsy_bits, jgl::graphsy::bits);
JGL_ADAPTER(unimplemented_4, jgl::graphsy::unimplemented_4);
JGL_ADAPTER(ignored_1, jgl::graphsy::ignored_1);
JGL_ADAPTER(is_rgb565, jgl::graphsy::is_rgb565);
JGL_ADAPTER(graphsy_fonts_begin, jgl::graphsy::fonts_begin);
JGL_ADAPTER(measuring_dc_close, jgl::graphsy::close_measuring_dc);
JGL_ADAPTER(graphsy_fonts_end, jgl::graphsy::fonts_end);
JGL_ADAPTER(graphsy_set_palette, jgl::graphsy::set_palette);
JGL_ADAPTER(graphsy_release_palette, jgl::graphsy::release_palette);
JGL_ADAPTER(global_palette_set, jgl::graphsy::set_global_palette);
JGL_ADAPTER(global_palette_release, jgl::graphsy::release_global_palette);
