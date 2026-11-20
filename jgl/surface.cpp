// jgl.dll's surfaces' lifecycle and the slots that work through their DCs
// (jgl/include/jgl/surface.h). The GDI calls are the HLE's, through jgl's
// imports, in the original's order and with its arguments: the exe's
// StretchBlt and OpenGL code use the same DCs.
//
// The draws behind (slot 0x38) keep their loops' counts, steps and table in
// statics of jgl's .data around 0x10070d68, as the sprites' draws do; every
// read of one of them in jgl.dll comes after its own function's write of it,
// so the hand-written draws keep them as C++ locals
// (civ3/state/shadow_known.cpp has them as the shadow check's known
// differences). Where the originals set a vtable that the next store replaces
// (the destructors') or that is the object's already, they are left out.

#include "platform/guest_rect.h"
#include "jgl/object.h"
#include "jgl/surface.h"

JGL_HAND_WRITTEN(crt_operator_delete);
JGL_HAND_WRITTEN(crt_exit);

namespace jgl::surface {

namespace {

// What the slots return besides 0.
constexpr uint32_t failed = 1;
constexpr uint32_t bad_argument = 3; // a size below 0, or no surface, rectangle or pixels
constexpr uint32_t not_held = 7;     // a DC not held
constexpr uint32_t missing = 0x10;   // a surface, rectangle or palette needed but null
constexpr uint32_t bad_bits = 0x17;

// graphsy's slots (vtable 0x100685f8) that the constructor and create call.
namespace graphsy_slot {
inline constexpr uint32_t bits = 0xb0;      // (): the display's bits a pixel (its +0x134)
} // namespace graphsy_slot

// GDI's and USER's constants.
constexpr uint32_t dib_rgb_colors = 0;
constexpr uint32_t transparent = 1;        // SetBkMode
constexpr uint32_t ta_baseline = 0x18;     // SetTextAlign
constexpr uint32_t system_font = 0xd;      // GetStockObject
constexpr uint32_t srccopy = 0xcc0020;     // StretchBlt
constexpr uint32_t dibindex = 0x10ff0000;  // a COLORREF of a palette index
constexpr uint32_t mb_iconwarning = 0x30;  // MessageBoxA
// FormatMessageA: FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
// in the user's default language, into the buffer of 0x400 bytes.
constexpr uint32_t from_system = 0x1200;
constexpr uint32_t lang_user_default = 0x400;
constexpr uint32_t message_size = 0x400;

// A colours_serial that no palette's serial number is.
constexpr uint32_t no_serial = 0xffffffff;

// RGB555's magenta, with bit 31 set: the colour that clears a surface.
constexpr uint32_t clear_rgb555 = 0x80007c1f;

uint32_t virtual_call(rc::Cpu& c, uint32_t self, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::call_virtual(c, self, slot, args);
}

uint32_t graphsy(const rc::Cpu& c) { return rc::rd32(c.mem, globals::graphsy); }

// The original's int arithmetic, which wraps.
int32_t add(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t sub(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b)); }

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

Surface construct(rc::Cpu& c, Surface self, uint32_t holder) {
	civ3::direct<object::construct>(c, Object(c, self.addr));
	self.vtable() = globals::surface_vtable;
	self.unknown_08() = 0;
	self.rgb565() = 0;
	self.width() = 0;
	self.height() = 0;
	self.pitch() = 0;
	const Rect bounds = self.bounds();
	bounds.left() = 0;
	bounds.top() = 0;
	bounds.right() = 0;
	bounds.bottom() = 0;
	self.unknown_74() = 0;
	// None yet, so that the first set_palette sets the colours. The original
	// leaves the debug heap's 0xcdcdcdcd, which no palette's serial number
	// equals: its constructor (0x1003cee0) and invalidate (0x1003cfa0) set
	// 0, and renew (0x1003cfb0) a number of 1 to 0xffff.
	self.colours_serial() = no_serial;
	self.palette() = 0;
	self.holder() = holder;
	const BitmapInfoHeader info = self.info();
	info.size() = static_cast<uint32_t>(sizeof(BitmapInfoHeaderLayout));
	info.width() = 0;
	info.height() = 0;
	info.planes() = 1;
	info.bit_count() = 8;
	info.compression() = 0;
	info.size_image() = 0;
	info.x_pels_per_meter() = 0;
	info.y_pels_per_meter() = 0;
	info.colours_used() = 256;
	info.colours_important() = 0;
	self.clip_region() = 0;
	self.old_bitmap() = 0;
	self.bitmap() = 0;
	self.dc_held() = 0;
	self.dc() = 0;
	self.pixels() = nullptr;
	self.dc_holds() = 0;
	self.locks() = 0;
	civ3::call_import(c, imports::InitializeCriticalSection, {self.lock().addr});
	// The original asks graphsy's IsRGB565 (slot 0xb4) to pick RGB565's
	// magenta or this one; it answers 0 (SurfaceFormat).
	self.clear_colour() = clear_rgb555;
	return self;
}

void destruct(rc::Cpu& c, Surface self) {
	// The holder's jgl_surface (the engine surface's +4).
	if (const uint32_t holder = self.holder()) rc::wr32(c.mem, holder + 4, 0);
	civ3::call_import(c, imports::DeleteCriticalSection, {self.lock().addr});
	civ3::direct<destroy>(c, self);
	civ3::direct<object::destruct>(c, Object(c, self.addr));
}

Surface scalar_deleting_destructor(rc::Cpu& c, Surface self, uint32_t flags) {
	civ3::direct<destruct>(c, self);
	if (flags & 1) civ3::call(c, jgl_crt_operator_delete, {self.addr});
	return self;
}

uint32_t create(rc::Cpu& c, Surface self, int32_t width, int32_t height, int32_t bits, uint32_t) {
	if (width < 0 || height < 0) return bad_argument;
	if (width == self.width() && height == self.height() && (self.bits() == bits || bits == 0)) return 0;
	virtual_call(c, self.addr, surface_slot::destroy);
	if (bits == 0) {
		const int32_t display = static_cast<int32_t>(virtual_call(c, graphsy(c), graphsy_slot::bits));
		self.bits() = display != 0 ? display : 8;
	} else {
		self.bits() = bits;
	}
	const uint32_t dc = civ3::call_import(c, imports::CreateCompatibleDC, {0});
	self.dc() = dc;
	if (!dc) return failed;
	const BitmapInfoHeader info = self.info();
	info.height() = -height;
	info.bit_count() = static_cast<uint16_t>(self.bits().get());
	info.width() = width;
	info.colours_used() = 0;
	const uint32_t bitmap =
	    civ3::call_import(c, imports::CreateDIBSection, {dc, info.addr, dib_rgb_colors, self.pixels().addr, 0, 0});
	self.bitmap() = bitmap;
	if (!bitmap) {
		// The system's message, into the original's buffer (its frame's
		// 0x400 bytes), which nothing shows; then the program ends.
		const uint32_t message = c.esp - message_size;
		const uint32_t error = civ3::import_at(c, message_size, imports::GetLastError);
		civ3::import_at(c, message_size, imports::FormatMessageA,
		                {from_system, 0, error, lang_user_default, message, message_size, 0});
		civ3::import_at(c, message_size, imports::MessageBoxA,
		                {0, globals::str_draw_buffer_failed, globals::str_fatal_error, mb_iconwarning});
		civ3::call(c, jgl_crt_exit, {4});
	}
	self.old_bitmap() = civ3::call_import(c, imports::SelectObject, {self.dc(), bitmap});
	// The pitch in pixels, of rows of whole dwords but for 24 and 32 bits,
	// whose rows the original rounds otherwise.
	const uint32_t w = u(width);
	switch (self.bits().get()) {
	case 8: self.pitch() = static_cast<int32_t>((w + 3) & ~3u); break;
	case 16: self.pitch() = static_cast<int32_t>((w + 1) & ~1u); break;
	case 24: self.pitch() = static_cast<int32_t>(w + (w & 1)); break;
	case 32: self.pitch() = width; break;
	default: return bad_bits;
	}
	self.width() = width;
	self.height() = height;
	// RGB555, whatever the bits.
	self.rgb565() = 0;
	self.red_shift() = 10;
	self.green_shift() = 5;
	self.blue_shift() = 0;
	self.red_mask() = 0x7c00;
	self.green_mask() = 0x3e0;
	self.blue_mask() = 0x1f;
	civ3::call_import(c, imports::SetBkMode, {self.dc(), transparent});
	civ3::call_import(c, imports::SetTextAlign, {self.dc(), ta_baseline});
	const Rect bounds = self.bounds();
	bounds.left() = 0;
	bounds.top() = 0;
	bounds.right() = width;
	bounds.bottom() = height;
	virtual_call(c, self.addr, surface_slot::set_clip, {bounds.addr});
	return 0;
}

uint32_t destroy(rc::Cpu& c, Surface self) {
	if (const uint32_t dc = self.dc()) {
		self.dc_holds() = 0;
		self.locks() = 0;
		if (const uint32_t old = self.old_bitmap()) {
			civ3::call_import(c, imports::SelectObject, {dc, old});
			self.old_bitmap() = 0;
		}
		civ3::call_import(c, imports::DeleteDC, {self.dc()});
		self.dc_held() = 0;
		self.dc() = 0;
	}
	if (const uint32_t bitmap = self.bitmap()) {
		civ3::call_import(c, imports::DeleteObject, {bitmap});
		self.bitmap() = 0;
	}
	const uint32_t region = self.clip_region();
	if (!region) return 0;
	const uint32_t deleted = civ3::call_import(c, imports::DeleteObject, {region});
	self.clip_region() = 0;
	return deleted;
}

uint32_t hold_dc(rc::Cpu&, Surface self) {
	const uint32_t dc = self.dc();
	self.dc_held() = dc;
	++self.dc_holds();
	return dc;
}

int32_t release_dc(rc::Cpu&, Surface self, int32_t count) {
	const int32_t left = sub(self.dc_holds(), count);
	self.dc_holds() = left;
	if (left <= 0) {
		self.dc_held() = 0;
		self.dc_holds() = 0;
	}
	return left;
}

// A region that is not made leaves the DC held.
uint32_t set_clip(rc::Cpu& c, Surface self, Rect rect) {
	if (!rect) return bad_argument;
	// A copy of it where the original's frame has it, as it may be the clip
	// itself, which IntersectRect writes.
	const Rect copy(c, c.esp - 0x10);
	copy.left() = rect.left();
	copy.top() = rect.top();
	copy.right() = rect.right();
	copy.bottom() = rect.bottom();
	const Rect clip = self.clip(), bounds = self.bounds();
	if (!civ3::platform_at<platform::rect::intersect>(c, 0x10, clip.addr, bounds.addr, copy.addr)) return failed;
	if (const uint32_t dc = virtual_call(c, self.addr, surface_slot::hold_dc)) {
		if (const uint32_t old = self.clip_region()) {
			civ3::call_import(c, imports::DeleteObject, {old});
			self.clip_region() = 0;
		}
		if (platform::rect::equal(c, clip.addr, bounds.addr)) {
			civ3::call_import(c, imports::SelectClipRgn, {dc, 0});
		} else {
			const uint32_t region = civ3::call_import(c, imports::CreateRectRgnIndirect, {clip.addr});
			self.clip_region() = region;
			if (!region) return failed;
			civ3::call_import(c, imports::SelectClipRgn, {dc, region});
		}
	}
	virtual_call(c, self.addr, surface_slot::release_dc, {1});
	return 0;
}

// The original asks `onto` for its format before it tests it for null.
uint32_t draw_behind(rc::Cpu& c, Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y,
                     int32_t width, int32_t height, uint32_t key) {
	if (SurfaceFormat(c, virtual_call(c, self.addr, surface_slot::format)).bits() != 8) return bad_bits;
	const int32_t bits = SurfaceFormat(c, virtual_call(c, onto.addr, surface_slot::format)).bits();
	if (bits == 8) return civ3::direct<draw_behind_8_to_8>(c, self, onto, x, y, to_x, to_y, width, height, key);
	if (bits == 16) return civ3::direct<draw_behind_8_to_16>(c, self, onto, x, y, to_x, to_y, width, height, key);
	return bad_bits;
}

namespace {

// What the two draws behind share: the rectangle at (x, y) of `self` moved
// to its first pixel on it, cut to its width and height, then onto `onto` at
// (to_x, to_y), cut to its clip, where the originals' frames have it (`at`
// below the entry esp) for IntersectRect. False where nothing is left.
struct Placed {
	int32_t x, y;
	int32_t left, top, right, bottom;
};
bool place(rc::Cpu& c, Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t width,
           int32_t height, uint32_t at, Placed& p) {
	if (x < 0) {
		width = add(width, x);
		to_x = sub(to_x, x);
		x = 0;
	}
	if (y < 0) {
		height = add(height, y);
		to_y = sub(to_y, y);
		y = 0;
	}
	const auto self_width = [&] { return static_cast<int32_t>(virtual_call(c, self.addr, surface_slot::width)); };
	const auto self_height = [&] { return static_cast<int32_t>(virtual_call(c, self.addr, surface_slot::height)); };
	if (x > self_width() || y > self_height()) return false;
	if (add(x, width) > self_width()) width = sub(self_width(), x);
	if (add(y, height) > self_height()) height = sub(self_height(), y);
	const uint32_t clip = virtual_call(c, onto.addr, surface_slot::clip);
	const Rect r(c, c.esp - at);
	r.left() = to_x;
	r.top() = to_y;
	r.right() = add(to_x, width);
	r.bottom() = add(to_y, height);
	if (!civ3::platform_at<platform::rect::intersect>(c, at, r.addr, r.addr, clip)) return false;
	p.left = r.left();
	p.top = r.top();
	p.right = r.right();
	p.bottom = r.bottom();
	p.x = add(x, sub(p.left, to_x));
	p.y = add(y, sub(p.top, to_y));
	return true;
}

} // namespace

// Where `self`'s pixel is null, `onto` is left locked.
uint32_t draw_behind_8_to_16(rc::Cpu& c, Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x,
                             int32_t to_y, int32_t width, int32_t height, uint32_t key) {
	if (!onto) return bad_argument;
	Placed p;
	if (!place(c, self, onto, x, y, to_x, to_y, width, height, 0x18, p)) return 0;
	// Its own palette, or the global holder's, which the original takes
	// without asking whether there is a holder.
	uint32_t palette = self.palette();
	if (!palette) palette = rc::rd32(c.mem, rc::rd32(c.mem, globals::global_palette_holder) + 4);
	if (!palette) return missing;
	// The table of `onto`'s format, which is RGB555 (SurfaceFormat).
	const uint32_t table = virtual_call(c, palette, palette_slot::rgb555);
	uint32_t to = virtual_call(c, onto.addr, surface_slot::pixel16, {u(p.left), u(p.top)});
	if (!to) return bad_argument;
	uint32_t from = virtual_call(c, self.addr, surface_slot::pixel8, {u(p.x), u(p.y)});
	if (!from) return bad_argument;
	const uint32_t to_pitch = virtual_call(c, onto.addr, surface_slot::pitch);
	const uint32_t from_pitch = virtual_call(c, self.addr, surface_slot::pitch);
	// IntersectRect left a rectangle that is not empty.
	const uint32_t rows = u(sub(p.bottom, p.top)), columns = u(sub(p.right, p.left));
	const uint16_t keyed = rc::rd16(c.mem, table + 2 * (key & 0xff));
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = columns; k != 0; --k, ++from, to += 2) {
			if (rc::rd16(c.mem, to) == keyed) rc::wr16(c.mem, to, rc::rd16(c.mem, table + 2 * rc::rd8(c.mem, from)));
		}
		from += from_pitch - columns;
		to += 2 * (to_pitch - columns);
	}
	virtual_call(c, self.addr, surface_slot::unlock, {1});
	virtual_call(c, onto.addr, surface_slot::unlock, {1});
	return 0;
}

