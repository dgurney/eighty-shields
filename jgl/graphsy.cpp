// jgl.dll library object (graphsy): window lifecycle, display modes, Present,
// object factories, font measuring context, and global palette.

#include "jgl/crt.h"
#include "jgl/object.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/font.h"
#include "jgl/graphsy.h"
#include "jgl/palette.h"
#include "jgl/sprite.h"
#include "platform/display.h"
#include "platform/surface.h"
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
uint32_t close_measuring_context();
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

// The exe's module handle (GetModuleHandleA(NULL)'s), its image base.
constexpr uint32_t exe_image_base = 0x400000;

// The class and window styles of the window: its own DC, double clicks, and
// redrawn whole when sized (CS_OWNDC, CS_DBLCLKS, CS_HREDRAW, CS_VREDRAW); a
// popup that clips its children and siblings (WS_POPUP, WS_CLIPSIBLINGS,
// WS_CLIPCHILDREN), on the taskbar (WS_EX_APPWINDOW).
constexpr uint32_t class_style = 0x2b, window_style = 0x86000000, window_ex_style = 0x40000;

// The bits of the screen surface that Init makes (its third argument's).
constexpr int32_t screen_bits = 8;

constexpr uint32_t failed = 1, mode_failed = 2, bad_index = 3;

// Refresh-rate cap for slot 0x58 when a lower rate is already available.
constexpr int32_t highest_frequency = 75;

void save(jgl::SavedMode saved, const platform::display::Mode& mode) {
	saved.saved() = 1;
	saved.width() = mode.width;
	saved.height() = mode.height;
	saved.bits() = mode.bpp;
	saved.frequency() = mode.hz;
}

// The display changed back to the saved mode, or to the desktop's where none
// is saved (where the original gives ChangeDisplaySettingsA a DEVMODEA that
// nothing filled in). Whether it changed.
bool restore(jgl::SavedMode saved) {
	if (!saved.saved()) {
		platform::display::restore_desktop_mode();
		return true;
	}
	return platform::display::set_mode({saved.width(), saved.height(), saved.bits(), saved.frequency()});
}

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
	// The original's debug heap fills both DEVMODEAs with 0xcd (0x1004e1c0),
	// whose dmSize declares no DEVMODEA's size until EnumDisplaySettingsA
	// fills one in.
	self.desktop_mode().saved() = 0;
	self.saved_mode().saved() = 0;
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
	self.instance() = exe_image_base;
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
	screen.make(self.width(), self.height(), self.bits(), 1);
	return 0;
}

