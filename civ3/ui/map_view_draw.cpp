// The map views' drawing (civ3/include/civ3/ui/map_view.h): the terrain
// shaded, the territory over it and the tiles' pixels copied to the screen's.

#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/crt/runtime.h"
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
CIV3_HAND_WRITTEN(minimap_draw);
CIV3_HAND_WRITTEN(surface_bits16);
CIV3_HAND_WRITTEN(color_green_byte);
CIV3_HAND_WRITTEN(color_red_byte);
CIV3_RECOMPILED(color_from_rgb);
CIV3_HAND_WRITTEN(map_minimap_tile);
CIV3_HAND_WRITTEN(map_view_tint_land);
CIV3_HAND_WRITTEN(map_view_draw_city);
CIV3_HAND_WRITTEN(map_view_draw_territory);
CIV3_HAND_WRITTEN(map_view_lay_out);
CIV3_HAND_WRITTEN(map_view_make_surfaces);
CIV3_HAND_WRITTEN(map_view_tile_construct);
CIV3_HAND_WRITTEN(map_view_tile_destruct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(map_wrap_x);
CIV3_HAND_WRITTEN(map_wrap_y);
CIV3_RECOMPILED(rect_deflate);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A surface's jgl surface's slots: its changed rectangle, its width and
// height, and the address of its pixel at (x, y).
constexpr uint32_t jgl_changed = 0xd4, jgl_width = 0xd8, jgl_height = 0xdc, jgl_pixel_at = 0x1c;
// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, even for black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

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
// surface, each of whose pixels goes halfway to a grey (0x1ce7) by its red,
// green and blue apart; that copied to the territory's surface; the drawn
// surface cleared, each of the view's pixels listed first among its tile's
// (map_minimap_tile), the tile dirty; the territory drawn over, and the
// tiles drawn.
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
	const uint32_t grey = 0x80001ce7u;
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

// (0x005780e0) Laid out at (width, height), or, where either is negative,
// at the navigator's box's size: the main interface's navigator rectangle
// its second box less 0x1a across and 0xc down (rect_deflate), the bottom
// one lower for the height. The size cut to the map's shape (its height
// over the aspect, a whole width over height, where that is 2 or more; its
// width over the height over width where that is 0) and made even; its
// place the navigator's box, which it sets less 0x1a, 0xc, 0x1a and 0xb,
// moved by half what the shape leaves. Its target the interface's surface,
// the territory shown; its points made anew and set; its tile records
// destroyed and made anew (new[]'s), each its tile's place and dirty; its
// pixels a tile; its surfaces made (map_view_make_surfaces), and with
// `draw` its territory and tiles drawn.
void map_view_lay_out(rc::Cpu& c, MapView self, int32_t width, int32_t height, uint8_t draw) {
	constexpr uint32_t depth = 0x1c;
	const MainGui gui(c, globals::main_gui);
	const civ3::Array<civ3::Field<int32_t>, 4> box = gui.boxes()[0];
	civ3::Array<civ3::Field<int32_t>, 4> nav = gui.navigator_rect();
	const auto from_box = [&] {
		for (uint32_t k = 0; k < 4; ++k) nav[k] = int32_t{box[k]};
		call_at(c, depth, civ3_rect_deflate, {nav.addr, 0x1a, 0xc});
	};
	self.laid_out() = 1;
	if (width < 0 || height < 0) {
		from_box();
		self.width() = nav[2] - nav[0];
		self.box_width() = self.width();
		from_box();
		nav[3] = nav[3] + 1;
		self.height() = nav[3] - nav[1];
		self.box_height() = self.height();
	} else {
		self.width() = width;
		self.box_width() = width;
		self.height() = height;
		self.box_height() = height;
	}
	const auto map = [&] { return the_map(c); };
	const int32_t aspect = map().width() / map().height();
	self.aspect() = aspect;
	if (aspect > 1) self.height() = self.height() / aspect;
	else if (aspect < 1) self.width() = self.width() / (map().height() / map().width());
	if (self.width() & 1) self.width() = self.width() + 1;
	int32_t dx = 0, dy = 0;
	if (aspect > 1) dy = (self.box_height() - self.height()) / 2;
	else if (aspect < 1) dx = (self.box_width() - self.width()) / 2;
	nav[0] = int32_t{box[0]} + 0x1a;
	nav[1] = int32_t{box[1]} + 0xc;
	nav[2] = int32_t{box[2]} - 0x1a;
	nav[3] = int32_t{box[3]} - 0xb;
	self.place()[0] = nav[0] + dx;
	self.place()[1] = nav[1] + dy;
	self.place()[2] = int32_t{nav[2]};
	self.place()[3] = int32_t{nav[3]};
	self.target() = globals::main_gui + Form::surface_at;
	self.shown() = self.territory().addr;
	if (const uint32_t points = self.points().get()) {
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(points));
		rc::wr32(c.mem, self.points().addr, 0);
	}
	rc::wr32(c.mem, self.points().addr,
	         direct_at<crt::operator_new>(c, depth, u32(self.height() * self.width() * 4)).addr);
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			const uint32_t point = self.points().get() + 4 * u32(self.width() * y + x);
			rc::wr16(c.mem, point, static_cast<uint16_t>(x));
			rc::wr16(c.mem, point + 2, static_cast<uint16_t>(y));
		}
	if (const uint32_t records = self.tiles().get()) {
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(records), 0x18, static_cast<int32_t>(rc::rd32(c.mem, records - 4)),
		                                              entries::map_view_tile_destruct);
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(records - 4));
		rc::wr32(c.mem, self.tiles().addr, 0);
	}
	const int32_t count = map().height() * map().width();
	const uint32_t block = direct_at<crt::operator_new>(c, depth, u32(count * 0x18 + 4)).addr;
	uint32_t records = 0;
	if (block) {
		rc::wr32(c.mem, block, u32(count));
		records = block + 4;
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(records), 0x18, count, entries::map_view_tile_construct,
		                                               entries::map_view_tile_destruct);
	}
	rc::wr32(c.mem, self.tiles().addr, records);
	for (int32_t y = 0; y < map().height(); ++y)
		for (int32_t x = 0; x < map().width(); ++x) {
			const MapViewTile t = record(c, self, x, y);
			t.x() = static_cast<uint16_t>(x);
			t.y() = static_cast<uint16_t>(y);
			t.dirty() = 1;
		}
	self.tile_pixels() = self.width() / map().width();
	method_at(c, depth, civ3_map_view_make_surfaces, self.addr);
	if (!draw) return;
	method_at(c, depth, civ3_map_view_draw_territory, self.addr);
	method_at(c, depth, civ3_map_view_redraw_tiles, self.addr, {0});
}

