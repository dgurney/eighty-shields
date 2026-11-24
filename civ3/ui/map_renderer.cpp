// The map's renderer (civ3/include/civ3/ui/map_renderer.h): the slots that
// draw a tile's layers and the tiles.

#include "platform/guest_rect.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/paths.h"
#include "civ3/game/tile.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/prefs.h"
#include "civ3/engine/flc.h"

#include <bit>
#include <cstring>
#include <strings.h>
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_draw_line);
CIV3_HAND_WRITTEN(map_distance_sum);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(surface_set_transparent);
CIV3_HAND_WRITTEN(sprite_draw_scaled);
CIV3_HAND_WRITTEN(sprite_draw_shaded_scaled);
CIV3_HAND_WRITTEN(sprite_draw_blended);
CIV3_HAND_WRITTEN(sprite_draw_blended_scaled);
CIV3_HAND_WRITTEN(palette_construct);
CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(surface_fill_rect);
CIV3_HAND_WRITTEN(surface_copy_rects);
CIV3_HAND_WRITTEN(main_screen_draw_city_hud);
CIV3_HAND_WRITTEN(main_screen_draw_colony_labels);
CIV3_HAND_WRITTEN(city_draw_framed);
CIV3_HAND_WRITTEN(map_renderer_base_draw_layers);
CIV3_HAND_WRITTEN(map_renderer_base_forward);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_draw_filtered_scaled);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(surface_copy_same_rect);
CIV3_HAND_WRITTEN(main_screen_tile_to_point);
CIV3_HAND_WRITTEN(main_screen_tile_from_point);
CIV3_HAND_WRITTEN(city_controls_tile);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A sprite's bytes, in the arrays of the resources' sprites.
constexpr uint32_t sprite_size = 0x2c;
// The vector deleting destructor's flags for an array.
constexpr uint32_t delete_array = 3;

// The map's zoom (Map::zoomed_slot) and a tile's width and height on the
// screen by it, halved where it is zoomed out.
// With a depth, from below a frame whose locals the calls keep.
bool zoomed(rc::Cpu& c, uint32_t map, uint32_t depth = 0) {
	return static_cast<uint8_t>(virtual_at(c, depth, map, Map::zoomed_slot)) != 0;
}
int32_t tile_width(rc::Cpu& c, uint32_t map, uint32_t depth = 0) { return zoomed(c, map, depth) ? 0x40 : 0x80; }
int32_t tile_height(rc::Cpu& c, uint32_t map, uint32_t depth = 0) { return zoomed(c, map, depth) ? 0x20 : 0x40; }
int32_t tile_width(rc::Cpu& c, const Map& map, uint32_t depth = 0) { return tile_width(c, map.addr, depth); }
int32_t tile_height(rc::Cpu& c, const Map& map, uint32_t depth = 0) { return tile_height(c, map.addr, depth); }

// A coordinate wrapped where the map wraps that way, once.
int32_t wrap(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return v + size;
	return v >= size ? v - size : v;
}
int32_t wrap_x(const Map& map, int32_t x) { return wrap(x, map.width(), map.wrap_flags() & Map::wraps_x); }
int32_t wrap_y(const Map& map, int32_t y) { return wrap(y, map.height(), map.wrap_flags() & Map::wraps_y); }
bool on_map(const Map& map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }

uint32_t tile_xy(rc::Cpu& c, const Map& map, int32_t x, int32_t y) {
	return call_virtual(c, map.addr, Map::tile_xy_slot, {u32(x), u32(y)});
}

// Whether `player` has seen the tile at (x, y) of the game's map, by its
// index as the original inlines tile_at's: the bit of the player's id (its
// 0x1c, read as the original reads it) of the tile's 0x58; any tile for no
// player (0 and below).
bool seen(rc::Cpu& c, int32_t player, int32_t x, int32_t y, uint32_t depth) {
	if (player <= 0) return true;
	const Map map = the_map(c);
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
	const Tile t = direct_at<map::tile>(c, depth, map, index);
	return (rc::rd32(c.mem, t.addr + 0x58) & (1u << (civ3::player(c, u32(player)).id() & 31))) != 0;
}

// A diamond's four lines around the tile drawn at (px, py), as the
// originals compute them: the zoom asked anew for each of the line's
// sizes, of the game's map for the upper two and of the renderer's for the
// lower two.
void outline(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t px, int32_t py, uint32_t color) {
	const auto line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		method_at(c, 0, civ3_surface_draw_line, surface, {u32(x0), u32(y0), u32(x1), u32(y1), color});
	};
	const uint32_t game_map = globals::map, map = self.map().addr;
	{
		const int32_t w = tile_width(c, game_map), h = tile_height(c, game_map);
		line(px, py + h / 2, px + w / 2, py);
	}
	{
		const int32_t h = tile_height(c, game_map), w = tile_width(c, game_map), w2 = tile_width(c, game_map);
		line(px + w2 / 2, py, px + w, py + h / 2);
	}
	{
		const int32_t h = tile_height(c, map), w = tile_width(c, map), h2 = tile_height(c, map), w2 = tile_width(c, map);
		line(px + w2 / 2, py + h2, px + w, py + h / 2);
	}
	{
		const int32_t h = tile_height(c, map), w = tile_width(c, map), h2 = tile_height(c, map);
		line(px, py + h2 / 2, px + w / 2, py + h);
	}
}

} // namespace

void map_renderer_draw_tile(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py, uint32_t surface,
                            uint32_t neighbours, int32_t x, int32_t y, uint32_t layers) {
	layers &= (u32(x) + u32(y)) & 1 ? MapRenderer::odd_layers : MapRenderer::even_layers;
	const auto slot = [&](uint32_t s, std::initializer_list<uint32_t> args) { call_virtual(c, self.addr, s, args); };
	const uint32_t sx = u32(px), sy = u32(py), tx = u32(x), ty = u32(y), p = u32(player);
	if (layers & 0x1) slot(MapRenderer::terrain, {tx, ty, surface, sx, sy, neighbours});
	if (layers & 0x4010) slot(MapRenderer::mountains, {tx, ty, surface, sx, sy, layers});
	if (layers & 0x800) slot(MapRenderer::irrigation, {p, tx, ty, surface, sx, sy});
	if (layers & 0xe) slot(MapRenderer::rivers, {tx, ty, surface, sx, sy, layers});
	if (layers & 0x40) slot(MapRenderer::tnt, {tx, ty, surface, sx, sy});
	if (layers & 0x20) slot(MapRenderer::forests, {tx, ty, surface, sx, sy});
	if (layers & 0x60) {
		const uint32_t t = tile_xy(c, self.map(), x, y);
		if (static_cast<uint8_t>(call_virtual(c, t, Tile::is_landmark_slot)))
			slot(MapRenderer::landmark_terrain, {call_virtual(c, t, Tile::terrain_type_slot), surface, sx, sy});
	}
	if (layers & 0x200) slot(MapRenderer::territory, {tx, ty, surface, sx, sy});
	if (layers & 0x400) {
		slot(MapRenderer::roads, {p, tx, ty, surface, sx, sy});
		slot(MapRenderer::railroads, {p, tx, ty, surface, sx, sy});
	}
	if (layers & 0x80) slot(MapRenderer::buildings, {p, tx, ty, surface, sx, sy});
	if (layers & 0x8000) slot(MapRenderer::pollution, {p, tx, ty, surface, sx, sy});
	if (layers & 0x1000) slot(MapRenderer::resources, {p, tx, ty, surface, sx, sy});
	if (layers & 0x2000) slot(MapRenderer::city_and_victory, {p, tx, ty, surface, sx, sy});
	if (layers & 0x10000) slot(MapRenderer::layer_10000, {p, tx, ty, surface, sx, sy});
	if (layers & 0x100) {
		slot(MapRenderer::units, {p, surface, tx, ty, sx, sy});
		slot(MapRenderer::grid_outline, {surface, tx, ty, sx, sy});
		slot(MapRenderer::range_outline, {surface, tx, ty, sx, sy});
		slot(MapRenderer::fog, {p, surface, tx, ty, sx, sy});
	}
}

void map_renderer_draw_tiles(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py, uint32_t surface,
                             gaddr<int32_t> rect, int32_t x, int32_t y, uint32_t layers) {
	// The corners that the screen's tiles under the rectangle go into,
	// where the original's frame has them: the first's x and y, the last's.
	const uint32_t x0 = c.esp - 0xc, y0 = c.esp - 0x10, x1 = c.esp - 0x1c, y1 = c.esp - 0x14;
	constexpr uint32_t depth = 0x30;
	if (const uint32_t jgl = rc::rd32(c.mem, surface + 4)) virtual_at(c, depth, jgl, 0xc4);
	const MainScreen screen(c, globals::main_screen);
	const bool around = on_map(self.map(), x, y);
	if (around) {
		rc::wr32(c.mem, y1, u32(y + 1));
		rc::wr32(c.mem, y0, u32(y - 1));
		rc::wr32(c.mem, x0, u32(x - 1));
		rc::wr32(c.mem, x1, u32(y == self.map().height() - 1 ? x + 2 : x + 1));
	} else if (rect.addr) {
		const auto at = [&](uint32_t k) { return rc::rd32(c.mem, rect.addr + 4 * k); };
		method_at(c, depth, civ3_main_screen_tile_from_point, screen.addr, {at(0), at(1), x0, y0});
		method_at(c, depth, civ3_main_screen_tile_from_point, screen.addr, {at(2), at(3), x1, y1});
		method_at(c, depth, civ3_surface_set_clip, surface, {rect.addr});
	} else {
		rc::wr32(c.mem, y1, u32(screen.screen_tile_bottom()));
		rc::wr32(c.mem, y0, u32(screen.screen_tile_top()));
		rc::wr32(c.mem, x0, u32(screen.screen_tile_left()));
		rc::wr32(c.mem, x1, u32(screen.screen_tile_right()));
	}
	const auto rd = [&](uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); };
	for (int32_t ty = rd(y0); ty <= rd(y1); ++ty) {
		for (int32_t tx = rd(x0); tx <= rd(x1); ++tx) {
			const Map map = self.map();
			if (!on_map(map, wrap_x(map, tx), wrap_y(map, ty))) continue;
			uint32_t neighbours;
			int32_t sx, sy;
			if (around) {
				// Which neighbour of (x, y) the tile is, as the bits of a
				// tile's sides [guess].
				neighbours = tx < x ? 4 : 0xf;
				if (tx > x) neighbours &= 2;
				if (ty < y) neighbours &= 8;
				if (ty > y) neighbours &= 1;
				const int32_t w = tile_width(c, map, depth);
				sx = static_cast<int32_t>(u32(px) + u32(w / 2) * (u32(tx) - u32(x) - 1));
				const int32_t h = tile_height(c, map, depth);
				sy = static_cast<int32_t>(u32(py) + u32(h / 2) * (u32(ty) - u32(y) - 1));
			} else {
				const int32_t wx = wrap_x(map, tx), wy = wrap_y(map, ty);
				if (u32(wx + wy) & 1) {
					// The four neighbours on the tile's sides, each that the
					// player has seen.
					neighbours = 0;
					for (int32_t k = 0; k < 4; ++k) {
						const Map m = self.map();
						const int32_t nx = wrap_x(m, tx + k / 2 - (k & 1)), ny = wrap_y(m, ty + (k + 1) / 2 - 1);
						if (on_map(m, nx, ny)) neighbours |= u32(seen(c, player, nx, ny, depth)) << k;
					}
				} else {
					neighbours = seen(c, player, wx, wy, depth);
				}
				const int32_t w = tile_width(c, map, depth), cx = screen.scroll_x(), cy = screen.scroll_y();
				const int32_t w2 = tile_width(c, map, depth);
				sx = static_cast<int32_t>((u32(tx) - u32(screen.screen_tile_left()) - 1) * u32(w / 2) - u32(cx % (w2 / 2)));
				const int32_t h = tile_height(c, map, depth), h2 = tile_height(c, map, depth);
				sy = static_cast<int32_t>((u32(ty) - u32(screen.screen_tile_top()) - 1) * u32(h / 2) - u32(cy % (h2 / 2)));
			}
			const Map m = self.map();
			virtual_at(c, depth, self.addr, MapRenderer::tile,
			           {u32(player), u32(sx), u32(sy), surface, neighbours, u32(wrap_x(m, tx)), u32(wrap_y(m, ty)), layers});
		}
	}
}