// As draw_behind_8_to_16, with the key's index and the pixels themselves.
uint32_t draw_behind_8_to_8(rc::Cpu& c, Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x,
                            int32_t to_y, int32_t width, int32_t height, uint32_t key) {
	if (!onto) return bad_argument;
	Placed p;
	if (!place(c, self, onto, x, y, to_x, to_y, width, height, 0x2c, p)) return 0;
	uint32_t to = virtual_call(c, onto.addr, surface_slot::pixel8, {u(p.left), u(p.top)});
	if (!to) return bad_argument;
	uint32_t from = virtual_call(c, self.addr, surface_slot::pixel8, {u(p.x), u(p.y)});
	if (!from) return bad_argument;
	const uint32_t to_pitch = virtual_call(c, onto.addr, surface_slot::pitch);
	const uint32_t from_pitch = virtual_call(c, self.addr, surface_slot::pitch);
	const uint32_t rows = u(sub(p.bottom, p.top)), columns = u(sub(p.right, p.left));
	const uint8_t keyed = static_cast<uint8_t>(key);
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = columns; k != 0; --k, ++from, ++to) {
			if (rc::rd8(c.mem, to) == keyed) rc::wr8(c.mem, to, rc::rd8(c.mem, from));
		}
		from += from_pitch - columns;
		to += to_pitch - columns;
	}
	virtual_call(c, self.addr, surface_slot::unlock, {1});
	virtual_call(c, onto.addr, surface_slot::unlock, {1});
	return 0;
}

