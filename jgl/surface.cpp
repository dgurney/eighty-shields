// jgl.dll's surfaces' lifecycle and the slots that work through their DCs
// (jgl/include/jgl/surface.h), which draw on the platform's drawing surface
// that stands for the DC and its DIB section. The exe's blits and line object
// use the same drawing surfaces.
//
// The draws behind (slot 0x38) keep their loops' counts, steps and table in
// statics of jgl's .data around 0x10070d68, as the sprites' draws do; every
// read of one of them in jgl.dll comes after its own function's write of it,
// so the hand-written draws keep them as C++ locals. Where the originals set
// a vtable that the next store replaces (the destructors') or that is the
// object's already, they are left out.

#include "civ3/engine/pcx.h"
#include "civ3/engine/flc.h"
#include "jgl/crt.h"
#include "jgl/state.h"
#include "platform/surface.h"
#include "platform/text.h"
#include "platform/dialog.h"
#include "civ3/globals.h"
#include "civ3/raw.h"
#include "civ3/engine/rectangle.h"
#include "jgl/object.h"
#include "jgl/graphsy.h"
#include "jgl/font.h"
#include "jgl/surface.h"

namespace jgl::surface {

namespace {

// What the slots return besides 0.
constexpr uint32_t failed = 1;
constexpr uint32_t bad_argument = 3; // a size below 0, or no surface, rectangle or pixels
constexpr uint32_t not_held = 7;     // a DC not held
constexpr uint32_t missing = 0x10;   // a surface, rectangle or palette needed but null
constexpr uint32_t bad_bits = 0x17;

// What create shows where it makes no DIB section, and its caption.
JGL_STRING(str_draw_buffer_failed, "Unable to allocate draw-buffer; terminating program.");
JGL_STRING(str_fatal_error, "FATAL ERROR");

// A colours_serial that no palette's serial number is.
constexpr uint32_t no_serial = 0xffffffff;

// RGB555's magenta, with bit 31 set: the colour that clears a surface.
constexpr uint32_t clear_rgb555 = 0x80007c1f;

// The original's int arithmetic, which wraps.

} // namespace

} // namespace jgl::surface

jgl::Surface::Surface(EngineSurface* holder) {
	using namespace surface;
	Surface* self = this;
	self->unknown_08 = 0;
	self->pixel_format.rgb565 = 0;
	self->width = 0;
	self->height = 0;
	self->pitch = 0;
	Rect* bounds = &self->bounds;
	bounds->left = 0;
	bounds->top = 0;
	bounds->right = 0;
	bounds->bottom = 0;
	self->unknown_74 = 0;
	// None yet, so that the first set_palette sets the colours. The original
	// leaves the debug heap's 0xcdcdcdcd, which no palette's serial number
	// equals: its constructor (0x1003cee0) and invalidate (0x1003cfa0) set
	// 0, and renew (0x1003cfb0) a number of 1 to 0xffff.
	self->colours_serial = no_serial;
	self->palette = 0;
	self->holder = holder;
	BitmapInfoHeader* info = &self->info;
	info->size = static_cast<uint32_t>(sizeof(BitmapInfoHeader));
	info->width = 0;
	info->height = 0;
	info->planes = 1;
	info->bit_count = 8;
	info->compression = 0;
	info->size_image = 0;
	info->x_pels_per_meter = 0;
	info->y_pels_per_meter = 0;
	info->colours_used = 256;
	info->colours_important = 0;
	self->clipped = 0;
	self->old_bitmap = 0;
	self->bitmap = 0;
	self->dc_held = 0;
	self->dc = 0;
	self->pixels = nullptr;
	self->dc_holds = 0;
	self->locks = 0;
	// The original initializes the critical section `lock` here, which
	// nothing ever enters.
	// The original asks graphsy's IsRGB565 (slot 0xb4) to pick RGB565's
	// magenta or this one; it answers 0 (SurfaceFormat).
	self->clear_colour = clear_rgb555;
}

jgl::Surface::~Surface() {
	Surface* self = this;
	// The holder's jgl_surface (the engine surface's +4).
	if (EngineSurface* holder = self->holder) holder->jgl_surface = nullptr;
	self->Surface::destroy();
}

jgl::Surface* jgl::Surface::scalar_deleting_destructor(uint32_t flags) {
	Surface* self = this;
	self->~Surface();
	if (flags & 1) jgl::crt::operator_delete(self);
	return self;
}