void map_renderer_draw_terrain(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                               int32_t py, uint32_t neighbours) {
	// The generator of the polar caps' pictures, a local where the
	// original's frame has it, 4 below the return address.
	const Random rng(c, c.esp - 4);
	const auto map = [&] () -> civ3::Map { return self.map(); };
	const int32_t below = wrap_y(map(), y + 1);
	if (x >= 0 && x < map().width() && below >= 0 && below < map().height()) {
		const uint32_t art = call_virtual(c, tile_xy(c, map(), x, wrap_y(map(), y + 1)), Tile::get_art_slot);
		const uint32_t landmark =
		    static_cast<uint8_t>(call_virtual(c, tile_xy(c, map(), x, y), Tile::is_landmark_slot));
		call_virtual(c, self.addr, MapRenderer::terrain_images,
		             {u32(static_cast<int32_t>(art) >> 8), art & 0xff, surface, u32(px), u32(py), neighbours, landmark});
	}
	// The polar caps, on a map that does not wrap north to south and has
	// its flag 4: on its two top and two bottom rows, a picture of eight
	// drawn by a generator seeded by the tile's index and the map's seed.
	const uint32_t flags = map().wrap_flags();
	if (flags & Map::wraps_y || !(flags & 4)) return;
	const uint32_t index = (u32(map().width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
	rng.state() = index * 21031 + u32(map().seed());
	const int32_t r = direct_at<random::draw>(c, 4, rng, 8u) & 0xffff;
	if (y >= 0 && y < 2) {
		const int32_t h = tile_height(c, map().addr), w = tile_width(c, map().addr);
		call_virtual(c, self.addr, MapRenderer::polar_icecaps,
		             {u32(r + (y == 1 ? 8 : 0)), surface, u32(px - w / 2), u32(py - h / 2)});
		return;
	}
	const int32_t height = map().height();
	if (y < height - 2 || y >= height) return;
	const int32_t h = tile_height(c, map().addr), w = tile_width(c, map().addr);
	call_virtual(c, self.addr, MapRenderer::polar_icecaps,
	             {u32(r + 0x10 + (y == height - 2 ? 8 : 0)), surface, u32(px - w / 2), u32(py + h / 2)});
}

void map_renderer_draw_forests(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                               int32_t py) {
	// The generator of the pictures, 0xc below the return address, where
	// the original's frame has it; the calls go below the frame.
	constexpr uint32_t depth = 0x20;
	const Random rng(c, c.esp - 0xc);
	const auto at = [&](int32_t tx, int32_t ty) {
		return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(tx), u32(ty)});
	};
	const auto terrain = [&](uint32_t t) { return static_cast<int32_t>(virtual_at(c, depth, t, Tile::terrain_type_slot)); };
	const auto base = [&](uint32_t t) { return static_cast<int32_t>(virtual_at(c, depth, t, Tile::base_terrain_slot)); };
	const uint32_t t = at(x, y);
	if (terrain(t) != Tile::forest && terrain(t) != Tile::jungle && terrain(t) != Tile::marsh) return;
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 1313 + u32(map.seed());
	}
	for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	// The small pictures where a diagonal neighbour is coast, or one of the
	// two to the east and the north is hills, a volcano or mountains.
	bool small = false;
	for (int32_t k = 0; k < 4; ++k) {
		const Map map = self.map();
		const int32_t nx = wrap_x(map, x + 1 - 2 * (k / 2)), ny = wrap_y(map, y - 1 + ((k + 1) & 2));
		if (!on_map(map, nx, ny)) continue;
		if (terrain(at(nx, ny)) == Tile::coast) small = true;
		if ((k == 0 || k == 3) && (terrain(at(nx, ny)) == Tile::hills || terrain(at(nx, ny)) == Tile::volcano ||
		                           terrain(at(nx, ny)) == Tile::mountains))
			small = true;
	}
	// The pictures' kind by the base terrain: plains 1, tundra 2, grassland,
	// marsh and volcano 0; desert and the rest the original's py, which its
	// frame holds where the variable would be.
	int32_t kind;
	switch (base(t)) {
	case Tile::plains: kind = 1; break;
	case Tile::tundra: kind = 2; break;
	case Tile::grassland: kind = 0; break;
	case Tile::desert: kind = py; break;
	default: kind = base(t) == Tile::volcano || base(t) == Tile::marsh ? 0 : py; break;
	}
	const auto draw = [&](uint32_t slot, uint32_t pictures, bool with_landmark) {
		const uint32_t landmark = with_landmark ? static_cast<uint8_t>(virtual_at(c, depth, t, Tile::is_landmark_slot)) : 0;
		const auto picture = u32(direct_at<random::draw>(c, depth, rng, pictures) & 0xffff);
		if (with_landmark)
			virtual_at(c, depth, self.addr, slot, {u32(kind), picture, surface, u32(px), u32(py - 12), landmark});
		else
			virtual_at(c, depth, self.addr, slot, {u32(kind), picture, surface, u32(px), u32(py - 12)});
	};
	if (terrain(t) == Tile::forest) {
		if (static_cast<uint8_t>(virtual_at(c, depth, t, Tile::is_pine_forest_slot)))
			draw(MapRenderer::forests_pines, 12, true);
		else if (small)
			draw(MapRenderer::forests_small, 10, true);
		else
			draw(MapRenderer::forests_large, 8, true);
	} else if (terrain(t) == Tile::jungle) {
		if (small)
			draw(MapRenderer::jungles_small, 12, false);
		else
			draw(MapRenderer::jungles_large, 8, false);
	} else if (terrain(t) == Tile::marsh) {
		if (small)
			draw(MapRenderer::marsh_small, 10, false);
		else
			draw(MapRenderer::marsh_large, 8, false);
	}
}

namespace {

// The midpoints' pattern that leaves some diagonal neighbours unjoined:
// the k-th neighbour's midpoint with the tile, by k.
bool unjoined(int32_t k, int32_t mx, int32_t my) {
	if (k == 1 || k == 2) return (3 * mx - my) % 7 == 0 || (mx + 2 * my) % 5 == 0 || (7 * mx + my) % 11 == 0;
	return (3 * mx - my) % 5 == 0 || (mx - 2 * my) % 5 == 0;
}

} // namespace

void map_renderer_draw_mountains(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                                 int32_t py, uint32_t layers) {
	// The generator and the corners, where the original's frame has them;
	// the calls go below the frame.
	constexpr uint32_t depth = 0x24;
	const Random rng(c, c.esp - 0xc);
	const auto at = [&](int32_t tx, int32_t ty) {
		return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(tx), u32(ty)});
	};
	const auto terrain = [&](uint32_t t) { return static_cast<int32_t>(virtual_at(c, depth, t, Tile::terrain_type_slot)); };
	const auto high = [&](int32_t tx, int32_t ty) {
		return terrain(at(tx, ty)) == Tile::mountains || terrain(at(tx, ty)) == Tile::hills ||
		       terrain(at(tx, ty)) == Tile::volcano;
	};
	if (!high(x, y)) return;
	// The corners joined to its high diagonal neighbours.
	uint32_t corners = 0;
	for (int32_t k = 0; k < 4; ++k) {
		const Map map = self.map();
		const int32_t nx = wrap_x(map, x + 2 * (k & 1) - 1), ny = wrap_y(map, y + 2 * (k / 2) - 1);
		if (!on_map(map, nx, ny) || !high(nx, ny) || unjoined(k, (x + nx) / 2, (ny + y) / 2)) continue;
		corners |= 1u << k;
	}
	// The pictures' kind: snow-capped mountains 3; else by the diagonal
	// neighbours, 0 where one is other than forest, jungle or high, or none
	// is forest or jungle, 1 for more forests, 2 for more jungles, and a
	// draw of the generator seeded from the tile on a tie.
	int32_t kind;
	if (terrain(at(x, y)) == Tile::mountains &&
	    static_cast<uint8_t>(virtual_at(c, depth, at(x, y), Tile::is_snowcapped_slot))) {
		kind = 3;
	} else {
		{
			const Map map = self.map();
			const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
			rng.state() = index * 121472 + u32(map.seed());
		}
		for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
		bool other = false;
		int32_t forests = 0, jungles = 0;
		for (int32_t k = 0; k < 4; ++k) {
			const Map map = self.map();
			const int32_t nx = wrap_x(map, x + 1 - 2 * (k / 2)), ny = wrap_y(map, y - 1 + ((k + 1) & 2));
			if (!on_map(map, nx, ny)) continue;
			const uint32_t t = at(nx, ny);
			if (terrain(t) == Tile::forest)
				++forests;
			else if (terrain(t) == Tile::jungle)
				++jungles;
			else if (terrain(t) != Tile::hills && terrain(t) != Tile::volcano && terrain(t) != Tile::mountains)
				other = true;
		}
		if (other || (!forests && !jungles))
			kind = 0;
		else if (forests > jungles)
			kind = 1;
		else if (forests < jungles)
			kind = 2;
		else
			kind = (direct_at<random::draw>(c, depth, rng, 2u) & 0xffff) ? 2 : 1;
	}
	const uint32_t t = at(x, y);
	// The picture raised by a part of a tile's height, less where zoomed out.
	const auto draw = [&](uint32_t slot, int32_t raise, int32_t zoomed_raise) {
		const int32_t up = zoomed(c, self.map().addr) ? zoomed_raise : raise;
		const uint32_t landmark = static_cast<uint8_t>(virtual_at(c, depth, t, Tile::is_landmark_slot));
		virtual_at(c, depth, self.addr, slot, {u32(kind), corners, surface, u32(px), u32(py - up), landmark});
	};
	if (layers & 0x10 && terrain(t) == Tile::mountains) {
		draw(MapRenderer::mountains_picture, 24, 12);
	} else if (layers & 0x4000 && terrain(t) == Tile::hills) {
		draw(MapRenderer::hills, 8, 4);
	} else if (layers & 0x10 && terrain(t) == Tile::volcano) {
		// The volcano keeps its corners in the tile [guess: for its smoke].
		rc::wr32(c.mem, t + 0x38, corners);
		const int32_t up = zoomed(c, self.map().addr) ? 12 : 24;
		virtual_at(c, depth, self.addr, MapRenderer::volcano_slot, {u32(kind), corners, surface, u32(px), u32(py - up)});
	}
}

void map_renderer_draw_rivers(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                              int32_t py, uint32_t layers) {
	// The generator, where the original's frame has it; the calls go below
	// the frame.
	constexpr uint32_t depth = 0x24;
	const Random rng(c, c.esp - 8);
	const auto at = [&](int32_t tx, int32_t ty) {
		return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(tx), u32(ty)});
	};
	const auto ask = [&](uint32_t t, uint32_t slot) { return virtual_at(c, depth, t, slot); };
	const auto ask0 = [&](uint32_t t, uint32_t slot) { return static_cast<uint8_t>(virtual_at(c, depth, t, slot, {0})) != 0; };
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * (u32(y) - 1) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 0x845fed + u32(map.seed());
	}
	for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	int32_t variant = direct_at<random::draw>(c, depth, rng, 2u) & 0xffff;
	// The rivers of the four neighbours on its sides that run into the
	// tile, and of those the flood plains'; whether one has what a river
	// runs under (`blocked` [guess]: a city, a building, an improvement of
	// the tile's, a camp, a hut, or by some rivers mountains); whether one
	// is coast; and the features' bits 24 to 27 of their sides.
	uint32_t rivers = 0, floods = 0;
	bool blocked = false, coast = false, features = false;
	// What a river runs under on the neighbour (tx, ty).
	const auto under = [&](int32_t tx, int32_t ty, bool second_barricade) {
		bool b = ask0(at(tx, ty), Tile::has_airfield_slot);
		b |= ask0(at(tx, ty), Tile::has_radar_slot);
		b |= ask0(at(tx, ty), Tile::has_outpost);
		b |= ask0(at(tx, ty), Tile::has_fortress_slot);
		b |= ask0(at(tx, ty), Tile::has_barricade);
		b |= ask0(at(tx, ty), Tile::has_goody_hut_slot);
		b |= ask0(at(tx, ty), Tile::has_camp_slot);
		if (second_barricade) b |= ask0(at(tx, ty), Tile::has_barricade);
		b |= ask(at(tx, ty), Tile::get_unknown_24_slot) != 0;
		return b;
	};
	const auto city_or_colony = [&](int32_t tx, int32_t ty) {
		const bool city = direct_at<tile::has_city>(c, depth, Tile(c, at(tx, ty)));
		return direct_at<tile::has_colony>(c, depth, Tile(c, at(tx, ty))) || city;
	};
	const auto high = [&](int32_t tx, int32_t ty) {
		const auto t = static_cast<int32_t>(ask(at(tx, ty), Tile::terrain_type_slot));
		return t == Tile::mountains || t == Tile::volcano;
	};
	const auto river_bits = [&](int32_t tx, int32_t ty) { return static_cast<uint8_t>(ask(at(tx, ty), Tile::get_rivers_slot)); };
	const auto flood = [&](int32_t tx, int32_t ty) { return ask(at(tx, ty), Tile::terrain_type_slot) == Tile::flood_plain; };
	const auto coastal = [&](int32_t tx, int32_t ty) { return ask(at(tx, ty), Tile::base_terrain_slot) == Tile::coast; };
	const auto feature = [&](int32_t tx, int32_t ty, uint32_t bit) { return (ask(at(tx, ty), Tile::get_features_slot) >> bit & 1) != 0; };
	const Map map = self.map();
	// North (x, y - 1).
	if (int32_t tx = wrap_x(map, x), ty = wrap_y(map, y - 1); on_map(map, tx, ty)) {
		const bool f = flood(tx, ty);
		if (river_bits(tx, ty) & 0x08) {
			rivers = 2;
			if (f) floods = 2;
		}
		if (river_bits(tx, ty) & 0x20) {
			rivers |= 1;
			if (f) floods |= 1;
		}
		blocked = city_or_colony(tx, ty);
		blocked |= under(tx, ty, true);
		features = feature(tx, ty, 27);
	}
	// West (x - 1, y): its flood plain's bit 1 lost [the original sets its
	// flag instead of the mask's bit].
	if (int32_t tx = wrap_x(self.map(), x - 1), ty = wrap_y(self.map(), y); on_map(self.map(), tx, ty)) {
		const bool f = flood(tx, ty);
		if (river_bits(tx, ty) & 0x02) {
			rivers |= 1;
			blocked |= high(tx, ty);
		}
		if (river_bits(tx, ty) & 0x08) {
			rivers |= 4;
			if (f) floods |= 4;
		}
		blocked |= city_or_colony(tx, ty);
		blocked |= under(tx, ty, false);
		coast |= coastal(tx, ty);
		features |= feature(tx, ty, 26);
	}
	// East (x + 1, y).
	if (int32_t tx = wrap_x(self.map(), x + 1), ty = wrap_y(self.map(), y); on_map(self.map(), tx, ty)) {
		const bool f = flood(tx, ty);
		if (river_bits(tx, ty) & 0x20) {
			rivers |= 8;
			if (f) floods |= 8;
		}
		if (river_bits(tx, ty) & 0x80) {
			rivers |= 2;
			if (f) floods |= 2;
			blocked |= high(tx, ty);
		}
		blocked |= city_or_colony(tx, ty);
		blocked |= under(tx, ty, false);
		coast |= coastal(tx, ty);
		features |= feature(tx, ty, 25);
	}
	// South (x, y + 1).
	if (int32_t tx = wrap_x(self.map(), x), ty = wrap_y(self.map(), y + 1); on_map(self.map(), tx, ty)) {
		const bool f = flood(tx, ty);
		if (river_bits(tx, ty) & 0x02) {
			rivers |= 8;
			if (f) floods |= 8;
		}
		if (river_bits(tx, ty) & 0x80) {
			rivers |= 4;
			if (f) floods |= 4;
		}
		// Mountains, a volcano (asked apart) or a city.
		const bool here = ask(at(tx, ty), Tile::terrain_type_slot) == Tile::mountains ||
		                  ask(at(tx, ty), Tile::terrain_type_slot) == Tile::volcano ||
		                  direct_at<tile::has_city>(c, depth, Tile(c, at(tx, ty)));
		blocked |= direct_at<tile::has_colony>(c, depth, Tile(c, at(tx, ty))) || here;
		blocked |= under(tx, ty, false);
		coast |= coastal(tx, ty);
		features |= feature(tx, ty, 24);
	}
	if (floods) {
		if (layers & 0x8) virtual_at(c, depth, self.addr, MapRenderer::flood_plains_slot, {floods, surface, u32(px), u32(py)});
		variant = 0;
	}
	// A river's end (one side only) is its mouth where no neighbour is coast.
	const uint32_t picture = std::popcount(rivers) == 1 ? !coast : u32(variant);
	if (!rivers && !features) return;
	if ((layers & 0x2 && !blocked) || (layers & 0x4 && blocked))
		virtual_at(c, depth, self.addr, MapRenderer::rivers_picture_slot, {rivers, picture, surface, u32(px), u32(py)});
}