uint32_t stretch_to(rc::Cpu& c, Surface self, Surface onto, Rect from, Rect to) {
	if (!onto || !from || !to) return missing;
	const uint32_t onto_dc = virtual_call(c, onto.addr, surface_slot::hold_dc);
	if (!onto_dc) return not_held;
	const uint32_t dc = virtual_call(c, self.addr, surface_slot::hold_dc);
	if (!dc) {
		virtual_call(c, onto.addr, surface_slot::release_dc, {1});
		return not_held;
	}
	civ3::call_import(c, imports::StretchBlt,
	                  {onto_dc, u(to.left()), u(to.top()), u(sub(to.right(), to.left())), u(sub(to.bottom(), to.top())),
	                   dc, u(from.left()), u(from.top()), u(sub(from.right(), from.left())),
	                   u(sub(from.bottom(), from.top())), srccopy});
	virtual_call(c, onto.addr, surface_slot::release_dc, {1});
	virtual_call(c, self.addr, surface_slot::release_dc, {1});
	return 0;
}

// The jgl font's HFONT is its +0x18; the original reads it after it holds
// the DC.
uint32_t select_font(rc::Cpu& c, Surface self, civ3::gaddr<uint32_t> font) {
	const uint32_t dc = virtual_call(c, self.addr, surface_slot::hold_dc);
	const uint32_t hfont = rc::rd32(c.mem, rc::rd32(c.mem, font.addr) + 0x18);
	civ3::call_import(c, imports::SelectObject, {dc, hfont});
	virtual_call(c, self.addr, surface_slot::release_dc, {1});
	return 0;
}

