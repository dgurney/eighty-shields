// jgl.dll's sprites (vtable 0x10068440, 0x50 bytes, made by graphsy slot
// 0x80 and its constructor 0x10007e80): a picture of 8-bit palette indices
// or 16-bit pixels, drawn onto surfaces but where it has its key colour.
#pragma once

#include "civ3/guest/jgl_override.h"
#include "jgl/palette.h"
#include "jgl/surface.h"
#include "civ3/guest/native.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

struct Graphsy;

namespace sprite_flag {
// Trimmed-row flag (0x10070d94 is always 0 in jgl.dll, so no sprite is ever trimmed).
inline constexpr uint32_t trimmed = 0x1;
} // namespace sprite_flag

namespace sprite_slot {
inline constexpr uint32_t create = 0x04;   // (pixels, width, height, bits, flag, palette)
inline constexpr uint32_t free = 0x08;        // (): its pixels freed
inline constexpr uint32_t copy = 0x0c;     // (sprite): copies its pixels and metadata
inline constexpr uint32_t set_palette = 0x10; // (palette or null)
inline constexpr uint32_t pixels = 0x20; // (): its pixels
inline constexpr uint32_t written = 0x24; // (1): after its pixels were used, which does nothing
inline constexpr uint32_t bits = 0x28;    // (): its bits, 8 or 16
inline constexpr uint32_t draw = 0x44;    // (surface, x, y, palette or null)
inline constexpr uint32_t draw_alpha = 0x50;  // (alpha sprite, under, onto, x, y, palette or null)
inline constexpr uint32_t draw_masked = 0x58; // (mask sprite, surface, x, y, palette or null)
inline constexpr uint32_t draw_direct = 0x5c; // (surface, x, y, palette or null): index 0xfe drawn too
inline constexpr uint32_t draw_keyed = 0x74;    // (surface, x, y, colour, palette or null): its shape in one colour
inline constexpr uint32_t draw_shaded = 0x7c;   // (surface, x, y, table, palette or null)
inline constexpr uint32_t draw_filtered = 0x84; // (surface, x, y, table, palette or null)
// (surface, x, y, level, palette or null, flag): blended with the surface's pixels
inline constexpr uint32_t draw_translucent = 0x94;
// (under, onto, x, y, x and y scale, unit, shades, palette or null)
inline constexpr uint32_t draw_blended_scaled = 0x88;
inline constexpr uint32_t draw_blended = 0x8c; // (under, onto, x, y, shades, palette or null)
} // namespace sprite_slot

struct Sprite : Object {
	civ3::Vtable class_vtable() const override;
	civ3::Vtable vtable() const { return class_vtable(); }
	uint32_t delete_object(uint32_t) override;
	virtual uint32_t create(const uint8_t*, uint32_t, uint32_t, uint32_t, uint32_t, Palette*);
	virtual uint32_t release_pixels();
	virtual Sprite* copy_from(Sprite*);
	virtual uint32_t set_palette(Palette*);
	virtual Palette* get_palette();
	virtual void set_key(uint32_t);
	virtual uint8_t* pixel_data();
	virtual uint32_t written(uint32_t);
	virtual uint32_t bit_depth();
	virtual uint32_t get_pitch();
	virtual uint32_t get_width();
	virtual uint32_t get_height();
	virtual uint32_t draw(Surface*, uint32_t, uint32_t, Palette*);
	virtual uint32_t draw_alpha(Sprite*, Surface*, Surface*, uint32_t, uint32_t, Palette*);
	virtual uint32_t draw_masked(Sprite*, Surface*, uint32_t, uint32_t, Palette*);
	virtual uint32_t draw_direct(Surface*, uint32_t, uint32_t, Palette*);
	virtual uint32_t draw_keyed(Surface*, uint32_t, uint32_t, uint32_t, Palette*);
	virtual uint32_t draw_shaded(Surface*, uint32_t, uint32_t, const uint16_t*, Palette*);
	virtual uint32_t draw_filtered(Surface*, uint32_t, uint32_t, const uint8_t*, Palette*);
	virtual uint32_t draw_blended_scaled(Surface*, Surface*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, const uint8_t*, Palette*);
	virtual uint32_t draw_blended(Surface*, Surface*, uint32_t, uint32_t, const uint8_t*, Palette*);
	virtual uint32_t draw_tinted(Surface*, uint32_t, uint32_t, uint32_t, Palette*, uint32_t);
	uint32_t unknown_04; // the constructor leaves it
	uint32_t unknown_08;
	// Where its holder keeps it, which the destructor clears.
	struct Sprite** holder;
	// The palette its 8-bit pixels index, or null for the global palette
	// holder's (jgl::globals::global_palette_holder).
	Palette* palette;
	uint8_t* pixels;
	uint32_t flags;
	void* runs; // a trimmed sprite's rows' runs
	int32_t bits;           // 8 or 16
	int32_t bytes;          // of its pixels
	// A 16-bit sprite's key colour, which its draw leaves the surface's pixels
	// under (its low 16 bits): a palette index where it is 0 or more, which
	// each draw first turns into that index's pixel, a 16-bit value that is
	// again an index for the next. Its shaded draw (sprite::draw_shaded_16)
	// sets it to the index 0xff and reads it no more.
	int32_t key;
	int32_t pitch; // in pixels
	int32_t width;
	int32_t height;
	uint8_t lock[0x18]; // a CRITICAL_SECTION
	CIV3_FIELDS(vtable, unknown_04, unknown_08, holder, palette, pixels, flags, runs, bits, bytes, key, pitch, width,
	            height, lock)
};
namespace sprite {

Sprite* construct(Sprite* self, struct Sprite** holder);
void destruct(Sprite* self);

// Sprite slot 0x44: draws the sprite onto `surface` with its top left
// corner at (x, y), with `palette` for its own if not null.
uint32_t draw(Sprite* sprite, Surface* surface, int32_t x, int32_t y, Palette* palette);

// Sprite slot 0x5c, which draws the 8-bit sprites' index 0xfe too.
uint32_t draw_direct(Sprite* sprite, Surface* surface, int32_t x, int32_t y, Palette* palette);

// The draws of each kind of sprite onto a surface, which draw() and
// draw_direct() pick.
uint32_t draw_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y);
uint32_t draw_8_to_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y);
uint32_t draw_direct_8_to_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y);
uint32_t draw_8_to_8(Sprite* sprite, Surface* surface, int32_t x, int32_t y);
uint32_t draw_direct_8_to_8(Sprite* sprite, Surface* surface, int32_t x, int32_t y);

