// The explosions' shade tables (docs/re/engine-drawing.md, "The shade
// tables"): for each 16-bit colour, its shades at 15 brightnesses, then its
// blends toward each of up to 16 of a palette's colours.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(palette_construct);
CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(pcx_read);

namespace {

// jgl's slot of its pixel format: 1 for RGB565, 555 otherwise.
constexpr uint32_t format_slot = 0xb4;
// A jgl palette's slot that copies its entries (buffer, first, count).
constexpr uint32_t entries_slot = 0x10;

// The palette's colours that the blends go toward: the first 16 that are
// not the PCX's transparent blue (0, 0, 255).
constexpr int32_t most_colours = 16;
// The shades' tables before the blends'.
constexpr int32_t shades = 15;

bool rgb565(rc::Cpu& c) { return civ3::call_virtual(c, rc::rd32(c.mem, civ3::globals::jgl), format_slot) == 1; }

// A colour of 8-bit components in the screen's format, as the original
// packs it, which jgl's format slot is asked for each time.
uint16_t pack(rc::Cpu& c, uint32_t r, uint32_t g, uint32_t b) {
	return static_cast<uint16_t>(rgb565(c) ? (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
	                                       : (r >> 3) << 10 | (g >> 3) << 5 | b >> 3);
}

struct Colour {
	int32_t index, r, g, b;
};

// The tables' entries for every colour of 8-bit components a multiple of
// 8: table `table`'s entry of the colour packed at (r, g, b), its index
// asked of jgl's format first and its value second, the value's components
// `start` and `step` scaled by 256 (the shift's arithmetic as the
// original's, of signed sums).
template <typename Start>
void fill(rc::Cpu& c, uint32_t out, uint32_t table, int32_t step, Start start) {
	const uint32_t base = rc::rd32(c.mem, out);
	for (int32_t r = 0, sr = start(0); r < 0x100; r += 8, sr += step) {
		for (int32_t g = 0, sg = start(1); g < 0x100; g += 8, sg += step) {
			for (int32_t b = 0, sb = start(2); b < 0x100; b += 8, sb += step) {
				const uint16_t at = pack(c, static_cast<uint32_t>(r), static_cast<uint32_t>(g), static_cast<uint32_t>(b));
				const uint16_t v = pack(c, static_cast<uint8_t>(sr >> 8), static_cast<uint8_t>(sg >> 8),
				                        static_cast<uint8_t>(sb >> 8));
				rc::wr16(c.mem, base + 2 * (table + at), v);
			}
		}
	}
}

} // namespace

// make(out, path): where *out has no tables yet, the tables made from the
// PCX at `path`'s palette (the explosions' Art\ExplosionPalette.pcx along
// the search path, the only caller's): 15 shades of every colour, from a
// sixteenth to fifteen sixteenths of it (step k * 128), then for each of
// the palette's first 16 colours other than (0, 0, 255) the blend from that
// colour weighted by its index toward every colour weighted by 256 less it.
// 0x10000 bytes a table.
CIV3_CDECL(shade_tables_make) {
	const uint32_t out = A(0), path = A(1);
	if (rc::rd32(c.mem, out)) return c.eax;
	// The palette, the surface it is read with and the palette's RGB
	// entries, where the original's frame has them, as their addresses are
	// passed on; the calls go below them.
	constexpr uint32_t depth = 0x71c;
	const uint32_t palette = c.esp - 0x71c, surface = c.esp - 0x5c4, rgb = c.esp - 0x308;
	civ3::method_at(c, depth, civ3_palette_construct, palette);
	civ3::method_at(c, depth, civ3_surface_construct, surface);
	civ3::method_at(c, depth, civ3_pcx_read, surface, {path, palette, 0, 0x100, 0});
	const uint32_t jgl_palette = rc::rd32(c.mem, palette + 4);
	if (jgl_palette) civ3::virtual_at(c, depth, jgl_palette, entries_slot, {rgb, 0, 0x100});
	// Without a palette (the PCX not read: the install without the file)
	// the original reads its buffer unset; it has no colours here
	// (docs/re/engine-drawing.md, "The shade tables").
	Colour colours[most_colours];
	int32_t found = 0;
	for (int32_t i = 0; jgl_palette && i < 0x100 && found < most_colours; ++i) {
		const uint32_t at = rgb + 3 * static_cast<uint32_t>(i);
		const int32_t r = rc::rd8(c.mem, at), g = rc::rd8(c.mem, at + 1), b = rc::rd8(c.mem, at + 2);
		if (r == 0 && g == 0 && b == 0xff) continue;
		colours[found++] = {i, r, g, b};
	}
	const int32_t tables = found + shades;
	rc::wr32(c.mem, out, civ3::direct_at<civ3::crt::operator_new>(c, depth, static_cast<uint32_t>(tables) << 16).addr);
	for (int32_t k = 1; k <= shades; ++k) {
		const int32_t step = 0x80 * k;
		fill(c, out, static_cast<uint32_t>(k - 1) << 15, step, [](int) { return 0; });
	}
	for (int32_t t = shades; t < tables; ++t) {
		const Colour& colour = colours[t - shades];
		const int32_t weight = colour.index;
		const int32_t from[3] = {colour.r * weight, colour.g * weight, colour.b * weight};
		fill(c, out, static_cast<uint32_t>(t) << 15, (0x100 - weight) * 8, [&](int i) { return from[i]; });
	}
	civ3::method_at(c, depth, civ3_surface_destruct, surface);
	civ3::method_at(c, depth, civ3_palette_destruct, palette);
	return c.eax;
}