uint32_t deselect_font(rc::Cpu& c, Surface self) {
	const uint32_t dc = virtual_call(c, self.addr, surface_slot::hold_dc);
	const uint32_t font = civ3::call_import(c, imports::GetStockObject, {system_font});
	civ3::call_import(c, imports::SelectObject, {dc, font});
	virtual_call(c, self.addr, surface_slot::release_dc, {1});
	return 0;
}

uint32_t text_index(rc::Cpu& c, Surface self, uint16_t index) {
	const uint32_t dc = virtual_call(c, self.addr, surface_slot::hold_dc);
	civ3::call_import(c, imports::SetTextColor, {dc, dibindex | uint32_t{index}});
	virtual_call(c, self.addr, surface_slot::release_dc, {1});
	return 0;
}

uint32_t text_rgb(rc::Cpu& c, Surface self, uint8_t red, uint8_t green, uint8_t blue) {
	const uint32_t dc = virtual_call(c, self.addr, surface_slot::hold_dc);
	const uint32_t colour = uint32_t{red} | uint32_t{green} << 8 | uint32_t{blue} << 16;
	civ3::call_import(c, imports::SetTextColor, {dc, colour});
	virtual_call(c, self.addr, surface_slot::release_dc, {1});
	return 0;
}

uint32_t text_out(rc::Cpu& c, Surface self, int32_t x, int32_t y, civ3::gaddr<const char> text, int32_t length) {
	const uint32_t dc = virtual_call(c, self.addr, surface_slot::hold_dc);
	civ3::call_import(c, imports::TextOutA, {dc, u(x), u(y), text.addr, u(length)});
	virtual_call(c, self.addr, surface_slot::release_dc, {1});
	return 0;
}

