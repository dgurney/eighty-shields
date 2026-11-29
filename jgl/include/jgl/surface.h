// jgl.dll surface object (vtable 0x10068238, 0x4d4 bytes).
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

// Surface pixel format (+0x24). jgl.dll always constructs RGB555 surfaces
// (IsRGB565 at 0x1003bf10 returns 0), so RGB565 paths are omitted.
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
inline constexpr uint32_t destroy = 0x08;    // (): its drawing surface deleted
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

// Surface (0x4d4 bytes, ctor 0x100015f0; DIB section allocated by slot 0x04, 0x10001800).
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
	// Serial of the palette last applied to the colour table (slot 0xec).
	uint32_t colours_serial;
	civ3::gaddr<Palette> palette; // its Palette, or null
	// Its owner, which graphsy slot 0x7c (0x1003bff0) is given: the exe's
	// engine surface, whose jgl_surface (its +4) keeps it and which the
	// destructor clears.
	civ3::gaddr<EngineSurface> holder;
	// The BITMAPINFO of its DIB section in the original: the header and 256
	// colours, which its drawing surface is made of.
	civ3::embed<BitmapInfoHeader> info;
	uint32_t colours[256]; // RGBQUADs
	// 1 where its clip is not its bounds: where the original kept the HRGN
	// selected as its DC's clip.
	uint32_t clipped;
	// The original's DIB section and the bitmap its DC held before it
	// (HBITMAPs), which the constructor clears and nothing else writes: the
	// drawing surface is both.
	uint32_t old_bitmap;
	uint32_t bitmap;
	uint32_t dc_held; // the DC, while slot 0x28 holds it
	// Its drawing surface (platform::surface), in the original a memory DC
	// with its DIB section selected: the exe's blits and line object draw on
	// it, as they drew through the DC. Of its value, the game's code only
	// tests whether it is 0 (destroy here, the line object's init); the rest
	// pass it on to the platform.
	uint32_t dc;
	civ3::gaddr<uint8_t> pixels; // the drawing surface's
	int32_t dc_holds;         // slot 0x28's, which slot 0x2c undoes
	int32_t locks;            // slot 0x10's, which slot 0x24 undoes
	civ3::gaddr<uint8_t> locked; // the pixels while locked
	// What clears it (slot 0xc0): RGB555's magenta with bit 31 set, which the
	// constructor picks by graphsy's IsRGB565 (SurfaceFormat). Slot 0x84
	// draws the surface with it as its sprite's key.
	uint32_t clear_colour;
};
struct Surface : civ3::View<Surface, SurfaceLayout> {
	using View::View;
	CIV3_FIELDS(vtable, unknown_04, unknown_08, lock, bits, rgb565, red_shift, green_shift, blue_shift, red_mask,
	            green_mask, blue_mask, width, height, pitch, clip, bounds, unknown_64, unknown_74, unknown_75,
	            colours_serial, palette, holder, info, colours, clipped, old_bitmap, bitmap, dc_held, dc, pixels,
	            dc_holds, locks, locked, clear_colour)
	CIV3_VIRTUAL(destroy, surface_slot::destroy, uint32_t())
	CIV3_VIRTUAL(pixel, surface_slot::pixel, civ3::gaddr<uint8_t>(int32_t, int32_t))
	CIV3_VIRTUAL(lock_pixels, surface_slot::lock, civ3::gaddr<uint8_t>())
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

// Surface lifecycle and the operations on its drawing surface (shared with the exe's blits and lines).
namespace surface {

// Constructor (0x100015f0), destructor (0x10001710), scalar deleting dtor (0x100015d0).
Surface construct(Surface self, EngineSurface holder);
void destruct(Surface self);
Surface scalar_deleting_destructor(Surface self, uint32_t flags);

// Slot 0x04: make its drawing surface, top down (terminates on failure).
uint32_t create(Surface self, int32_t width, int32_t height, int32_t bits, uint32_t flags);
// Slot 0x08: delete its drawing surface.
uint32_t destroy(Surface self);

// Slots 0x28 and 0x2c: increment/decrement DC hold count.
uint32_t hold_dc(Surface self);
int32_t release_dc(Surface self, int32_t count);

// Slot 0x34: intersect `rect` with bounds and clip the drawing surface to it.
uint32_t set_clip(Surface self, Rect rect);

// Slot 0x38: draw 8-bit surface onto `onto` only where `onto` matches `key`.
uint32_t draw_behind(Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t width, int32_t height, uint32_t key);
uint32_t draw_behind_8_to_16(Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t width, int32_t height, uint32_t key);
uint32_t draw_behind_8_to_8(Surface self, Surface onto, int32_t x, int32_t y, int32_t to_x, int32_t to_y, int32_t width, int32_t height, uint32_t key);

// Slot 0x40: StretchBlt `from` onto `onto`'s `to`.
uint32_t stretch_to(Surface self, Surface onto, Rect from, Rect to);

// Slots 0xa8..0xb8: font selection, text color, and text on the drawing surface.
uint32_t select_font(Surface self, civ3::gaddr<civ3::gaddr<Font>> font);
uint32_t deselect_font(Surface self);
uint32_t text_index(Surface self, uint16_t index);
uint32_t text_rgb(Surface self, uint8_t red, uint8_t green, uint8_t blue);
uint32_t text_out(Surface self, int32_t x, int32_t y, civ3::gaddr<const char> text, int32_t length);

// Slot 0xec: update palette and the drawing surface's colour table when serial changes.
uint32_t set_palette(Surface self, Palette palette);

} // namespace surface

} // namespace jgl

