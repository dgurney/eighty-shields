// The replay's marks on its map view (civ3/include/civ3/ui/replay_screen.h),
// which its drawing of a turn and its undoing of one call: a tile's
// territory painted in a player's colour or cleared to grey, and a razed
// city's mark. Each blends the view's terrain pixels with a colour into its
// territory's surface, a channel at a time in RGB555: the originals ask
// jgl's IsRGB565 (slot 0xb4) before each channel and the colour, which
// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat), as
// map_view_tint_land does (civ3/ui/advisors_map_view.cpp).

#include "civ3/engine/pcx.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/replay_screen.h"

CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(map_wrap_x);
CIV3_HAND_WRITTEN(map_wrap_y);
CIV3_HAND_WRITTEN(surface_copy_same_area);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A surface's jgl surface's slots: the address of its pixel at (x, y), and
// its width and height.
constexpr uint32_t jgl_pixel_at = 0x1c, jgl_width = 0xd8, jgl_height = 0xdc;
// The grey a tile of no one's goes halfway to: RGB555's, as the originals
// pick it for IsRGB565's 0 (0x800039e7 for RGB565).
constexpr uint32_t grey = 0x80001ce7u;

uint32_t jgl_of(rc::Cpu& c, uint32_t surface) { return Surface(c, surface).jgl_surface(); }

// The record of the view's tile (tx, ty), as the originals index the
// records: by the map's width, unchecked.
MapViewTile record(rc::Cpu& c, MapView self, int32_t tx, int32_t ty) {
	return MapViewTile(c, self.tiles().get() + 0x18 * (u32(the_map(c).width()) * u32(ty) + u32(tx)));
}

// The address of the pixel at (x, y) of a surface's jgl surface, 0 where it
// has none.
uint32_t pixel_at(rc::Cpu& c, uint32_t surface, uint32_t x, uint32_t y) {
	const uint32_t jgl = jgl_of(c, surface);
	return jgl ? call_virtual(c, jgl, jgl_pixel_at, {x, y}) : 0;
}

// A pixel's channels as the originals take them apart, each the top bits
// of a byte.
struct Channels {
	uint32_t red, green, blue;
};
Channels channels(uint32_t pixel) {
	return {(pixel >> 7) & 0xf8, (pixel >> 2) & 0xf8, (pixel << 3) & 0xff};
}
uint16_t pixel_of(uint32_t red, uint32_t green, uint32_t blue) {
	return static_cast<uint16_t>(((((red & 0xff) >> 3) << 5 | (green & 0xff) >> 3) << 5) | (blue & 0xff) >> 3);
}

// The terrain's pixel blended toward `colour` into the territory's pixel:
// three parts the colour to one the terrain's, or half each.
void blend(rc::Cpu& c, uint32_t from, uint32_t to, uint32_t colour, bool three_to_one) {
	const Channels s = channels(rc::rd16(c.mem, from));
	const Channels k = channels(colour & 0xffff);
	const auto mix = [&](uint32_t a, uint32_t b) { return three_to_one ? (a * 3 + b) >> 2 : (a + b) >> 1; };
	rc::wr16(c.mem, to, pixel_of(mix(k.red, s.red), mix(k.green, s.green), mix(k.blue, s.blue)));
}

// Each of the tile record's pixels whose map tile is land, blended from the
// terrain's surface into the territory's.
void blend_tile(rc::Cpu& c, MapView self, int32_t tx, int32_t ty, uint32_t colour, bool three_to_one) {
	const MapViewTile t = record(c, self, tx, ty);
	for (uint32_t at = t.first().get(); at != t.last().get(); at += 4) {
		// A point is its pixel's x and y, a word each.
		const uint32_t xy = rc::rd32(c.mem, rc::rd32(c.mem, at));
		const uint32_t x = xy & 0xffff, y = xy >> 16;
		const uint32_t from = pixel_at(c, self.terrain().addr, x, y);
		const uint32_t to = pixel_at(c, self.territory().addr, x, y);
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * t.y() + (t.x() >> 1u)) & 0xffff;
		const Tile tile = direct<map::tile>(c, map, static_cast<int32_t>(index));
		if (static_cast<uint8_t>(tile.call_virtual(c, Tile::is_water_slot))) continue;
		blend(c, from, to, colour, three_to_one);
	}
}

} // namespace

void replay_paint_tile_territory(rc::Cpu& c, MapView self, int32_t tx, int32_t ty, uint32_t colour) {
	blend_tile(c, self, tx, ty, colour, true);
}

void replay_clear_tile_territory(rc::Cpu& c, MapView self, int32_t tx, int32_t ty) {
	blend_tile(c, self, tx, ty, grey, false);
}

void replay_mark_razed_city(rc::Cpu& c, MapView self, int32_t tx, int32_t ty, uint32_t) {
	int32_t r = self.tile_pixels() >> 2;
	if (r < 1) r = 1;
	else if (r > 4) r = 4;
	const MapViewTile tile = record(c, self, tx, ty);
	if (!tile.addr) return;
	const int32_t width = self.width(), height = self.height();
	const Map map = the_map(c);
	const int32_t x = direct<map::wrap_x>(c, map, int32_t{tile.x()});
	const int32_t y = direct<map::wrap_y>(c, map, int32_t{tile.y()});
	// The record's place is on the map, which its wrap keeps, so the
	// original's test of it (map_in_bounds, 0x00579af7) always passes and
	// its path past the scaling, which would leave the place unset, is left
	// out: the lay-out gives every record its own x below the map's width
	// and y below its height (0x00578411, 0x00578428), as for
	// replay_mark_city.
	const int32_t px = x * width / map.width(), py = y * height / (map.height() - 1);
	const int32_t left = (self.tile_pixels() >> 2) - r + px, top = (self.tile_pixels() >> 4) - r + py;
	const uint32_t territory = self.territory().addr;
	const auto size = [&](uint32_t slot) {
		const uint32_t jgl = jgl_of(c, territory);
		return jgl ? static_cast<int32_t>(call_virtual(c, jgl, slot)) : 0;
	};
	// The original's loops count up its arguments, the tile's place, to
	// the square's right and bottom, and blend only the square's top left
	// pixel, as often as the first row's count (0x00579b31 to 0x00579dc7):
	// the column's count is not reset for the next rows.
	for (; ty <= (self.tile_pixels() >> 4) + py + r; ++ty)
		for (; tx <= (self.tile_pixels() >> 2) + px + r; ++tx) {
			if (left <= 0 || top <= 0) continue;
			if (left >= size(jgl_width) || top >= size(jgl_height)) continue;
			const uint32_t from = pixel_at(c, self.terrain().addr, u32(left), u32(top));
			const uint32_t to = pixel_at(c, territory, u32(left), u32(top));
			blend(c, from, to, grey, false);
		}
	if (self.shown() != territory) return;
	const int32_t side = 2 * r + 1;
	call_method(c, civ3_surface_copy_same_area, territory, {self.drawn().addr, u32(left), u32(top), u32(side), u32(side)});
}

} // namespace civ3::ui

CIV3_ADAPTER(replay_paint_tile_territory, civ3::ui::replay_paint_tile_territory);
CIV3_ADAPTER(replay_clear_tile_territory, civ3::ui::replay_clear_tile_territory);
CIV3_ADAPTER(replay_mark_razed_city, civ3::ui::replay_mark_razed_city);
