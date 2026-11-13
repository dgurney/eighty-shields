// The map views' drawing (civ3/include/civ3/ui/map_view.h): the terrain
// shaded, the territory over it and the tiles' pixels copied to the screen's.

#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"

CIV3_HAND_WRITTEN(map_view_update);
CIV3_HAND_WRITTEN(map_view_redraw_tiles);
CIV3_HAND_WRITTEN(map_view_refresh);
CIV3_HAND_WRITTEN(map_view_click);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(city_at);
CIV3_HAND_WRITTEN(player_civ_color);
CIV3_HAND_WRITTEN(surface_copy_same_rect);
CIV3_HAND_WRITTEN(surface_clear);
CIV3_HAND_WRITTEN(int_vector_insert);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_RECOMPILED(minimap_draw);
CIV3_HAND_WRITTEN(surface_bits16);
CIV3_HAND_WRITTEN(color_green_byte);
CIV3_RECOMPILED(color_red_byte);
CIV3_RECOMPILED(color_from_rgb);
CIV3_HAND_WRITTEN(map_minimap_tile);
CIV3_HAND_WRITTEN(map_view_tint_land);
CIV3_RECOMPILED(map_view_draw_city);
CIV3_RECOMPILED(map_view_draw_territory);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A surface's jgl surface's slots: its changed rectangle, its width and
// height, and the address of its pixel at (x, y).
constexpr uint32_t jgl_changed = 0xd4, jgl_width = 0xd8, jgl_height = 0xdc, jgl_pixel_at = 0x1c;
// jgl's slot of its pixel format: 1 for RGB565.
constexpr uint32_t jgl_format = 0xb4;

// A surface's jgl surface (Surface's 4).
uint32_t jgl_of(rc::Cpu& c, uint32_t surface) { return rc::rd32(c.mem, surface + 4); }

// A tile's index on the map, as the original inlines it.
uint32_t index_of(Map map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
}

// The record of the view's tile (x, y).
MapViewTile record(rc::Cpu& c, MapView self, int32_t x, int32_t y) {
	return MapViewTile(c, self.tiles().get() + 0x18 * (u32(the_map(c).width()) * u32(y) + u32(x)));
}

// The tile's pixels copied from one jgl surface to another, each asked of
// the jgl surfaces `from` and `to` give anew, none's pixel at address 0.
template <typename From, typename To>
void copy_pixels(rc::Cpu& c, uint32_t depth, MapViewTile t, const From& from, const To& to) {
	for (uint32_t at = t.first().get(); at != t.last().get(); at += 4) {
		const uint32_t point = rc::rd32(c.mem, at);
		const uint32_t x = rc::rd16(c.mem, point), y = rc::rd16(c.mem, point + 2);
		const uint32_t src = from() ? virtual_at(c, depth, from(), jgl_pixel_at, {x, y}) : 0;
		const uint32_t dst = to() ? virtual_at(c, depth, to(), jgl_pixel_at, {x, y}) : 0;
		rc::wr16(c.mem, dst, rc::rd16(c.mem, src));
	}
}

// Whether the screen's player has explored the tile (x, y).
bool explored(rc::Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const int32_t viewer = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	const Tile t = direct_at<map::tile>(c, depth, the_map(c), static_cast<int32_t>(index_of(the_map(c), x, y)));
	return (t.explored() & (1u << (civ3::player(c, u32(viewer)).id() & 31))) != 0;
}

// The tile's pixels copied from the shown surface to the drawn one, the
// record no longer dirty, and a city on it drawn over them.
void present(rc::Cpu& c, uint32_t depth, MapView self, MapViewTile t) {
	copy_pixels(c, depth, t, [&] { return jgl_of(c, self.shown()); }, [&] { return jgl_of(c, self.drawn().addr); });
	t.dirty() = 0;
	if (direct_at<map::city_at>(c, depth, int32_t{t.x()}, int32_t{t.y()}).addr)
		method_at(c, depth, civ3_map_view_draw_city, self.addr, {t.addr});
}

} // namespace