// An 8-bit sprite's shape onto an 8-bit surface in one palette index (sprite
// slot 0x74's draw of 8-bit sprites onto 8-bit surfaces): `colour` where the
// sprite has an index below 0xfe.
uint32_t draw_keyed_8_to_8(Sprite* sprite, Surface* surface, int32_t x, int32_t y, uint8_t colour);

// Sprite slot 0x50: blend sprite with `under` onto `onto` via 8-bit `alpha` sprite.
uint32_t draw_alpha(Sprite* sprite, Sprite* alpha, Surface* under, Surface* onto, int32_t x, int32_t y, Palette* palette);
uint32_t draw_alpha_8_to_16(Sprite* sprite, Sprite* alpha, Surface* under, Surface* onto, int32_t x, int32_t y);

// Sprite slot 0x58: blend sprite onto 16-bit surface via 8-bit `mask` sprite.
uint32_t draw_masked(Sprite* sprite, Sprite* mask, Surface* surface, int32_t x, int32_t y, Palette* palette);

// Sprite slots 0x8c and 0x88: indices >= 0xe0 select levels from `shades` over `onto` (or `under` where keyed).
uint32_t draw_blended(Sprite* sprite, Surface* under, Surface* onto, int32_t x, int32_t y, const uint16_t* shades, Palette* palette);
uint32_t draw_blended_scaled(Sprite* sprite, Surface* under, Surface* onto, int32_t x, int32_t y, int32_t scale_x, int32_t scale_y, int32_t unit, const uint16_t* shades, Palette* palette);
uint32_t draw_blended_8_to_16(Sprite* sprite, Surface* under, int32_t x, int32_t y, const uint16_t* shades, Surface* onto);
uint32_t draw_blended_scaled_8_to_16(Sprite* sprite, Surface* under, int32_t x, int32_t y, int32_t scale, int32_t unit, const uint16_t* shades, Surface* onto);

// Sprite slot 0x74: draw 8-bit sprite pixels (< 0xfe) in a single colour.
uint32_t draw_keyed(Sprite* sprite, Surface* surface, int32_t x, int32_t y, int32_t colour, Palette* palette);

// Sprite slots 0x7c and 0x84: map sprite pixels through `table` against the 16-bit surface pixel.
uint32_t draw_shaded(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const uint16_t* table, Palette* palette);
uint32_t draw_filtered(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const uint16_t* table, Palette* palette);

uint32_t draw_keyed_8_to_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y, int32_t colour);
uint32_t draw_shaded_8_to_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const uint16_t* table);
uint32_t draw_shaded_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const uint16_t* table);
uint32_t draw_filtered_8_to_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const uint16_t* table);
// Slot 0x84 for 16-bit sprites (0x1000aa40): no-op.
uint32_t draw_unsupported_16(Sprite* sprite, Surface* surface, int32_t x, int32_t y, const uint16_t* table);

// Sprite slot 0x94: draw 8-bit sprite translucently onto 16-bit RGB555 surface.
// `level_bits` is a float in [0, 1]; non-zero low byte of `skip_last_eight` skips 0xf8..0xfe too.
uint32_t draw_translucent(Sprite* sprite, Surface* surface, int32_t x, int32_t y, uint32_t level_bits, Palette* palette, uint32_t skip_last_eight);

// An 8-bit sprite onto a 16-bit RGB555 surface, each pixel `Sixteenths` of
// the sprite's and the rest the surface's (jgl.dll has one function for each).
template <uint32_t Sixteenths>
uint32_t draw_translucent_555(Sprite* sprite, Surface* surface, int32_t x, int32_t y, uint32_t skip_last_eight);

} // namespace sprite

} // namespace jgl

