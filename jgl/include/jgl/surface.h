// jgl.dll's surfaces (vtable 0x10068238), as the sprites' draws use them:
// through the slots of their vtable, the pixel format that slot 0xe4 points
// to, and the RECTs that slots 0xcc and 0xd4 point to. The exe calls the same
// slots (civ3/include/civ3/engine/pcx.h's jgl_surface).
#pragma once

#include "civ3/view.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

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

// A surface's pixel format (its +0x24).
struct SurfaceFormatLayout {
	static constexpr bool partial = true;

	int32_t bits;   // 8 or 16
	int32_t rgb565; // 0 where its 16-bit pixels are RGB555, 1 where RGB565
};
static_assert(offsetof(SurfaceFormatLayout, rgb565) == 0x4);
struct SurfaceFormat : civ3::View<SurfaceFormat, SurfaceFormatLayout> {
	using View::View;
	CIV3_FIELDS(bits, rgb565)
};

// The slots of a surface's vtable, all thiscall.
namespace surface_slot {
inline constexpr uint32_t lock = 0x10;    // (): its pixels, locked once more, or null for one without
inline constexpr uint32_t bits16 = 0x20;  // (): its pixels, locked once more (lock again)
inline constexpr uint32_t unlock = 0x24;  // (count): as many locks undone
inline constexpr uint32_t clip = 0xcc;    // (): its clip RECT
inline constexpr uint32_t pitch = 0xe0;   // (): the pixels of a row
inline constexpr uint32_t format = 0xe4;  // (): its SurfaceFormat
inline constexpr uint32_t palette = 0xe8; // (): its palette, or null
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
	uint32_t vtable;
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
	uint8_t unknown_74;
	uint8_t unknown_75[3];
	uint32_t unknown_78;
	uint32_t palette; // its Palette, or null
	// Where its holder keeps it, which the destructor clears ([holder+4]).
	uint32_t holder;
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
	// What clears it (slot 0xc0): RGB555's or RGB565's magenta with bit 31
	// set, by graphsy's IsRGB565 at construction.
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
	            unknown_78, palette, holder, info, colours, clip_region, old_bitmap, bitmap, dc_held, dc, pixels,
	            dc_holds, locks, locked, clear_colour)
};

} // namespace jgl