// Slot 0x08, Shutdown (0x1003b390): restore desktop mode, destroy window and screen.
uint32_t jgl::graphsy::shutdown(Graphsy self) {
	restore(self.desktop_mode());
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

// Slot 0x68 (0x1003b560): the display's modes listed afresh.
jgl::GrowingArray jgl::graphsy::modes(Graphsy) {
	const GrowingArray modes = the_display_modes();
	modes.count() = 0;
	for (const platform::display::Mode& m : platform::display::modes()) {
		const jgl::Mode mode(append(modes, sizeof(ModeLayout)).as<jgl::Mode>());
		mode.width() = static_cast<int32_t>(m.width);
		mode.height() = static_cast<int32_t>(m.height);
		mode.width_again() = static_cast<int32_t>(m.width);
		mode.bits() = static_cast<int32_t>(m.bpp);
		mode.frequency() = static_cast<int32_t>(m.hz);
	}
	return modes;
}

// Slot 0x64 (0x1003b9e0): the current mode saved as the desktop's, the
// display changed to listed mode `index`, and the screen made again.
uint32_t jgl::graphsy::change_mode(Graphsy self, int32_t index) {
	save(self.desktop_mode(), platform::display::current_mode());
	const GrowingArray list = the_display_modes();
	if (index >= list.count()) return bad_index;
	const jgl::Mode m = jgl::mode_at(list, static_cast<uint32_t>(index));
	const platform::display::Mode mode{static_cast<uint32_t>(m.width().get()), static_cast<uint32_t>(m.height().get()),
	                                   static_cast<uint32_t>(m.bits().get()), static_cast<uint32_t>(m.frequency().get())};
	if (!platform::display::set_mode(mode)) return mode_failed;
	self.width() = static_cast<int32_t>(mode.width);
	self.height() = static_cast<int32_t>(mode.height);
	self.bits() = static_cast<int32_t>(mode.bpp);
	return self.screen()->make(self.width(), self.height(), self.bits(), 1);
}

// Slot 0x6c (0x1003bc40): the current mode saved at +0x98, and the display
// changed to (width, height) at its bits and refresh rate.
uint32_t jgl::graphsy::switch_mode(Graphsy self, uint32_t width, uint32_t height) {
	const platform::display::Mode current = platform::display::current_mode();
	save(self.saved_mode(), current);
	return platform::display::set_mode({width, height, current.bpp, current.hz}) ? 0 : mode_failed;
}

// Slot 0x70 (0x1003bcb0): the mode saved at +0x98 back: 0, or 2.
uint32_t jgl::graphsy::restore_mode(Graphsy self) {
	return restore(self.saved_mode()) ? 0 : mode_failed;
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

// Slots 0x88..0x94 (0x1003c0c0): delete a JGL graphics object via slot 0x00.
void jgl::graphsy::delete_graphics_object(Graphsy, Object object) {
	if (!object) return;
	object.delete_object(1);
}

// Slot 0xa4, Present (0x1003baa0): the screen surface copied to the window,
// all of it for a null `rect`, else where `rect` meets its bounds, in the
// global palette. Each copy to the window pays its modelled cost
// (platform::surface::present).
uint32_t jgl::graphsy::present(Graphsy self, Rect rect) {
	const Surface surface = *self.screen()->surface();
	const uint32_t source = surface.hold_dc();
	surface.set_palette(*global_palette_holder()->palette());
	if (rect) {
		const platform::Rect bounds = read_rect(surface.bounds_rect());
		const platform::Rect area = read_rect(rect).intersect(bounds);
		if (!area.empty()) platform::surface::present(self.window(), source, area, area.left, area.top);
	} else {
		// Its height from one call of the bounds' slot and its width from a
		// second, as the original's.
		const Rect first = surface.bounds_rect();
		const Rect second = surface.bounds_rect();
		const int32_t width = second.right() - second.left(), height = first.bottom() - first.top();
		platform::surface::present(self.window(), source, {0, 0, width, height}, 0, 0);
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

// The vtable stubs that are actually called: 0x1003be40,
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
// afresh: 0. The original's is a memory DC that fonts are measured in, 2
// where none can be made; the platform measures fonts without one.
uint32_t jgl::graphsy::fonts_begin(Graphsy) {
	jgl::graphsy::close_measuring_context();
	fonts_measuring() = 1;
	return 0;
}

// Slot 0xbc (0x1003c140), and slot 0xb8 first (0x1003c680): the measuring
// context closed, where there is one: whether there was.
uint32_t jgl::graphsy::close_measuring_context() {
	if (!fonts_measuring()) return 0;
	fonts_measuring() = 0;
	return 1;
}

uint32_t jgl::graphsy::fonts_end(Graphsy) { return jgl::graphsy::close_measuring_context(); }

// Slots 0xc0 and 0xc4 (0x1003c150, 0x1003c170): the global palette made of
// the two palette holders, and deleted.
uint32_t jgl::graphsy::set_palette(Graphsy, PaletteHolder first, PaletteHolder second) {
	return jgl::graphsy::set_global_palette(first, second);
}
uint32_t jgl::graphsy::release_palette(Graphsy) { return jgl::graphsy::release_global_palette(); }

// Global palette creation (0x1003d220): both holders' palettes made. The
// original first makes a Windows palette of the system colours (ten at each
// end, explicit indices at 8, 9, 246 and 247, the middle 236 reserved for
// animation), which changes no pixel of the game's 16-bit display: the
// platform makes none, and keeps only that there is one.
uint32_t jgl::graphsy::set_global_palette(PaletteHolder first, PaletteHolder second) {
	jgl::graphsy::release_global_palette();
	jgl::global_palette_made() = 1;
	first.create_palette();
	second.create_palette();
	global_palette_second_holder() = second;
	global_palette_holder() = first;
	return 0;
}

// The global palette deleted (0x1003d350), where there is one: whether there
// was.
uint32_t jgl::graphsy::release_global_palette() {
	if (!jgl::global_palette_made()) return 0;
	jgl::global_palette_made() = 0;
	return 1;
}