uint32_t jgl::Surface::do_create(int32_t width, int32_t height, int32_t bits, uint32_t) {
	Surface* self = this;
	if (width < 0 || height < 0) return surface::bad_argument;
	if (width == self->width && height == self->height && (self->pixel_format.bits == bits || bits == 0)) return 0;
	self->destroy();
	if (bits == 0) {
		const int32_t display = graphsy_object()->screen_bits();
		self->pixel_format.bits = display != 0 ? display : 8;
	} else {
		self->pixel_format.bits = bits;
	}
	// The original makes a memory DC, then a DIB section of the BITMAPINFO
	// selected into it.
	BitmapInfoHeader* info = &self->info;
	info->height = -height;
	info->bit_count = static_cast<uint16_t>(self->pixel_format.bits);
	info->width = width;
	info->colours_used = 0;
	const platform::surface::Created made =
		platform::surface::create(width, height, static_cast<uint32_t>(self->pixel_format.bits), (*self).colours);
	self->dc = made.surface;
	self->pixels = civ3::pointer_from_host<uint8_t>(made.pixels);
	if (!made.surface) {
		// The original formats the system's message into its frame's 0x400
		// bytes, which nothing shows; then the program ends.
		platform::dialog::message(civ3::host_text(jgl::surface::str_draw_buffer_failed.ptr()), civ3::host_text(jgl::surface::str_fatal_error.ptr()), platform::dialog::Buttons::ok, platform::dialog::Icon::warning);
		jgl::crt::exit(4);
	}
	// The pitch in pixels, of rows of whole dwords but for 24 and 32 bits,
	// whose rows the original rounds otherwise.
	const uint32_t w = static_cast<uint32_t>(width);
	switch (self->pixel_format.bits) {
	case 8: self->pitch = static_cast<int32_t>((w + 3) & ~3u); break;
	case 16: self->pitch = static_cast<int32_t>((w + 1) & ~1u); break;
	case 24: self->pitch = static_cast<int32_t>(w + (w & 1)); break;
	case 32: self->pitch = width; break;
	default: return surface::bad_bits;
	}
	self->width = width;
	self->height = height;
	// RGB555, whatever the bits.
	self->pixel_format.rgb565 = 0;
	self->red_shift = 10;
	self->green_shift = 5;
	self->blue_shift = 0;
	self->red_mask = 0x7c00;
	self->green_mask = 0x3e0;
	self->blue_mask = 0x1f;
	Rect* bounds = &self->bounds;
	bounds->left = 0;
	bounds->top = 0;
	bounds->right = width;
	bounds->bottom = height;
	self->set_clip(bounds);
	return 0;
}

// Slot 0x08: delete its drawing surface. 1 where its clip was not its
// bounds, as the original returns whether DeleteObject deleted the clip's
// region.
uint32_t jgl::Surface::destroy() {
	Surface* self = this;
	if (const uint32_t dc = self->dc) {
		self->dc_holds = 0;
		self->locks = 0;
		platform::surface::destroy(dc);
		self->dc_held = 0;
		self->dc = 0;
	}
	if (!self->clipped) return 0;
	self->clipped = 0;
	return 1;
}

// Slot 0x28: increment the DC hold count.
uint32_t jgl::Surface::hold_dc() {
	Surface* self = this;
	const uint32_t dc = self->dc;
	self->dc_held = dc;
	++self->dc_holds;
	return dc;
}

int32_t jgl::Surface::do_release_dc(int32_t count) {
	Surface* self = this;
	const int32_t left = self->dc_holds - count;
	self->dc_holds = left;
	if (left <= 0) {
		self->dc_held = 0;
		self->dc_holds = 0;
	}
	return left;
}

// Slot 0x34: intersect `rect` with bounds and clip the drawing surface to it.
uint32_t jgl::Surface::set_clip(Rect* rect) {
	Surface* self = this;
	if (!rect) return surface::bad_argument;
	// A copy of it where the original's frame has it, as it may be the clip
	// itself, which IntersectRect writes.
	Rect copy_storage{};
	Rect* copy = &copy_storage;
	copy->left = rect->left;
	copy->top = rect->top;
	copy->right = rect->right;
	copy->bottom = rect->bottom;
	Rect* clip = &self->clip, *bounds = &self->bounds;
	if (civ3::set_rect(clip, civ3::get_rect(bounds).intersect(civ3::get_rect(copy))).empty()) return surface::failed;
	if (const uint32_t dc = self->hold_dc()) {
		// The original deletes the old clip region and selects a new one, or
		// none where the clip is the bounds.
		if (civ3::get_rect(clip) == civ3::get_rect(bounds)) {
			self->clipped = 0;
			platform::surface::reset_clip(dc);
		} else {
			self->clipped = 1;
			platform::surface::set_clip(dc, {clip->left, clip->top, clip->right, clip->bottom});
		}
	}
	self->release_dc(1);
	return 0;
}