// (0x005784c0) Its four surfaces made at its size (surface_init, 16 bits),
// its terrain drawn (minimap_draw) and copied to the shaded surface, each of
// whose pixels goes halfway to a grey (0x1ce7), that copied to the
// territory's, the drawn surface cleared, and each of its pixels listed
// first among its tile's (map_minimap_tile).
void map_view_make_surfaces(rc::Cpu& c, MapView self) {
	// Its locals that the original passes on: the pixel's tile and point.
	constexpr uint32_t depth = 0x2c;
	const uint32_t tx_at = c.esp - 0x4, ty_at = c.esp - 0x8, point_at = c.esp - 0xc;
	const uint32_t shaded = self.shaded().addr, territory = self.territory().addr;
	for (const uint32_t surface : {self.terrain().addr, territory, shaded, self.drawn().addr})
		method_at(c, depth, civ3_surface_init, surface, {u32(self.width()), u32(self.height()), 0x10, 1, 0, 0});
	call_at(c, depth, civ3_minimap_draw, {self.terrain().addr, u32(self.width()), u32(self.height())});
	const auto changed = [&](uint32_t surface) {
		const uint32_t jgl = jgl_of(c, surface);
		return jgl ? virtual_at(c, depth, jgl, jgl_changed) : 0;
	};
	method_at(c, depth, civ3_surface_copy_same_rect, self.terrain().addr, {shaded, changed(shaded)});
	const uint32_t grey = 0x80001ce7u;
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
	method_at(c, depth, civ3_surface_clear, self.drawn().addr, {0x80000000});
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			call_at(c, depth, civ3_map_minimap_tile,
			        {u32(x), u32(y), tx_at, ty_at, u32(self.width()), u32(self.height()), 0, 0});
			rc::wr32(c.mem, point_at, self.points().get() + 4 * (u32(self.width()) * u32(y) + u32(x)));
			const MapViewTile t =
			    record(c, self, static_cast<int32_t>(rc::rd32(c.mem, tx_at)), static_cast<int32_t>(rc::rd32(c.mem, ty_at)));
			method_at(c, depth, civ3_int_vector_insert, t.addr + 4, {t.first().get(), 1, point_at});
		}
}