// (0x00578780) Its terrain drawn (minimap_draw) and copied to the shaded
// surface, each of whose pixels goes halfway to a grey (0x39e7 in RGB565,
// 0x1ce7 in RGB555) by its red, green and blue apart; that copied to the
// territory's surface; the drawn surface cleared, each of the view's pixels
// listed first among its tile's (map_minimap_tile), the tile dirty; the
// territory drawn over, and the tiles drawn.
void map_view_update(rc::Cpu& c, MapView self) {
	// Its locals that the original passes on: the pixel's tile and point.
	constexpr uint32_t depth = 0x2c;
	const uint32_t tx_at = c.esp - 0x10, ty_at = c.esp - 0x14, point_at = c.esp - 0x4;
	const uint32_t shaded = self.shaded().addr, territory = self.territory().addr;
	call_at(c, depth, civ3_minimap_draw, {self.terrain().addr, u32(self.width()), u32(self.height())});
	const auto changed = [&](uint32_t surface) {
		const uint32_t jgl = jgl_of(c, surface);
		return jgl ? virtual_at(c, depth, jgl, jgl_changed) : 0;
	};
	method_at(c, depth, civ3_surface_copy_same_rect, self.terrain().addr, {shaded, changed(shaded)});
	const uint32_t grey = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_format) != 1 ? 0x80001ce7u : 0x800039e7u;
	const auto size = [&](uint32_t slot) {
		const uint32_t jgl = jgl_of(c, shaded);
		return jgl ? static_cast<int32_t>(virtual_at(c, depth, jgl, slot)) : 0;
	};
	const int32_t w = size(jgl_width);
	const int32_t count = size(jgl_height) * w;
	const uint32_t pixels = method_at(c, depth, civ3_surface_bits16, shaded);
	const uint32_t grey_blue = (grey << 3) & 0xff;
	for (int32_t i = 0; i < count; ++i) {
		const uint32_t at = pixels + 2 * u32(i);
		const auto pixel = [&] { return u32(rc::rd16(c.mem, at)); };
		// The colour's parts as the original pushes them: the blue first,
		// below the green's and the red's asking.
		const uint32_t blue = ((((pixel() & 0xff) << 3) & 0xff) + grey_blue) >> 1;
		const uint32_t g1 = call_at(c, depth + 4, civ3_color_green_byte, {pixel()}) & 0xff;
		const uint32_t green = (g1 + (call_at(c, depth + 8, civ3_color_green_byte, {grey}) & 0xff)) >> 1;
		const uint32_t r1 = call_at(c, depth + 8, civ3_color_red_byte, {pixel()}) & 0xff;
		const uint32_t red = (r1 + (call_at(c, depth + 0xc, civ3_color_red_byte, {grey}) & 0xff)) >> 1;
		rc::wr16(c.mem, at, static_cast<uint16_t>(call_at(c, depth, civ3_color_from_rgb, {red, green, blue})));
	}
	method_at(c, depth, civ3_surface_copy_same_rect, shaded, {territory, changed(territory)});
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_format);
	method_at(c, depth, civ3_surface_clear, self.drawn().addr, {0x80000000});
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			call_at(c, depth, civ3_map_minimap_tile,
			        {u32(x), u32(y), tx_at, ty_at, u32(self.width()), u32(self.height()), 0, 0});
			rc::wr32(c.mem, point_at, self.points().get() + 4 * (u32(self.width()) * u32(y) + u32(x)));
			const auto t = [&] {
				return record(c, self, static_cast<int32_t>(rc::rd32(c.mem, tx_at)), static_cast<int32_t>(rc::rd32(c.mem, ty_at)));
			};
			method_at(c, depth, civ3_int_vector_insert, t().addr + 4, {t().first().get(), 1, point_at});
			t().dirty() = 1;
		}
	method_at(c, depth, civ3_map_view_draw_territory, self.addr);
	method_at(c, depth, civ3_map_view_redraw_tiles, self.addr, {0});
}

