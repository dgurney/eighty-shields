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

using civ3::gaddr;

struct Graphsy;

// Its flags (+0x18).
namespace sprite_flag {
// Its rows are stored without their runs of the key colour at either end,
// with a table of each row's runs (+0x1c). No sprite is: only `or ..., 1` at
// 0x1000a13d (in 0x10009f50) and 0x1000ac40 (in sprite slot 0x04, 0x1000aa60)
// set it, each behind a test of the global at 0x10070d94 (0x10009fbb,
// 0x1000aac8), which the image holds as 0, nothing writes, and no code or data
// holds the address of (`recomp scratch game_gog/Conquests/jgl.dll 10070d94
// 10070d98`); the constructor (0x10007ea4) and slot 0x08 (0x10007fb6) write
// 0, and slot 0x0c (0x10009ec8) copies another sprite's flags. So the
// hand-written code leaves out what the originals do with a trimmed sprite.
inline constexpr uint32_t trimmed = 0x1;
} // namespace sprite_flag

struct SpriteLayout {
	civ3::vptr vtable;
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

// The slots of a sprite's vtable, all thiscall.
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

struct Sprite : civ3::View<Sprite, SpriteLayout> {
	using View::View;
	CIV3_FIELDS(vtable, unknown_04, unknown_08, holder, palette, pixels, flags, runs, bits, bytes, key, pitch, width,
	            height, lock)
	CIV3_VIRTUAL(create, sprite_slot::create, uint32_t(civ3::gaddr<const uint8_t>, uint32_t, uint32_t, uint32_t, uint32_t, Palette))
	CIV3_VIRTUAL(release_pixels, sprite_slot::free, uint32_t())
	CIV3_VIRTUAL(copy_from, sprite_slot::copy, Sprite(Sprite))
	CIV3_VIRTUAL(set_palette, sprite_slot::set_palette, uint32_t(Palette))
	CIV3_VIRTUAL(pixel_data, sprite_slot::pixels, civ3::gaddr<uint8_t>())
	CIV3_VIRTUAL(written, sprite_slot::written, void(uint32_t))
	CIV3_VIRTUAL(bit_depth, sprite_slot::bits, uint32_t())
};

JGL_GLOBAL_INIT(sprite_scale_x, sprite_scale_x, int32_t, 1);
JGL_GLOBAL_INIT(sprite_scale_y, sprite_scale_y, int32_t, 1);
JGL_GLOBAL_INIT(sprite_scale_unit, sprite_scale_unit, int32_t, 1);

namespace sprite {

Sprite construct(rc::Cpu& c, Sprite self, civ3::gaddr<uint32_t> holder);
void destruct(rc::Cpu& c, Sprite self);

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
uint32_t draw_8_to_8(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y);
uint32_t draw_direct_8_to_8(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y);

// An 8-bit sprite's shape onto an 8-bit surface in one palette index (sprite
// slot 0x74's draw of 8-bit sprites onto 8-bit surfaces): `colour` where the
// sprite has an index below 0xfe.
uint32_t draw_keyed_8_to_8(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint8_t colour);

// Sprite slot 0x50 (jgl/sprite_blit_more.cpp): the sprite onto `onto`, its
// pixels lightened by `under`'s through the 8-bit `alpha` sprite.
uint32_t draw_alpha(rc::Cpu& c, Sprite sprite, Sprite alpha, Surface under, Surface onto, int32_t x, int32_t y,
                    civ3::gaddr<Palette> palette);
uint32_t draw_alpha_8_to_16(rc::Cpu& c, Sprite sprite, Sprite alpha, Surface under, Surface onto, int32_t x,
                            int32_t y);

// Sprite slot 0x58 (jgl/sprite_blit_more.cpp): the sprite onto a 16-bit
// surface, blended with what is there through the 8-bit `mask` sprite.
uint32_t draw_masked(rc::Cpu& c, Sprite sprite, Sprite mask, Surface surface, int32_t x, int32_t y,
                     civ3::gaddr<Palette> palette);

// Sprite slots 0x8c and 0x88: the sprite onto `onto`, its indices from
// 0xe0 on as levels of `shades`, a table of each level's 16-bit pixels, of
// the pixel under it, `under`'s where `onto` has the key colour.
uint32_t draw_blended(rc::Cpu& c, Sprite sprite, Surface under, Surface onto, int32_t x, int32_t y,
                      civ3::gaddr<const uint16_t> shades, civ3::gaddr<Palette> palette);
uint32_t draw_blended_scaled(rc::Cpu& c, Sprite sprite, Surface under, Surface onto, int32_t x, int32_t y,
                             int32_t scale_x, int32_t scale_y, int32_t unit, civ3::gaddr<const uint16_t> shades,
                             civ3::gaddr<Palette> palette);
uint32_t draw_blended_8_to_16(rc::Cpu& c, Sprite sprite, Surface under, int32_t x, int32_t y, civ3::gaddr<const uint16_t> shades,
                              Surface onto);
uint32_t draw_blended_scaled_8_to_16(rc::Cpu& c, Sprite sprite, Surface under, int32_t x, int32_t y,
                                     int32_t scale, int32_t unit, civ3::gaddr<const uint16_t> shades, Surface onto);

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
// The 16-bit sprites' draw of slot 0x84 (0x1000aa40), which draws nothing.
uint32_t draw_unsupported_16(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                             civ3::gaddr<const uint16_t> table);
// Sprite slot 0x94: draws an 8-bit sprite onto a 16-bit `surface` with its
// top left corner at (x, y), each pixel blended with the surface's, and
// nothing onto an 8-bit one. `level_bits` is a float, the sprite's share from
// 0 to 1, whose nearest sixteenth picks one of the kernels below; `palette`,
// if not null, takes the place of the sprite's own. Where the low byte of
// `skip_last_eight` is not 0, the indices 0xf8 to 0xfe are left out too, as
// 0xff always is.
uint32_t draw_translucent(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y, uint32_t level_bits,
                          civ3::gaddr<Palette> palette, uint32_t skip_last_eight);

// An 8-bit sprite onto a 16-bit RGB555 surface, each pixel `Sixteenths` of
// the sprite's and the rest the surface's (jgl.dll has one function for each).
template <uint32_t Sixteenths>
uint32_t draw_translucent_555(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y,
                              uint32_t skip_last_eight);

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
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent, sprite_blit_translucent);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<1>, sprite_blit_translucent_555_1);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<2>, sprite_blit_translucent_555_2);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<3>, sprite_blit_translucent_555_3);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<4>, sprite_blit_translucent_555_4);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<5>, sprite_blit_translucent_555_5);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<6>, sprite_blit_translucent_555_6);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<7>, sprite_blit_translucent_555_7);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<8>, sprite_blit_translucent_555_8);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<9>, sprite_blit_translucent_555_9);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<10>, sprite_blit_translucent_555_10);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<11>, sprite_blit_translucent_555_11);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<12>, sprite_blit_translucent_555_12);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<13>, sprite_blit_translucent_555_13);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<14>, sprite_blit_translucent_555_14);
JGL_NATIVE(thiscall, jgl::sprite::draw_translucent_555<15>, sprite_blit_translucent_555_15);
JGL_NATIVE(thiscall, jgl::sprite::draw_8_to_8, sprite_blit_8_to_8);
JGL_NATIVE(thiscall, jgl::sprite::draw_direct_8_to_8, sprite_blit_direct_8_to_8);
JGL_NATIVE(thiscall, jgl::sprite::draw_keyed_8_to_8, sprite_blit_keyed_8_to_8);
JGL_NATIVE(thiscall, jgl::sprite::draw_alpha, sprite_blit_alpha);
JGL_NATIVE(thiscall, jgl::sprite::draw_alpha_8_to_16, sprite_blit_alpha_8_to_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_masked, sprite_blit_masked);
JGL_NATIVE(thiscall, jgl::sprite::draw_blended, sprite_blit_blended);
JGL_NATIVE(thiscall, jgl::sprite::draw_blended_scaled, sprite_blit_blended_scaled);
JGL_NATIVE(thiscall, jgl::sprite::draw_blended_8_to_16, sprite_blit_blended_8_to_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_blended_scaled_8_to_16, sprite_blit_blended_scaled_8_to_16);
JGL_NATIVE(thiscall, jgl::sprite::draw_unsupported_16, sprite_blit_unsupported_16);

JGL_NATIVE(thiscall, jgl::sprite::construct, sprite_object_construct);
JGL_NATIVE(thiscall, jgl::sprite::destruct, sprite_object_destruct);