MapViewTile map_view_tile_construct(rc::Cpu& c, MapViewTile self) {
	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies the top byte of `this` from its spill of ecx).
	rc::wr8(c.mem, self.allocator().addr, 0);
	dead_stack_copied(c, self.allocator().addr, 1);
	self.first().set(0);
	self.last().set(0);
	self.end().set(0);
	return self;
}

// (0x00579120) The city's mark on the tile of `tile` (a record of the view,
// or none): the tile's place, wrapped (map_wrap_x, map_wrap_y), at its
// pixel in the view; a square of 2 * r + 1 pixels around it, r a quarter
// of the tile's pixels from 1 to 4, at a quarter of them across and a
// sixteenth down from it, white (0xffff, 0x7fff in RGB555) on the
// territory's surface where inside it; and where the territory is shown,
// the square copied from it to the drawn surface.
void map_view_draw_city(rc::Cpu& c, MapView self, MapViewTile tile) {
	constexpr uint32_t depth = 0x18;
	int32_t r = self.tile_pixels() >> 2;
	if (r < 1) r = 1;
	else if (r > 4) r = 4;
	if (!tile.addr) return;
	const Map map = the_map(c);
	const int32_t x = direct_at<map::wrap_x>(c, depth, map, int32_t{tile.x()});
	const int32_t y = direct_at<map::wrap_y>(c, depth, map, int32_t{tile.y()});
	// A record's place is on the map, which its wrap keeps, so the
	// original's path for one off it (0x00579191 on) is left out: its four
	// callers (0x00578b46, 0x00578bef, 0x005790d5, 0x0057aed0) call it only
	// after city_at of the record's place gave a city, which city_at gives
	// none for off the map (map::city_at's bounds).
	const int32_t px = x * self.width() / map.width(), py = y * self.height() / (map.height() - 1);
	const uint32_t territory = self.territory().addr;
	const auto size = [&](uint32_t slot) {
		const uint32_t jgl = jgl_of(c, territory);
		return jgl ? static_cast<int32_t>(virtual_at(c, depth, jgl, slot)) : 0;
	};
	for (int32_t row = (self.tile_pixels() >> 4) - r + py; row < self.height(); ++row) {
		if (row > (self.tile_pixels() >> 4) + py + r) break;
		for (int32_t col = (self.tile_pixels() >> 2) - r + px; col < self.width(); ++col) {
			if (col > (self.tile_pixels() >> 2) + px + r) break;
			if (col <= 0 || row <= 0) continue;
			if (col >= size(jgl_width) || row >= size(jgl_height)) continue;
			const uint32_t white = 0x80007fffu;
			const uint32_t jgl = jgl_of(c, territory);
			const uint32_t at = jgl ? virtual_at(c, depth, jgl, jgl_pixel_at, {u32(col), u32(row)}) : 0;
			rc::wr16(c.mem, at, static_cast<uint16_t>(white));
		}
	}
	if (self.shown() != territory) return;
	const int32_t side = 2 * r + 1;
	method_at(c, depth - 4, civ3_surface_copy_same_area, territory,
	          {self.drawn().addr, u32((self.tile_pixels() >> 2) - r + px), u32((self.tile_pixels() >> 4) - r + py), u32(side), u32(side)});
}