namespace {

// The map's art (slot 72): each file of the terrain's, its name's place in
// the exe (in one of its three tables of names, or after the names'
// first, art_names), the renderer's
// copy of the name it last read, what more the file needs, and its runs of
// sprites.
enum class Special : uint8_t { none, fog, territory };
enum class Files : uint8_t { terrain, rivers, low_terrain, names };
struct Art {
	Files files;
	uint32_t name, loaded;
	Special special;
	uint32_t runs;
	// Where the name read is kept, where not at `loaded`: the original
	// keeps one file's at another's, so that both are read every time.
	uint32_t kept = 0;
};
// A run of sprites cut from the picture, row by row: the first's place in
// the renderer, its corner in the picture, their size, how many across and
// down, and the step in the renderer from one to the next across and down.
struct Run {
	uint32_t sprite;
	int32_t x, y, w, h, cols, rows;
	uint32_t col_step, row_step;
};
constexpr Art arts[] = {
	{Files::terrain, 0x0, 0x3570, Special::none, 1},
	{Files::terrain, 0x104, 0x3674, Special::none, 1},
	{Files::terrain, 0x208, 0x3778, Special::none, 1},
	{Files::terrain, 0x30c, 0x387c, Special::none, 1},
	{Files::terrain, 0x410, 0x3980, Special::none, 1},
	{Files::terrain, 0x514, 0x3a84, Special::none, 1},
	{Files::terrain, 0x618, 0x3b88, Special::none, 1},
	{Files::terrain, 0x71c, 0x3c8c, Special::none, 1},
	{Files::terrain, 0x820, 0x3d90, Special::none, 1},
	{Files::low_terrain, 0x0, 0x1a04, Special::none, 1},
	{Files::low_terrain, 0x104, 0x1b08, Special::none, 1},
	{Files::low_terrain, 0x208, 0x1c0c, Special::none, 1},
	{Files::low_terrain, 0x30c, 0x1d10, Special::none, 1},
	{Files::low_terrain, 0x410, 0x1e14, Special::none, 1},
	{Files::low_terrain, 0x514, 0x1f18, Special::none, 1},
	{Files::low_terrain, 0x618, 0x201c, Special::none, 1},
	{Files::low_terrain, 0x71c, 0x2120, Special::none, 1},
	{Files::low_terrain, 0x820, 0x2224, Special::none, 1},
	{Files::names, 0x4a4, 0x283c, Special::none, 1},
	{Files::names, 0x48c, 0xbcc, Special::none, 1},
	{Files::names, 0x46c, 0xcd0, Special::none, 1},
	{Files::names, 0x450, 0xdd4, Special::none, 1},
	{Files::names, 0x438, 0x16f8, Special::none, 1},
	{Files::names, 0x41c, 0x6b8, Special::fog, 1},
	{Files::names, 0x400, 0x5b4, Special::none, 1},
	{Files::rivers, 0x0, 0x3368, Special::none, 1},
	{Files::rivers, 0x104, 0x346c, Special::none, 1},
	{Files::names, 0x3e4, 0x3160, Special::none, 1},
	{Files::names, 0x3c0, 0xed8, Special::none, 1},
	{Files::names, 0x39c, 0x10e0, Special::none, 1},
	{Files::names, 0x380, 0xfdc, Special::none, 1},
	{Files::names, 0x35c, 0x11e4, Special::none, 1},
	{Files::names, 0x340, 0x242c, Special::none, 1},
	{Files::names, 0x31c, 0x2530, Special::none, 1},
	{Files::names, 0x2f8, 0x2634, Special::none, 1},
	{Files::names, 0x2d8, 0x2738, Special::none, 1},
	{Files::names, 0x2c0, 0x2328, Special::none, 3, 0x7bc},
	{Files::names, 0x2a4, 0x17fc, Special::none, 1},
	{Files::names, 0x288, 0x12e8, Special::none, 1},
	{Files::names, 0x264, 0x13ec, Special::none, 1},
	{Files::names, 0x240, 0x14f0, Special::none, 1},
	{Files::names, 0x220, 0x15f4, Special::none, 1},
	{Files::names, 0x208, 0x2c4c, Special::none, 1},
	{Files::names, 0x1ec, 0x2b48, Special::none, 1},
	{Files::names, 0x1d0, 0x2e54, Special::territory, 1},
	{Files::names, 0x1b4, 0x1900, Special::none, 4},
	{Files::names, 0x190, 0x7bc, Special::none, 6},
	{Files::names, 0x170, 0x8c0, Special::none, 3},
	{Files::names, 0x150, 0x9c4, Special::none, 3},
	{Files::names, 0x12c, 0x3264, Special::none, 1},
	{Files::names, 0x118, 0x2f58, Special::none, 3},
	{Files::names, 0xfc, 0xac8, Special::none, 2},
	{Files::names, 0xd8, 0x2d50, Special::none, 4},
	{Files::names, 0xbc, 0x2940, Special::none, 1},
	{Files::names, 0xa4, 0x2a44, Special::none, 1},
	{Files::names, 0x7c, 0x3ac, Special::none, 3},
	{Files::names, 0x4c, 0x4b0, Special::none, 3},
	{Files::names, 0x30, 0x305c, Special::none, 1},
};
constexpr Run runs[] = {
	{0x102d0, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x110bc, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x11ea8, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x12c94, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x13a80, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x1486c, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x15658, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x16444, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x17230, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x191a4, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x19f90, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x1ad7c, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x1bb68, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x1c954, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x1d740, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x1e52c, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x1f318, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x20104, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x4fe4, 0, 0, 128, 64, 8, 4, 0x2c, 0x160},
	{0xfa90, 0, 0, 128, 72, 4, 4, 0x2c, 0xb0},
	{0xfd50, 0, 0, 128, 72, 4, 4, 0x2c, 0xb0},
	{0x10010, 0, 0, 128, 72, 4, 4, 0x2c, 0xb0},
	{0x18ee4, 0, 0, 128, 72, 4, 4, 0x2c, 0xb0},
	{0x41f8, 0, 0, 128, 64, 9, 9, 0x2c, 0x18c},
	{0x3f38, 0, 0, 128, 64, 4, 4, 0x2c, 0xb0},
	{0x1801c, 0, 0, 128, 64, 4, 4, 0x58, 0x160},
	{0x18048, 0, 0, 128, 64, 4, 4, 0x58, 0x160},
	{0xc154, 0, 0, 128, 64, 4, 1, 0x2c, 0x0},
	{0xe120, 0, 0, 128, 64, 4, 4, 0x2c, 0xb0},
	{0xe3e0, 0, 0, 128, 64, 4, 4, 0x2c, 0xb0},
	{0xe6a0, 0, 0, 128, 64, 4, 4, 0x2c, 0xb0},
	{0xe960, 0, 0, 128, 64, 4, 4, 0x2c, 0xb0},
	{0xc6a8, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0xc968, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0xcc28, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0xcee8, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0xc338, 0, 0, 128, 88, 4, 3, 0x2c, 0xb0}, {0xc548, 512, 176, 128, 88, 1, 1, 0x0, 0x0}, {0xc574, 0, 264, 128, 88, 5, 1, 0x2c, 0x0},
	{0x186fc, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0xef90, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0xf250, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0xf510, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0xf7d0, 0, 0, 128, 88, 4, 4, 0x2c, 0xb0},
	{0x8424, 0, 0, 128, 64, 16, 16, 0x2c, 0x2c0},
	{0x5564, 0, 0, 128, 64, 16, 17, 0x2c, 0x2c0},
	{0x1859c, 0, 0, 128, 72, 2, 4, 0x2c, 0x58},
	{0x189bc, 0, 0, 128, 88, 4, 3, 0x2c, 0xb0}, {0x18bcc, 512, 176, 128, 88, 2, 1, 0x2c, 0x0}, {0x18c24, 0, 264, 128, 88, 6, 2, 0x2c, 0xb0}, {0x18ddc, 0, 440, 128, 88, 6, 1, 0x2c, 0x0},
	{0xec20, 0, 0, 128, 88, 4, 3, 0x2c, 0xb0}, {0xee30, 512, 176, 128, 88, 2, 1, 0x2c, 0x0}, {0xee88, 0, 264, 128, 88, 6, 1, 0x2c, 0x0}, {0xd1a8, 0, 352, 128, 88, 4, 2, 0x2c, 0xb0}, {0xd5c8, 0, 528, 128, 88, 5, 2, 0x2c, 0xdc}, {0xdaf0, 0, 704, 128, 88, 6, 2, 0x2c, 0x108},
	{0xd308, 0, 352, 128, 88, 4, 2, 0x2c, 0xb0}, {0xd780, 0, 528, 128, 88, 5, 2, 0x2c, 0xdc}, {0xdd00, 0, 704, 128, 88, 6, 2, 0x2c, 0x108},
	{0xd468, 0, 352, 128, 88, 4, 2, 0x2c, 0xb0}, {0xd938, 0, 528, 128, 88, 5, 2, 0x2c, 0xdc}, {0xdf10, 0, 704, 128, 88, 6, 2, 0x2c, 0x108},
	{0xc204, 0, 0, 128, 64, 1, 7, 0x0, 0x2c},
	{0xbf44, 0, 0, 128, 64, 3, 3, 0x2c, 0x84}, {0xbe3c, 0, 192, 128, 64, 3, 2, 0x2c, 0x294}, {0xbec0, 0, 320, 128, 64, 3, 1, 0x2c, 0x0},
	{0xb2e4, 0, 0, 128, 64, 3, 2, 0x2c, 0x84}, {0xb3ec, 0, 128, 128, 64, 2, 1, 0x2c, 0x0},
	{0xb184, 0, 0, 128, 64, 1, 4, 0x0, 0x2c}, {0xb0d4, 128, 0, 128, 64, 1, 4, 0x0, 0x2c}, {0x3eb4, 256, 0, 128, 64, 1, 2, 0x0, 0x2c}, {0xb234, 384, 0, 128, 64, 1, 4, 0x0, 0x2c},
	{0xb54c, 0, 0, 128, 64, 5, 5, 0x2c, 0xdc},
	{0xb998, 0, 0, 128, 64, 5, 5, 0x2c, 0xdc},
	{0xb024, 0, 0, 128, 64, 2, 1, 0x2c, 0x0}, {0xb444, 0, 64, 128, 128, 3, 1, 0x2c, 0x0}, {0xbde4, 0, 192, 128, 128, 1, 1, 0x0, 0x0},
	{0xb07c, 0, 0, 128, 64, 2, 1, 0x2c, 0x0}, {0xb4c8, 0, 64, 128, 128, 3, 1, 0x2c, 0x0}, {0xbe10, 0, 192, 128, 128, 1, 1, 0x0, 0x0},
	{0x3f0c, 0, 0, 128, 64, 1, 1, 0x0, 0x0},
};

} // namespace

