// jgl.dll's surfaces (vtable 0x10068238), as the sprites' draws use them:
// through the slots of their vtable, the pixel format that slot 0xe4 points
// to, and the RECTs that slots 0xcc and 0xd4 point to. The exe calls the same
// slots (civ3/include/civ3/engine/pcx.h's jgl_surface).
#pragma once

#include "civ3/guest/jgl_override.h"
#include "jgl/palette.h"
#include "civ3/guest/native.h"
#include "civ3/guest/virtual.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

using civ3::gaddr;

struct Font;
struct Palette;
struct EngineSurface;

// A RECT.
struct RectLayout {
	int32_t left;
	int32_t top;
	int32_t right;
	int32_t bottom;
};
static_assert(sizeof(RectLayout) == 0x10);
struct Rect : civ3::View<Rect, RectLayout> {
	using View::View;
	CIV3_FIELDS(left, top, right, bottom)
};

// A surface's pixel format (its +0x24). Every surface is RGB555: only the
// constructor (0x10001618, after xor eax,eax) and create (0x1000198c, of ebx
// cleared at 0x10001889) write `rgb565`; the only pointer jgl hands out into
// the format is slot 0xe4's (lea eax,[ecx+0x24] at 0x100026e0), and its 123
// callers in jgl.dll and every hand-written caller in civ3/ and jgl/ only
// read through it. graphsy's IsRGB565 (slot 0xb4, 0x1003bf10) is `xor
// eax,eax; ret`. So the hand-written code leaves out what the originals do
// for RGB565 and for a format that is neither, and the RGB565 translucent
// kernels (0x100242d0 to 0x10032500) are not compiled
// (tools/tester/data/jgl-areas.toml).
struct SurfaceFormatLayout {
	static constexpr bool partial = true;

	int32_t bits;   // 8 or 16
	int32_t rgb565; // 0: RGB555 (1 would be RGB565)
};
static_assert(offsetof(SurfaceFormatLayout, rgb565) == 0x4);
struct SurfaceFormat : civ3::View<SurfaceFormat, SurfaceFormatLayout> {
	using View::View;
	CIV3_FIELDS(bits, rgb565)
};

// The slots of a surface's vtable, all thiscall.
namespace surface_slot {
inline constexpr uint32_t destroy = 0x08;    // (): its DC, DIB section and clip region deleted
inline constexpr uint32_t pixel = 0x0c;      // (x, y): the pixel's address, locked once more, or null
inline constexpr uint32_t lock = 0x10;       // (): its pixels, locked once more, or null for one without
inline constexpr uint32_t pixel8 = 0x14;     // (x, y): the same as pixel, through slot 0x0c
inline constexpr uint32_t bits8 = 0x18;      // (): its pixels, locked once more (lock again)
inline constexpr uint32_t pixel16 = 0x1c;    // (x, y): as pixel8
inline constexpr uint32_t bits16 = 0x20;     // (): its pixels, locked once more (lock again)
inline constexpr uint32_t unlock = 0x24;     // (count): as many locks undone
inline constexpr uint32_t hold_dc = 0x28;    // (): its DC, held once more
inline constexpr uint32_t release_dc = 0x2c; // (count): as many holds undone
inline constexpr uint32_t set_clip = 0x34;   // (RECT): the clip that RECT within its bounds
inline constexpr uint32_t fill = 0x44;       // (RECT or null, colour)
inline constexpr uint32_t remap = 0x5c;      // (RECT, 256 palette indices)
inline constexpr uint32_t line = 0x64;       // (x0, y0, x1, y1, colour, unused)
inline constexpr uint32_t get_clip = 0xc8;   // (RECT): its clip copied out
inline constexpr uint32_t clip = 0xcc;       // (): its clip RECT
inline constexpr uint32_t bounds = 0xd4;     // (): its bounds RECT
inline constexpr uint32_t width = 0xd8;      // (): its bounds' width
inline constexpr uint32_t height = 0xdc;     // (): its bounds' height
inline constexpr uint32_t pitch = 0xe0;      // (): the pixels of a row
inline constexpr uint32_t format = 0xe4;     // (): its SurfaceFormat
inline constexpr uint32_t palette = 0xe8;    // (): its palette, or null
} // namespace surface_slot

// A BITMAPINFOHEADER.
struct BitmapInfoHeaderLayout {
	uint32_t size;
	int32_t width;
	int32_t height; // below 0: rows top down
	uint16_t planes;
	uint16_t bit_count;
	uint32_t compression;
	uint32_t size_image;
	int32_t x_pels_per_meter;
	int32_t y_pels_per_meter;
	uint32_t colours_used;
	uint32_t colours_important;
};
static_assert(sizeof(BitmapInfoHeaderLayout) == 0x28);
struct BitmapInfoHeader : civ3::View<BitmapInfoHeader, BitmapInfoHeaderLayout> {
	using View::View;
	CIV3_FIELDS(size, width, height, planes, bit_count, compression, size_image, x_pels_per_meter, y_pels_per_meter,
	            colours_used, colours_important)
};

