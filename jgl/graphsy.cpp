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
Graphsy get_object();
Graphsy construct(Graphsy self);
civ3::gaddr<void> clear_copy_data(civ3::gaddr<void> self);
void destruct(Graphsy self);
Graphsy delete_object(Graphsy self, uint32_t flags);
void release(Graphsy);
uint32_t init(Graphsy self, EventSink sink, civ3::gaddr<const char> title, EngineSurface screen, uint32_t icon);
uint32_t shutdown(Graphsy self);
uint32_t show(Graphsy self);
uint32_t window(Graphsy self);
uint32_t instance(Graphsy self);
uint32_t place_window(Graphsy self, int32_t x, int32_t y, int32_t width, int32_t height);
int32_t pointer(Graphsy self, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y);
uint32_t invalidate(Graphsy self, Rect rect);
uint32_t window_rect(Graphsy self, Rect rect);
uint32_t set_mode(Graphsy self, int32_t width, int32_t height, int32_t bits);
uint32_t set_mode_refresh(Graphsy self, int32_t width, int32_t height, int32_t bits, uint32_t keep, int32_t wanted);
uint32_t keep_mode(Graphsy self, int32_t width, int32_t height, int32_t bits, uint32_t keep);
GrowingArray modes(Graphsy);
uint32_t change_mode(Graphsy self, int32_t index);
uint32_t switch_mode(Graphsy self, uint32_t width, uint32_t height);
uint32_t restore_mode(Graphsy self);
Font new_font(Graphsy, FontHolder holder);
Palette new_palette(Graphsy, PaletteHolder holder);
Surface new_surface(Graphsy, EngineSurface holder, uint32_t);
Sprite new_sprite(Graphsy, civ3::gaddr<civ3::gaddr<struct Sprite>> holder, uint32_t);
void delete_graphics_object(Graphsy, Object object);
uint32_t present(Graphsy self, Rect rect);
int32_t width(Graphsy self);
int32_t height(Graphsy self);
int32_t bits(Graphsy self);
uint32_t unimplemented_4(civ3::gaddr<void>, uint32_t, uint32_t, uint32_t, uint32_t);
void ignored_1(civ3::gaddr<void>, uint32_t);
uint32_t is_rgb565(civ3::gaddr<void>);
uint32_t fonts_begin(Graphsy);
uint32_t close_measuring_dc();
uint32_t fonts_end(Graphsy);
uint32_t set_palette(Graphsy, PaletteHolder first, PaletteHolder second);
uint32_t release_palette(Graphsy);
uint32_t set_global_palette(PaletteHolder first, PaletteHolder second);
uint32_t release_global_palette();
}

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

// The refresh rate that slot 0x58 takes at most where a lower one is offered.
constexpr int32_t highest_frequency = 75;

} // namespace

// The export (0x1003b290): the library object, made once, which both globals
// hold.
jgl::Graphsy jgl::open_graphics() {
	initialize_display_lists();
	return graphsy::get_object();
}

jgl::Graphsy jgl::graphsy::get_object() {
	const Graphsy memory = Graphsy(jgl::crt::operator_new(sizeof(GraphsyLayout)).as<Graphsy>());
	const Graphsy object = memory ? construct(memory) : memory;
	owned_graphsy() = object;
	graphsy_object() = object;
	return object;
}