// The original asks `onto` for its format before it tests it for null.
uint32_t jgl::Surface::draw_behind(Surface* onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t width, int32_t height, uint32_t key) {
	Surface* self = this;
	if (self->format()->bits != 8) return surface::bad_bits;
	const int32_t bits = onto->format()->bits;
	if (bits == 8) return self->Surface::draw_behind_8_to_8(onto, x, y, to_x, to_y, width, height, key);
	if (bits == 16) return self->Surface::draw_behind_8_to_16(onto, x, y, to_x, to_y, width, height, key);
	return surface::bad_bits;
}

namespace jgl::surface {

namespace {

// What the two draws behind share: the rectangle at (x, y) of `self` moved
// to its first pixel on it, cut to its width and height, then onto `onto` at
// (to_x, to_y), cut to its clip, where the originals' frames have it (`at`
// below the entry esp) for IntersectRect. False where nothing is left.
struct Placed {
	int32_t x, y;
	int32_t left, top, right, bottom;
};
bool place(Surface* self, Surface* onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t width, int32_t height, uint32_t, Placed& p) {
	if (x < 0) {
		width = width + x;
		to_x = to_x - x;
		x = 0;
	}
	if (y < 0) {
		height = height + y;
		to_y = to_y - y;
		y = 0;
	}
	const auto self_width = [&] { return static_cast<int32_t>(self->get_width()); };
	const auto self_height = [&] { return static_cast<int32_t>(self->get_height()); };
	if (x > self_width() || y > self_height()) return false;
	if (x + width > self_width()) width = self_width() - x;
	if (y + height > self_height()) height = self_height() - y;
	Rect* clip = onto->clip_rect();
	Rect r_storage{};
	Rect* r = &r_storage;
	r->left = to_x;
	r->top = to_y;
	r->right = to_x + width;
	r->bottom = to_y + height;
	if (civ3::set_rect(r, civ3::get_rect(r).intersect(civ3::get_rect(clip))).empty()) return false;
	p.left = r->left;
	p.top = r->top;
	p.right = r->right;
	p.bottom = r->bottom;
	p.x = x + p.left - to_x;
	p.y = y + p.top - to_y;
	return true;
}

} // namespace

} // namespace jgl::surface

// Where `self`'s pixel is null, `onto` is left locked.
uint32_t jgl::Surface::draw_behind_8_to_16(Surface* onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t width, int32_t height, uint32_t key) {
	Surface* self = this;
	if (!onto) return surface::bad_argument;
	surface::Placed p;
	if (!place(self, onto, x, y, to_x, to_y, width, height, 0x18, p)) return 0;
	// Its own palette, or the global holder's, which the original takes
	// without asking whether there is a holder.
	Palette* palette = self->palette;
	if (!palette) palette = global_palette_holder()->jgl_palette;
	if (!palette) return surface::missing;
	// The table of `onto`'s format, which is RGB555 (SurfaceFormat).
	uint16_t* const table = palette->rgb555_table();
	uint8_t* to = reinterpret_cast<uint8_t*>(onto->pixel16(static_cast<uint32_t>(p.left), static_cast<uint32_t>(p.top)));
	if (!to) return surface::bad_argument;
	uint8_t* from = self->pixel8(static_cast<uint32_t>(p.x), static_cast<uint32_t>(p.y));
	if (!from) return surface::bad_argument;
	const uint32_t to_pitch = onto->get_pitch();
	const uint32_t from_pitch = self->get_pitch();
	// IntersectRect left a rectangle that is not empty.
	const uint32_t rows = static_cast<uint32_t>(p.bottom - p.top), columns = static_cast<uint32_t>(p.right - p.left);
	const uint16_t keyed = civ3::load<uint16_t>(civ3::raw_bytes(table) + 2 * (key & 0xff));
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = columns; k != 0; --k, from += 1, to += 2) {
			if (civ3::load<uint16_t>(civ3::raw_bytes(to)) == keyed) civ3::store<uint16_t>(civ3::raw_bytes(to), civ3::load<uint16_t>(civ3::raw_bytes(table) + 2 * civ3::raw_bytes(from)[0]));
		}
		from += static_cast<int32_t>(from_pitch - columns);
		to += static_cast<int32_t>(2 * (to_pitch - columns));
	}
	self->unlock(1);
	onto->unlock(1);
	return 0;
}

