// The advisors' map view's tint of its land (0x00578c30), which its refresh
// (map_view_refresh) asks for each tile of a colour.

#include "civ3/engine/pcx.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/game/map.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/virtual.h"
#include "civ3/ui/map_view.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/guest/override.h"

namespace {

using namespace civ3;

} // namespace

// map_view_tint_land(target, tile, colour): where `tile` is land, each of its
// points' pixels on the target three parts `colour` and one part the view's
// pixel there, a channel at a time in RGB555: the original asks jgl's
// IsRGB565 (slot 0xb4) for each, five times a point, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat). An image that is null gives a
// null pixel, as the original's.
uint32_t civ3::ui::map_view_tint_land(rc::Cpu& c, MapView self, Surface target, MapViewTile tile, int32_t colour) {
	constexpr uint32_t depth = 0x30;
	const Surface source = self.terrain();
	const auto pixel = [&](Surface surface, Point16 point) {
		const JglSurface image = drawing_surface(c, surface);
		return image ? image.pixel16_at(c, depth, point.x().get(), point.y().get()) : gaddr<uint16_t>(nullptr);
	};
	for (gaddr<gaddr<Point16>> at = tile.first().get(); at != tile.last().get(); at = at.plus(1)) {
		const Point16 point = *deref(c, at);
		const gaddr<uint16_t> from = pixel(source, point);
		const gaddr<uint16_t> to = pixel(target, point);
		const Map map = the_map(c);
		const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * tile.y() + (tile.x() >> 1u)) & 0xffff;
		const civ3::Tile t = civ3::direct_at<civ3::map::tile>(c, depth, map, static_cast<int32_t>(index));
		if (static_cast<uint8_t>(t.is_water_at(c, depth))) continue;
		const int32_t src = deref(c, from).get();
		const int32_t green_src = (src >> 2) & 0xf8;
		const int32_t green = (colour >> 2) & 0xf8;
		const uint8_t red_src = static_cast<uint8_t>(src >> 7);
		const uint8_t red_colour = static_cast<uint8_t>(colour >> 7);
		const uint32_t red = static_cast<uint32_t>(((red_colour & 0xf8) * 3 + (red_src & 0xf8)) >> 2);
		const uint32_t g = (static_cast<uint32_t>((green * 3 + green_src) >> 2) & 0xff) >> 3;
		const uint32_t r = ((red & 0xff) >> 3) << 5;
		const uint32_t blue_colour = static_cast<uint8_t>(colour << 3), blue_src = static_cast<uint8_t>(src << 3);
		const uint32_t blue = (((blue_colour * 3 + blue_src) >> 2) & 0xff) >> 3;
		deref(c, to) = static_cast<uint16_t>(((r | g) << 5) | blue);
	}
	return 0u;
}

namespace {

// The minimap's colours of the 14 terrains (Tile::terrain_type_slot), in RGB555,
// the top bit set. The original asks jgl's IsRGB565 (slot 0xb4) for each
// pixel's, and for the edge's white and black, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
constexpr uint32_t terrain_colors[14] = {
	0x80007bd7, 0x80006aaa, 0x80004646, 0x80006fbd, 0x800030c2, 0x80001986, 0x80006739,
	0x800025e6, 0x80000d60, 0x800031eb, 0x80003401, 0x80001295, 0x80000e11, 0x8000012b,
};

} // namespace

CIV3_HAND_WRITTEN(map_wrap_x);
CIV3_HAND_WRITTEN(map_wrap_y);
CIV3_HAND_WRITTEN(map_minimap_tile);
CIV3_HAND_WRITTEN(color_red_byte);
CIV3_HAND_WRITTEN(color_green_byte);
CIV3_HAND_WRITTEN(color_from_rgb);

