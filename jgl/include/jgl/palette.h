// jgl.dll's palette object (vtable 0x10068938, 0x820 bytes, made by graphsy
// slot 0x78, 0x1003bf80, and its constructor 0x1003cee0): a LOGPALETTE of
// 256 entries, and the tables that turn an entry's index into the pixel of
// a 16-bit surface, rebuilt when the palette's serial number changes.
#pragma once

#include "civ3/guest/jgl_override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/virtual.h"

#include <cstddef>
#include <cstdint>

namespace jgl {

using civ3::gaddr;

// A PALETTEENTRY.
struct PaletteEntryLayout {
	uint8_t red;
	uint8_t green;
	uint8_t blue;
	uint8_t flags;
};
static_assert(sizeof(PaletteEntryLayout) == 4);

struct PaletteEntry : civ3::View<PaletteEntry, PaletteEntryLayout> {
	using View::View;
	CIV3_FIELDS(red, green, blue, flags)
};

struct Palette;

// The exe's palette wrapper (civ3/engine/palette_list.cpp): slot 0 creates
// the jgl palette that the wrapper holds at +4.
struct PaletteHolderLayout {
	static constexpr bool partial = true;
	civ3::vptr vtable;
	civ3::gaddr<Palette> palette;
};
static_assert(offsetof(PaletteHolderLayout, palette) == 4);
struct PaletteHolder : civ3::View<PaletteHolder, PaletteHolderLayout> {
	using View::View;
	CIV3_FIELDS(vtable, palette)
	CIV3_VIRTUAL(create_palette, 0x00, uint32_t())
};

JGL_GLOBAL(global_palette_holder, global_palette_holder, civ3::gaddr<PaletteHolder>);
JGL_GLOBAL(global_palette_second_holder, global_palette_second_holder, civ3::gaddr<PaletteHolder>);

struct PaletteLayout {
	civ3::vptr vtable;
	uint32_t unknown_04; // the constructor leaves it
	// The LOGPALETTE that CreatePalette is given (0x1003d220).
	uint16_t version;
	uint16_t count;
	civ3::embed<PaletteEntry> entries[256];
	// Each entry as an RGB555 and as an RGB565 pixel.
	uint16_t rgb555[256];
	uint16_t rgb565[256];
	// What the constructor is given (graphsy slot 0x78's argument).
	civ3::gaddr<PaletteHolder> holder;
	// A new number whenever the entries change (0x1003cfb0), and the number
	// the tables were built for.
	uint32_t serial;
	uint32_t tables_serial;
	// The QueryPerformanceCounter value the serial number is made from.
	uint32_t counter_low;
	uint32_t counter_high;
};
static_assert(offsetof(PaletteLayout, version) == 0x8);
static_assert(offsetof(PaletteLayout, entries) == 0xc);
static_assert(offsetof(PaletteLayout, rgb555) == 0x40c);
static_assert(offsetof(PaletteLayout, rgb565) == 0x60c);
static_assert(offsetof(PaletteLayout, holder) == 0x80c);
static_assert(offsetof(PaletteLayout, serial) == 0x810);
static_assert(offsetof(PaletteLayout, tables_serial) == 0x814);
static_assert(offsetof(PaletteLayout, counter_low) == 0x818);
static_assert(sizeof(PaletteLayout) == 0x820);

// The slots of a palette's vtable that the draws call, thiscall.
namespace palette_slot {
inline constexpr uint32_t invalidate = 0x08; // (): no serial number
inline constexpr uint32_t rgb555 = 0x18; // (): the address of its rgb555 table
inline constexpr uint32_t rgb565 = 0x1c; // (): the address of its rgb565 table
inline constexpr uint32_t entry_rgb = 0x20; // (index): the address of jgl's triple of its red, green and blue
} // namespace palette_slot

struct Palette : civ3::View<Palette, PaletteLayout> {
	using View::View;
	CIV3_FIELDS(vtable, unknown_04, version, count, entries, rgb555, rgb565, holder, serial, tables_serial,
	            counter_low, counter_high)
	CIV3_VIRTUAL(invalidate, palette_slot::invalidate, uint32_t())
	CIV3_VIRTUAL(rgb555_table, palette_slot::rgb555, civ3::gaddr<uint16_t>())
	CIV3_VIRTUAL(rgb565_table, palette_slot::rgb565, civ3::gaddr<uint16_t>())
	CIV3_VIRTUAL(entry_colour, palette_slot::entry_rgb, civ3::gaddr<uint8_t>(uint32_t))
};

// The Windows palette that graphsy's global palette's set makes
// (0x1003d220), and that its release (0x1003d350) deletes and clears.
JGL_GLOBAL(global_hpalette, global_hpalette, uint32_t);

// An RGBQUAD: blue first, as the system palette gives its colours.
struct Rgbquad {
	uint8_t blue;
	uint8_t green;
	uint8_t red;
	uint8_t reserved;
};
static_assert(sizeof(Rgbquad) == 4);

// The Windows system palette's first and last ten colours, which bracket the
// default palette (palette slot 0x04, 0x1003d090, and graphsy's global
// palette, 0x1003d220).
JGL_LITERAL(system_colours_first, Rgbquad[10],
            {{0x00, 0x00, 0x00, 0}, {0x00, 0x00, 0x80, 0}, {0x00, 0x80, 0x00, 0}, {0x00, 0x80, 0x80, 0},
             {0x80, 0x00, 0x00, 0}, {0x80, 0x00, 0x80, 0}, {0x80, 0x80, 0x00, 0}, {0xc0, 0xc0, 0xc0, 0},
             {0xc0, 0xdc, 0xc0, 0}, {0xf0, 0xca, 0xa6, 0}});
JGL_LITERAL(system_colours_last, Rgbquad[10],
            {{0xf0, 0xfb, 0xff, 0}, {0xa4, 0xa0, 0xa0, 0}, {0x80, 0x80, 0x80, 0}, {0x00, 0x00, 0xff, 0},
             {0x00, 0xff, 0x00, 0}, {0x00, 0xff, 0xff, 0}, {0xff, 0x00, 0x00, 0}, {0xff, 0x00, 0xff, 0},
             {0xff, 0xff, 0x00, 0}, {0xff, 0xff, 0xff, 0}});

namespace palette {
uint32_t random_below(rc::Cpu& c, civ3::gaddr<uint32_t> seed, uint32_t n);
uint32_t renew(rc::Cpu& c, Palette palette);

// Its entries as a DIB section's colour table (0x1003d3a0): 256 RGBQUADs
// into `quads`, each reserved byte 0.
void colour_table(rc::Cpu& c, Palette palette, civ3::gaddr<void> quads);

} // namespace palette

} // namespace jgl

JGL_NATIVE(thiscall, jgl::palette::random_below, random_below);
JGL_NATIVE(thiscall, jgl::palette::renew, palette_renew);
JGL_NATIVE(thiscall, jgl::palette::colour_table, palette_colour_table);

namespace jgl::palette {
Palette construct(rc::Cpu& c, Palette self, PaletteHolder holder);
}

JGL_NATIVE(thiscall, jgl::palette::construct, palette_object_construct);