// A surface (0x4d4 bytes, made by graphsy slot 0x7c, 0x1003bff0, and its
// constructor 0x100015f0; its pixels a DIB section that slot 0x04,
// 0x10001800, makes). Its base is every jgl object's (jgl/include/jgl/object.h).
struct SurfaceLayout {
	civ3::vptr vtable;
	uint32_t unknown_04;
	uint32_t unknown_08;
	uint8_t lock[0x18]; // a CRITICAL_SECTION
	// Its pixel format, which slot 0xe4 points to: as SurfaceFormatLayout,
	// then the channels' shifts and masks of its 16-bit pixels, RGB555's.
	int32_t bits;
	int32_t rgb565;
	uint16_t red_shift;
	uint16_t green_shift;
	uint16_t blue_shift;
	uint16_t red_mask;
	uint16_t green_mask;
	uint16_t blue_mask;
	int32_t width;
	int32_t height;
	int32_t pitch; // in pixels: the width rounded up to 4 bytes
	civ3::embed<Rect> clip;
	civ3::embed<Rect> bounds; // (0, 0, width, height)
	uint8_t unknown_64[0x10];
	uint8_t unknown_74; // the constructor clears it; nothing of the surface's own code reads it
	uint8_t unknown_75[3];
	// The serial number of the palette that the DIB section's colours were
	// last set from (slot 0xec), or none (jgl/surface.cpp's construct).
	uint32_t colours_serial;
	civ3::gaddr<Palette> palette; // its Palette, or null
	// Its owner, which graphsy slot 0x7c (0x1003bff0) is given: the exe's
	// engine surface, whose jgl_surface (its +4) keeps it and which the
	// destructor clears.
	civ3::gaddr<EngineSurface> holder;
	// The BITMAPINFO of its DIB section: the header and 256 colours.
	civ3::embed<BitmapInfoHeader> info;
	uint32_t colours[256]; // RGBQUADs
	uint32_t clip_region;  // an HRGN, or null where the clip is its bounds
	uint32_t old_bitmap;   // what the DC held before the DIB section
	uint32_t bitmap;       // the DIB section, an HBITMAP
	uint32_t dc_held;      // the DC, while slot 0x28 holds it
	uint32_t dc;           // a memory DC, which the DIB section is selected into
	civ3::gaddr<void> pixels; // the DIB section's
	int32_t dc_holds;         // slot 0x28's, which slot 0x2c undoes
	int32_t locks;            // slot 0x10's, which slot 0x24 undoes
	civ3::gaddr<void> locked; // the pixels while locked
	// What clears it (slot 0xc0): RGB555's magenta with bit 31 set, which the
	// constructor picks by graphsy's IsRGB565 (SurfaceFormat). Slot 0x84
	// draws the surface with it as its sprite's key.
	uint32_t clear_colour;
};
static_assert(offsetof(SurfaceLayout, lock) == 0xc);
static_assert(offsetof(SurfaceLayout, bits) == 0x24);
static_assert(offsetof(SurfaceLayout, rgb565) == 0x28);
static_assert(offsetof(SurfaceLayout, red_shift) == 0x2c);
static_assert(offsetof(SurfaceLayout, blue_mask) == 0x36);
static_assert(offsetof(SurfaceLayout, width) == 0x38);
static_assert(offsetof(SurfaceLayout, height) == 0x3c);
static_assert(offsetof(SurfaceLayout, pitch) == 0x40);
static_assert(offsetof(SurfaceLayout, clip) == 0x44);
static_assert(offsetof(SurfaceLayout, bounds) == 0x54);
static_assert(offsetof(SurfaceLayout, unknown_74) == 0x74);
static_assert(offsetof(SurfaceLayout, palette) == 0x7c);
static_assert(offsetof(SurfaceLayout, holder) == 0x80);
static_assert(offsetof(SurfaceLayout, info) == 0x84);
static_assert(offsetof(SurfaceLayout, colours) == 0xac);
static_assert(offsetof(SurfaceLayout, clip_region) == 0x4ac);
static_assert(offsetof(SurfaceLayout, old_bitmap) == 0x4b0);
static_assert(offsetof(SurfaceLayout, bitmap) == 0x4b4);
static_assert(offsetof(SurfaceLayout, dc_held) == 0x4b8);
static_assert(offsetof(SurfaceLayout, dc) == 0x4bc);
static_assert(offsetof(SurfaceLayout, pixels) == 0x4c0);
static_assert(offsetof(SurfaceLayout, dc_holds) == 0x4c4);
static_assert(offsetof(SurfaceLayout, locks) == 0x4c8);
static_assert(offsetof(SurfaceLayout, locked) == 0x4cc);
static_assert(offsetof(SurfaceLayout, clear_colour) == 0x4d0);
static_assert(sizeof(SurfaceLayout) == 0x4d4);