void map_renderer_load_images(rc::Cpu& c, MapRenderer self) {
	// The picture's surface, where the original's frame has it; the calls go
	// below the frame.
	constexpr uint32_t depth = 0x2ec;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const auto read = [&](uint32_t path) { return method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 2}); };
	const auto resolve = [&](uint32_t file) {
		return direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(file), true).addr;
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		method_at(c, depth, civ3_sprite_from_surface, sprite, {surface, u32(x), u32(y), u32(w), u32(h), 1, 1});
	};
	const Run* run = runs;
	for (const Art& art : arts) {
		const uint32_t base = art.files == Files::terrain ? globals::art_terrain_files
		                    : art.files == Files::rivers ? globals::art_river_files
		                    : art.files == Files::low_terrain ? globals::art_low_terrain_files : globals::art_names;
		const uint32_t file = base + art.name;
		const uint32_t path = resolve(file);
		const uint32_t loaded = self.addr + art.loaded;
		// A file the renderer has read last keeps its sprites.
		if (!strcasecmp(ptr(c, path), ptr(c, loaded))) {
			run += art.runs;
			continue;
		}
		civ3::guest_copy(c, art.kept ? self.addr + art.kept : loaded, path, std::strlen(ptr(c, path)) + 1);
		const uint32_t result = read(path);
		if (art.special == Special::fog) {
			// The fog's picture is the exe's own, copied over the file's
			// pixels (0xa2000 bytes).
			const uint32_t jgl = Surface(c, surface).jgl_surface();
			const uint32_t pixels = jgl ? virtual_at(c, depth, jgl, 0x10) : result;
			civ3::guest_copy(c, pixels, globals::fog_pixels, 0x28800 * 4);
		} else if (art.special == Special::territory) {
			// Its first two colours transparent [guess].
			method_at(c, depth, civ3_surface_set_transparent, surface, {0, 0xff});
			method_at(c, depth, civ3_surface_set_transparent, surface, {1, 0xff});
		}
		for (uint32_t k = 0; k < art.runs; ++k, ++run)
			for (int32_t r = 0; r < run->rows; ++r)
				for (int32_t col = 0; col < run->cols; ++col)
					cut(self.addr + run->sprite + u32(r) * run->row_step + u32(col) * run->col_step, run->x + col * run->w,
					    run->y + r * run->h, run->w, run->h);
	}
	// The resources' sprites anew, where the scenario has goods: cells of 49
	// pixels a 50 apart, as many as the pictures hold, in arrays of the
	// heap, the old ones deleted.
	for (Field<uint32_t> sprites : {self.resource_sprites(), self.resource_shadow_sprites()}) {
		if (const uint32_t old = sprites) {
			virtual_at(c, depth, old, 0, {delete_array});
			sprites = 0;
		}
	}
	if (Field<int32_t>(c.mem, globals::scenario_good_count)) {
		// The shadows take the pictures' count of cells.
		read(resolve(globals::art_names + 0x1c));
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		const int32_t cols = static_cast<int32_t>(jgl ? virtual_at(c, depth, jgl, 0xd8) : 0) / 50;
		const uint32_t jgl2 = Surface(c, surface).jgl_surface();
		const int32_t rows = static_cast<int32_t>(jgl2 ? virtual_at(c, depth, jgl2, 0xdc) : 0) / 50;
		const auto cells = [&](Field<uint32_t> at) {
			if (!cols || !rows) return;
			const uint32_t count = u32(cols) * u32(rows);
			const uint32_t block = direct_at<crt::operator_new>(c, depth, count * sprite_size + 4).addr;
			uint32_t sprites = 0;
			if (block) {
				rc::wr32(c.mem, block, count);
				sprites = block + 4;
				direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(sprites), sprite_size,
				                                               static_cast<int32_t>(count), entries::sprite_construct,
				                                               entries::sprite_destruct);
			}
			at = sprites;
			for (int32_t r = 0; r < rows; ++r)
				for (int32_t col = 0; col < cols; ++col)
					cut(at + (u32(r) * u32(cols) + u32(col)) * sprite_size, 1 + 50 * col, 1 + 50 * r, 0x31, 0x31);
		};
		cells(self.resource_sprites());
		read(resolve(globals::art_names));
		cells(self.resource_shadow_sprites());
	}
	method_at(c, depth, civ3_surface_release, surface);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void map_renderer_draw_irrigation(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                  int32_t px, int32_t py) {
	const auto irrigated = [&](int32_t tx, int32_t ty) {
		return static_cast<uint8_t>(call_virtual(c, tile_xy(c, self.map(), tx, ty), Tile::has_irrigation_slot, {u32(player)})) != 0;
	};
	if (!irrigated(x, y)) return;
	uint32_t corners = 0;
	for (int32_t k = 0; k < 4; ++k) {
		const Map map = self.map();
		const int32_t nx = wrap_x(map, x + 2 * (k & 1) - 1), ny = wrap_y(map, y + 2 * (k / 2) - 1);
		if (!on_map(map, nx, ny) || !irrigated(nx, ny)) continue;
		if (unjoined(k, (nx + x) / 2, (ny + y) / 2)) continue;
		corners |= 1u << k;
	}
	const uint32_t t = tile_xy(c, self.map(), x, y);
	call_virtual(c, self.addr, MapRenderer::irrigation_picture,
	             {call_virtual(c, t, Tile::base_terrain_slot), corners, surface, u32(px), u32(py)});
}

void map_renderer_draw_grid(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t, int32_t, int32_t px,
                            int32_t py) {
	if (!self.grid() && (static_cast<uint8_t>(call(c, civ3_is_multiplayer)) || !Field<uint8_t>(c.mem, globals::tutorial_on)))
		return;
	outline(c, self, surface, px, py, self.grid_color());
}

void map_renderer_draw_range(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t x, int32_t y, int32_t px,
                             int32_t py) {
	if (!self.range_shown()) return;
	const int32_t range = self.range();
	if (static_cast<int32_t>(call_method(c, civ3_map_distance_sum, globals::map,
	                                     {u32(self.range_x()), u32(self.range_y()), u32(x), u32(y)})) > range)
		return;
	outline(c, self, surface, px, py, self.range_color());
}

uint32_t map_renderer_resource_sprite(rc::Cpu&, MapRenderer self, int32_t icon, bool shadow) {
	const uint32_t sprites = shadow ? self.resource_shadow_sprites() : self.resource_sprites();
	return sprites + u32(icon) * sprite_size;
}

// The pictures' first, each array through its first sprite's vector
// deleting destructor.
void map_renderer_free_resource_sprites(rc::Cpu& c, MapRenderer self) {
	for (Field<uint32_t> sprites : {self.resource_sprites(), self.resource_shadow_sprites()}) {
		if (const uint32_t array = sprites) {
			call_virtual(c, array, 0, {delete_array});
			sprites = 0;
		}
	}
}

// The base's destructor: its surface's, which it is (a jump to it).
void map_renderer_base_destruct(rc::Cpu& c, MapRenderer self) { call_method(c, civ3_surface_destruct, self.addr); }

void map_renderer_base_toggle(rc::Cpu&, MapRenderer self) { self.grid() = self.grid() ^ 1; }

MapRenderer map_renderer_base_delete(rc::Cpu& c, MapRenderer self, uint32_t flags) {
	method_at(c, 4, civ3_map_renderer_base_destruct, self.addr);
	if (flags & 1) direct_at<crt::operator_delete>(c, 4, gaddr<void>(self.addr));
	return self;
}

// A surface with the base's vtable, no grid nor range shown, both colours
// none (-1), no tile to show the range around and no map.
MapRenderer map_renderer_base_construct(rc::Cpu& c, MapRenderer self) {
	call_method(c, civ3_surface_construct, self.addr);
	self.vtable() = globals::map_renderer_base_vtable;
	self.grid() = 0;
	self.range_shown() = 0;
	self.grid_color() = 0xffffffffu;
	self.unknown_2c4() = 1;
	self.range_color() = 0xffffffffu;
	self.unknown_2cc() = 1;
	self.range() = 0;
	self.range_x() = -1;
	self.range_y() = -1;
	self.flags() = 0x1ae80;
	self.map_at() = 0;
	return self;
}

namespace {

// The renderer's pictures: the sprite `index` of the cut at `base`, and one
// drawn scaled by map_zoomed, `depth` below the caller's entry.
uint32_t sprite_at(MapRenderer self, uint32_t base, int32_t index) { return self.addr + base + u32(index) * sprite_size; }
uint32_t scale(rc::Cpu& c) { return rc::rd8(c.mem, globals::map_zoomed) ? 2 : 1; }
void draw(rc::Cpu& c, uint32_t depth, uint32_t sprite, uint32_t surface, int32_t px, int32_t py) {
	method_at(c, depth, civ3_sprite_draw_scaled, sprite, {surface, u32(px), u32(py), 1, 1, scale(c), 0});
}
void draw_shaded(rc::Cpu& c, uint32_t depth, uint32_t sprite, uint32_t surface, int32_t px, int32_t py) {
	method_at(c, depth, civ3_sprite_draw_shaded_scaled, sprite,
	          {surface, u32(px), u32(py), rc::rd32(c.mem, globals::resource_shade), 1, 1, scale(c), 0});
}

// The debug bits, which a network game clears its 4 and 8 of first; 8
// shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
uint32_t debug_bits(rc::Cpu& c, uint32_t depth) {
	const Game game = the_game(c);
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() &= ~network_cleared;
	return game.debug_bits();
}

// A tile's index on the game's map as the original inlines tile_at's, and
// the tile.
uint32_t tile_index(rc::Cpu& c, int32_t x, int32_t y) {
	return (u32(the_map(c).width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
}
Tile tile_of(rc::Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return direct_at<map::tile>(c, depth, the_map(c), static_cast<int32_t>(tile_index(c, x, y)));
}

bool yields_shown(rc::Cpu& c) { return (the_game(c).preferences() & Game::yields_shown) != 0; }

// The owner of the building of the list on (x, y), by the tile's
// `building`, else `player`.
int32_t building_owner(rc::Cpu& c, uint32_t depth, uint32_t list, int32_t player, int32_t x, int32_t y) {
	const Tile t = tile_of(c, depth, x, y);
	const auto id = static_cast<int16_t>(virtual_at(c, depth, t.addr, Tile::get_building_slot));
	const uint32_t building = IdList(c, list).object(id);
	return building ? MapBuilding(c, building).owner() : player;
}

// A building raised by half a tile, its shadow shaded first.
void draw_raised(rc::Cpu& c, MapRenderer self, uint32_t shadow, uint32_t picture, int32_t index, uint32_t surface,
                 int32_t px, int32_t py) {
	constexpr uint32_t depth = 0x10;
	const int32_t y = py - 0x40 / static_cast<int32_t>(scale(c));
	draw_shaded(c, depth, sprite_at(self, shadow, index), surface, px, y);
	draw(c, depth, sprite_at(self, picture, index), surface, px, y);
}

int32_t era(rc::Cpu& c, int32_t player) { return civ3::player(c, u32(player)).era(); }

} // namespace

bool map_renderer_clean_map(rc::Cpu& c, MapRenderer) { return (debug_bits(c, 0) & 1) != 0; }

void map_renderer_draw_view(rc::Cpu& c, MapRenderer self, int32_t player, int32_t a1, int32_t a2, uint32_t surface,
                            int32_t a4, int32_t a5, int32_t a6) {
	const int32_t who = (debug_bits(c, 8) & reveal_all) == reveal_all ? 0 : player;
	method_at(c, 8, civ3_map_renderer_base_draw_layers, self.addr, {u32(who), u32(a1), u32(a2), surface, u32(a4), u32(a5), u32(a6)});
	if (const uint32_t jgl = Surface(c, surface).jgl_surface()) virtual_at(c, 0, jgl, 0xc4);
}

void map_renderer_draw_airfield(rc::Cpu& c, MapRenderer self, int32_t player, int32_t, int32_t, uint32_t surface,
                                int32_t px, int32_t py) {
	constexpr uint32_t depth = 0x10;
	const int32_t index = (era(c, player) - 1) / 2;
	draw_shaded(c, depth, sprite_at(self, 0xb07c, index), surface, px, py);
	draw(c, depth, sprite_at(self, 0xb024, index), surface, px, py);
}

void map_renderer_draw_camp(rc::Cpu& c, MapRenderer self, int32_t, uint32_t surface, int32_t px, int32_t py) {
	draw(c, 0, self.addr + 0x3eb4, surface, px, py);
}

void map_renderer_draw_terrain_images(rc::Cpu& c, MapRenderer self, int32_t file, int32_t picture, uint32_t surface,
                                      int32_t px, int32_t py, uint32_t neighbours, bool landmark) {
	// The tile's rectangle and the surface's clip as it was, where the
	// original's frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x30;
	const uint32_t rect = c.esp - 0x20, old = c.esp - 0x10;
	const bool clip = !(neighbours & 1);
	if (clip) {
		if (const uint32_t jgl = Surface(c, surface).jgl_surface()) virtual_at(c, depth, jgl, 0xc8, {old});
		const Map map = self.map();
		const int32_t w = tile_width(c, map, depth), h = tile_height(c, map, depth);
		rc::wr32(c.mem, rect, u32(px));
		rc::wr32(c.mem, rect + 4, u32(py));
		rc::wr32(c.mem, rect + 8, u32(px + w));
		rc::wr32(c.mem, rect + 0xc, u32(py + h));
		civ3::platform_at<platform::rect::intersect>(c, depth, rect, rect, old);
		method_at(c, depth, civ3_surface_set_clip, surface, {rect});
	}
	draw(c, depth, sprite_at(self, landmark ? 0x191a4 : 0x102d0, file * 81 + picture), surface, px, py);
	if (clip) method_at(c, depth, civ3_surface_set_clip, surface, {old});
}

void map_renderer_draw_city(rc::Cpu& c, MapRenderer, int32_t player, int32_t x, int32_t y, uint32_t surface,
                            int32_t px, int32_t py) {
	const City city = direct_at<map::city_at>(c, 4, x, y);
	if (!city) return;
	if ((debug_bits(c, 4) & reveal_all) != reveal_all) {
		// The city's tile by its coordinates' words, unsigned.
		const auto cx = static_cast<uint16_t>(city.x()), cy = static_cast<uint16_t>(city.y());
		const Tile t = tile_of(c, 4, cx, cy);
		if (!(t.explored() & (1u << (civ3::player(c, u32(player) & 0xff).id() & 31)))) return;
	}
	constexpr uint32_t depth = 8;
	const int32_t h = tile_height(c, globals::map, depth) / 2, w = tile_width(c, globals::map, depth) / 2;
	method_at(c, depth, civ3_city_draw_framed, city.addr, {surface, u32(px + w), u32(py + h), 0, 1, 1, scale(c)});
}

void map_renderer_draw_colony(rc::Cpu& c, MapRenderer self, int32_t player, int32_t, int32_t, uint32_t surface,
                              int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xb0d4, era(c, player)), surface, px, py);
}
void map_renderer_draw_fortress(rc::Cpu& c, MapRenderer self, int32_t player, int32_t, int32_t, uint32_t surface,
                                int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xb184, era(c, player)), surface, px, py);
}
void map_renderer_draw_barricade(rc::Cpu& c, MapRenderer self, int32_t player, int32_t, int32_t, uint32_t surface,
                                 int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xb234, era(c, player)), surface, px, py);
}