// (0x00578a00) Of each tile the screen's player has explored, all or the
// dirty ones: its pixels presented (present); after one of all, a dirty
// record (which a city's drawing may set) is cleared.
void map_view_redraw_tiles(rc::Cpu& c, MapView self, uint8_t all) {
	constexpr uint32_t depth = 0x1c;
	if (!self.tiles().get()) return;
	const Map map = the_map(c);
	for (int32_t y = 0; y < map.height(); ++y)
		for (int32_t x = 0; x < map.width(); ++x) {
			if ((x + y) & 1) continue;
			if (!explored(c, depth, x, y)) continue;
			const MapViewTile t = record(c, self, x, y);
			if (all) {
				present(c, depth, self, t);
				if (t.dirty()) t.dirty() = 0;
			} else if (t.dirty()) {
				present(c, depth, self, t);
			}
		}
}

// (0x00578e90) Of the tiles within 2 * `level` rows and columns of (x, y)
// (wrapped across where the map wraps, none past its bottom row): the
// territory's surface given the owner's colour where a player owns it, else
// the shaded terrain's pixels; and where the territory's surface is shown,
// a tile not dirty presented.
void map_view_refresh(rc::Cpu& c, MapView self, int32_t x, int32_t y, int32_t level) {
	constexpr uint32_t depth = 0x24;
	const Map map = the_map(c);
	const int32_t reach = level + level;
	for (int32_t row = y - reach; row <= y + reach; ++row)
		for (int32_t col = x - reach; col <= x + reach; ++col) {
			if ((row + col) & 1) continue;
			if (row < 0) continue;
			if (row >= map.height()) break;
			const int32_t w = map.width();
			int32_t tx = col;
			if (map.wrap_flags() & Map::wraps_x) tx = col < 0 ? w + col : col >= w ? col - w : col;
			if (tx < 0 || tx >= w) continue;
			const Tile tile = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index_of(map, tx, row)));
			const uint8_t owner = static_cast<uint8_t>(tile.call_virtual(c, Tile::get_territory));
			const MapViewTile t = record(c, self, tx, row);
			if (owner > 0 && owner < 0x20) {
				const uint32_t colour = method_at(c, depth, civ3_player_civ_color, civ3::player(c, owner).addr);
				method_at(c, depth, civ3_map_view_tint_land, self.addr, {self.territory().addr, t.addr, colour});
			} else {
				copy_pixels(c, depth, t, [&] { return jgl_of(c, self.shaded().addr); }, [&] { return jgl_of(c, self.territory().addr); });
			}
			if (!t.dirty() && self.shown() == self.territory().addr) present(c, depth, self, t);
		}
}

// (0x0057af90) The tile at the view's pixel (x, y), written over the
// arguments as the original has it: where there is one, the click's sound
// and the main screen centred on it.
void map_view_click(rc::Cpu& c, MapView self, int32_t, int32_t) {
	constexpr uint32_t depth = 0;
	const uint32_t x_at = c.esp + 4, y_at = c.esp + 8;
	if (call_at(c, depth, civ3_map_minimap_tile,
	            {rc::rd32(c.mem, x_at), rc::rd32(c.mem, y_at), x_at, y_at, u32(self.width()), u32(self.height()), 0, 0}))
		return;
	call_at(c, depth, civ3_play_sound_effect, {2});
	direct_at<main_screen_center_on>(c, depth, the_main_screen(c), static_cast<int32_t>(rc::rd32(c.mem, x_at)),
	                                 static_cast<int32_t>(rc::rd32(c.mem, y_at)), 0, 0, uint8_t{0});
}

} // namespace civ3::ui

CIV3_ADAPTER(map_view_update, civ3::ui::map_view_update);
CIV3_ADAPTER(map_view_redraw_tiles, civ3::ui::map_view_redraw_tiles);
CIV3_ADAPTER(map_view_refresh, civ3::ui::map_view_refresh);
CIV3_ADAPTER(map_view_click, civ3::ui::map_view_click);
