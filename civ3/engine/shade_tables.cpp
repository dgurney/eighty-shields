// The explosions' shade tables: for each 16-bit colour, its shades at 15
// brightnesses, then its blends toward each of up to 16 of a palette's
// colours.

#include "civ3/crt/runtime.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/shade_tables.h"
#include "civ3/engine/native/surface.h"
#include "civ3/guest/bytes.h"

namespace {

using civ3::Bytes;

// The palette's colours that the blends go toward: the first 16 that are
// not the PCX's transparent blue (0, 0, 255).
constexpr int32_t most_colours = 16;
// The shades' tables before the blends'.
constexpr int32_t shades = 15;

// A colour of 8-bit components in the screen's format. The original asks
// jgl's IsRGB565 (slot 0xb4) each time, which answers 0: RGB555
// (jgl/include/jgl/surface.h, SurfaceFormat).
uint16_t pack(uint32_t r, uint32_t g, uint32_t b) {
	return static_cast<uint16_t>((r >> 3) << 10 | (g >> 3) << 5 | b >> 3);
}

struct Colour {
	int32_t index, r, g, b;
};

// The tables' entries for every colour of 8-bit components a multiple of
// 8: table `table`'s entry of the colour packed at (r, g, b), the value's
// components `start` and `step` scaled by 256 (the shift's arithmetic as
// the original's, of signed sums).
template <typename Start>
void fill(const Bytes& base, uint32_t table, int32_t step, Start start) {
	for (int32_t r = 0, sr = start(0); r < 0x100; r += 8, sr += step) {
		for (int32_t g = 0, sg = start(1); g < 0x100; g += 8, sg += step) {
			for (int32_t b = 0, sb = start(2); b < 0x100; b += 8, sb += step) {
				const uint16_t at = pack(static_cast<uint32_t>(r), static_cast<uint32_t>(g), static_cast<uint32_t>(b));
				const uint16_t v = pack(static_cast<uint8_t>(sr >> 8), static_cast<uint8_t>(sg >> 8), static_cast<uint8_t>(sb >> 8));
				base.at<uint16_t>(sizeof(uint16_t) * (table + at)) = v;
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
void civ3::engine::shade_tables_make(rc::Cpu& c, gaddr<gaddr<uint8_t>> tables_out, gaddr<const char> path) {
	const Ptr<Field<uint8_t>> out = deref(c, tables_out);
	if (out) return;
	// The palette, the surface it is read with and the palette's RGB
	// entries, where the original's frame has them, as their addresses are
	// passed on; the calls go below them.
	constexpr uint32_t depth = 0x71c;

	civ3::storage_t<Palette> palette_storage{};
	const Palette palette = civ3::local_view<Palette>(palette_storage);
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<uint8_t[3 * Palette::entries]> rgb_storage{};
	const Array<Field<uint8_t>, 3 * Palette::entries> rgb = civ3::local_view<uint8_t[3 * Palette::entries]>(rgb_storage);
	direct_at<palette_construct>(c, depth, palette);
	direct_at<surface_construct>(c, depth, surface);
	direct_at<pcx_read>(c, depth, surface, path, palette, 0, Palette::entries, 0);
	const JglPalette jgl_palette(c, palette.jgl_palette());
	if (jgl_palette) jgl_palette.get_entries_at(c, depth, rgb.ptr(), 0, Palette::entries);
	// Without a palette (the PCX not read: the install without the file)
	// the original reads its buffer unset; it has no colours here
	// (docs/re/departures.md, "The shade tables without a palette").
	Colour colours[most_colours];
	int32_t found = 0;
	for (int32_t i = 0; jgl_palette && i < 0x100 && found < most_colours; ++i) {
		const uint32_t at = 3 * static_cast<uint32_t>(i);
		const int32_t r = rgb[at], g = rgb[at + 1], b = rgb[at + 2];
		if (r == 0 && g == 0 && b == 0xff) continue;
		colours[found++] = {i, r, g, b};
	}
	const int32_t tables = found + shades;
	out.set(direct_at<crt::operator_new>(c, depth, static_cast<uint32_t>(tables) << 16).as<uint8_t>());
	const Bytes base(out);
	for (int32_t k = 1; k <= shades; ++k) {
		const int32_t step = 0x80 * k;
		fill(base, static_cast<uint32_t>(k - 1) << 15, step, [](int) { return 0; });
	}
	for (int32_t t = shades; t < tables; ++t) {
		const Colour& colour = colours[t - shades];
		const int32_t weight = colour.index;
		const int32_t from[3] = {colour.r * weight, colour.g * weight, colour.b * weight};
		fill(base, static_cast<uint32_t>(t) << 15, (0x100 - weight) * 8, [&](int i) { return from[i]; });
	}
	direct_at<surface_destruct>(c, depth, surface);
	direct_at<palette_destruct>(c, depth, palette);
}
CIV3_ADAPTER(shade_tables_make, civ3::engine::shade_tables_make);