void map_renderer_draw_flood_plains(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                    int32_t py) {
	draw(c, 0, sprite_at(self, 0x3f38, picture), surface, px, py);
}
void map_renderer_draw_goody_hut(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                 int32_t py) {
	draw(c, 0, sprite_at(self, 0xb2e4, picture), surface, px, py);
}
void map_renderer_draw_polar_icecaps(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py) {
	draw(c, 0, sprite_at(self, 0x4fe4, picture), surface, px, py);
}
void map_renderer_draw_pollution_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                         int32_t py) {
	draw(c, 0, sprite_at(self, 0xb54c, picture), surface, px, py);
}
void map_renderer_draw_craters(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xb998, picture), surface, px, py);
}
void map_renderer_draw_railroads_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                         int32_t py) {
	draw(c, 0, sprite_at(self, 0x5564, picture), surface, px, py);
}
void map_renderer_draw_roads_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py) {
	draw(c, 0, sprite_at(self, 0x8424, picture), surface, px, py);
}
void map_renderer_draw_waterfall(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                 int32_t py) {
	draw(c, 0, sprite_at(self, 0xc154, picture), surface, px, py);
}

void map_renderer_draw_forests_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark) {
	draw(c, 0, landmark ? sprite_at(self, 0x189bc, picture) : sprite_at(self, 0xd1a8, kind * 8 + picture), surface, px, py);
}
void map_renderer_draw_forests_pines(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark) {
	draw(c, 0, landmark ? sprite_at(self, 0x18cd4, picture) : sprite_at(self, 0xdaf0, kind * 12 + picture), surface, px,
	     py);
}
void map_renderer_draw_forests_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark) {
	draw(c, 0, landmark ? sprite_at(self, 0x18b1c, picture) : sprite_at(self, 0xd5c8, kind * 10 + picture), surface, px,
	     py);
}

void map_renderer_draw_resource(rc::Cpu& c, MapRenderer self, int32_t icon, int32_t player, int32_t x, int32_t y,
                                uint32_t surface, int32_t px, int32_t py) {
	// The original keeps `self` in a slot of its frame.
	if ((debug_bits(c, 4) & reveal_all) != reveal_all &&
	    direct_at<tile::resource_visible_to>(c, 4, tile_of(c, 8, x, y), player) == -1)
		return;
	constexpr uint32_t depth = 0x14;
	const auto at = [&](uint32_t sprites, bool shaded) {
		const int32_t h = tile_height(c, globals::map, depth) / 2, w = tile_width(c, globals::map, depth) / 2;
		// The icons are 49 pixels square, halved zoomed out.
		const int32_t half = 0x31 / (rc::rd8(c.mem, globals::map_zoomed) ? 4 : 2);
		const uint32_t sprite = sprites + u32(icon) * sprite_size;
		if (shaded) draw_shaded(c, depth, sprite, surface, px + w - half, py + h - half);
		else draw(c, depth, sprite, surface, px + w - half, py + h - half);
	};
	at(self.resource_shadow_sprites(), true);
	at(self.resource_sprites(), false);
}

void map_renderer_draw_hills(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface, int32_t px,
                             int32_t py, bool landmark) {
	draw(c, 0, landmark ? sprite_at(self, 0x18ee4, corners) : sprite_at(self, 0xfa90, kind * 16 + corners), surface, px,
	     py);
}
void map_renderer_draw_mountains_picture(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface,
                                         int32_t px, int32_t py, bool landmark) {
	draw(c, 0, landmark ? sprite_at(self, 0x186fc, corners) : sprite_at(self, 0xef90, kind * 16 + corners), surface, px,
	     py);
}
void map_renderer_draw_volcano(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface,
                               int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xc6a8, kind * 16 + corners), surface, px, py);
}

void map_renderer_draw_irrigation_picture(rc::Cpu& c, MapRenderer self, int32_t terrain, int32_t corners,
                                          uint32_t surface, int32_t px, int32_t py) {
	const int32_t kind = terrain >= 4 ? 2 : terrain;
	draw(c, 4, sprite_at(self, 0xe120, kind * 16 + corners), surface, px, py);
}

void map_renderer_draw_jungles_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xec20, kind * 8 + picture), surface, px, py);
}
void map_renderer_draw_jungles_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xed80, kind * 12 + picture), surface, px, py);
}
void map_renderer_draw_marsh_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                   int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xc338, kind * 8 + picture), surface, px, py);
}
void map_renderer_draw_marsh_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                   int32_t px, int32_t py) {
	draw(c, 0, sprite_at(self, 0xc498, kind * 12 + picture), surface, px, py);
}

void map_renderer_draw_mine(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t px, int32_t py) {
	draw(c, 0, self.addr + 0x3ee0, surface, px, py);
}

void map_renderer_draw_outpost(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                               int32_t px, int32_t py) {
	const int32_t owner = building_owner(c, 0x10, globals::outpost_list, player, x, y);
	draw_raised(c, self, 0xb4c8, 0xb444, std::min(era(c, owner), 2), surface, px, py);
}
void map_renderer_draw_radar(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                             int32_t px, int32_t py) {
	const int32_t owner = building_owner(c, 0x10, globals::radar_tower_list, player, x, y);
	const int32_t owner_era = era(c, owner);
	draw_raised(c, self, 0xbe10, 0xbde4, owner_era > 0 ? 0 : owner_era, surface, px, py);
}

void map_renderer_draw_rivers_picture(rc::Cpu& c, MapRenderer self, int32_t sides, int32_t picture, uint32_t surface,
                                      int32_t px, int32_t py) {
	if (sides) draw(c, 4, sprite_at(self, 0x1801c, sides * 2 + picture), surface, px, py);
}

void map_renderer_draw_ruins(rc::Cpu& c, MapRenderer self, int32_t index, uint32_t surface, int32_t px, int32_t py) {
	constexpr uint32_t depth = 0x10;
	const Map map = self.map();
	const Sprite sprite(c, globals::destroyed_city_sprites + u32(index) * sprite_size);
	const int32_t h = tile_height(c, map, depth) / 2, w = tile_width(c, map, depth) / 2;
	const int32_t div = rc::rd8(c.mem, globals::map_zoomed) ? 4 : 2;
	draw(c, depth, sprite.addr, surface, px + w - sprite.width() / div, py + h - sprite.height() / div);
}

void map_renderer_draw_border(rc::Cpu& c, MapRenderer self, int32_t player, int32_t side, bool outer, int32_t, int32_t,
                              uint32_t surface, int32_t px, int32_t py) {
	// The palette and the two colours, where the original's frame has them,
	// as their addresses are passed on.
	constexpr uint32_t depth = 0x128;
	const uint32_t palette = c.esp - 0x124, colours = c.esp - 0xcc;
	method_at(c, depth, civ3_palette_construct, palette);
	const Palette own(c, rc::rd32(c.mem, globals::player_palettes + 4 * u32(civ3::player(c, u32(player)).colour())));
	if (const uint32_t jgl = own.jgl_palette()) virtual_at(c, depth, jgl, 0x10, {colours, 0x40, 2});
	const Palette mine(c, palette);
	if (!mine.jgl_palette()) virtual_at(c, depth, palette, 0);
	virtual_at(c, depth, mine.jgl_palette(), 0x14, {colours, 0x40, 2});
	const uint32_t sprite = sprite_at(self, 0x1859c, side * 2 + outer);
	const uint32_t shades = rc::rd32(c.mem, globals::explosion_shade_tables);
	if (!rc::rd8(c.mem, globals::map_zoomed))
		method_at(c, depth, civ3_sprite_draw_blended, sprite, {surface, surface, u32(px), u32(py), shades, palette});
	else
		method_at(c, depth, civ3_sprite_draw_blended_scaled, sprite,
		          {surface, surface, u32(px), u32(py), 1, 1, 2, shades, palette});
	method_at(c, depth, civ3_palette_destruct, palette);
}

