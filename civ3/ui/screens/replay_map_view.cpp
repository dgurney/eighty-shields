// The replay's marks on its map view (civ3/include/civ3/ui/replay_screen.h),
// which its drawing of a turn and its undoing of one call: a tile's
// territory painted in a player's colour or cleared to grey, and a razed
// city's mark. Each blends the view's terrain pixels with a colour into its
// territory's surface, a channel at a time in RGB555: the originals ask
// jgl's IsRGB565 (slot 0xb4) before each channel and the colour, which
// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat), as
// map_view_tint_land does (civ3/ui/advisors_map_view.cpp).

#include "civ3/engine/pcx.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

// The grey a tile of no one's goes halfway to: RGB555's, as the originals
// pick it for IsRGB565's 0 (0x800039e7 for RGB565).
constexpr uint32_t grey = 0x80001ce7u;

JglSurface jgl_of(Surface surface) { return *surface.jgl_surface(); }

// The record of the view's tile (tx, ty), as the originals index the
// records: by the map's width, unchecked.
MapViewTile record(MapView self, int32_t tx, int32_t ty) {
	return self.tiles()[static_cast<uint32_t>(the_map().width()) * static_cast<uint32_t>(ty) + static_cast<uint32_t>(tx)];
}

// The pixel at (x, y) of a surface's jgl surface, null where it has none.
gaddr<uint16_t> pixel_at(Surface surface, uint32_t x, uint32_t y) {
	const JglSurface jgl = jgl_of(surface);
	return jgl ? jgl.pixel16(x, y) : gaddr<uint16_t>(nullptr);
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
void blend(gaddr<uint16_t> from, gaddr<uint16_t> to, uint32_t colour, bool three_to_one) {
	const Channels s = channels(deref(from));
	const Channels k = channels(colour & 0xffff);
	const auto mix = [&](uint32_t a, uint32_t b) { return three_to_one ? (a * 3 + b) >> 2 : (a + b) >> 1; };
	deref(to) = pixel_of(mix(k.red, s.red), mix(k.green, s.green), mix(k.blue, s.blue));
}

// Each of the tile record's pixels whose map tile is land, blended from the
// terrain's surface into the territory's.
void blend_tile(MapView self, int32_t tx, int32_t ty, uint32_t colour, bool three_to_one) {
	const MapViewTile t = record(self, tx, ty);
	for (gaddr<gaddr<Point16>> at = t.first(); at != t.last().get(); at = at.plus(1)) {
		// A point is its pixel's x and y, a word each.
		const Point16 point = *deref(at);
		const uint32_t x = point.x(), y = point.y();
		const gaddr<uint16_t> from = pixel_at(self.terrain(), x, y);
		const gaddr<uint16_t> to = pixel_at(self.territory(), x, y);
		const Map map = the_map();
		const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * t.y() + (t.x() >> 1u)) & 0xffff;
		const Tile tile = map::tile(map, static_cast<int32_t>(index));
		if (tile.is_water()) continue;
		blend(from, to, colour, three_to_one);
	}
}

} // namespace

void replay_paint_tile_territory(MapView self, int32_t tx, int32_t ty, uint32_t colour) {
	blend_tile(self, tx, ty, colour, true);
}

void replay_clear_tile_territory(MapView self, int32_t tx, int32_t ty) {
	blend_tile(self, tx, ty, grey, false);
}

void replay_mark_razed_city(MapView self, int32_t tx, int32_t ty, uint32_t) {
	int32_t r = self.tile_pixels() >> 2;
	if (r < 1) r = 1;
	else if (r > 4) r = 4;
	const MapViewTile tile = record(self, tx, ty);
	if (!tile) return;
	const int32_t width = self.width(), height = self.height();
	const Map map = the_map();
	const int32_t x = map::wrap_x(map, int32_t{tile.x()});
	const int32_t y = map::wrap_y(map, int32_t{tile.y()});
	// The record's place is on the map, which its wrap keeps, so the
	// original's test of it (map_in_bounds, 0x00579af7) always passes and
	// its path past the scaling, which would leave the place unset, is left
	// out: the lay-out gives every record its own x below the map's width
	// and y below its height (0x00578411, 0x00578428), as for
	// replay_mark_city.
	const int32_t px = x * width / map.width(), py = y * height / (map.height() - 1);
	const int32_t left = (self.tile_pixels() >> 2) - r + px, top = (self.tile_pixels() >> 4) - r + py;
	const Surface territory = self.territory();
	const auto surface_width = [&] {
		const JglSurface jgl = jgl_of(territory);
		return jgl ? static_cast<int32_t>(jgl.width()) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl = jgl_of(territory);
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	};
	// The original's loops count up its arguments, the tile's place, to
	// the square's right and bottom, and blend only the square's top left
	// pixel, as often as the first row's count (0x00579b31 to 0x00579dc7):
	// the column's count is not reset for the next rows.
	for (; ty <= (self.tile_pixels() >> 4) + py + r; ++ty)
		for (; tx <= (self.tile_pixels() >> 2) + px + r; ++tx) {
			if (left <= 0 || top <= 0) continue;
			if (left >= surface_width() || top >= surface_height()) continue;
			const gaddr<uint16_t> from = pixel_at(self.terrain(), static_cast<uint32_t>(left), static_cast<uint32_t>(top));
			const gaddr<uint16_t> to = pixel_at(territory, static_cast<uint32_t>(left), static_cast<uint32_t>(top));
			blend(from, to, grey, false);
		}
	if (self.shown() != territory) return;
	const int32_t side = 2 * r + 1;
	engine::surface_copy_same_area(self.territory(), self.drawn(), static_cast<uint32_t>(left), static_cast<uint32_t>(top), static_cast<uint32_t>(side), static_cast<uint32_t>(side));
}

} // namespace civ3::ui

