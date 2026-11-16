// jgl.dll's sprites (vtable 0x10068440, 0x50 bytes, made by graphsy slot
// 0x80 and its constructor 0x10007e80): a picture of 8-bit palette indices
// or 16-bit pixels, drawn onto surfaces but where it has its key colour.
#pragma once

#include "jgl/override.h"
#include "jgl/palette.h"
#include "jgl/surface.h"
#include "civ3/native.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

// Its flags (+0x18).
namespace sprite_flag {
// Its rows are stored without their runs of the key colour at either end,
// with a table of each row's runs (+0x1c): what sprite slot 0x04 (0x1000aa60)
// makes only while the global at 0x10070d94 is not 0, which nothing writes
// and the image holds as 0.
inline constexpr uint32_t trimmed = 0x1;
} // namespace sprite_flag

struct SpriteLayout {
	uint32_t vtable;
	uint32_t unknown_04; // the constructor leaves it
	uint32_t unknown_08;
	// Where its holder keeps it, which the destructor clears.
	civ3::gaddr<uint32_t> holder;
	// The palette its 8-bit pixels index, or null for the global palette
	// holder's (jgl::globals::global_palette_holder).
	civ3::gaddr<Palette> palette;
	civ3::gaddr<void> pixels;
	uint32_t flags;
	civ3::gaddr<void> runs; // a trimmed sprite's rows' runs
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
};
static_assert(offsetof(SpriteLayout, holder) == 0xc);
static_assert(offsetof(SpriteLayout, palette) == 0x10);
static_assert(offsetof(SpriteLayout, pixels) == 0x14);
static_assert(offsetof(SpriteLayout, flags) == 0x18);
static_assert(offsetof(SpriteLayout, runs) == 0x1c);
static_assert(offsetof(SpriteLayout, bits) == 0x20);
static_assert(offsetof(SpriteLayout, bytes) == 0x24);
static_assert(offsetof(SpriteLayout, key) == 0x28);
static_assert(offsetof(SpriteLayout, pitch) == 0x2c);
static_assert(offsetof(SpriteLayout, width) == 0x30);
static_assert(offsetof(SpriteLayout, height) == 0x34);
static_assert(offsetof(SpriteLayout, lock) == 0x38);
static_assert(sizeof(SpriteLayout) == 0x50);

struct Sprite : civ3::View<Sprite, SpriteLayout> {
	using View::View;
	CIV3_FIELDS(vtable, unknown_04, unknown_08, holder, palette, pixels, flags, runs, bits, bytes, key, pitch, width,
	            height, lock)
};

// The slots of a sprite's vtable, all thiscall.
namespace sprite_slot {
inline constexpr uint32_t free = 0x08;        // (): its pixels freed
inline constexpr uint32_t set_palette = 0x10; // (palette or null)
inline constexpr uint32_t pixels = 0x20; // (): its pixels
inline constexpr uint32_t written = 0x24; // (1): after its pixels were used, which does nothing
inline constexpr uint32_t draw = 0x44;    // (surface, x, y, palette or null)
inline constexpr uint32_t draw_direct = 0x5c; // (surface, x, y, palette or null): index 0xfe drawn too
inline constexpr uint32_t draw_keyed = 0x74;    // (surface, x, y, colour, palette or null): its shape in one colour
inline constexpr uint32_t draw_shaded = 0x7c;   // (surface, x, y, table, palette or null)
inline constexpr uint32_t draw_filtered = 0x84; // (surface, x, y, table, palette or null)
} // namespace sprite_slot

namespace sprite {

// Sprite slot 0x44: draws the sprite onto `surface` with its top left
// corner at (x, y), with `palette` for its own if not null.
uint32_t draw(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, civ3::gaddr<Palette> palette);

// Sprite slot 0x5c, which draws the 8-bit sprites' index 0xfe too.
uint32_t draw_direct(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                     civ3::gaddr<Palette> palette);

// The draws of each kind of sprite onto a surface, which draw() and
// draw_direct() pick.
uint32_t draw_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y);
uint32_t draw_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y);
uint32_t draw_direct_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y);

// Sprite slot 0x74 (jgl/sprite_blit_effects.cpp): the 8-bit sprite's pixels
// below index 0xfe drawn in one colour, the low byte of `colour` as an index
// onto an 8-bit surface; onto a 16-bit one, the low 16 bits of `colour` as a
// pixel where it is below 0, else that index's pixel in the sprite's palette.
// A 16-bit sprite is not drawn.
uint32_t draw_keyed(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, int32_t colour,
                    civ3::gaddr<Palette> palette);

// Sprite slots 0x7c and 0x84: the sprite's pixels drawn as what `table`
// gives for each with the surface's pixel under it; only onto a 16-bit
// surface.
uint32_t draw_shaded(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                     civ3::gaddr<const uint16_t> table, civ3::gaddr<Palette> palette);
uint32_t draw_filtered(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                       civ3::gaddr<const uint16_t> table, civ3::gaddr<Palette> palette);

// Their draws of each kind of sprite onto a 16-bit surface.
uint32_t draw_keyed_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, int32_t colour);
uint32_t draw_shaded_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                             civ3::gaddr<const uint16_t> table);
uint32_t draw_shaded_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                        civ3::gaddr<const uint16_t> table);
uint32_t draw_filtered_8_to_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                               civ3::gaddr<const uint16_t> table);
uint32_t draw_filtered_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                          civ3::gaddr<const uint16_t> table);

} // namespace sprite

} // namespace jgl

JGL_NATIVE(thiscall, jgl::sprite::draw, sprite_blit);
JGL_NATIVE(thiscall, jgl::sprite::draw_16, sprite_blit_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_8_to_16, sprite_blit_8_to_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_direct, sprite_blit_direct);
JGL_NATIVE(thiscall, jgl::sprite::draw_direct_8_to_16, sprite_blit_direct_8_to_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_keyed, sprite_blit_keyed);
JGL_NATIVE(thiscall, jgl::sprite::draw_keyed_8_to_16, sprite_blit_keyed_8_to_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_shaded, sprite_blit_shaded);
JGL_NATIVE(thiscall, jgl::sprite::draw_shaded_8_to_16, sprite_blit_shaded_8_to_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_shaded_16, sprite_blit_shaded_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_filtered, sprite_blit_filtered);
JGL_NATIVE(thiscall, jgl::sprite::draw_filtered_8_to_16, sprite_blit_filtered_8_to_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_filtered_16, sprite_blit_filtered_16);