void map_renderer_draw_none(rc::Cpu&, MapRenderer, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {}
void map_renderer_draw_layer_10000(rc::Cpu&, MapRenderer, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {}

void map_renderer_draw_landmark_terrain(rc::Cpu& c, MapRenderer self, int32_t terrain, uint32_t surface, int32_t px,
                                        int32_t py) {
	// The marker of each land terrain but tundra, floodplains, marsh and
	// volcanoes, and of the sea (not the coast or the ocean): the original's
	// table at 0x004c3e04.
	int32_t marker;
	switch (terrain) {
	case Tile::desert: marker = 3; break;
	case Tile::plains: marker = 4; break;
	case Tile::grassland: marker = 5; break;
	case Tile::hills: marker = 1; break;
	case Tile::mountains: marker = 2; break;
	case Tile::forest:
	case Tile::jungle: marker = 0; break;
	case Tile::sea: marker = 6; break;
	default: return;
	}
	if (yields_shown(c)) draw(c, 4, sprite_at(self, 0xc204, marker), surface, px, py);
}

void map_renderer_draw_yields_desert(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py, int32_t) {
	if (yields_shown(c)) draw(c, 0, sprite_at(self, 0xbe3c, picture), surface, px, py);
}
void map_renderer_draw_yields_flood_plain(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py) {
	if (yields_shown(c)) draw(c, 0, sprite_at(self, 0xbec0, picture), surface, px, py);
}
void map_renderer_draw_yields_grassland(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py, int32_t) {
	if (yields_shown(c)) draw(c, 0, sprite_at(self, 0xbf44, picture), surface, px, py);
}
void map_renderer_draw_yields_shield_grassland(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py, int32_t) {
	draw(c, 0, sprite_at(self, yields_shown(c) ? 0xbfc8 : 0xbe3c, picture), surface, px, py);
}
void map_renderer_draw_yields_plains(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py, int32_t) {
	if (yields_shown(c)) draw(c, 0, sprite_at(self, 0xc04c, picture), surface, px, py);
}
void map_renderer_draw_yields_tundra(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py) {
	if (yields_shown(c)) draw(c, 0, sprite_at(self, 0xc0d0, picture), surface, px, py);
}

void map_renderer_draw_victory_point(rc::Cpu& c, MapRenderer self, int32_t, int32_t, int32_t, uint32_t surface,
                                     int32_t px, int32_t py) {
	draw(c, 0, self.addr + 0x3f0c, surface, px, py);
}

void map_renderer_toggle_grid(rc::Cpu& c, MapRenderer self) {
	self.grid() = self.grid() ^ 1;
	direct<prefs::write_int>(c, gaddr<const char>(globals::str_grid_on), self.grid() ? 1u : 0u, 0);
}

void map_renderer_draw_screen(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, int32_t a2) {
	constexpr uint32_t depth = 4;
	const uint32_t area = self.addr + MapRenderer::area_at;
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	if (rc::rd8(c.mem, globals::city_form_open)) method_at(c, depth, civ3_surface_fill_rect, self.addr, {area, 0x80000000});
	method_at(c, depth, civ3_map_renderer_base_forward, self.addr, {u32(player), self.addr, u32(a2)});
	if (!static_cast<uint8_t>(virtual_at(c, depth, self.addr, MapRenderer::clean_map_slot))) {
		method_at(c, depth, civ3_main_screen_draw_city_hud, globals::main_screen, {self.addr});
		method_at(c, depth, civ3_main_screen_draw_colony_labels, globals::main_screen, {self.addr});
	}
	const uint32_t jgl = Surface(c, self.addr).jgl_surface();
	const uint32_t changed = jgl ? virtual_at(c, depth, jgl, 0xd4) : 0;
	method_at(c, depth, civ3_surface_copy_rects, self.addr, {surface, changed, area});
}

void map_renderer_draw_changed(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface) {
	// The tiles' rectangle, the place of each and its rectangle, where the
	// original's frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x38;
	const uint32_t joined = c.esp - 0x20, rect = c.esp - 0x10, px = c.esp - 0x2c, py = c.esp - 0x30;
	if ((debug_bits(c, depth) & reveal_all) == reveal_all) {
		method_at(c, depth, civ3_surface_copy_same_area, self.addr,
		          {surface, 0, 0, rc::rd32(c.mem, globals::screen_width), rc::rd32(c.mem, globals::screen_height)});
		return;
	}
	const uint32_t first = rc::rd32(c.mem, globals::map_list + 4);
	if (!first || rc::rd32(c.mem, globals::map_list + 8) == first) return;
	const uint32_t game_map = globals::map;
	for (int32_t i = 0; i < 4; ++i) rc::wr32(c.mem, joined + 4 * u32(i), 0);
	for (uint32_t at = first; at != rc::rd32(c.mem, globals::map_list + 8); at += 4) {
		method_at(c, depth + 4, civ3_main_screen_tile_to_point, globals::main_screen,
		          {rc::rd16(c.mem, at), rc::rd16(c.mem, at + 2), px, py});
		const int32_t w = tile_width(c, game_map, depth + 4), h = tile_height(c, game_map, depth + 4) / 2;
		const int32_t hw = tile_width(c, game_map, depth + 4) / 2, th = tile_height(c, game_map, depth + 4);
		const int32_t left = static_cast<int32_t>(rc::rd32(c.mem, px)) - hw, top = static_cast<int32_t>(rc::rd32(c.mem, py)) - h;
		rc::wr32(c.mem, rect, u32(left));
		rc::wr32(c.mem, rect + 4, u32(top));
		rc::wr32(c.mem, rect + 8, u32(left + w));
		rc::wr32(c.mem, rect + 0xc, u32(top + th));
		civ3::platform_at<platform::rect::unite>(c, depth + 4, joined, joined, rect);
	}
	rc::wr32(c.mem, joined + 8, rc::rd32(c.mem, joined + 8) + u32(tile_width(c, game_map, depth)));
	rc::wr32(c.mem, joined + 0xc, rc::rd32(c.mem, joined + 0xc) + u32(tile_height(c, game_map, depth)));
	const uint32_t jgl = Surface(c, surface).jgl_surface();
	const uint32_t bounds = jgl ? virtual_at(c, depth, jgl, 0xcc) : 0;
	civ3::platform_at<platform::rect::intersect>(c, depth, joined, joined, bounds);
	method_at(c, depth, civ3_surface_copy_same_rect, self.addr, {surface, joined});
	method_at(c, depth, civ3_map_renderer_draw_fog, self.addr, {u32(player), surface, joined});
}

void map_renderer_draw_fog(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, gaddr<int32_t> rect) {
	if ((debug_bits(c, 0x48) & reveal_all) == reveal_all) return;
	// The corners' tiles, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 0x54;
	const uint32_t x0_at = c.esp - 0x44, y0_at = c.esp - 0x30, x1_at = c.esp - 0x3c, y1_at = c.esp - 0x38;
	const auto rd = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); };
	const int32_t left = rd(globals::screen_tile_left), right = rd(globals::screen_tile_right);
	const int32_t top = rd(globals::screen_tile_top), bottom = rd(globals::screen_tile_bottom);
	int32_t x0 = left, x1 = right, y0 = top, y1 = bottom;
	if (rect.addr) {
		const auto corner = [&](uint32_t i) { return rc::rd32(c.mem, rect.addr + 4 * i); };
		method_at(c, depth, civ3_main_screen_tile_from_point, globals::main_screen, {corner(0), corner(1), x0_at, y0_at});
		method_at(c, depth, civ3_main_screen_tile_from_point, globals::main_screen, {corner(2), corner(3), x1_at, y1_at});
		x0 = wrap_x(self.map(), rd(x0_at) - 1);
		y0 = wrap_y(self.map(), rd(y0_at) - 1);
		x1 = wrap_x(self.map(), rd(x1_at) + 1);
		y1 = wrap_y(self.map(), rd(y1_at) + 1);
		method_at(c, depth, civ3_surface_set_clip, surface, {rect.addr});
		// A range that wraps is taken on the side the screen is.
		const int32_t width = self.map().width(), height = self.map().height();
		if (x0 > x1) {
			if (((left + right) & ~1) > (width & ~1)) x1 += width;
			else x0 -= width;
		} else if (left > x1) {
			x0 += width;
			x1 += width;
		}
		if (y0 > y1) {
			if (((top + bottom) & ~1) > (height & ~1)) y1 += height;
			else y0 -= height;
		} else if (top > y1) {
			y0 += height;
			y1 += height;
		}
	}
	const Map game_map = the_map(c);
	const auto bit = [&] { return 1u << (civ3::player(c, u32(player)).id() & 31); };
	const auto index = [&](int32_t x, int32_t y) {
		return static_cast<int32_t>((u32(game_map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
	};
	for (int32_t y = y0; y <= y1; ++y)
		for (int32_t x = x0; x <= x1; ++x) {
			const int32_t wx = direct_at<map::wrap_x>(c, depth, game_map, x);
			if (!((wx + direct_at<map::wrap_y>(c, depth, game_map, y)) & 1)) continue;
			uint32_t explored = 0, lit = 0;
			// The neighbours on the tile's corners: above, left, right and
			// below.
			for (int32_t k = 0; k < 4; ++k) {
				const int32_t nx = direct_at<map::wrap_x>(c, depth, game_map, x + (k >> 1) - (k & 1));
				const int32_t ny = direct_at<map::wrap_y>(c, depth, game_map, (k + 1) / 2 + y - 1);
				const Map map = self.map();
				if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
				const uint32_t corner = 1u << k;
				if (player <= 0) explored |= corner;
				else if (direct_at<map::tile>(c, depth, game_map, index(nx, ny)).explored() & bit()) explored |= corner;
				if (const City city{c, self.city()}) {
					const auto n = static_cast<int32_t>(virtual_at(c, depth, map.addr, Map::neighbor_index_slot,
					                                               {u32(city.x()), u32(city.y()), u32(nx), u32(ny), 0x15}));
					if (n != -1 && direct_at<cities::controls_tile>(c, depth, city, n, false)) {
						lit |= corner;
						explored |= corner;
					}
				} else if (player <= 0) {
					lit |= corner;
				} else {
					// Seen now by any of the tile's ways, or explored under the
					// clean map.
					uint32_t seen = direct_at<map::tile>(c, depth, game_map, index(nx, ny)).visible()[0];
					seen |= direct_at<map::tile_at>(c, depth, nx, ny).visible()[1];
					seen |= direct_at<map::tile_at>(c, depth + 8, nx, ny).visible()[2];
					seen |= direct_at<map::tile_at>(c, depth + 0x10, nx, ny).visible_by_recon();
					bool on = (seen & bit()) != 0;
					if (!on && (debug_bits(c, depth) & 1) == 1)
						on = (direct_at<map::tile>(c, depth, game_map, index(nx, ny)).explored() & bit()) != 0;
					if (on) lit |= corner;
				}
			}
			// Where the tile is on the renderer: by the main screen's scroll,
			// a half tile at a time.
			const MainScreen screen = the_main_screen(c);
			const int32_t hw = tile_width(c, self.map(), depth) / 2, hw2 = tile_width(c, self.map(), depth) / 2;
			const int32_t px = (x - left - 1) * hw - screen.scroll_x() % hw2;
			const int32_t hh = tile_height(c, self.map(), depth) / 2, hh2 = tile_height(c, self.map(), depth) / 2;
			const int32_t py = (y - top - 1) * hh - screen.scroll_y() % hh2;
			method_at(c, depth, civ3_map_renderer_draw_fog_tile, self.addr,
			          {u32(player), u32(px), u32(py), surface, explored, lit, u32(wrap_x(self.map(), x)),
			           u32(wrap_y(self.map(), y))});
		}
	if (const uint32_t jgl = Surface(c, surface).jgl_surface()) virtual_at(c, 0x48, jgl, 0xc4);
}

void map_renderer_draw_fog_tile(rc::Cpu& c, MapRenderer self, int32_t, int32_t px, int32_t py, uint32_t surface,
                                uint32_t explored, uint32_t lit, int32_t, int32_t) {
	// Each corner a digit of base 3, the top's the lowest.
	uint8_t picture = 0;
	uint8_t weight = 1;
	for (uint32_t k = 0; k < 4; ++k, weight *= 3) {
		if (lit & (1u << k)) picture += 2 * weight;
		else if (explored & (1u << k)) picture += weight;
	}
	if (picture >= 80) return;
	method_at(c, 8, civ3_sprite_draw_filtered_scaled, sprite_at(self, 0x41f8, picture),
	          {surface, u32(px), u32(py), rc::rd32(c.mem, globals::explosion_shade_tables), 1, 1, scale(c), 0});
}

void map_renderer_base_forward(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, int32_t a2) {
	virtual_at(c, 0, self.addr, MapRenderer::draw_area_slot,
	           {u32(player), 0xffffffff, 0xffffffff, surface, u32(a2), 0xffffffff, 0xffffffff});
}

void map_renderer_base_draw_layers(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py,
                                   uint32_t surface, int32_t rect, int32_t x, int32_t y) {
	if (!self.map().tiles().get()) return;
	constexpr uint32_t depth = 0x10;
	// Each pass's layers, less those the clean map hides (the renderer's
	// flags) where it is shown; the last pass's, the units', always.
	const auto pass = [&](uint32_t layers) {
		virtual_at(c, depth, self.addr, MapRenderer::tiles_slot,
		           {u32(player), u32(px), u32(py), surface, u32(rect), u32(x), u32(y), layers});
	};
	const auto shown = [&](uint32_t layers) {
		return static_cast<uint8_t>(virtual_at(c, depth, self.addr, MapRenderer::clean_map_slot)) ? ~self.flags() & layers : layers;
	};
	for (const uint32_t layers : {0x9u, 0x4u, 0x1fef0u, 0x2u}) pass(shown(layers));
	virtual_at(c, depth, self.addr, MapRenderer::clean_map_slot);
	pass(0x100);
}

void map_renderer_set_map(rc::Cpu&, MapRenderer self, uint32_t map) {
	// The grid's and the range's colours as RGB555 pixels, with the 1 after
	// each: the original asks jgl's IsRGB565 (slot 0xb4) for each, which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	self.unknown_2c4() = 1;
	self.grid_color() = 0x8000318cu;
	self.unknown_2cc() = 1;
	self.range_color() = 0x80007c00u;
	self.map_at() = map;
}

void map_renderer_draw_info_tile(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py, uint32_t surface,
                                 int32_t x, int32_t y) {
	virtual_at(c, 0, self.addr, MapRenderer::draw_area_slot, {u32(player), u32(px), u32(py), surface, 0, u32(x), u32(y)});
}

void map_renderer_draw_resources(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py) {
	constexpr uint32_t depth = 0xc;
	const uint32_t map = self.map().addr;
	const uint32_t t = virtual_at(c, depth, map, Map::tile_xy_slot, {u32(x), u32(y)});
	const auto resource = static_cast<int32_t>(virtual_at(c, depth, t, Tile::get_resource_slot));
	if (resource == -1) return;
	// The GOOD record, written in y's argument slot as the original has it.
	const uint32_t record_at = c.esp + 0xc;
	virtual_at(c, depth + 4, map, Map::scenario_record_slot, {0x444f4f47, u32(resource), record_at});
	const uint32_t record = rc::rd32(c.mem, record_at);
	if (!record) {
		// A resource of no record is taken off the tile.
		virtual_at(c, depth, t, Tile::set_resource_slot, {0xffffffff});
		return;
	}
	virtual_at(c, depth, self.addr, MapRenderer::resource_icon,
	           {rc::rd32(c.mem, record + 0x48), u32(player), u32(x), u32(y), surface, u32(px), u32(py)});
}

void map_renderer_draw_city_and_victory(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y,
                                        uint32_t surface, int32_t px, int32_t py) {
	constexpr uint32_t depth = 0xc;
	const auto tile = [&] { return Tile(c, virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(x), u32(y)})); };
	if (!direct_at<tile::has_city>(c, depth, tile())) return;
	const std::initializer_list<uint32_t> args{u32(player), u32(x), u32(y), surface, u32(px), u32(py)};
	virtual_at(c, depth, self.addr, MapRenderer::city_image, args);
	if (static_cast<uint8_t>(virtual_at(c, depth, tile().addr, Tile::has_victory_location_slot)))
		virtual_at(c, depth, self.addr, MapRenderer::victory_point, args);
}

void map_renderer_draw_pollution(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py) {
	// The generator of the pictures, 4 below the return address, where the
	// original's frame has it.
	constexpr uint32_t depth = 0x18;
	const Random rng(c, c.esp - 4);
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 21030 + u32(map.seed());
	}
	for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	const auto at = [&](int32_t tx, int32_t ty) {
		return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(tx), u32(ty)});
	};
	// Craters and then pollution: a picture by the diagonal neighbours that
	// have them too, or of a lone one, one of ten drawn.
	const auto layer = [&](uint32_t has, uint32_t slot) {
		if (!static_cast<uint8_t>(virtual_at(c, depth, at(x, y), has, {u32(player)}))) return;
		uint32_t joined = 0;
		for (int32_t k = 0; k < 4; ++k) {
			const Map map = self.map();
			const int32_t nx = wrap_x(map, x + ((k + 1) & 2) - 1), ny = wrap_y(map, y + (k / 2) * 2 - 1);
			if (!on_map(map, nx, ny)) continue;
			if (static_cast<uint8_t>(virtual_at(c, depth, at(nx, ny), has, {u32(player)}))) joined |= 1u << k;
		}
		const uint32_t picture = joined ? joined + 9 : u32(direct_at<random::draw>(c, depth, rng, 10u) & 0xffff);
		virtual_at(c, depth, self.addr, slot, {picture, surface, u32(px), u32(py)});
	};
	layer(Tile::has_craters, MapRenderer::craters);
	layer(Tile::has_pollution, MapRenderer::pollution_picture);
}