// minimap_draw(image, width, height): the map drawn on `image` (its picture at
// its 0x4, whose slot 0x1c(0, 0) gives its first pixel), `width` by `height`:
// each point the map's tile there (map_minimap_tile) and, where it is on the
// map, a pixel of the four tiles about it (each the terrain's colour, or off
// the map black where the map does not wrap, else white) blended by the
// point's remainders, a channel at a time, clamped to a byte. The pixels go
// one after another; a point off the map writes none. The remainder of x goes
// in the image's argument slot and that of y, the tile and the point's count
// in the original's locals (0x34, 0x30, 0x2c below the entry esp).
uint32_t civ3::ui::minimap_draw(rc::Cpu& c, Surface surface, int32_t width, int32_t height) {
	civ3::storage_t<uint32_t> rem_x_storage{};
	constexpr uint32_t depth = 0x44;

	civ3::storage_t<uint32_t> rem_y_storage{};
	Local<uint32_t> rem_x = civ3::local_view<uint32_t>(rem_x_storage), rem_y = civ3::local_view<uint32_t>(rem_y_storage);
	civ3::storage_t<uint32_t> ty_storage{};
	civ3::storage_t<uint32_t> tx_storage{};
	Local<uint32_t> tx = civ3::local_view<uint32_t>(tx_storage), ty = civ3::local_view<uint32_t>(ty_storage);
	const uint32_t d = static_cast<uint32_t>(width) * static_cast<uint32_t>(height) * 2;
	const JglSurface image = drawing_surface(c, surface);
	gaddr<uint16_t> pixel = image ? image.pixel16_at(c, depth - 4, 0, 0) : gaddr<uint16_t>(nullptr);
	const Map map = the_map(c);
	for (int32_t y = 0; y < height; ++y) {
		for (int32_t x = 0; x < width; ++x) {
			if (static_cast<uint32_t>(civ3::direct_at<civ3::map::minimap_tile>(c, depth, x, y, tx.ptr().as<int32_t>(), ty.ptr().as<int32_t>(),
			                                                          width, height, rem_x.ptr().as<int32_t>(), rem_y.ptr().as<int32_t>())))
				continue;
			const uint32_t half = d >> 1;
			if (rem_x.get() < half) {
				tx -= 1;
				ty += 1;
				rem_x += half;
			} else {
				rem_x -= half;
			}
			if (rem_y.get() < half) {
				tx -= 1;
				ty -= 1;
				rem_y += half;
			} else {
				rem_y -= half;
			}
			uint32_t red = 0, green = 0, blue = 0;
			for (uint32_t k = 0; k < 4; ++k) {
				const int32_t mx = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, static_cast<int32_t>(((k + 1) >> 1) + tx.get()));
				const uint32_t right = k & 1, below = k >> 1;
				const int32_t my = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, static_cast<int32_t>(below - right + ty.get()));
				uint32_t color;
				if (mx < 0 || mx >= map.width() || my < 0 || my >= map.height()) {
					color = (map.wrap_flags() & 3) == 0 ? 0x80000000 : 0x80007fff;
				} else {
					const uint32_t index =
						(static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(my) + ((static_cast<uint32_t>(mx) >> 1) & 0x7fff)) & 0xffff;
					const civ3::Tile t = civ3::direct_at<civ3::map::tile>(c, depth, map, static_cast<int32_t>(index));
					const uint32_t terrain = static_cast<uint32_t>(t.terrain_type_at(c, depth));
					if (terrain < 14) color = terrain_colors[terrain];
					else color = civ3::direct_at<civ3::engine::color_from_rgb>(c, depth, 0, 0, 0);
				}
				const auto share = [&](uint32_t v) {
					const uint32_t wx = right ? rem_x.get() : d - rem_x.get(), wy = below ? rem_y.get() : d - rem_y.get();
					return v * wx / d * wy / d;
				};
				red += share(civ3::direct_at<civ3::engine::color_red_byte>(c, depth, static_cast<int32_t>(color)) & 0xff);
				green += share(civ3::direct_at<civ3::engine::color_green_byte>(c, depth, static_cast<int32_t>(color)) & 0xff);
				blue += share(static_cast<uint8_t>(color << 3));
			}
			const auto clamp = [](uint32_t v) { return v > 0xff ? 0xffu : v; };
			const uint32_t packed = civ3::direct_at<civ3::engine::color_from_rgb>(c, depth, clamp(red),
				clamp(green), clamp(blue));
			deref(c, pixel) = static_cast<uint16_t>(packed);
			pixel = pixel.plus(1);
		}
	}
	return 0u;
}

CIV3_ADAPTER(map_view_tint_land, civ3::ui::map_view_tint_land);
CIV3_ADAPTER(minimap_draw, civ3::ui::minimap_draw);