// As draw_behind_8_to_16, with the key's index and the pixels themselves.
uint32_t jgl::Surface::draw_behind_8_to_8(Surface* onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t width, int32_t height, uint32_t key) {
	Surface* self = this;
	if (!onto) return surface::bad_argument;
	surface::Placed p;
	if (!place(self, onto, x, y, to_x, to_y, width, height, 0x2c, p)) return 0;
	uint8_t* to = onto->pixel8(static_cast<uint32_t>(p.left), static_cast<uint32_t>(p.top));
	if (!to) return surface::bad_argument;
	uint8_t* from = self->pixel8(static_cast<uint32_t>(p.x), static_cast<uint32_t>(p.y));
	if (!from) return surface::bad_argument;
	const uint32_t to_pitch = onto->get_pitch();
	const uint32_t from_pitch = self->get_pitch();
	const uint32_t rows = static_cast<uint32_t>(p.bottom - p.top), columns = static_cast<uint32_t>(p.right - p.left);
	const uint8_t keyed = static_cast<uint8_t>(key);
	for (uint32_t row = rows; row != 0; --row) {
		for (uint32_t k = columns; k != 0; --k, from += 1, to += 1) {
			if (civ3::raw_bytes(to)[0] == keyed) civ3::raw_bytes(to)[0] = civ3::raw_bytes(from)[0];
		}
		from += static_cast<int32_t>(from_pitch - columns);
		to += static_cast<int32_t>(to_pitch - columns);
	}
	self->unlock(1);
	onto->unlock(1);
	return 0;
}

uint32_t jgl::Surface::copy_rects(Surface* onto, Rect* from, Rect* to) {
	Surface* self = this;
	if (!onto || !from || !to) return surface::missing;
	const uint32_t onto_dc = onto->hold_dc();
	if (!onto_dc) return surface::not_held;
	const uint32_t dc = self->hold_dc();
	if (!dc) {
		onto->release_dc(1);
		return surface::not_held;
	}
	platform::surface::blit(onto_dc, {to->left, to->top, to->right, to->bottom}, dc, {from->left, from->top, from->right, from->bottom});
	onto->release_dc(1);
	self->release_dc(1);
	return 0;
}

// The jgl font's platform font is its +0x18; the original reads it after it
// holds the DC.
uint32_t jgl::Surface::do_select_font(Font** font) {
	Surface* self = this;
	const uint32_t dc = self->hold_dc();
	const uint32_t selected = (*font)->font;
	platform::surface::set_font(dc, selected);
	self->release_dc(1);
	return 0;
}

// The original selects the stock SYSTEM_FONT.
uint32_t jgl::Surface::do_deselect_font() {
	Surface* self = this;
	const uint32_t dc = self->hold_dc();
	platform::surface::set_font(dc, platform::text::system_font());
	self->release_dc(1);
	return 0;
}

// A colour of the colour table's index (the original's DIBINDEX COLORREF).
uint32_t jgl::Surface::text_index(uint16_t index) {
	Surface* self = this;
	const uint32_t dc = self->hold_dc();
	platform::surface::set_text_color(dc, {.indexed = true, .index = index});
	self->release_dc(1);
	return 0;
}

uint32_t jgl::Surface::text_rgb(uint8_t red, uint8_t green, uint8_t blue) {
	Surface* self = this;
	const uint32_t dc = self->hold_dc();
	platform::surface::set_text_color(dc, {.red = red, .green = green, .blue = blue});
	self->release_dc(1);
	return 0;
}

// The text's baseline at y, over what is there: create's TA_BASELINE and
// TRANSPARENT in the original.
uint32_t jgl::Surface::do_text_out(int32_t x, int32_t y, const char* text, int32_t length) {
	Surface* self = this;
	const uint32_t dc = self->hold_dc();
	platform::surface::draw_text(dc, x, y, std::string_view(civ3::host_text(text), static_cast<uint32_t>(length)));
	self->release_dc(1);
	return 0;
}

// The colours go through a buffer where the original's frame has it (0x400
// bytes), and the colour table set (SetDIBColorTable's) is that of the DC
// that hold_dc left in dc_held. Without a palette eax is left as it was; with colours already of
// its serial number it is that number, and where the DC is not held 0.
uint32_t jgl::Surface::set_palette(Palette* palette) {
	Surface* self = this;
	if (!palette) return 0u;
	self->palette = palette;
	const uint32_t serial = palette->serial;
	if (self->colours_serial == serial) return serial;
	self->colours_serial = serial;
	uint32_t quads_storage[256]{};
	auto&& quads = quads_storage;
	palette->Palette::colour_table(quads);
	if (!self->hold_dc()) return 0;
	platform::surface::set_palette(self->dc_held, quads_storage);
	return self->release_dc(1);
}