void map_renderer_draw_buildings(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py) {
	// The generator of the ruins' and the huts' pictures, 4 below the
	// return address, where the original's frame has it.
	constexpr uint32_t depth = 0x14;
	const Random rng(c, c.esp - 4);
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 0x20c7d + u32(map.seed());
	}
	for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	const auto tile = [&] { return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(x), u32(y)}); };
	const auto has = [&](uint32_t slot, uint32_t who) { return static_cast<uint8_t>(virtual_at(c, depth, tile(), slot, {who})) != 0; };
	const auto building = [&](uint32_t slot) {
		virtual_at(c, depth, self.addr, slot, {u32(player), u32(x), u32(y), surface, u32(px), u32(py)});
	};
	// A picture drawn of `n`, drawn below the picture's own three arguments.
	const auto drawn = [&](uint32_t n) { return u32(direct_at<random::draw>(c, depth + 0xc, rng, n) & 0xffff); };
	if (virtual_at(c, depth, tile(), Tile::get_unknown_24_slot))
		virtual_at(c, depth, self.addr, MapRenderer::ruins, {drawn(3), surface, u32(px), u32(py)});
	if (has(Tile::has_airfield_slot, 0)) building(MapRenderer::airfield);
	if (has(Tile::has_mine_slot, u32(player))) virtual_at(c, depth, self.addr, MapRenderer::mine_slot, {surface, u32(px), u32(py)});
	if (has(Tile::has_barricade, u32(player))) building(MapRenderer::barricade);
	else if (has(Tile::has_fortress_slot, u32(player))) building(MapRenderer::fortress);
	if (has(Tile::has_goody_hut_slot, u32(player)))
		virtual_at(c, depth, self.addr, MapRenderer::goody_hut, {drawn(8), surface, u32(px), u32(py)});
	if (has(Tile::has_camp_slot, 0) && has(Tile::has_camp_slot, u32(player))) {
		const uint32_t t = tile();
		const uint32_t tribe = virtual_at(c, depth + 0xc, t, Tile::get_barbarian_tribe_slot);
		virtual_at(c, depth, self.addr, MapRenderer::camp_slot, {tribe, surface, u32(px), u32(py)});
	}
	if (direct_at<tile::has_colony>(c, depth, Tile(c, tile()))) building(MapRenderer::colony);
	if (has(Tile::has_radar_slot, 0)) building(MapRenderer::radar);
	if (has(Tile::has_outpost, 0)) building(MapRenderer::outpost);
	if (static_cast<uint8_t>(virtual_at(c, depth, tile(), Tile::has_victory_location_slot)) &&
	    !direct_at<tile::has_city>(c, depth, Tile(c, tile())))
		building(MapRenderer::victory_point);
}

void map_renderer_draw_roads(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                             int32_t px, int32_t py) {
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 0x20;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	const auto at = [&](int32_t tx, int32_t ty) {
		return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(tx), u32(ty)});
	};
	const auto has = [&](uint32_t t, uint32_t slot, uint32_t who) { return static_cast<uint8_t>(virtual_at(c, depth, t, slot, {who})) != 0; };
	if (!has(at(x, y), Tile::has_road_slot, u32(player))) return;
	// The roads to the eight neighbours, but where both tiles have railroads.
	uint32_t joined = 0;
	for (int32_t k = 1; k < 9; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const Map map = self.map();
		const int32_t nx = wrap_x(map, static_cast<int32_t>(rc::rd32(c.mem, dx)) + x);
		const int32_t ny = wrap_y(map, static_cast<int32_t>(rc::rd32(c.mem, dy)) + y);
		if (!on_map(map, nx, ny)) continue;
		if (!has(at(nx, ny), Tile::has_road_slot, u32(player))) continue;
		if (has(at(nx, ny), Tile::has_railroad_slot, u32(player)) && has(at(x, y), Tile::has_railroad_slot, u32(player))) continue;
		joined |= 1u << (k - 1);
	}
	// A lone road shows but on a city's tile or under a railroad.
	if (!joined && (direct_at<tile::has_city>(c, depth, Tile(c, at(x, y))) || has(at(x, y), Tile::has_railroad_slot, 0)))
		return;
	virtual_at(c, depth, self.addr, MapRenderer::roads_picture_slot, {joined, surface, u32(px), u32(py)});
}

void map_renderer_draw_railroads(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py) {
	// The generator and the neighbour's offsets, where the original's frame
	// has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x18;
	const Random rng(c, c.esp - 0xc);
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	const auto at = [&](int32_t tx, int32_t ty) {
		return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(tx), u32(ty)});
	};
	if (!static_cast<uint8_t>(virtual_at(c, depth, at(x, y), Tile::has_railroad_slot, {u32(player)}))) return;
	uint32_t joined = 0;
	for (int32_t k = 1; k < 9; ++k) {
		direct_at<map::neighbor_offset>(c, depth + 4, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const Map map = self.map();
		const int32_t nx = wrap_x(map, static_cast<int32_t>(rc::rd32(c.mem, dx)) + x);
		const int32_t ny = wrap_y(map, static_cast<int32_t>(rc::rd32(c.mem, dy)) + y);
		if (!on_map(map, nx, ny)) continue;
		if (static_cast<uint8_t>(virtual_at(c, depth + 4, at(nx, ny), Tile::has_railroad_slot, {u32(player)})))
			joined |= 1u << (k - 1);
	}
	// A lone railroad shows but on a city's tile.
	if (!joined && direct_at<tile::has_city>(c, depth, Tile(c, at(x, y)))) return;
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 15221 + u32(map.seed());
	}
	for (int k = 0; k < 3; ++k) direct_at<random::step>(c, depth, rng);
	// All eight joined: one of 17 pictures from there.
	uint32_t picture = joined;
	if (joined == 0xff) picture += u32(direct_at<random::draw>(c, depth, rng, 0x11u) & 0xffff);
	virtual_at(c, depth, self.addr, MapRenderer::railroads_picture_slot, {picture, surface, u32(px), u32(py)});
}

void map_renderer_draw_yields(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                              int32_t py) {
	// The generator of the pictures, 4 below the return address, where the
	// original's frame has it.
	constexpr uint32_t depth = 0x14;
	const Random rng(c, c.esp - 4);
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 64536 + u32(map.seed());
	}
	for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	const auto at = [&] { return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(x), u32(y)}); };
	const uint32_t t = at();
	// One of three pictures of the terrain's, drawn below the picture's
	// other arguments; with whether the tile is a landmark, but tundra's and
	// flood plains'.
	const auto with_landmark = [&](uint32_t slot) {
		const uint32_t landmark = virtual_at(c, depth, t, Tile::is_landmark_slot);
		const uint32_t picture = u32(direct_at<random::draw>(c, depth + 0x10, rng, 3u) & 0xffff);
		virtual_at(c, depth, self.addr, slot, {picture, surface, u32(px), u32(py), landmark});
	};
	const auto plain = [&](uint32_t slot) {
		const uint32_t picture = u32(direct_at<random::draw>(c, depth + 0xc, rng, 3u) & 0xffff);
		virtual_at(c, depth, self.addr, slot, {picture, surface, u32(px), u32(py)});
	};
	switch (virtual_at(c, depth, t, Tile::terrain_type_slot)) {
	case Tile::desert: with_landmark(MapRenderer::yields_desert); break;
	case Tile::plains: with_landmark(MapRenderer::yields_plains); break;
	case Tile::grassland:
		with_landmark(static_cast<uint8_t>(virtual_at(c, depth, at(), Tile::has_feature_16_slot)) ? MapRenderer::yields_shield_grassland
		                                                                                      : MapRenderer::yields_grassland);
		break;
	case Tile::tundra: plain(MapRenderer::yields_tundra); break;
	case Tile::flood_plain: plain(MapRenderer::yields_flood_plain); break;
	default: break;
	}
}

void map_renderer_draw_territory(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                                 int32_t py) {
	constexpr uint32_t depth = 0x20;
	const auto at = [&](int32_t tx, int32_t ty) {
		return virtual_at(c, depth, self.map().addr, Map::tile_xy_slot, {u32(tx), u32(ty)});
	};
	const auto owner_of = [&](int32_t tx, int32_t ty) { return virtual_at(c, depth, at(tx, ty), Tile::get_territory_slot) & 0xff; };
	const auto terrain = [&](int32_t tx, int32_t ty) { return static_cast<int32_t>(virtual_at(c, depth, at(tx, ty), Tile::terrain_type_slot)); };
	const uint32_t owner = owner_of(x, y);
	// Hills, volcanoes and mountains, each asked anew in that order.
	const bool high = terrain(x, y) == Tile::hills || terrain(x, y) == Tile::volcano || terrain(x, y) == Tile::mountains;
	if (!owner) return;
	// Each diagonal neighbour of another owner (none counts): the border on
	// its side, raised a little; between two high tiles, outer or not by a
	// pattern of their middle's coordinates [guess: to break up the line].
	for (int32_t k = 0; k < 4; ++k) {
		const Map map = self.map();
		const int32_t nx = wrap_x(map, x + (k & 1) * 2 - 1), ny = wrap_y(map, y + (k / 2) * 2 - 1);
		if (!on_map(map, nx, ny)) continue;
		if (owner_of(nx, ny) == owner) continue;
		bool outer = false;
		if (high && (terrain(nx, ny) == Tile::mountains || terrain(nx, ny) == Tile::volcano || terrain(nx, ny) == Tile::hills)) {
			const int32_t mx = (x + nx) / 2, my = (y + ny) / 2;
			if (k == 1 || k == 2)
				outer = (3 * mx - my) % 7 != 0 && (mx + 2 * my) % 5 != 0 && (7 * mx + my) % 11 != 0;
			else
				outer = (3 * mx - my) % 5 != 0 && (mx - 2 * my) % 5 != 0;
		}
		const int32_t raised = py - (static_cast<uint8_t>(virtual_at(c, depth, self.map().addr, Map::zoomed_slot)) ? 4 : 8);
		virtual_at(c, depth, self.addr, MapRenderer::border_slot,
		           {owner, u32(k), outer, u32(x), u32(y), surface, u32(px), u32(raised)});
	}
}