// (0x00579840) The city's mark on the replay's map view at tile (tx, ty): the
// view's tile record for (tx, ty), its place wrapped (map_wrap_x, map_wrap_y)
// and scaled to the view, and a square of 2 * r + 1 white pixels (RGB555
// 0x7fff) around it on the territory's surface, copied to the drawn one where
// the territory shows. Unlike map_view_draw_city, the loops do not stop at
// the view's width and height and instead test each pixel against the
// territory surface's size.
void replay_mark_city(rc::Cpu& c, MapView self, int32_t tx, int32_t ty) {
	int32_t r = self.tile_pixels() >> 2;
	if (r < 1) r = 1;
	else if (r > 4) r = 4;
	const MapViewTile tile = record(c, self, tx, ty);
	if (!tile.addr) return;
	const Map map = the_map(c);
	const int32_t x = direct<map::wrap_x>(c, map, int32_t{tile.x()});
	const int32_t y = direct<map::wrap_y>(c, map, int32_t{tile.y()});
	// A record's place is on the map, which its wrap keeps, so the
	// original's path for one off it (0x005798c7 to 0x005798df, which leaves
	// tx and ty as the pixel) is left out: the lay-out gives every record
	// its own x below the map's width and y below its height (0x00578411,
	// 0x00578428).
	const int32_t px = x * self.width() / map.width(), py = y * self.height() / (map.height() - 1);
	const uint32_t territory = self.territory().addr;
	const auto size = [&](uint32_t slot) {
		const uint32_t jgl = jgl_of(c, territory);
		return jgl ? static_cast<int32_t>(call_virtual(c, jgl, slot)) : 0;
	};
	for (int32_t row = (self.tile_pixels() >> 4) - r + py; row <= (self.tile_pixels() >> 4) + py + r; ++row)
		for (int32_t col = (self.tile_pixels() >> 2) - r + px; col <= (self.tile_pixels() >> 2) + px + r; ++col) {
			if (col <= 0 || row <= 0) continue;
			if (col >= size(jgl_width) || row >= size(jgl_height)) continue;
			const uint32_t white = 0x80007fffu;
			const uint32_t jgl = jgl_of(c, territory);
			const uint32_t at = jgl ? call_virtual(c, jgl, jgl_pixel_at, {u32(col), u32(row)}) : 0;
			rc::wr16(c.mem, at, static_cast<uint16_t>(white));
		}
	if (self.shown() != territory) return;
	const int32_t side = 2 * r + 1;
	call_method(c, civ3_surface_copy_same_area, territory,
	            {self.drawn().addr, u32((self.tile_pixels() >> 2) - r + px), u32((self.tile_pixels() >> 4) - r + py), u32(side), u32(side)});
}

// (0x00579e20) Of each tile of the map (those of an even x + y), owned by
// a player (its territory 1 to 31): its pixels on the territory's surface
// in the owner's colour (map_view_tint_land).
void map_view_draw_territory(rc::Cpu& c, MapView self) {
	constexpr uint32_t depth = 0x14;
	const Map map = the_map(c);
	for (int32_t y = 0; y < map.height(); ++y)
		for (int32_t x = 0; x < map.width(); ++x) {
			if ((x + y) & 1) continue;
			const Tile tile = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index_of(map, x, y)));
			const uint8_t owner = static_cast<uint8_t>(tile.call_virtual(c, Tile::get_territory));
			if (owner == 0 || owner >= 0x20) continue;
			const uint32_t colour = method_at(c, depth, civ3_player_civ_color, civ3::player(c, owner).addr);
			method_at(c, depth, civ3_map_view_tint_land, self.addr, {self.territory().addr, record(c, self, x, y).addr, colour});
		}
}

} // namespace civ3::ui

CIV3_ADAPTER(map_view_update, civ3::ui::map_view_update);
CIV3_ADAPTER(map_view_redraw_tiles, civ3::ui::map_view_redraw_tiles);
CIV3_ADAPTER(map_view_refresh, civ3::ui::map_view_refresh);
CIV3_ADAPTER(map_view_click, civ3::ui::map_view_click);
CIV3_ADAPTER(map_view_lay_out, civ3::ui::map_view_lay_out);
CIV3_ADAPTER(map_view_make_surfaces, civ3::ui::map_view_make_surfaces);
CIV3_ADAPTER(map_view_tile_construct, civ3::ui::map_view_tile_construct);
CIV3_ADAPTER(map_view_draw_city, civ3::ui::map_view_draw_city);
CIV3_ADAPTER(replay_mark_city, civ3::ui::replay_mark_city);
CIV3_ADAPTER(map_view_draw_territory, civ3::ui::map_view_draw_territory);