// The colours go through a buffer where the original's frame has it (0x400
// bytes), and SetDIBColorTable is given the DC that hold_dc left in
// dc_held. Without a palette eax is left as it was; with colours already of
// its serial number it is that number, and where the DC is not held 0.
uint32_t set_palette(rc::Cpu& c, Surface self, Palette palette) {
	if (!palette) return c.eax;
	self.palette() = palette.addr;
	const uint32_t serial = palette.serial();
	if (self.colours_serial() == serial) return serial;
	self.colours_serial() = serial;
	constexpr uint32_t size = 0x400;
	const uint32_t quads = c.esp - size;
	civ3::direct_at<jgl::palette::colour_table>(c, size, palette, civ3::gaddr<void>(quads));
	if (!civ3::virtual_at(c, size, self.addr, surface_slot::hold_dc)) return 0;
	civ3::import_at(c, size, imports::SetDIBColorTable, {self.dc_held(), 0, 256, quads});
	return virtual_call(c, self.addr, surface_slot::release_dc, {1});
}

} // namespace jgl::surface

JGL_ADAPTER(jgl_surface_construct, jgl::surface::construct);
JGL_ADAPTER(jgl_surface_destruct, jgl::surface::destruct);
JGL_ADAPTER(jgl_surface_delete, jgl::surface::scalar_deleting_destructor);
JGL_ADAPTER(jgl_surface_create, jgl::surface::create);
JGL_ADAPTER(jgl_surface_destroy, jgl::surface::destroy);
JGL_ADAPTER(jgl_surface_hold_dc, jgl::surface::hold_dc);
JGL_ADAPTER(jgl_surface_release_dc, jgl::surface::release_dc);
JGL_ADAPTER(jgl_surface_set_clip, jgl::surface::set_clip);
JGL_ADAPTER(jgl_surface_draw_behind, jgl::surface::draw_behind);
JGL_ADAPTER(jgl_surface_draw_behind_8_to_16, jgl::surface::draw_behind_8_to_16);
JGL_ADAPTER(jgl_surface_draw_behind_8_to_8, jgl::surface::draw_behind_8_to_8);
JGL_ADAPTER(jgl_surface_stretch_to, jgl::surface::stretch_to);
JGL_ADAPTER(jgl_surface_select_font, jgl::surface::select_font);
JGL_ADAPTER(jgl_surface_deselect_font, jgl::surface::deselect_font);
JGL_ADAPTER(jgl_surface_text_index, jgl::surface::text_index);
JGL_ADAPTER(jgl_surface_text_rgb, jgl::surface::text_rgb);
JGL_ADAPTER(jgl_surface_text_out, jgl::surface::text_out);
JGL_ADAPTER(jgl_surface_set_palette, jgl::surface::set_palette);