namespace {

// The renderer's arrays of sprites, as its constructor makes them and its
// destructor destroys them in reverse.
struct SpriteArray {
	uint32_t at;
	int32_t count;
};
constexpr SpriteArray sprite_arrays[] = {
	{0x3f38, 16}, {0x41f8, 81}, {0x4fe4, 32}, {0x5564, 272}, {0x8424, 256}, {0xb024, 2}, {0xb07c, 2},
	{0xb0d4, 4}, {0xb184, 4}, {0xb234, 4}, {0xb2e4, 8}, {0xb444, 3}, {0xb4c8, 3}, {0xb54c, 25},
	{0xb998, 25}, {0xbde4, 1}, {0xbe10, 1}, {0xbe3c, 3}, {0xbec0, 3}, {0xbf44, 3}, {0xbfc8, 3},
	{0xc04c, 3}, {0xc0d0, 3}, {0xc154, 4}, {0xc204, 7}, {0xc338, 8}, {0xc498, 12}, {0xc6a8, 64},
	{0xd1a8, 24}, {0xd5c8, 30}, {0xdaf0, 36}, {0xe120, 64}, {0xec20, 8}, {0xed80, 12}, {0xef90, 64},
	{0xfa90, 48}, {0x102d0, 729}, {0x1801c, 32}, {0x1859c, 8}, {0x186fc, 16}, {0x189bc, 8}, {0x18b1c, 10},
	{0x18cd4, 12}, {0x18ee4, 16}, {0x191a4, 729},
};
// Its three sprites of their own.
constexpr uint32_t own_sprites[] = {0x3eb4, 0x3ee0, 0x3f0c};
// The names of the art files it read last, emptied: each one's first byte.
constexpr uint32_t loaded_names[] = {
	0x3ac,  0x5b4,  0x6b8,  0x7bc,  0x8c0,  0x9c4,  0xac8,  0xbcc,  0xcd0,  0xdd4,  0xed8,  0xfdc,
	0x10e0, 0x11e4, 0x12e8, 0x13ec, 0x14f0, 0x15f4, 0x283c, 0x2940, 0x2b48, 0x2c4c, 0x2d50, 0x2e54,
	0x2f58, 0x305c, 0x3160, 0x2328, 0x242c, 0x2530, 0x2634, 0x2738,
};

} // namespace

MapRenderer map_renderer_construct(rc::Cpu& c, MapRenderer self) {
	constexpr uint32_t depth = 0x18;
	method_at(c, depth, civ3_map_renderer_base_construct, self.addr);
	for (const uint32_t at : own_sprites) method_at(c, depth, civ3_sprite_construct, self.addr + at);
	for (const SpriteArray& a : sprite_arrays)
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(self.addr + a.at), sprite_size, a.count,
		                                               entries::sprite_construct, entries::sprite_destruct);
	self.vtable() = globals::map_renderer_vtable;
	self.city() = 0;
	self.unknown_3e98() = 0;
	civ3::platform_at<platform::rect::clear>(c, depth, self.addr + MapRenderer::area_at);
	self.resource_sprites() = 0;
	self.resource_shadow_sprites() = 0;
	for (const uint32_t at : loaded_names) rc::wr8(c.mem, self.addr + at, 0);
	// The rivers' two names, and the terrain's: 81 a 0x104 apart from
	// 0x3570, which the original empties though the terrain's files are
	// nine, past them into its arrays of sprites made above.
	for (uint32_t k = 0; k < 2; ++k) rc::wr8(c.mem, self.addr + 0x3368 + k * 0x104, 0);
	for (uint32_t k = 0; k < 0x51; ++k) rc::wr8(c.mem, self.addr + 0x3570 + k * 0x104, 0);
	return self;
}

void map_renderer_destruct(rc::Cpu& c, MapRenderer self) {
	constexpr uint32_t depth = 0x14;
	self.vtable() = globals::map_renderer_vtable;
	// The resources' arrays, through their first sprite's vector deleting
	// destructor, as map_renderer_free_resource_sprites does.
	for (Field<uint32_t> sprites : {self.resource_sprites(), self.resource_shadow_sprites()}) {
		if (const uint32_t array = sprites) {
			virtual_at(c, depth, array, 0, {delete_array});
			sprites = 0;
		}
	}
	for (auto a = std::rbegin(sprite_arrays); a != std::rend(sprite_arrays); ++a)
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(self.addr + a->at), sprite_size, a->count,
		                                              entries::sprite_destruct);
	for (auto at = std::rbegin(own_sprites); at != std::rend(own_sprites); ++at) {
		rc::wr32(c.mem, self.addr + *at, globals::sprite_vtable);
		method_at(c, depth, civ3_sprite_release, self.addr + *at);
	}
	method_at(c, depth, civ3_surface_destruct, self.addr);
}

MapRenderer map_renderer_delete(rc::Cpu& c, MapRenderer self, uint32_t flags) {
	method_at(c, 4, civ3_map_renderer_destruct, self.addr);
	if (flags & 1) direct_at<crt::operator_delete>(c, 4, gaddr<void>(self.addr));
	return self;
}

} // namespace civ3::ui

CIV3_ADAPTER(map_renderer_draw_tile, civ3::ui::map_renderer_draw_tile);
CIV3_ADAPTER(map_renderer_draw_tiles, civ3::ui::map_renderer_draw_tiles);
CIV3_ADAPTER(map_renderer_draw_terrain, civ3::ui::map_renderer_draw_terrain);
CIV3_ADAPTER(map_renderer_draw_forests, civ3::ui::map_renderer_draw_forests);
CIV3_ADAPTER(map_renderer_draw_mountains, civ3::ui::map_renderer_draw_mountains);
CIV3_ADAPTER(map_renderer_draw_rivers, civ3::ui::map_renderer_draw_rivers);
CIV3_ADAPTER(map_renderer_load_images, civ3::ui::map_renderer_load_images);
CIV3_ADAPTER(map_renderer_draw_irrigation, civ3::ui::map_renderer_draw_irrigation);
CIV3_ADAPTER(map_renderer_draw_grid, civ3::ui::map_renderer_draw_grid);
CIV3_ADAPTER(map_renderer_draw_range, civ3::ui::map_renderer_draw_range);
CIV3_ADAPTER(map_resource_sprite, civ3::ui::map_renderer_resource_sprite);
CIV3_ADAPTER(map_renderer_free_resource_sprites, civ3::ui::map_renderer_free_resource_sprites);
CIV3_ADAPTER(map_renderer_base_construct, civ3::ui::map_renderer_base_construct);
CIV3_ADAPTER(map_renderer_base_destruct, civ3::ui::map_renderer_base_destruct);
CIV3_ADAPTER(map_renderer_base_toggle, civ3::ui::map_renderer_base_toggle);
CIV3_ADAPTER(map_renderer_base_delete, civ3::ui::map_renderer_base_delete);
CIV3_ADAPTER(map_renderer_clean_map, civ3::ui::map_renderer_clean_map);
CIV3_ADAPTER(map_renderer_draw_view, civ3::ui::map_renderer_draw_view);
CIV3_ADAPTER(map_renderer_draw_airfield, civ3::ui::map_renderer_draw_airfield);
CIV3_ADAPTER(map_renderer_draw_camp, civ3::ui::map_renderer_draw_camp);
CIV3_ADAPTER(map_renderer_draw_terrain_images, civ3::ui::map_renderer_draw_terrain_images);
CIV3_ADAPTER(map_renderer_draw_city, civ3::ui::map_renderer_draw_city);
CIV3_ADAPTER(map_renderer_draw_colony, civ3::ui::map_renderer_draw_colony);
CIV3_ADAPTER(map_renderer_draw_fortress, civ3::ui::map_renderer_draw_fortress);
CIV3_ADAPTER(map_renderer_draw_barricade, civ3::ui::map_renderer_draw_barricade);
CIV3_ADAPTER(map_renderer_draw_flood_plains, civ3::ui::map_renderer_draw_flood_plains);
CIV3_ADAPTER(map_renderer_draw_goody_hut, civ3::ui::map_renderer_draw_goody_hut);
CIV3_ADAPTER(map_renderer_draw_polar_icecaps, civ3::ui::map_renderer_draw_polar_icecaps);
CIV3_ADAPTER(map_renderer_draw_pollution_picture, civ3::ui::map_renderer_draw_pollution_picture);
CIV3_ADAPTER(map_renderer_draw_craters, civ3::ui::map_renderer_draw_craters);
CIV3_ADAPTER(map_renderer_draw_railroads_picture, civ3::ui::map_renderer_draw_railroads_picture);
CIV3_ADAPTER(map_renderer_draw_roads_picture, civ3::ui::map_renderer_draw_roads_picture);
CIV3_ADAPTER(map_renderer_draw_waterfall, civ3::ui::map_renderer_draw_waterfall);
CIV3_ADAPTER(map_renderer_draw_forests_large, civ3::ui::map_renderer_draw_forests_large);
CIV3_ADAPTER(map_renderer_draw_forests_pines, civ3::ui::map_renderer_draw_forests_pines);
CIV3_ADAPTER(map_renderer_draw_forests_small, civ3::ui::map_renderer_draw_forests_small);
CIV3_ADAPTER(map_renderer_draw_resource, civ3::ui::map_renderer_draw_resource);
CIV3_ADAPTER(map_renderer_draw_hills, civ3::ui::map_renderer_draw_hills);
CIV3_ADAPTER(map_renderer_draw_mountains_picture, civ3::ui::map_renderer_draw_mountains_picture);
CIV3_ADAPTER(map_renderer_draw_volcano, civ3::ui::map_renderer_draw_volcano);
CIV3_ADAPTER(map_renderer_draw_irrigation_picture, civ3::ui::map_renderer_draw_irrigation_picture);
CIV3_ADAPTER(map_renderer_draw_jungles_large, civ3::ui::map_renderer_draw_jungles_large);
CIV3_ADAPTER(map_renderer_draw_jungles_small, civ3::ui::map_renderer_draw_jungles_small);
CIV3_ADAPTER(map_renderer_draw_marsh_large, civ3::ui::map_renderer_draw_marsh_large);
CIV3_ADAPTER(map_renderer_draw_marsh_small, civ3::ui::map_renderer_draw_marsh_small);
CIV3_ADAPTER(map_renderer_draw_mine, civ3::ui::map_renderer_draw_mine);
CIV3_ADAPTER(map_renderer_draw_outpost, civ3::ui::map_renderer_draw_outpost);
CIV3_ADAPTER(map_renderer_draw_radar, civ3::ui::map_renderer_draw_radar);
CIV3_ADAPTER(map_renderer_draw_rivers_picture, civ3::ui::map_renderer_draw_rivers_picture);
CIV3_ADAPTER(map_renderer_draw_ruins, civ3::ui::map_renderer_draw_ruins);
CIV3_ADAPTER(map_renderer_draw_border, civ3::ui::map_renderer_draw_border);
CIV3_ADAPTER(map_renderer_draw_none, civ3::ui::map_renderer_draw_none);
CIV3_ADAPTER(map_renderer_draw_layer_10000, civ3::ui::map_renderer_draw_layer_10000);
CIV3_ADAPTER(map_renderer_draw_landmark_terrain, civ3::ui::map_renderer_draw_landmark_terrain);
CIV3_ADAPTER(map_renderer_draw_yields_desert, civ3::ui::map_renderer_draw_yields_desert);
CIV3_ADAPTER(map_renderer_draw_yields_flood_plain, civ3::ui::map_renderer_draw_yields_flood_plain);
CIV3_ADAPTER(map_renderer_draw_yields_grassland, civ3::ui::map_renderer_draw_yields_grassland);
CIV3_ADAPTER(map_renderer_draw_yields_shield_grassland, civ3::ui::map_renderer_draw_yields_shield_grassland);
CIV3_ADAPTER(map_renderer_draw_yields_plains, civ3::ui::map_renderer_draw_yields_plains);
CIV3_ADAPTER(map_renderer_draw_yields_tundra, civ3::ui::map_renderer_draw_yields_tundra);
CIV3_ADAPTER(map_renderer_draw_victory_point, civ3::ui::map_renderer_draw_victory_point);
CIV3_ADAPTER(map_renderer_toggle_grid, civ3::ui::map_renderer_toggle_grid);
CIV3_ADAPTER(map_renderer_draw_screen, civ3::ui::map_renderer_draw_screen);
CIV3_ADAPTER(map_renderer_delete, civ3::ui::map_renderer_delete);
CIV3_ADAPTER(map_renderer_draw_changed, civ3::ui::map_renderer_draw_changed);
CIV3_ADAPTER(map_renderer_draw_fog, civ3::ui::map_renderer_draw_fog);
CIV3_ADAPTER(map_renderer_draw_fog_tile, civ3::ui::map_renderer_draw_fog_tile);
CIV3_ADAPTER(map_renderer_base_forward, civ3::ui::map_renderer_base_forward);
CIV3_ADAPTER(map_renderer_base_draw_layers, civ3::ui::map_renderer_base_draw_layers);
CIV3_ADAPTER(map_renderer_set_map, civ3::ui::map_renderer_set_map);
CIV3_ADAPTER(map_renderer_draw_info_tile, civ3::ui::map_renderer_draw_info_tile);
CIV3_ADAPTER(map_renderer_draw_resources, civ3::ui::map_renderer_draw_resources);
CIV3_ADAPTER(map_renderer_draw_city_and_victory, civ3::ui::map_renderer_draw_city_and_victory);
CIV3_ADAPTER(map_renderer_draw_pollution, civ3::ui::map_renderer_draw_pollution);
CIV3_ADAPTER(map_renderer_draw_buildings, civ3::ui::map_renderer_draw_buildings);
CIV3_ADAPTER(map_renderer_draw_roads, civ3::ui::map_renderer_draw_roads);
CIV3_ADAPTER(map_renderer_draw_railroads, civ3::ui::map_renderer_draw_railroads);
CIV3_ADAPTER(map_renderer_draw_yields, civ3::ui::map_renderer_draw_yields);
CIV3_ADAPTER(map_renderer_draw_territory, civ3::ui::map_renderer_draw_territory);
CIV3_ADAPTER(map_renderer_construct, civ3::ui::map_renderer_construct);
CIV3_ADAPTER(map_renderer_destruct, civ3::ui::map_renderer_destruct);