// The constructor (0x1003b2e0): no window and no screen yet, and no
// copy-data callback. +0x13c it leaves.
jgl::Graphsy jgl::graphsy::construct(Graphsy self) {
	self.vtable() = JGL_VTABLE(graphsy_base_vtable);
	jgl::graphsy::clear_copy_data(self.desktop_mode().ptr());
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
civ3::gaddr<void> jgl::graphsy::clear_copy_data(civ3::gaddr<void> self) {
	copy_data_callback() = nullptr;
	return self;
}

// The destructor (0x1003b380) and slot 0x00, which frees it for bit 0 of
// `flags` (0x1003b360).
void jgl::graphsy::destruct(Graphsy self) {
	self.vtable() = JGL_VTABLE(graphsy_base_vtable);
}

jgl::Graphsy jgl::graphsy::delete_object(Graphsy self, uint32_t flags) {
	jgl::graphsy::destruct(self);
	if (flags & 1) jgl::crt::operator_delete(self.ptr());
	return self;
}

// Slot 0x0c, Release (0x1003b2c0): every jgl object still made deleted, then
// the library object.
void jgl::graphsy::release(Graphsy) {
	jgl::object::list_delete_all();
	if (const Graphsy g = *owned_graphsy()) g.delete_object(1);
}

// Slot 0x04, Init (0x1003b400): the window, of the exe's event sink, titled
// `title`, with the icon `icon` of the exe's resources; then the exe's screen
// surface made its size. 0, or 1 where the window was not made.
uint32_t jgl::graphsy::init(Graphsy self, EventSink sink, civ3::gaddr<const char> title, EngineSurface screen, uint32_t icon) {
	self.instance() = platform::module::game();
	event_sink() = sink;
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
	const platform::window::Opened opened = platform::window::open(spec);
	if (!opened.registered) return failed;
	self.window() = opened.window;
	if (!opened.window) return failed;
	self.width() = opened.width;
	self.height() = opened.height;
	self.bits() = screen_bits;
	self.window_dc() = opened.dc;
	screen.make(self.width(), self.height(), self.bits(), 1);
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
uint32_t jgl::graphsy::shutdown(Graphsy self) {
	platform::display::change(&self.desktop_mode().native(), 0);
	if (self.window()) {
		platform::window::destroy(self.window());
		self.window() = 0;
	}
	if (const EngineSurface screen = *self.screen()) {
		screen.release();
		self.screen() = nullptr;
	}
	const bool forgotten = platform::window::unregister(civ3::host_text(window_class_name.ptr()), self.instance());
	self.instance() = 0;
	return forgotten ? 1 : 0;
}

// Slot 0x10 (0x1003bea0): the window shown; whether it was.
uint32_t jgl::graphsy::show(Graphsy self) {
	return platform::window::show(self.window(), platform::window::Show::normal) ? 1 : 0;
}

// Slots 0x20 and 0x24 (0x1003be80, 0x1003be90): the window, and the exe's
// module.
uint32_t jgl::graphsy::window(Graphsy self) { return self.window(); }
uint32_t jgl::graphsy::instance(Graphsy self) { return self.instance(); }

// Slot 0x28 (0x1003bc10): the window moved to (x, y) and sized.
uint32_t jgl::graphsy::place_window(Graphsy self, int32_t x, int32_t y, int32_t width, int32_t height) {
	return platform::window::place(self.window(), x, y, width, height, 0) ? 1 : 0;
}

// Slot 0x2c (0x1003bbd0): the pointer in the window's coordinates, written
// to `x` and `y`; the original leaves y in eax.
int32_t jgl::graphsy::pointer(Graphsy self, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y) {
	const platform::window::Point p = platform::window::pointer(self.window());
	civ3::deref(x) = p.x;
	civ3::deref(y) = p.y;
	return p.y;
}

// Slot 0x30 (0x1003bbb0): the RECT of the window (all of it for null) to be
// painted, not erased.
uint32_t jgl::graphsy::invalidate(Graphsy self, Rect rect) {
	const platform::Rect area = rect ? read_rect(rect) : platform::Rect{};
	return platform::window::invalidate(self.window(), rect ? &area : nullptr, false) ? 1 : 0;
}

// Slot 0x38 (0x1003bb70): the window's rectangle in screen coordinates,
// written to `rect`; 0 for no window.
uint32_t jgl::graphsy::window_rect(Graphsy self, Rect rect) {
	platform::Rect frame;
	if (!platform::window::frame(self.window(), frame)) return 0;
	rect.left() = frame.left;
	rect.top() = frame.top;
	rect.right() = frame.right;
	rect.bottom() = frame.bottom;
	return 1;
}

// Slot 0x58 (0x1003b870): the display in the listed mode of the size and
// bits with the highest refresh rate, but the first one found where a
// higher one is above 75 Hz; 1 where none is listed.
uint32_t jgl::graphsy::set_mode(Graphsy self, int32_t width, int32_t height, int32_t bits) {
	const GrowingArray list = self.modes();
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
	return self.change_mode(best);
}

// Slot 0x5c (0x1003b900): where `keep`, slot 0x60's; else the display in the
// listed mode of the size and bits at the refresh rate, or the highest one
// listed where that is not; 1 where none is listed.
uint32_t jgl::graphsy::set_mode_refresh(Graphsy self, int32_t width, int32_t height, int32_t bits, uint32_t keep, int32_t wanted) {
	if (keep & 0xff) return self.keep_mode(width, height, bits, keep);
	const GrowingArray list = self.modes();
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
	return self.change_mode(best);
}

// Slot 0x60 (0x1003b810): where `keep`, the display kept as it is and the
// screen surface made of the size and bits given; else slot 0x58's mode of
// the size, at the screen's bits.
uint32_t jgl::graphsy::keep_mode(Graphsy self, int32_t width, int32_t height, int32_t bits, uint32_t keep) {
	if (!(keep & 0xff))
		return self.set_mode(width, height, self.bits());
	self.width() = width;
	self.height() = height;
	self.bits() = bits;
	return self.screen()->make(width, height, bits, 1);
}

// Appends an element of `size` bytes to the array, which grows by its growth
// when full, as the original's code grows it (into a new block from jgl's
// heap, the old one copied and deleted, null or not), its calls `depth`
// bytes below the entry: the element's address.
civ3::gaddr<void> append(const jgl::GrowingArray& a, uint32_t size) {
	const int32_t count = a.count();
	if (count < a.capacity()) {
		a.count() = count + 1;
		return a.elements().get().as<uint8_t>() + static_cast<uint32_t>(count) * size;
	}
	const int32_t growth = a.growth();
	const civ3::gaddr<void> grown =
		jgl::crt::operator_new(static_cast<uint32_t>(growth + a.capacity()) * size);
	a.capacity() = a.capacity() + growth;
	const civ3::gaddr<void> old = a.elements().get();
	if (old) civ3::Bytes(grown).copy_forward(civ3::Bytes(old), static_cast<uint32_t>(count) * size);
	a.count() = count + 1;
	jgl::crt::operator_delete(old);
	a.elements().set(grown);
	return grown.as<uint8_t>() + static_cast<uint32_t>(count) * size;
}

// Slot 0x68 (0x1003b560): the display's modes listed afresh, each with its
// DEVMODEA record, of the size jgl declares, as the display describes it:
// the list of the modes.
jgl::GrowingArray jgl::graphsy::modes(Graphsy) {
	// The record each mode is described in, where the original's frame has
	// it, which the calls go below.
	civ3::storage_t<DevMode> record_storage{};
	const DevMode record = civ3::local_view<DevMode>(record_storage);
	record.size() = jgl::devmode_size;
	record.fields() = 0;
	record.driver_extra() = 0;
	const GrowingArray modes = the_display_modes(), records = the_display_mode_records();
	modes.count() = 0;
	records.count() = 0;
	for (uint32_t i = 0; platform::display::describe(i, &record.native()); ++i) {
		const jgl::Mode mode(append(modes, sizeof(ModeLayout)).as<jgl::Mode>());
		mode.width() = static_cast<int32_t>(record.width().get());
		mode.height() = static_cast<int32_t>(record.height().get());
		mode.width_again() = static_cast<int32_t>(record.width().get());
		mode.bits() = static_cast<int32_t>(record.bits().get());
		mode.frequency() = static_cast<int32_t>(record.frequency().get());
		const civ3::Bytes target(append(records, devmode_size));
		target.copy_forward(civ3::bytes_of(record), devmode_size);
	}
	return modes;
}

// Slot 0x64 (0x1003b9e0): the display's mode saved at +0x04, then the display
// in the listed mode of the index, all four of its fields, and the screen
// surface made its size: the surface's result, 3 for an index past the
// list, 2 where the display has no such mode. The change is of a copy of the
// listed record, where the original's frame has it, that declares its size.
uint32_t jgl::graphsy::change_mode(Graphsy self, int32_t index) {
	platform::display::describe(platform::display::current_mode, &self.desktop_mode().native());
	const GrowingArray records = the_display_mode_records();
	if (index >= records.count()) return bad_index;
	civ3::storage_t<DevMode> change_storage{};
	const DevMode change = civ3::local_view<DevMode>(change_storage);
	const civ3::Bytes saved = civ3::Bytes(records.elements()) + static_cast<uint32_t>(index) * devmode_size;
	civ3::bytes_of(change).copy_forward(saved, devmode_size);
	change.size() = jgl::devmode_size;
	change.fields() = jgl::devmode_field::bits | jgl::devmode_field::width | jgl::devmode_field::height |
	                  jgl::devmode_field::frequency;
	const int32_t changed = platform::display::change(&change.native(), change_for_run);
	if (changed) return mode_failed;
	const uint32_t width = change.width(), height = change.height(), bits = change.bits();
	self.width() = width;
	self.height() = height;
	self.bits() = bits;
	return self.screen()->make(width, height, bits, 1);
}

// Slot 0x6c (0x1003bc40): the display's mode saved at +0x98, then the
// display at the size, in the saved mode's depth: 0, or 2 where it offers no
// such mode. The change is of a copy of the saved record, where the
// original's frame has it, with the size, DM_BITSPERPEL, DM_PELSWIDTH and
// DM_PELSHEIGHT.
uint32_t jgl::graphsy::switch_mode(Graphsy self, uint32_t width, uint32_t height) {
	platform::display::describe(platform::display::current_mode, &self.saved_mode().native());
	civ3::storage_t<DevMode> change_storage{};
	const DevMode change = civ3::local_view<DevMode>(change_storage);
	civ3::bytes_of(change).copy_forward(civ3::bytes_of(self.saved_mode()), devmode_size);
	change.width() = width;
	change.height() = height;
	change.fields() = jgl::devmode_field::bits | jgl::devmode_field::width | jgl::devmode_field::height;
	const int32_t changed = platform::display::change(&change.native(), change_for_run);
	return changed ? mode_failed : 0;
}

// Slot 0x70 (0x1003bcb0): the mode saved at +0x98 back: 0, or 2.
uint32_t jgl::graphsy::restore_mode(Graphsy self) {
	return platform::display::change(&self.saved_mode().native(), jgl::change_for_run) ? mode_failed : 0;
}

// Slots 0x74 to 0x80 (0x1003bf20, 0x1003bf80, 0x1003bff0, 0x1003c060): a
// new font, palette, surface or sprite of `holder`, or null where the heap
// has no room. The surface's and the sprite's second argument nothing reads.
jgl::Font jgl::graphsy::new_font(Graphsy, FontHolder holder) {
	const Font memory = Font(jgl::crt::operator_new(sizeof(FontLayout)).as<Font>());
	return memory ? jgl::font::construct(memory, holder) : memory;
}

jgl::Palette jgl::graphsy::new_palette(Graphsy, PaletteHolder holder) {
	const Palette memory = Palette(jgl::crt::operator_new(sizeof(PaletteLayout)).as<Palette>());
	return memory ? jgl::palette::construct(memory, holder) : memory;
}

jgl::Surface jgl::graphsy::new_surface(Graphsy, EngineSurface holder, uint32_t) {
	const Surface memory = Surface(jgl::crt::operator_new(sizeof(SurfaceLayout)).as<Surface>());
	return memory ? jgl::surface::construct(memory, holder) : memory;
}

jgl::Sprite jgl::graphsy::new_sprite(Graphsy, civ3::gaddr<civ3::gaddr<struct Sprite>> holder, uint32_t) {
	const Sprite memory = Sprite(jgl::crt::operator_new(sizeof(SpriteLayout)).as<Sprite>());
	return memory ? jgl::sprite::construct(memory, holder) : memory;
}

// Slots 0x88 to 0x94 (0x1003c0c0): the object deleted, through its slot
// 0x00, to which the original jumps with its argument slot made 1; eax as
// the caller left it for null.
void jgl::graphsy::delete_graphics_object(Graphsy, Object object) {
	civ3::storage_t<uint32_t> result_storage{};
	if (!object) return;
	civ3::local_view<uint32_t>(result_storage) = 1;
	object.delete_object(1);
}

// Slot 0xa4, Present (0x1003baa0): the screen surface copied to the window,
// all of it for a null `rect`, else where `rect` meets its bounds, in the
// global palette. Each copy to the window pays its modelled cost
// (platform::window::present).
uint32_t jgl::graphsy::present(Graphsy self, Rect rect) {
	const Surface surface = *self.screen()->surface();
	const uint32_t source = surface.hold_dc();
	surface.set_palette(*global_palette_holder()->palette());
	if (rect) {
		const platform::Rect bounds = read_rect(surface.bounds_rect());
		const platform::Rect area = read_rect(rect).intersect(bounds);
		if (!area.empty()) platform::window::present(self.window_dc(), area, source, area.left, area.top);
	} else {
		// Its height from one call of the bounds' slot and its width from a
		// second, as the original's.
		const Rect first = surface.bounds_rect();
		const Rect second = surface.bounds_rect();
		const int32_t width = second.right() - second.left(), height = first.bottom() - first.top();
		platform::window::present(self.window_dc(), {0, 0, width, height}, source, 0, 0);
	}
	surface.release_dc(1);
	return 0;
}

// Slots 0xa8 and 0xac (0x1003bee0, 0x1003bef0): the screen's width and
// height.
int32_t jgl::graphsy::width(Graphsy self) { return self.width(); }
int32_t jgl::graphsy::height(Graphsy self) { return self.height(); }

// Slot 0xb0 (0x1003bf00): the screen's bits, which the surface's create asks
// for (0x10001868).
int32_t jgl::graphsy::bits(Graphsy self) { return self.bits(); }

// The vtables' stubs that are called (#378 drops the others): 0x1003be40,
// the surface's slots 0x88, 0x90, 0xa0 and 0xa4, which take four arguments
// and return 0x18; and 0x1003be50, the sprite's slot 0x24 and the surface's
// 0x30, which take one and leave eax as the caller had it.
uint32_t jgl::graphsy::unimplemented_4(civ3::gaddr<void>, uint32_t, uint32_t, uint32_t, uint32_t) {
	return 0x18;
}

void jgl::graphsy::ignored_1(civ3::gaddr<void>, uint32_t) {}

// Slot 0xb4, IsRGB565 (0x1003bf10), and slot 0x48, and the slots of the
// surface's and the library's base vtables that hold it: 0, as jgl.dll's 16-bit
// surfaces are RGB555 (0x1000198c).
uint32_t jgl::graphsy::is_rgb565(civ3::gaddr<void>) {
	return 0;
}

// Slot 0xb8 (0x1003c130): the fonts' measuring context (0x10070f34) made
// afresh: 0, or 2 where none can be made.
uint32_t jgl::graphsy::fonts_begin(Graphsy) {
	jgl::graphsy::close_measuring_dc();
	const uint32_t context = platform::text::open_context();
	measuring_dc() = context;
	return context ? 0 : 2;
}

// Slot 0xbc (0x1003c140), and slot 0xb8 first (0x1003c680): the measuring
// context closed, where there is one.
uint32_t jgl::graphsy::close_measuring_dc() {
	const uint32_t context = measuring_dc();
	if (!context) return 0;
	const bool closed = platform::text::close_context(context);
	measuring_dc() = 0;
	return closed ? 1 : 0;
}

uint32_t jgl::graphsy::fonts_end(Graphsy) { return jgl::graphsy::close_measuring_dc(); }

// Slots 0xc0 and 0xc4 (0x1003c150, 0x1003c170): the global palette made of
// the two palette holders, and deleted.
uint32_t jgl::graphsy::set_palette(Graphsy, PaletteHolder first, PaletteHolder second) {
	return jgl::graphsy::set_global_palette(first, second);
}
uint32_t jgl::graphsy::release_palette(Graphsy) { return jgl::graphsy::release_global_palette(); }

// The global palette (0x1003d220) made afresh, of 256 entries: the Windows
// system palette's first and last ten colours at either end, the eight and
// ninth and their counterparts at the end naming system indices instead
// (PC_EXPLICIT), and the 236 between them reserved for animation
// (PC_RESERVED | PC_NOCOLLAPSE), whose colours the palette's animation gives
// (palette_animate): their bytes are what jgl's heap gave the LOGPALETTE.
// Then the palettes of the two holders made (their slot 0x00), and kept: the
// first's at +0x04 is the one a sprite or surface without its own draws in.
// 0, 4 where the heap has no room, 1 where no palette can be made.
uint32_t jgl::graphsy::set_global_palette(PaletteHolder first, PaletteHolder second) {
	jgl::graphsy::release_global_palette();
	const LogPalette logpalette = LogPalette(jgl::crt::malloc(sizeof(LogPaletteLayout)).as<LogPalette>());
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
	const uint32_t palette = platform::display::make_palette(std::as_bytes(std::span(logpalette.native().entries).first(logpalette.count().get())));
	jgl::global_hpalette() = palette;
	jgl::crt::free(logpalette.ptr());
	if (!palette) return 1;
	first.create_palette();
	second.create_palette();
	global_palette_second_holder() = second;
	global_palette_holder() = first;
	return 0;
}

// The global palette deleted (0x1003d350), where there is one.
uint32_t jgl::graphsy::release_global_palette() {
	const uint32_t palette = jgl::global_hpalette();
	if (!palette) return 0;
	const bool deleted = platform::display::delete_palette(palette);
	jgl::global_hpalette() = 0;
	return deleted ? 1 : 0;
}