struct Surface : civ3::View<Surface, SurfaceLayout> {
	using View::View;
	CIV3_FIELDS(vtable, unknown_04, unknown_08, lock, bits, rgb565, red_shift, green_shift, blue_shift, red_mask,
	            green_mask, blue_mask, width, height, pitch, clip, bounds, unknown_64, unknown_74, unknown_75,
	            colours_serial, palette, holder, info, colours, clip_region, old_bitmap, bitmap, dc_held, dc, pixels,
	            dc_holds, locks, locked, clear_colour)
	CIV3_VIRTUAL(destroy, surface_slot::destroy, uint32_t())
	CIV3_VIRTUAL(pixel, surface_slot::pixel, civ3::gaddr<void>(int32_t, int32_t))
	CIV3_VIRTUAL(lock_pixels, surface_slot::lock, civ3::gaddr<void>())
	CIV3_VIRTUAL(pixel8, surface_slot::pixel8, civ3::gaddr<uint8_t>(int32_t, int32_t))
	CIV3_VIRTUAL(bits8, surface_slot::bits8, civ3::gaddr<uint8_t>())
	CIV3_VIRTUAL(pixel16, surface_slot::pixel16, civ3::gaddr<uint16_t>(int32_t, int32_t))
	CIV3_VIRTUAL(bits16, surface_slot::bits16, civ3::gaddr<uint16_t>())
	CIV3_VIRTUAL(unlock, surface_slot::unlock, uint32_t(uint32_t))
	CIV3_VIRTUAL(hold_dc, surface_slot::hold_dc, uint32_t())
	CIV3_VIRTUAL(release_dc, surface_slot::release_dc, uint32_t(uint32_t))
	CIV3_VIRTUAL(set_clip, surface_slot::set_clip, uint32_t(Rect))
	CIV3_VIRTUAL(fill, surface_slot::fill, uint32_t(Rect, int32_t))
	CIV3_VIRTUAL(remap, surface_slot::remap, uint32_t(Rect, civ3::gaddr<const uint8_t>))
	CIV3_VIRTUAL(line, surface_slot::line, uint32_t(int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(get_clip, surface_slot::get_clip, uint32_t(Rect))
	CIV3_VIRTUAL(clip_rect, surface_slot::clip, Rect())
	CIV3_VIRTUAL(bounds_rect, surface_slot::bounds, Rect())
	CIV3_VIRTUAL(get_width, surface_slot::width, uint32_t())
	CIV3_VIRTUAL(get_height, surface_slot::height, uint32_t())
	CIV3_VIRTUAL(get_pitch, surface_slot::pitch, uint32_t())
	CIV3_VIRTUAL(format, surface_slot::format, SurfaceFormat())
	CIV3_VIRTUAL(get_palette, surface_slot::palette, civ3::gaddr<Palette>())
	CIV3_VIRTUAL(set_palette, 0xec, uint32_t(Palette))
};

// The surface's lifecycle and the slots that work through its DC, on the
// HLE's GDI (jgl/surface.cpp): the exe's StretchBlt and OpenGL code use the
// same DCs.
namespace surface {

// The constructor (0x100015f0), of the block of 0x4d4 bytes that graphsy slot
// 0x7c makes for `holder`: no pixels, DC or palette yet, an 8-bit
// BITMAPINFO of 256 colours, and added to the list of objects.
Surface construct(rc::Cpu& c, Surface self, EngineSurface holder);
// The destructor (0x10001710): its holder's pointer to it cleared, its DC,
// DIB section and clip region deleted, and out of the list of objects; and
// the scalar deleting destructor (0x100015d0, slot 0x00).
void destruct(rc::Cpu& c, Surface self);
Surface scalar_deleting_destructor(rc::Cpu& c, Surface self, uint32_t flags);

// Slot 0x04: a DIB section of `width` by `height` with rows top down, of
// `bits` bits a pixel (0 for the display's, or 8 where it has none), in a
// memory DC; `flags` is not read. 0, or 3 for a size below 0, 1 where no DC
// is made, 0x17 for bits of no pitch (the DIB section kept). A surface of
// that size and bits already (or any, for 0) is kept as it is. Where no DIB
// section is made, it says so in a message box and ends the program.
uint32_t create(rc::Cpu& c, Surface self, int32_t width, int32_t height, int32_t bits, uint32_t flags);
// Slot 0x08: its DC (with its first bitmap selected back), DIB section and
// clip region deleted. Returns DeleteObject's result for the clip region,
// or 0 without one.
uint32_t destroy(rc::Cpu& c, Surface self);

// Slots 0x28 and 0x2c: its DC, held once more, and `count` holds undone,
// which returns the holds left (none once they are 0 or fewer).
uint32_t hold_dc(rc::Cpu& c, Surface self);
int32_t release_dc(rc::Cpu& c, Surface self, int32_t count);

// Slot 0x34: the clip, `rect` within its bounds, and the DC's clip region to
// it (none for the whole surface). 0, 3 without a rect, 1 where it misses the
// bounds or no region is made.
uint32_t set_clip(rc::Cpu& c, Surface self, Rect rect);

// Slot 0x38, for an 8-bit surface: the rectangle of `width` by `height` at
// (x, y) of it drawn onto `onto` at (to_x, to_y), clipped to both, behind
// onto's own pixels: only where onto has the key colour, palette index `key`
// (a 16-bit surface's pixel of it in the surface's palette). 0, or 0x17 for
// surfaces of other bits, 3 without `onto` or its pixels, 0x10 without a
// palette, 1 for an unknown 16-bit format.
uint32_t draw_behind(rc::Cpu& c, Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y,
                     int32_t width, int32_t height, uint32_t key);
// Its draws onto a 16-bit surface (0x10006a90) and an 8-bit one (0x10007340).
uint32_t draw_behind_8_to_16(rc::Cpu& c, Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x,
                             int32_t to_y, int32_t width, int32_t height, uint32_t key);
uint32_t draw_behind_8_to_8(rc::Cpu& c, Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x,
                            int32_t to_y, int32_t width, int32_t height, uint32_t key);

// Slot 0x40: its rectangle `from` stretched onto `onto`'s `to`, with
// StretchBlt. 0, 0x10 without one of the three, 7 where a DC is not held.
uint32_t stretch_to(rc::Cpu& c, Surface self, Surface onto, Rect from, Rect to);

// The text slots, each on its DC: the font of the jgl font that `font` holds
// (0xa8; the exe passes its font's +4), the system font back (0xac), the
// colour as a palette index (0xb0, DIBINDEX) or as RGB (0xb4), and TextOutA
// (0xb8). Each returns 0.
uint32_t select_font(rc::Cpu& c, Surface self, civ3::gaddr<civ3::gaddr<Font>> font);
uint32_t deselect_font(rc::Cpu& c, Surface self);
uint32_t text_index(rc::Cpu& c, Surface self, uint16_t index);
uint32_t text_rgb(rc::Cpu& c, Surface self, uint8_t red, uint8_t green, uint8_t blue);
uint32_t text_out(rc::Cpu& c, Surface self, int32_t x, int32_t y, civ3::gaddr<const char> text, int32_t length);

// Slot 0xec: its palette, and the DIB section's colours set from it, unless
// they were for its serial number already.
uint32_t set_palette(rc::Cpu& c, Surface self, Palette palette);

} // namespace surface

} // namespace jgl

JGL_NATIVE(thiscall, jgl::surface::construct, jgl_surface_construct);
JGL_NATIVE(thiscall, jgl::surface::destruct, jgl_surface_destruct);
JGL_NATIVE(thiscall, jgl::surface::scalar_deleting_destructor, jgl_surface_delete);
JGL_NATIVE(thiscall, jgl::surface::create, jgl_surface_create);
JGL_NATIVE(thiscall, jgl::surface::destroy, jgl_surface_destroy);
JGL_NATIVE(thiscall, jgl::surface::hold_dc, jgl_surface_hold_dc);
JGL_NATIVE(thiscall, jgl::surface::release_dc, jgl_surface_release_dc);
JGL_NATIVE(thiscall, jgl::surface::set_clip, jgl_surface_set_clip);
JGL_NATIVE(thiscall, jgl::surface::draw_behind, jgl_surface_draw_behind);
JGL_NATIVE(thiscall, jgl::surface::draw_behind_8_to_16, jgl_surface_draw_behind_8_to_16);
JGL_NATIVE(thiscall, jgl::surface::draw_behind_8_to_8, jgl_surface_draw_behind_8_to_8);
JGL_NATIVE(thiscall, jgl::surface::stretch_to, jgl_surface_stretch_to);
JGL_NATIVE(thiscall, jgl::surface::select_font, jgl_surface_select_font);
JGL_NATIVE(thiscall, jgl::surface::deselect_font, jgl_surface_deselect_font);
JGL_NATIVE(thiscall, jgl::surface::text_index, jgl_surface_text_index);
JGL_NATIVE(thiscall, jgl::surface::text_rgb, jgl_surface_text_rgb);
JGL_NATIVE(thiscall, jgl::surface::text_out, jgl_surface_text_out);
JGL_NATIVE(thiscall, jgl::surface::set_palette, jgl_surface_set_palette);
