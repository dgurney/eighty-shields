// The map's renderer (civ3/include/civ3/ui/map_renderer.h): the slots that
// draw a tile's layers and the tiles.

#include "civ3/ui/city_form.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(art_low_terrain_files, char[9][260], {
	"Art\\Terrain\\lxtgc.pcx",
	"Art\\Terrain\\lxpgc.pcx",
	"Art\\Terrain\\lxdgc.pcx",
	"Art\\Terrain\\lxdpc.pcx",
	"Art\\Terrain\\lxdgp.pcx",
	"Art\\Terrain\\lxggc.pcx",
	"Art\\Terrain\\lwCSO.pcx",
	"Art\\Terrain\\lwSSS.pcx",
	"Art\\Terrain\\lwOOO.pcx"
});
CIV3_LITERAL(art_river_files, char[2][260], {
	"Art\\Terrain\\deltaRivers.pcx",
	"Art\\Terrain\\mtnRivers.pcx"
});
CIV3_LITERAL(art_terrain_files, char[9][260], {
	"Art\\Terrain\\xtgc.pcx",
	"Art\\Terrain\\xpgc.pcx",
	"Art\\Terrain\\xdgc.pcx",
	"Art\\Terrain\\xdpc.pcx",
	"Art\\Terrain\\xdgp.pcx",
	"Art\\Terrain\\xggc.pcx",
	"Art\\Terrain\\wCSO.pcx",
	"Art\\Terrain\\wSSS.pcx",
	"Art\\Terrain\\wOOO.pcx"
});

} // namespace source_literals
} // namespace

#include "platform/guest_rect.h"
#include "platform/terrain_art.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/test_fog.h"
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
#include "civ3/guest/code.h"
#include "civ3/game/biq/resource.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"


namespace civ3::ui {

namespace {

struct MapArtNamesLayout {
	char resource_shadows[0x1c];
	char resources[0x14];
	char victory[0x1c];
	char airfields_shadows[0x30];
	char airfields[0x28];
	char craters[0x18];
	char pollution[0x1c];
	char buildings[0x24];
	char huts[0x1c];
	char yields[0x14];
	char landmarks[0x24];
	char tundra_forests[0x20];
	char plains_forests[0x20];
	char grassland_forests[0x24];
	char landmark_forests[0x1c];
	char territory[0x1c];
	char railroads[0x1c];
	char roads[0x18];
	char snow_mountains[0x20];
	char jungle_mountains[0x24];
	char forest_mountains[0x24];
	char mountains[0x1c];
	char landmark_mountains[0x1c];
	char marsh[0x18];
	char snow_volcanoes[0x20];
	char jungle_volcanoes[0x24];
	char forest_volcanoes[0x24];
	char volcanoes[0x1c];
	char tundra_irrigation[0x24];
	char grass_irrigation[0x1c];
	char plains_irrigation[0x24];
	char desert_irrigation[0x24];
	char waterfalls[0x1c];
	char flood_plains[0x1c];
	char fog[0x1c];
	char landmark_hills[0x18];
	char jungle_hills[0x1c];
	char forest_hills[0x20];
	char hills[0x18];
	char polar_icecaps[0x1c];
};
static_assert(sizeof(MapArtNamesLayout) == 0x4c0);
struct MapArtNames : View<MapArtNames, MapArtNamesLayout> {
	using View::View;
	CIV3_FIELDS(resource_shadows, resources, victory, airfields_shadows, airfields, craters,
	            pollution, buildings, huts, yields, landmarks, tundra_forests,
	            plains_forests, grassland_forests, landmark_forests, territory, railroads, roads,
	            snow_mountains, jungle_mountains, forest_mountains, mountains, landmark_mountains, marsh,
	            snow_volcanoes, jungle_volcanoes, forest_volcanoes, volcanoes, tundra_irrigation, grass_irrigation,
	            plains_irrigation, desert_irrigation, waterfalls, flood_plains, fog, landmark_hills,
	            jungle_hills, forest_hills, hills, polar_icecaps)
};
CIV3_GLOBAL(art_names, art_names, MapArtNames);
CIV3_GLOBAL(resource_shade, resource_shade, uint32_t);
CIV3_GLOBAL(outposts, outpost_list, IdList);
CIV3_GLOBAL(radar_towers, radar_tower_list, IdList);
CIV3_GLOBAL(destroyed_city_sprites, destroyed_city_sprites, embed<Sprite>[3]);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A sprite's bytes, in the arrays of the resources' sprites.
constexpr uint32_t sprite_size = Sprite::size;
// The vector deleting destructor's flags for an array.
constexpr uint32_t delete_array = 3;

// The map's zoom (Map::zoomed_slot) and a tile's width and height on the
// screen by it, halved where it is zoomed out.
// With a depth, from below a frame whose locals the calls keep.
bool zoomed(rc::Cpu& c, uint32_t map, uint32_t depth = 0) {
	return static_cast<uint8_t>(::civ3::Map(c, map).zoomed_at(c, depth)) != 0;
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
	return ::civ3::Map(c, map.addr).tile_xy(c, x, y).addr;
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
	return (t.explored().get() & (1u << (civ3::player(c, u32(player)).id() & 31))) != 0;
}

// A diamond's four lines around the tile drawn at (px, py), as the
// originals compute them: the zoom asked anew for each of the line's
// sizes, of the game's map for the upper two and of the renderer's for the
// lower two.
void outline(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t px, int32_t py, uint32_t color) {
	const auto line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		direct_at<engine::surface_draw_line>(c, 0, Surface(c, surface), u32(x0), u32(y0), u32(x1), u32(y1), color);
	};
	const uint32_t game_map = the_map(c).addr, map = self.map().addr;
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
	if (layers & 0x1) self.draw_terrain(c, x, y, surface, px, py, neighbours);
	if (layers & 0x4010) self.draw_mountains(c, x, y, surface, px, py, layers);
	if (layers & 0x800) self.draw_irrigation(c, player, x, y, surface, px, py);
	if (layers & 0xe) self.draw_rivers(c, x, y, surface, px, py, layers);
	if (layers & 0x40) self.draw_yields(c, x, y, surface, px, py);
	if (layers & 0x20) self.draw_forests(c, x, y, surface, px, py);
	if (layers & 0x60) {
		const uint32_t t = tile_xy(c, self.map(), x, y);
		if (static_cast<uint8_t>(::civ3::Tile(c, t).is_landmark(c)))
			self.draw_landmark_terrain(c, ::civ3::Tile(c, t).terrain_type(c), surface, px, py);
	}
	if (layers & 0x200) self.draw_territory(c, x, y, surface, px, py);
	if (layers & 0x400) {
		self.draw_roads(c, player, x, y, surface, px, py);
		self.draw_railroads(c, player, x, y, surface, px, py);
	}
	if (layers & 0x80) self.draw_buildings(c, player, x, y, surface, px, py);
	if (layers & 0x8000) self.draw_pollution(c, player, x, y, surface, px, py);
	if (layers & 0x1000) self.draw_resources(c, player, x, y, surface, px, py);
	if (layers & 0x2000) self.draw_city_and_victory(c, player, x, y, surface, px, py);
	if (layers & 0x10000) self.draw_layer_10000(c, player, x, y, surface, px, py);
	if (layers & 0x100) {
		self.draw_units(c, player, surface, x, y, px, py);
		self.draw_grid_outline(c, surface, x, y, px, py);
		self.draw_range_outline(c, surface, x, y, px, py);
		self.draw_fog(c, player, surface, x, y, px, py);
	}
}

void map_renderer_draw_tiles(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py, uint32_t surface,
                             gaddr<int32_t> rect, int32_t x, int32_t y, uint32_t layers) {
	// The corners that the screen's tiles under the rectangle go into,
	// where the original's frame has them: the first's x and y, the last's.
	const Frame frame(c);
	auto x0 = frame.local<int32_t>(0xc), y0 = frame.local<int32_t>(0x10);
	auto x1 = frame.local<int32_t>(0x1c), y1 = frame.local<int32_t>(0x14);
	constexpr uint32_t depth = 0x30;
	if (const uint32_t jgl = Surface(c, surface).jgl_surface()) JglSurface(c, jgl).reset_clip_at(c, depth);
	const MainScreen screen = civ3::the_main_screen(c);
	const bool around = on_map(self.map(), x, y);
	if (around) {
		y1 = y + 1;
		y0 = y - 1;
		x0 = x - 1;
		x1 = y == self.map().height() - 1 ? x + 2 : x + 1;
	} else if (rect.addr) {
		const Clip clip(c, rect.addr);
		civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, screen.addr),
			clip.left(), clip.top(), x0.ptr(), y0.ptr());
		civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::MainScreen(c, screen.addr),
			clip.right(), clip.bottom(), x1.ptr(), y1.ptr());
		direct_at<engine::surface_set_clip>(c, depth, Surface(c, surface), Clip(c, rect.addr));
	} else {
		y1 = screen.screen_tile_bottom();
		y0 = screen.screen_tile_top();
		x0 = screen.screen_tile_left();
		x1 = screen.screen_tile_right();
	}
	for (int32_t ty = y0.get(); ty <= y1.get(); ++ty) {
		for (int32_t tx = x0.get(); tx <= x1.get(); ++tx) {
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
			const int32_t tile_x = wrap_x(m, tx), tile_y = wrap_y(m, ty);
			self.draw_tile_at(c, depth, player, sx, sy, surface, neighbours, tile_x, tile_y, layers);
		}
	}
}

void map_renderer_draw_terrain(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                               int32_t py, uint32_t neighbours) {
	// The generator of the polar caps' pictures, a local where the
	// original's frame has it, 4 below the return address.
	const Random rng = civ3::Frame(c).local<Random>(4);
	const auto map = [&] () -> civ3::Map { return self.map(); };
	const int32_t below = wrap_y(map(), y + 1);
	if (x >= 0 && x < map().width() && below >= 0 && below < map().height()) {
		const uint32_t art = static_cast<uint32_t>(::civ3::Tile(c, tile_xy(c, map(), x, wrap_y(map(), y + 1))).get_art(c));
		const uint32_t landmark =
		    static_cast<uint8_t>(::civ3::Tile(c, tile_xy(c, map(), x, y)).is_landmark(c));
		self.draw_terrain_images(c, static_cast<int32_t>(art) >> 8, static_cast<int32_t>(art & 0xff), surface, px, py, neighbours, landmark);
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
		self.draw_polar_icecaps(c, r + (y == 1 ? 8 : 0), surface, px - w / 2, py - h / 2);
		return;
	}
	const int32_t height = map().height();
	if (y < height - 2 || y >= height) return;
	const int32_t h = tile_height(c, map().addr), w = tile_width(c, map().addr);
	self.draw_polar_icecaps(c, r + 0x10 + (y == height - 2 ? 8 : 0), surface, px - w / 2, py + h / 2);
}

void map_renderer_draw_forests(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                               int32_t py) {
	// The generator of the pictures, 0xc below the return address, where
	// the original's frame has it; the calls go below the frame.
	constexpr uint32_t depth = 0x20;
	const Random rng = civ3::Frame(c).local<Random>(0xc);
	const auto at = [&](int32_t tx, int32_t ty) {
		return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, tx, ty).addr;
	};
	const auto terrain = [&](uint32_t t) { return static_cast<int32_t>(::civ3::Tile(c, t).terrain_type_at(c, depth)); };
	const auto base = [&](uint32_t t) { return static_cast<int32_t>(::civ3::Tile(c, t).base_terrain_at(c, depth)); };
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
	const auto draw_forest = [&](auto paint, uint32_t pictures) {
		const uint32_t landmark = static_cast<uint8_t>(Tile(c, t).is_landmark_at(c, depth));
		const auto picture = u32(direct_at<random::draw>(c, depth, rng, pictures) & 0xffff);
		paint(kind, picture, surface, px, py - 12, landmark);
	};
	const auto draw_other = [&](auto paint, uint32_t pictures) {
		const int32_t picture = direct_at<random::draw>(c, depth, rng, pictures) & 0xffff;
		paint(kind, picture, surface, px, py - 12);
	};
	if (terrain(t) == Tile::forest) {
		if (static_cast<uint8_t>(::civ3::Tile(c, t).is_pine_forest_at(c, depth)))
			draw_forest([&](auto... args) { self.draw_forests_pines_at(c, depth, args...); }, 12);
		else if (small)
			draw_forest([&](auto... args) { self.draw_forests_small_at(c, depth, args...); }, 10);
		else
			draw_forest([&](auto... args) { self.draw_forests_large_at(c, depth, args...); }, 8);
	} else if (terrain(t) == Tile::jungle) {
		if (small)
			draw_other([&](auto... args) { self.draw_jungles_small_at(c, depth, args...); }, 12);
		else
			draw_other([&](auto... args) { self.draw_jungles_large_at(c, depth, args...); }, 8);
	} else if (terrain(t) == Tile::marsh) {
		if (small)
			draw_other([&](auto... args) { self.draw_marsh_small_at(c, depth, args...); }, 10);
		else
			draw_other([&](auto... args) { self.draw_marsh_large_at(c, depth, args...); }, 8);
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
	const Random rng = civ3::Frame(c).local<Random>(0xc);
	const auto at = [&](int32_t tx, int32_t ty) {
		return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, tx, ty).addr;
	};
	const auto terrain = [&](uint32_t t) { return static_cast<int32_t>(::civ3::Tile(c, t).terrain_type_at(c, depth)); };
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
	    static_cast<uint8_t>(::civ3::Tile(c, at(x, y)).is_snowcapped_at(c, depth))) {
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
	const auto draw = [&](auto paint, int32_t raise, int32_t zoomed_raise) {
		const int32_t up = zoomed(c, self.map().addr) ? zoomed_raise : raise;
		const uint32_t landmark = static_cast<uint8_t>(::civ3::Tile(c, t).is_landmark_at(c, depth));
		paint(kind, corners, surface, px, py - up, landmark);
	};
	if (layers & 0x10 && terrain(t) == Tile::mountains) {
		draw([&](auto... args) { self.draw_mountains_picture_at(c, depth, args...); }, 24, 12);
	} else if (layers & 0x4000 && terrain(t) == Tile::hills) {
		draw([&](auto... args) { self.draw_hills_at(c, depth, args...); }, 8, 4);
	} else if (layers & 0x10 && terrain(t) == Tile::volcano) {
		// The volcano keeps its corners in the tile [guess: for its smoke].
		Tile(c, t).shake() = static_cast<int32_t>(corners);
		const int32_t up = zoomed(c, self.map().addr) ? 12 : 24;
		::civ3::MapRenderer(c, self.addr).volcano_at(c, depth, kind, static_cast<int32_t>(corners), surface, px, py - up);
	}
}

void map_renderer_draw_rivers(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                              int32_t py, uint32_t layers) {
	// The generator, where the original's frame has it; the calls go below
	// the frame.
	constexpr uint32_t depth = 0x24;
	const Random rng = civ3::Frame(c).local<Random>(8);
	const auto at = [&](int32_t tx, int32_t ty) {
		return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, tx, ty).addr;
	};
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
		bool b = (static_cast<uint8_t>(Tile(c, at(tx, ty)).has_airfield_at(c, depth, 0)) != 0);
		b |= (static_cast<uint8_t>(Tile(c, at(tx, ty)).has_radar_at(c, depth, 0)) != 0);
		b |= (static_cast<uint8_t>(Tile(c, at(tx, ty)).has_outpost_at(c, depth, 0)) != 0);
		b |= (static_cast<uint8_t>(Tile(c, at(tx, ty)).has_fortress_at(c, depth, 0)) != 0);
		b |= (static_cast<uint8_t>(Tile(c, at(tx, ty)).has_barricade_at(c, depth, 0)) != 0);
		b |= (static_cast<uint8_t>(Tile(c, at(tx, ty)).has_goody_hut_at(c, depth, 0)) != 0);
		b |= (static_cast<uint8_t>(Tile(c, at(tx, ty)).has_camp_at(c, depth, 0)) != 0);
		if (second_barricade) b |= (static_cast<uint8_t>(Tile(c, at(tx, ty)).has_barricade_at(c, depth, 0)) != 0);
		b |= Tile(c, at(tx, ty)).get_unknown_24_at(c, depth) != 0;
		return b;
	};
	const auto city_or_colony = [&](int32_t tx, int32_t ty) {
		const bool city = direct_at<tile::has_city>(c, depth, Tile(c, at(tx, ty)));
		return direct_at<tile::has_colony>(c, depth, Tile(c, at(tx, ty))) || city;
	};
	const auto high = [&](int32_t tx, int32_t ty) {
		const auto t = static_cast<int32_t>(Tile(c, at(tx, ty)).terrain_type_at(c, depth));
		return t == Tile::mountains || t == Tile::volcano;
	};
	const auto river_bits = [&](int32_t tx, int32_t ty) { return static_cast<uint8_t>(Tile(c, at(tx, ty)).get_rivers_at(c, depth)); };
	const auto flood = [&](int32_t tx, int32_t ty) { return Tile(c, at(tx, ty)).terrain_type_at(c, depth) == Tile::flood_plain; };
	const auto coastal = [&](int32_t tx, int32_t ty) { return Tile(c, at(tx, ty)).base_terrain_at(c, depth) == Tile::coast; };
	const auto feature = [&](int32_t tx, int32_t ty, uint32_t bit) { return (Tile(c, at(tx, ty)).get_features_at(c, depth) >> bit & 1) != 0; };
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
		const bool here = Tile(c, at(tx, ty)).terrain_type_at(c, depth) == Tile::mountains ||
		                  Tile(c, at(tx, ty)).terrain_type_at(c, depth) == Tile::volcano ||
		                  direct_at<tile::has_city>(c, depth, Tile(c, at(tx, ty)));
		blocked |= direct_at<tile::has_colony>(c, depth, Tile(c, at(tx, ty))) || here;
		blocked |= under(tx, ty, false);
		coast |= coastal(tx, ty);
		features |= feature(tx, ty, 24);
	}
	if (floods) {
		if (layers & 0x8) ::civ3::MapRenderer(c, self.addr).flood_plains_at(c, depth, static_cast<int32_t>(floods), surface, px, py);
		variant = 0;
	}
	// A river's end (one side only) is its mouth where no neighbour is coast.
	const uint32_t picture = std::popcount(rivers) == 1 ? !coast : u32(variant);
	if (!rivers && !features) return;
	if ((layers & 0x2 && !blocked) || (layers & 0x4 && blocked))
		::civ3::MapRenderer(c, self.addr).rivers_picture_at(c, depth, static_cast<int32_t>(rivers), static_cast<int32_t>(picture), surface, px, py);
}


namespace {

// The map's art (slot 72): each file of the terrain's, its name's place in
// the exe (in one of its three tables of names, or after the names'
// first, art_names), the renderer's
// copy of the name it last read, what more the file needs, and its runs of
// sprites.
enum class Special : uint8_t { none, fog, territory };
using ArtPath = gaddr<const char> (*)(rc::Cpu&);
template <auto Field> gaddr<const char> named_art(rc::Cpu& c) {
	return gaddr<const char>((art_names(c).*Field)().addr);
}
template <auto Files, uint32_t Index> gaddr<const char> terrain_art(rc::Cpu&) {
	return gaddr<const char>(Files->ptr().addr + Index * sizeof(char[0x104]));
}

using CachedPath = Text<0x104> (*)(MapRenderer);
template <auto Field, uint32_t Index> Text<0x104> cached_path(MapRenderer renderer) {
	return (renderer.*Field)()[Index];
}
struct Art {
	ArtPath file;
	CachedPath loaded;
	Special special;
	uint32_t runs;
	// Where the name read is kept, where not at `loaded`: the original
	// keeps one file's at another's, so that both are read every time.
	CachedPath kept = nullptr;
};
// A run of sprites cut from the picture, row by row: the first's place in
// the renderer, its corner in the picture, their size, how many across and
// down, and the step in the renderer from one to the next across and down.
using SpriteAt = Sprite (*)(MapRenderer, uint32_t);

template <auto Field> Sprite atlas_sprite(MapRenderer renderer, uint32_t index) {
	return (renderer.*Field)()[index];
}

template <auto Field> Sprite individual_sprite(MapRenderer renderer, uint32_t) {
	return (renderer.*Field)();
}

struct Run {
	SpriteAt sprite;
	uint32_t first;
	int32_t x, y, w, h, cols, rows;
	uint32_t col_step, row_step;
};
constexpr Art arts[] = {
	{terrain_art<&::source_literals::art_terrain_files, 0>, cached_path<&MapRenderer::cached_terrain_paths, 0>, Special::none, 1},
	{terrain_art<&::source_literals::art_terrain_files, 1>, cached_path<&MapRenderer::cached_terrain_paths, 1>, Special::none, 1},
	{terrain_art<&::source_literals::art_terrain_files, 2>, cached_path<&MapRenderer::cached_terrain_paths, 2>, Special::none, 1},
	{terrain_art<&::source_literals::art_terrain_files, 3>, cached_path<&MapRenderer::cached_terrain_paths, 3>, Special::none, 1},
	{terrain_art<&::source_literals::art_terrain_files, 4>, cached_path<&MapRenderer::cached_terrain_paths, 4>, Special::none, 1},
	{terrain_art<&::source_literals::art_terrain_files, 5>, cached_path<&MapRenderer::cached_terrain_paths, 5>, Special::none, 1},
	{terrain_art<&::source_literals::art_terrain_files, 6>, cached_path<&MapRenderer::cached_terrain_paths, 6>, Special::none, 1},
	{terrain_art<&::source_literals::art_terrain_files, 7>, cached_path<&MapRenderer::cached_terrain_paths, 7>, Special::none, 1},
	{terrain_art<&::source_literals::art_terrain_files, 8>, cached_path<&MapRenderer::cached_terrain_paths, 8>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 0>, cached_path<&MapRenderer::cached_art_paths, 22>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 1>, cached_path<&MapRenderer::cached_art_paths, 23>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 2>, cached_path<&MapRenderer::cached_art_paths, 24>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 3>, cached_path<&MapRenderer::cached_art_paths, 25>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 4>, cached_path<&MapRenderer::cached_art_paths, 26>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 5>, cached_path<&MapRenderer::cached_art_paths, 27>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 6>, cached_path<&MapRenderer::cached_art_paths, 28>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 7>, cached_path<&MapRenderer::cached_art_paths, 29>, Special::none, 1},
	{terrain_art<&::source_literals::art_low_terrain_files, 8>, cached_path<&MapRenderer::cached_art_paths, 30>, Special::none, 1},
	{named_art<&MapArtNames::polar_icecaps>, cached_path<&MapRenderer::cached_art_paths, 36>, Special::none, 1},
	{named_art<&MapArtNames::hills>, cached_path<&MapRenderer::cached_art_paths, 8>, Special::none, 1},
	{named_art<&MapArtNames::forest_hills>, cached_path<&MapRenderer::cached_art_paths, 9>, Special::none, 1},
	{named_art<&MapArtNames::jungle_hills>, cached_path<&MapRenderer::cached_art_paths, 10>, Special::none, 1},
	{named_art<&MapArtNames::landmark_hills>, cached_path<&MapRenderer::cached_art_paths, 19>, Special::none, 1},
	{named_art<&MapArtNames::fog>, cached_path<&MapRenderer::cached_art_paths, 3>, Special::fog, 1},
	{named_art<&MapArtNames::flood_plains>, cached_path<&MapRenderer::cached_art_paths, 2>, Special::none, 1},
	{terrain_art<&::source_literals::art_river_files, 0>, cached_path<&MapRenderer::cached_river_paths, 0>, Special::none, 1},
	{terrain_art<&::source_literals::art_river_files, 1>, cached_path<&MapRenderer::cached_river_paths, 1>, Special::none, 1},
	{named_art<&MapArtNames::waterfalls>, cached_path<&MapRenderer::cached_art_paths, 45>, Special::none, 1},
	{named_art<&MapArtNames::desert_irrigation>, cached_path<&MapRenderer::cached_art_paths, 11>, Special::none, 1},
	{named_art<&MapArtNames::plains_irrigation>, cached_path<&MapRenderer::cached_art_paths, 13>, Special::none, 1},
	{named_art<&MapArtNames::grass_irrigation>, cached_path<&MapRenderer::cached_art_paths, 12>, Special::none, 1},
	{named_art<&MapArtNames::tundra_irrigation>, cached_path<&MapRenderer::cached_art_paths, 14>, Special::none, 1},
	{named_art<&MapArtNames::volcanoes>, cached_path<&MapRenderer::cached_art_paths, 32>, Special::none, 1},
	{named_art<&MapArtNames::forest_volcanoes>, cached_path<&MapRenderer::cached_art_paths, 33>, Special::none, 1},
	{named_art<&MapArtNames::jungle_volcanoes>, cached_path<&MapRenderer::cached_art_paths, 34>, Special::none, 1},
	{named_art<&MapArtNames::snow_volcanoes>, cached_path<&MapRenderer::cached_art_paths, 35>, Special::none, 1},
	{named_art<&MapArtNames::marsh>, cached_path<&MapRenderer::cached_art_paths, 31>, Special::none, 3, cached_path<&MapRenderer::cached_art_paths, 4>},
	{named_art<&MapArtNames::landmark_mountains>, cached_path<&MapRenderer::cached_art_paths, 20>, Special::none, 1},
	{named_art<&MapArtNames::mountains>, cached_path<&MapRenderer::cached_art_paths, 15>, Special::none, 1},
	{named_art<&MapArtNames::forest_mountains>, cached_path<&MapRenderer::cached_art_paths, 16>, Special::none, 1},
	{named_art<&MapArtNames::jungle_mountains>, cached_path<&MapRenderer::cached_art_paths, 17>, Special::none, 1},
	{named_art<&MapArtNames::snow_mountains>, cached_path<&MapRenderer::cached_art_paths, 18>, Special::none, 1},
	{named_art<&MapArtNames::roads>, cached_path<&MapRenderer::cached_art_paths, 40>, Special::none, 1},
	{named_art<&MapArtNames::railroads>, cached_path<&MapRenderer::cached_art_paths, 39>, Special::none, 1},
	{named_art<&MapArtNames::territory>, cached_path<&MapRenderer::cached_art_paths, 42>, Special::territory, 1},
	{named_art<&MapArtNames::landmark_forests>, cached_path<&MapRenderer::cached_art_paths, 21>, Special::none, 4},
	{named_art<&MapArtNames::grassland_forests>, cached_path<&MapRenderer::cached_art_paths, 4>, Special::none, 6},
	{named_art<&MapArtNames::plains_forests>, cached_path<&MapRenderer::cached_art_paths, 5>, Special::none, 3},
	{named_art<&MapArtNames::tundra_forests>, cached_path<&MapRenderer::cached_art_paths, 6>, Special::none, 3},
	{named_art<&MapArtNames::landmarks>, cached_path<&MapRenderer::cached_art_paths, 46>, Special::none, 1},
	{named_art<&MapArtNames::yields>, cached_path<&MapRenderer::cached_art_paths, 43>, Special::none, 3},
	{named_art<&MapArtNames::huts>, cached_path<&MapRenderer::cached_art_paths, 7>, Special::none, 2},
	{named_art<&MapArtNames::buildings>, cached_path<&MapRenderer::cached_art_paths, 41>, Special::none, 5},
	{named_art<&MapArtNames::pollution>, cached_path<&MapRenderer::cached_art_paths, 37>, Special::none, 1},
	{named_art<&MapArtNames::craters>, cached_path<&MapRenderer::cached_art_paths, 38>, Special::none, 1},
	{named_art<&MapArtNames::airfields>, cached_path<&MapRenderer::cached_art_paths, 0>, Special::none, 3},
	{named_art<&MapArtNames::airfields_shadows>, cached_path<&MapRenderer::cached_art_paths, 1>, Special::none, 3},
	{named_art<&MapArtNames::victory>, cached_path<&MapRenderer::cached_art_paths, 44>, Special::none, 1},
};
constexpr Run runs[] = {
	{atlas_sprite<&MapRenderer::terrain_sprites>, 0, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 81, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 162, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 243, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 324, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 405, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 486, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 567, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 648, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 0, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 81, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 162, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 243, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 324, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 405, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 486, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 567, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 648, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::polar_icecap_tiles>, 0, 0, 0, 128, 64, 8, 4, 1, 8},
	{atlas_sprite<&MapRenderer::hill_sprites>, 0, 0, 0, 128, 72, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::hill_sprites>, 16, 0, 0, 128, 72, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::hill_sprites>, 32, 0, 0, 128, 72, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::landmark_hills>, 0, 0, 0, 128, 72, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::fog_tiles>, 0, 0, 0, 128, 64, 9, 9, 1, 9},
	{atlas_sprite<&MapRenderer::flood_plain_tiles>, 0, 0, 0, 128, 64, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::river_sprites>, 0, 0, 0, 128, 64, 4, 4, 2, 8},
	{atlas_sprite<&MapRenderer::river_sprites>, 1, 0, 0, 128, 64, 4, 4, 2, 8},
	{atlas_sprite<&MapRenderer::waterfall_tiles>, 0, 0, 0, 128, 64, 4, 1, 1, 0},
	{atlas_sprite<&MapRenderer::irrigation_tiles>, 0, 0, 0, 128, 64, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::irrigation_tiles>, 16, 0, 0, 128, 64, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::irrigation_tiles>, 32, 0, 0, 128, 64, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::irrigation_tiles>, 48, 0, 0, 128, 64, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::volcano_tiles>, 0, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::volcano_tiles>, 16, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::volcano_tiles>, 32, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::volcano_tiles>, 48, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::large_marsh>, 0, 0, 0, 128, 88, 4, 3, 1, 4}, {atlas_sprite<&MapRenderer::small_marsh>, 4, 512, 176, 128, 88, 1, 1, 0, 0}, {atlas_sprite<&MapRenderer::small_marsh>, 5, 0, 264, 128, 88, 5, 1, 1, 0},
	{atlas_sprite<&MapRenderer::landmark_mountains>, 0, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::mountain_tiles>, 0, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::mountain_tiles>, 16, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::mountain_tiles>, 32, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::mountain_tiles>, 48, 0, 0, 128, 88, 4, 4, 1, 4},
	{atlas_sprite<&MapRenderer::road_tiles>, 0, 0, 0, 128, 64, 16, 16, 1, 16},
	{atlas_sprite<&MapRenderer::railroad_tiles>, 0, 0, 0, 128, 64, 16, 17, 1, 16},
	{atlas_sprite<&MapRenderer::border_sprites>, 0, 0, 0, 128, 72, 2, 4, 1, 2},
	{atlas_sprite<&MapRenderer::landmark_large_forests>, 0, 0, 0, 128, 88, 4, 3, 1, 4}, {atlas_sprite<&MapRenderer::landmark_small_forests>, 4, 512, 176, 128, 88, 2, 1, 1, 0}, {atlas_sprite<&MapRenderer::landmark_small_forests>, 6, 0, 264, 128, 88, 6, 2, 1, 4}, {atlas_sprite<&MapRenderer::landmark_pines>, 6, 0, 440, 128, 88, 6, 1, 1, 0},
	{atlas_sprite<&MapRenderer::large_jungles>, 0, 0, 0, 128, 88, 4, 3, 1, 4}, {atlas_sprite<&MapRenderer::small_jungles>, 4, 512, 176, 128, 88, 2, 1, 1, 0}, {atlas_sprite<&MapRenderer::small_jungles>, 6, 0, 264, 128, 88, 6, 1, 1, 0}, {atlas_sprite<&MapRenderer::large_forests>, 0, 0, 352, 128, 88, 4, 2, 1, 4}, {atlas_sprite<&MapRenderer::small_forests>, 0, 0, 528, 128, 88, 5, 2, 1, 5}, {atlas_sprite<&MapRenderer::pine_forests>, 0, 0, 704, 128, 88, 6, 2, 1, 6},
	{atlas_sprite<&MapRenderer::large_forests>, 8, 0, 352, 128, 88, 4, 2, 1, 4}, {atlas_sprite<&MapRenderer::small_forests>, 10, 0, 528, 128, 88, 5, 2, 1, 5}, {atlas_sprite<&MapRenderer::pine_forests>, 12, 0, 704, 128, 88, 6, 2, 1, 6},
	{atlas_sprite<&MapRenderer::large_forests>, 16, 0, 352, 128, 88, 4, 2, 1, 4}, {atlas_sprite<&MapRenderer::small_forests>, 20, 0, 528, 128, 88, 5, 2, 1, 5}, {atlas_sprite<&MapRenderer::pine_forests>, 24, 0, 704, 128, 88, 6, 2, 1, 6},
	{atlas_sprite<&MapRenderer::landmark_markers>, 0, 0, 0, 128, 64, 1, 7, 0, 1},
	{atlas_sprite<&MapRenderer::grassland_yields>, 0, 0, 0, 128, 64, 3, 3, 1, 3}, {atlas_sprite<&MapRenderer::desert_yields>, 0, 0, 192, 128, 64, 3, 2, 1, 15}, {atlas_sprite<&MapRenderer::flood_plain_yields>, 0, 0, 320, 128, 64, 3, 1, 1, 0},
	{atlas_sprite<&MapRenderer::goody_huts>, 0, 0, 0, 128, 64, 3, 2, 1, 3}, {atlas_sprite<&MapRenderer::goody_huts>, 6, 0, 128, 128, 64, 2, 1, 1, 0},
	{atlas_sprite<&MapRenderer::fortresses>, 0, 0, 0, 128, 64, 1, 4, 0, 1}, {atlas_sprite<&MapRenderer::colonies>, 0, 128, 0, 128, 64, 1, 4, 0, 1}, {individual_sprite<&MapRenderer::camp_sprite>, 0, 256, 0, 128, 64, 1, 1, 0, 0},
	{individual_sprite<&MapRenderer::mine_sprite>, 0, 256, 64, 128, 64, 1, 1, 0, 0}, {atlas_sprite<&MapRenderer::barricades>, 0, 384, 0, 128, 64, 1, 4, 0, 1},
	{atlas_sprite<&MapRenderer::pollution_tiles>, 0, 0, 0, 128, 64, 5, 5, 1, 5},
	{atlas_sprite<&MapRenderer::crater_tiles>, 0, 0, 0, 128, 64, 5, 5, 1, 5},
	{atlas_sprite<&MapRenderer::airfields>, 0, 0, 0, 128, 64, 2, 1, 1, 0}, {atlas_sprite<&MapRenderer::outpost_sprites>, 0, 0, 64, 128, 128, 3, 1, 1, 0}, {atlas_sprite<&MapRenderer::radar_sprites>, 0, 0, 192, 128, 128, 1, 1, 0, 0},
	{atlas_sprite<&MapRenderer::airfield_shadows>, 0, 0, 0, 128, 64, 2, 1, 1, 0}, {atlas_sprite<&MapRenderer::outpost_shadows>, 0, 0, 64, 128, 128, 3, 1, 1, 0}, {atlas_sprite<&MapRenderer::radar_shadows>, 0, 0, 192, 128, 128, 1, 1, 0, 0},
	{individual_sprite<&MapRenderer::victory_sprite>, 0, 0, 0, 128, 64, 1, 1, 0, 0},
};

} // namespace

void map_renderer_load_images(rc::Cpu& c, MapRenderer self) {
	// The picture's surface, where the original's frame has it; the calls go
	// below the frame.
	constexpr uint32_t depth = 0x2ec;
	const uint32_t surface = Frame(c).local<Surface>(0x2c4).addr;
	direct_at<engine::surface_construct>(c, depth, Surface(c, surface));
	const auto read = [&](uint32_t path) { return direct_at<engine::pcx_read>(c, depth, Surface(c, surface), path, 0, 0, 0x100, 2); };
	const auto resolve = [&](uint32_t file) {
		return direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(file), true).addr;
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		direct_at<engine::sprite_from_surface>(c, depth, Sprite(c, sprite), Surface(c, surface), x, y, w, h, 1, 1);
	};
	const Run* run = runs;
	for (const Art& art : arts) {
		const uint32_t path = resolve(art.file(c).addr);
		const auto loaded = art.loaded(self);
		// A file the renderer has read last keeps its sprites.
		if (crt::same_ignoring_case(c, path, loaded.addr)) {
			run += art.runs;
			continue;
		}
		Bytes(c, art.kept ? art.kept(self).addr : loaded.addr).strcpy(Bytes(c, path));
		const uint32_t result = read(path);
		if (art.special == Special::fog) {
			// The original keeps the scenario file's palette and dimensions
			// and replaces only its pixel indices (0xa2000 bytes at 0x00686468,
			// identical to the decoded base install's FogOfWar.pcx).
			const uint32_t jgl = Surface(c, surface).jgl_surface();
			const uint32_t pixels = jgl ? JglSurface(c, jgl).lock_at(c, depth) : result;
			const Bytes target(c, pixels);
#ifdef CIV3_TESTER
			target.copy(tester_fog_indices(c),
			            platform::terrain_art::fog_width * platform::terrain_art::fog_height);
#else
			const auto indices = platform::terrain_art::fog_indices();
			target.copy(indices.data(), indices.size());
#endif
		} else if (art.special == Special::territory) {
			// Its first two colours transparent [guess].
			direct_at<engine::surface_set_transparent>(c, depth, Surface(c, surface), 0, 0xff);
			direct_at<engine::surface_set_transparent>(c, depth, Surface(c, surface), 1, 0xff);
		}
		for (uint32_t k = 0; k < art.runs; ++k, ++run)
			for (int32_t r = 0; r < run->rows; ++r)
				for (int32_t col = 0; col < run->cols; ++col)
					cut(run->sprite(self, run->first + u32(r) * run->row_step + u32(col) * run->col_step).addr, run->x + col * run->w,
					    run->y + r * run->h, run->w, run->h);
	}
	// The resources' sprites anew, where the scenario has goods: cells of 49
	// pixels a 50 apart, as many as the pictures hold, in arrays of the
	// heap, the old ones deleted.
	for (auto sprites : {self.resource_sprites(), self.resource_shadow_sprites()}) {
		if (const uint32_t old = sprites.get()) {
			Sprite(c, old).delete_vector_at(c, depth, delete_array);
			sprites.set(0);
		}
	}
	if (civ3::the_scenario(c).resource_count()) {
		// The shadows take the pictures' count of cells.
		read(resolve(art_names(c).resources().addr));
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		const int32_t cols = static_cast<int32_t>(jgl ? ::civ3::JglSurface(c, jgl).width_at(c, depth) : 0) / 50;
		const uint32_t jgl2 = Surface(c, surface).jgl_surface();
		const int32_t rows = static_cast<int32_t>(jgl2 ? ::civ3::JglSurface(c, jgl2).height_at(c, depth) : 0) / 50;
		const auto cells = [&](Ptr<Sprite> at) {
			if (!cols || !rows) return;
			const uint32_t count = u32(cols) * u32(rows);
			const uint32_t block = direct_at<crt::operator_new>(c, depth, count * sprite_size + 4).addr;
			uint32_t sprites = 0;
			if (block) {
				deref(c, gaddr<uint32_t>(block)) = count;
				sprites = block + 4;
				direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(sprites), sprite_size,
				                                               static_cast<int32_t>(count), code_of<&engine::sprite_construct>().addr,
				                                               code_of<&engine::sprite_destruct>().addr);
			}
			at.set(sprites);
			for (int32_t r = 0; r < rows; ++r)
				for (int32_t col = 0; col < cols; ++col)
					cut(at[u32(r) * u32(cols) + u32(col)].addr, 1 + 50 * col, 1 + 50 * r, 0x31, 0x31);
		};
		cells(self.resource_sprites());
		read(resolve(art_names(c).resource_shadows().addr));
		cells(self.resource_shadow_sprites());
	}
	direct_at<engine::surface_release>(c, depth, Surface(c, surface));
	direct_at<engine::surface_destruct>(c, depth, Surface(c, surface));
}

void map_renderer_draw_irrigation(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                  int32_t px, int32_t py) {
	const auto irrigated = [&](int32_t tx, int32_t ty) {
		return static_cast<uint8_t>(::civ3::Tile(c, tile_xy(c, self.map(), tx, ty)).has_irrigation(c, u32(player))) != 0;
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
	self.draw_irrigation_picture(c, ::civ3::Tile(c, t).base_terrain(c), static_cast<int32_t>(corners), surface, px, py);
}

void map_renderer_draw_grid(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t, int32_t, int32_t px,
                            int32_t py) {
	if (!self.grid() && (static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) || !the_tutorial(c).on()))
		return;
	outline(c, self, surface, px, py, self.grid_color());
}

void map_renderer_draw_range(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t x, int32_t y, int32_t px,
                             int32_t py) {
	if (!self.range_shown()) return;
	const int32_t range = self.range();
	if (civ3::direct<civ3::map::distance_sum>(c, civ3::Map(c, the_map(c).addr), self.range_x(),
		self.range_y(), x, y) > range)
		return;
	outline(c, self, surface, px, py, self.range_color());
}

uint32_t map_renderer_resource_sprite(rc::Cpu&, MapRenderer self, int32_t icon, bool shadow) {
	const auto sprites = shadow ? self.resource_shadow_sprites() : self.resource_sprites();
	return sprites[u32(icon)].addr;
}

// The pictures' first, each array through its first sprite's vector
// deleting destructor.
void map_renderer_free_resource_sprites(rc::Cpu& c, MapRenderer self) {
	for (auto sprites : {self.resource_sprites(), self.resource_shadow_sprites()}) {
		if (const uint32_t array = sprites.get()) {
			Sprite(c, array).delete_vector(c, delete_array);
			sprites.set(0);
		}
	}
}

// The base's destructor: its surface's, which it is (a jump to it).
void map_renderer_base_destruct(rc::Cpu& c, MapRenderer self) { direct<engine::surface_destruct>(c, self.surface()); }

void map_renderer_base_toggle(rc::Cpu&, MapRenderer self) { self.grid() = self.grid() ^ 1; }

MapRenderer map_renderer_base_delete(rc::Cpu& c, MapRenderer self, uint32_t flags) {
	civ3::direct_at<civ3::ui::map_renderer_base_destruct>(c, 4, civ3::MapRenderer(c, self.addr));
	if (flags & 1) direct_at<crt::operator_delete>(c, 4, gaddr<void>(self.addr));
	return self;
}

// A surface with the base's vtable, no grid nor range shown, both colours
// none (-1), no tile to show the range around and no map.
MapRenderer map_renderer_base_construct(rc::Cpu& c, MapRenderer self) {
	direct<engine::surface_construct>(c, self.surface());
	self.vtable() = CIV3_VTABLE(map_renderer_base_vtable);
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
uint32_t scale(rc::Cpu& c) { return civ3::the_scenario(c).map_zoomed().get() ? 2 : 1; }
void draw(rc::Cpu& c, uint32_t depth, uint32_t sprite, uint32_t surface, int32_t px, int32_t py) {
	direct_at<engine::sprite_draw_scaled>(c, depth, Sprite(c, sprite), Surface(c, surface), u32(px), u32(py), 1, 1, scale(c), Palette(c, 0));
}
void draw_shaded(rc::Cpu& c, uint32_t depth, uint32_t sprite, uint32_t surface, int32_t px, int32_t py) {
	direct_at<engine::sprite_draw_shaded_scaled>(c, depth, Sprite(c, sprite), Surface(c, surface), u32(px), u32(py), resource_shade(c).get(), 1, 1, scale(c), Palette(c, 0));
}

// The debug bits, which a network game clears its 4 and 8 of first; 8
// shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
uint32_t debug_bits(rc::Cpu& c, uint32_t depth) {
	const Game game = the_game(c);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~network_cleared;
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
	const auto id = static_cast<int16_t>(::civ3::Tile(c, t.addr).get_building_at(c, depth));
	const uint32_t building = IdList(c, list).object(id);
	return building ? MapBuilding(c, building).owner() : player;
}

// A building raised by half a tile, its shadow shaded first.
void draw_raised(rc::Cpu& c, Sprite shadow, Sprite picture, uint32_t surface,
                 int32_t px, int32_t py) {
	constexpr uint32_t depth = 0x10;
	const int32_t y = py - 0x40 / static_cast<int32_t>(scale(c));
	draw_shaded(c, depth, shadow.addr, surface, px, y);
	draw(c, depth, picture.addr, surface, px, y);
}

int32_t era(rc::Cpu& c, int32_t player) { return civ3::player(c, u32(player)).era(); }

} // namespace

bool map_renderer_clean_map(rc::Cpu& c, MapRenderer) { return (debug_bits(c, 0) & 1) != 0; }

void map_renderer_draw_view(rc::Cpu& c, MapRenderer self, int32_t player, int32_t a1, int32_t a2, uint32_t surface,
                            int32_t a4, int32_t a5, int32_t a6) {
	const int32_t who = (debug_bits(c, 8) & reveal_all) == reveal_all ? 0 : player;
	civ3::direct_at<civ3::ui::map_renderer_base_draw_layers>(c, 8, civ3::MapRenderer(c, self.addr), who, a1, a2,
		surface, a4, a5, a6);
	if (const uint32_t jgl = Surface(c, surface).jgl_surface()) JglSurface(c, jgl).reset_clip(c);
}

void map_renderer_draw_airfield(rc::Cpu& c, MapRenderer self, int32_t player, int32_t, int32_t, uint32_t surface,
                                int32_t px, int32_t py) {
	constexpr uint32_t depth = 0x10;
	const int32_t index = (era(c, player) - 1) / 2;
	draw_shaded(c, depth, self.airfield_shadows()[u32(index)].addr, surface, px, py);
	draw(c, depth, self.airfields()[u32(index)].addr, surface, px, py);
}

void map_renderer_draw_camp(rc::Cpu& c, MapRenderer self, int32_t, uint32_t surface, int32_t px, int32_t py) {
	draw(c, 0, self.camp_sprite().addr, surface, px, py);
}

void map_renderer_draw_terrain_images(rc::Cpu& c, MapRenderer self, int32_t file, int32_t picture, uint32_t surface,
                                      int32_t px, int32_t py, uint32_t neighbours, bool landmark) {
	// The tile's rectangle and the surface's clip as it was, where the
	// original's frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x30;
	const Clip rect = Frame(c).local<Clip>(0x20), old = Frame(c).local<Clip>(0x10);
	const bool clip = !(neighbours & 1);
	if (clip) {
		if (const uint32_t jgl = Surface(c, surface).jgl_surface()) JglSurface(c, jgl).get_clip_at(c, depth, old);
		const Map map = self.map();
		const int32_t w = tile_width(c, map, depth), h = tile_height(c, map, depth);
		rect.left() = px;
		rect.top() = py;
		rect.right() = px + w;
		rect.bottom() = py + h;
		civ3::platform_at<platform::rect::intersect>(c, depth, rect.addr, rect.addr, old.addr);
		direct_at<engine::surface_set_clip>(c, depth, Surface(c, surface), rect);
	}
	draw(c, depth, (landmark ? self.landmark_terrain_sprites()[u32(file * 81 + picture)] : self.terrain_sprites()[u32(file * 81 + picture)]).addr, surface, px, py);
	if (clip) direct_at<engine::surface_set_clip>(c, depth, Surface(c, surface), old);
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
	const int32_t h = tile_height(c, the_map(c).addr, depth) / 2, w = tile_width(c, the_map(c).addr, depth) / 2;
	civ3::direct_at<civ3::cities::draw_framed>(c, depth, civ3::City(c, city.addr), surface, px + w, py + h, 0, 1, 1,
		static_cast<int32_t>(scale(c)));
}

void map_renderer_draw_colony(rc::Cpu& c, MapRenderer self, int32_t player, int32_t, int32_t, uint32_t surface,
                              int32_t px, int32_t py) {
	draw(c, 0, self.colonies()[u32(era(c, player))].addr, surface, px, py);
}
void map_renderer_draw_fortress(rc::Cpu& c, MapRenderer self, int32_t player, int32_t, int32_t, uint32_t surface,
                                int32_t px, int32_t py) {
	draw(c, 0, self.fortresses()[u32(era(c, player))].addr, surface, px, py);
}
void map_renderer_draw_barricade(rc::Cpu& c, MapRenderer self, int32_t player, int32_t, int32_t, uint32_t surface,
                                 int32_t px, int32_t py) {
	draw(c, 0, self.barricades()[u32(era(c, player))].addr, surface, px, py);
}

void map_renderer_draw_flood_plains(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                    int32_t py) {
	draw(c, 0, self.flood_plain_tiles()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_goody_hut(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                 int32_t py) {
	draw(c, 0, self.goody_huts()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_polar_icecaps(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py) {
	draw(c, 0, self.polar_icecap_tiles()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_pollution_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                         int32_t py) {
	draw(c, 0, self.pollution_tiles()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_craters(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px, int32_t py) {
	draw(c, 0, self.crater_tiles()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_railroads_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                         int32_t py) {
	draw(c, 0, self.railroad_tiles()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_roads_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py) {
	draw(c, 0, self.road_tiles()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_waterfall(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                 int32_t py) {
	draw(c, 0, self.waterfall_tiles()[u32(picture)].addr, surface, px, py);
}

void map_renderer_draw_forests_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark) {
	draw(c, 0, landmark ? self.landmark_large_forests()[u32(picture)].addr : self.large_forests()[u32(kind * 8 + picture)].addr, surface, px, py);
}
void map_renderer_draw_forests_pines(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark) {
	draw(c, 0, landmark ? self.landmark_pines()[u32(picture)].addr : self.pine_forests()[u32(kind * 12 + picture)].addr, surface, px,
	     py);
}
void map_renderer_draw_forests_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark) {
	draw(c, 0, landmark ? self.landmark_small_forests()[u32(picture)].addr : self.small_forests()[u32(kind * 10 + picture)].addr, surface, px,
	     py);
}

void map_renderer_draw_resource(rc::Cpu& c, MapRenderer self, int32_t icon, int32_t player, int32_t x, int32_t y,
                                uint32_t surface, int32_t px, int32_t py) {
	// The original keeps `self` in a slot of its frame.
	if ((debug_bits(c, 4) & reveal_all) != reveal_all &&
	    direct_at<tile::resource_visible_to>(c, 4, tile_of(c, 8, x, y), player) == -1)
		return;
	constexpr uint32_t depth = 0x14;
	const auto at = [&](Sprite sprite, bool shaded) {
		const int32_t h = tile_height(c, the_map(c).addr, depth) / 2, w = tile_width(c, the_map(c).addr, depth) / 2;
		// The icons are 49 pixels square, halved zoomed out.
		const int32_t half = 0x31 / (civ3::the_scenario(c).map_zoomed().get() ? 4 : 2);
		if (shaded) draw_shaded(c, depth, sprite.addr, surface, px + w - half, py + h - half);
		else draw(c, depth, sprite.addr, surface, px + w - half, py + h - half);
	};
	at(self.resource_shadow_sprites()[u32(icon)], true);
	at(self.resource_sprites()[u32(icon)], false);
}

void map_renderer_draw_hills(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface, int32_t px,
                             int32_t py, bool landmark) {
	draw(c, 0, landmark ? self.landmark_hills()[u32(corners)].addr : self.hill_sprites()[u32(kind * 16 + corners)].addr, surface, px,
	     py);
}
void map_renderer_draw_mountains_picture(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface,
                                         int32_t px, int32_t py, bool landmark) {
	draw(c, 0, landmark ? self.landmark_mountains()[u32(corners)].addr : self.mountain_tiles()[u32(kind * 16 + corners)].addr, surface, px,
	     py);
}
void map_renderer_draw_volcano(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface,
                               int32_t px, int32_t py) {
	draw(c, 0, self.volcano_tiles()[u32(kind * 16 + corners)].addr, surface, px, py);
}

void map_renderer_draw_irrigation_picture(rc::Cpu& c, MapRenderer self, int32_t terrain, int32_t corners,
                                          uint32_t surface, int32_t px, int32_t py) {
	const int32_t kind = terrain >= 4 ? 2 : terrain;
	draw(c, 4, self.irrigation_tiles()[u32(kind * 16 + corners)].addr, surface, px, py);
}

void map_renderer_draw_jungles_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py) {
	draw(c, 0, self.large_jungles()[u32(kind * 8 + picture)].addr, surface, px, py);
}
void map_renderer_draw_jungles_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py) {
	draw(c, 0, self.small_jungles()[u32(kind * 12 + picture)].addr, surface, px, py);
}
void map_renderer_draw_marsh_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                   int32_t px, int32_t py) {
	draw(c, 0, self.large_marsh()[u32(kind * 8 + picture)].addr, surface, px, py);
}
void map_renderer_draw_marsh_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                   int32_t px, int32_t py) {
	draw(c, 0, self.small_marsh()[u32(kind * 12 + picture)].addr, surface, px, py);
}

void map_renderer_draw_mine(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t px, int32_t py) {
	draw(c, 0, self.mine_sprite().addr, surface, px, py);
}

void map_renderer_draw_outpost(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                               int32_t px, int32_t py) {
	const int32_t owner = building_owner(c, 0x10, outposts(c).addr, player, x, y);
	const uint32_t index = u32(std::min(era(c, owner), 2));
	draw_raised(c, self.outpost_shadows()[index], self.outpost_sprites()[index], surface, px, py);
}
void map_renderer_draw_radar(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                             int32_t px, int32_t py) {
	const int32_t owner = building_owner(c, 0x10, radar_towers(c).addr, player, x, y);
	const int32_t owner_era = era(c, owner);
	const uint32_t index = u32(owner_era > 0 ? 0 : owner_era);
	draw_raised(c, self.radar_shadows()[index], self.radar_sprites()[index], surface, px, py);
}

void map_renderer_draw_rivers_picture(rc::Cpu& c, MapRenderer self, int32_t sides, int32_t picture, uint32_t surface,
                                      int32_t px, int32_t py) {
	if (sides) draw(c, 4, self.river_sprites()[u32(sides * 2 + picture)].addr, surface, px, py);
}

void map_renderer_draw_ruins(rc::Cpu& c, MapRenderer self, int32_t index, uint32_t surface, int32_t px, int32_t py) {
	constexpr uint32_t depth = 0x10;
	const Map map = self.map();
	const Sprite sprite(c, destroyed_city_sprites(c)[u32(index)].addr);
	const int32_t h = tile_height(c, map, depth) / 2, w = tile_width(c, map, depth) / 2;
	const int32_t div = civ3::the_scenario(c).map_zoomed().get() ? 4 : 2;
	draw(c, depth, sprite.addr, surface, px + w - sprite.width() / div, py + h - sprite.height() / div);
}

void map_renderer_draw_border(rc::Cpu& c, MapRenderer self, int32_t player, int32_t side, bool outer, int32_t, int32_t,
                              uint32_t surface, int32_t px, int32_t py) {
	// The palette and the two colours, where the original's frame has them,
	// as their addresses are passed on.
	constexpr uint32_t depth = 0x128;
	const Palette palette = Frame(c).local<Palette>(0x124);
	const auto colours = Frame(c).local<uint8_t[8]>(0xcc);
	direct_at<engine::palette_construct>(c, depth, palette);
	const Palette own = player_palette(c, civ3::player(c, u32(player)).colour());
	if (const uint32_t jgl = own.jgl_palette()) JglPalette(c, jgl).get_entries_at(c, depth, colours.addr, 0x40, 2);
	if (!palette.jgl_palette()) palette.make_palette_at(c, depth);
	JglPalette(c, palette.jgl_palette()).set_entries_at(c, depth, colours.addr, 0x40, 2);
	const uint32_t sprite = self.border_sprites()[u32(side * 2 + outer)].addr;
	const uint32_t shades = civ3::the_scenario(c).explosion_palette().get();
	if (!civ3::the_scenario(c).map_zoomed().get())
		direct_at<engine::sprite_draw_blended>(c, depth, Sprite(c, sprite), Surface(c, surface), Surface(c, surface), u32(px), u32(py), shades, palette);
	else
		direct_at<engine::sprite_draw_blended_scaled>(c, depth, Sprite(c, sprite), Surface(c, surface), Surface(c, surface), u32(px), u32(py), 1, 1, 2, shades, palette);
	direct_at<engine::palette_destruct>(c, depth, palette);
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
	if (yields_shown(c)) draw(c, 4, self.landmark_markers()[u32(marker)].addr, surface, px, py);
}

void map_renderer_draw_yields_desert(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py, int32_t) {
	if (yields_shown(c)) draw(c, 0, self.desert_yields()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_yields_flood_plain(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py) {
	if (yields_shown(c)) draw(c, 0, self.flood_plain_yields()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_yields_grassland(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py, int32_t) {
	if (yields_shown(c)) draw(c, 0, self.grassland_yields()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_yields_shield_grassland(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py, int32_t) {
	draw(c, 0, (yields_shown(c) ? self.shield_grassland_yields()[u32(picture)] : self.desert_yields()[u32(picture)]).addr, surface, px, py);
}
void map_renderer_draw_yields_plains(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py, int32_t) {
	if (yields_shown(c)) draw(c, 0, self.plains_yields()[u32(picture)].addr, surface, px, py);
}
void map_renderer_draw_yields_tundra(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                int32_t py) {
	if (yields_shown(c)) draw(c, 0, self.tundra_yields()[u32(picture)].addr, surface, px, py);
}

void map_renderer_draw_victory_point(rc::Cpu& c, MapRenderer self, int32_t, int32_t, int32_t, uint32_t surface,
                                     int32_t px, int32_t py) {
	draw(c, 0, self.victory_sprite().addr, surface, px, py);
}

void map_renderer_toggle_grid(rc::Cpu& c, MapRenderer self) {
	self.grid() = self.grid() ^ 1;
	direct<prefs::write_int>(c, gaddr<const char>(::civ3::source_literals::str_grid_on.ptr().addr), self.grid() ? 1u : 0u, 0);
}

void map_renderer_draw_screen(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, int32_t a2) {
	constexpr uint32_t depth = 4;
	const Clip area = self.area();
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	if (civ3::the_city_form(c).open().get()) direct_at<engine::surface_fill_rect>(c, depth, self.surface(), area, 0x80000000);
	civ3::direct_at<civ3::ui::map_renderer_base_forward>(c, depth, civ3::MapRenderer(c, self.addr), player,
		self.addr, a2);
	if (!static_cast<uint8_t>(::civ3::MapRenderer(c, self.addr).clean_map_at(c, depth))) {
		civ3::direct_at<civ3::ui::main_screen_draw_city_hud>(c, depth, civ3::the_main_screen(c),
			self.addr);
		civ3::direct_at<civ3::ui::main_screen_draw_colony_labels>(c, depth,
			civ3::the_main_screen(c), self.addr);
	}
	const uint32_t jgl = self.surface().jgl_surface();
	const uint32_t changed = jgl ? JglSurface(c, jgl).bounds_at(c, depth).addr : 0;
	direct_at<engine::surface_copy_rects>(c, depth, self.surface(), Surface(c, surface), Clip(c, changed), area);
}

void map_renderer_draw_changed(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface) {
	// The tiles' rectangle, the place of each and its rectangle, where the
	// original's frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x38;
	const Frame frame(c);
	const Clip joined = frame.local<Clip>(0x20), rect = frame.local<Clip>(0x10);
	const auto px = frame.local<int32_t>(0x2c), py = frame.local<int32_t>(0x30);
	if ((debug_bits(c, depth) & reveal_all) == reveal_all) {
		direct_at<engine::surface_copy_same_area>(c, depth, self.surface(), Surface(c, surface), 0, 0, static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()), static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get()));
		return;
	}
	const MainScreen screen = the_main_screen(c);
	const biq::IntVector changed(c, screen.map_list().addr);
	const uint32_t first = changed.first().get();
	if (!first || changed.last().get() == first) return;
	const uint32_t game_map = the_map(c).addr;
	joined.left() = 0;
	joined.top() = 0;
	joined.right() = 0;
	joined.bottom() = 0;
	for (uint32_t at = first; at != changed.last().get(); at += 4) {
		const Point16 tile(c, at);
		direct_at<main_screen_tile_to_point>(c, depth + 4, screen, tile.x(), tile.y(), px.ptr(), py.ptr());
		const int32_t w = tile_width(c, game_map, depth + 4), h = tile_height(c, game_map, depth + 4) / 2;
		const int32_t hw = tile_width(c, game_map, depth + 4) / 2, th = tile_height(c, game_map, depth + 4);
		const int32_t left = px.get() - hw, top = py.get() - h;
		rect.left() = left;
		rect.top() = top;
		rect.right() = left + w;
		rect.bottom() = top + th;
		civ3::platform_at<platform::rect::unite>(c, depth + 4, joined.addr, joined.addr, rect.addr);
	}
	const uint32_t right = joined.right();
	joined.right() = static_cast<int32_t>(right + u32(tile_width(c, game_map, depth)));
	const uint32_t bottom = joined.bottom();
	joined.bottom() = static_cast<int32_t>(bottom + u32(tile_height(c, game_map, depth)));
	const uint32_t jgl = Surface(c, surface).jgl_surface();
	const uint32_t bounds = jgl ? JglSurface(c, jgl).clip_at(c, depth).addr : 0;
	civ3::platform_at<platform::rect::intersect>(c, depth, joined.addr, joined.addr, bounds);
	direct_at<engine::surface_copy_same_rect>(c, depth, self.surface(), Surface(c, surface), joined);
	civ3::direct_at<civ3::ui::map_renderer_draw_fog>(c, depth, civ3::MapRenderer(c, self.addr), player, surface,
		joined.addr);
}

void map_renderer_draw_fog(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, gaddr<int32_t> rect) {
	if ((debug_bits(c, 0x48) & reveal_all) == reveal_all) return;
	// The corners' tiles, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 0x54;
	const Frame frame(c);
	const auto x0_at = frame.local<int32_t>(0x44), y0_at = frame.local<int32_t>(0x30);
	const auto x1_at = frame.local<int32_t>(0x3c), y1_at = frame.local<int32_t>(0x38);
	const MainScreen screen = the_main_screen(c);
	const int32_t left = screen.screen_tile_left(), right = screen.screen_tile_right();
	const int32_t top = screen.screen_tile_top(), bottom = screen.screen_tile_bottom();
	int32_t x0 = left, x1 = right, y0 = top, y1 = bottom;
	if (rect.addr) {
		const Clip clip(c, rect.addr);
		civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::the_main_screen(c),
			clip.left(), clip.top(), x0_at.ptr(), y0_at.ptr());
		civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, civ3::the_main_screen(c),
			clip.right(), clip.bottom(), x1_at.ptr(), y1_at.ptr());
		x0 = wrap_x(self.map(), x0_at.get() - 1);
		y0 = wrap_y(self.map(), y0_at.get() - 1);
		x1 = wrap_x(self.map(), x1_at.get() + 1);
		y1 = wrap_y(self.map(), y1_at.get() + 1);
		direct_at<engine::surface_set_clip>(c, depth, Surface(c, surface), Clip(c, rect.addr));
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
					const auto n = map.neighbor_index_at(c, depth, city.x(), city.y(), nx, ny, 0x15);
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
			civ3::direct_at<civ3::ui::map_renderer_draw_fog_tile>(c, depth, civ3::MapRenderer(c, self.addr), player,
				px, py, surface, explored, lit, wrap_x(self.map(), x), wrap_y(self.map(), y));
		}
	if (const uint32_t jgl = Surface(c, surface).jgl_surface()) JglSurface(c, jgl).reset_clip_at(c, 0x48);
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
	direct_at<engine::sprite_draw_filtered_scaled>(c, 8, Sprite(c, self.fog_tiles()[u32(picture)].addr), Surface(c, surface), u32(px), u32(py), civ3::the_scenario(c).explosion_palette().get(), 1, 1, scale(c), Palette(c, 0));
}

void map_renderer_base_forward(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, int32_t a2) {
	::civ3::MapRenderer(c, self.addr).draw_area_at(c, 0, player, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff), surface, a2, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
}

void map_renderer_base_draw_layers(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py,
                                   uint32_t surface, int32_t rect, int32_t x, int32_t y) {
	if (!self.map().tiles().get()) return;
	constexpr uint32_t depth = 0x10;
	// Each pass's layers, less those the clean map hides (the renderer's
	// flags) where it is shown; the last pass's, the units', always.
	const auto pass = [&](uint32_t layers) {
		::civ3::MapRenderer(c, self.addr).tiles_at(c, depth, player, px, py, surface, u32(rect), x, y, layers);
	};
	const auto shown = [&](uint32_t layers) {
		return static_cast<uint8_t>(::civ3::MapRenderer(c, self.addr).clean_map_at(c, depth)) ? ~self.flags() & layers : layers;
	};
	for (const uint32_t layers : {0x9u, 0x4u, 0x1fef0u, 0x2u}) pass(shown(layers));
	::civ3::MapRenderer(c, self.addr).clean_map_at(c, depth);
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
	::civ3::MapRenderer(c, self.addr).draw_area_at(c, 0, player, px, py, surface, 0, x, y);
}

void map_renderer_draw_resources(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py) {
	constexpr uint32_t depth = 0xc;
	const uint32_t map = self.map().addr;
	const uint32_t t = ::civ3::Map(c, map).tile_xy_at(c, depth, x, y).addr;
	const auto resource = static_cast<int32_t>(::civ3::Tile(c, t).get_resource_at(c, depth));
	if (resource == -1) return;
	// The GOOD record, written in y's argument slot as the original has it.
	const auto record_at = Frame(c).arg<uint32_t>(2);
	::civ3::Map(c, map).scenario_record_at(c, depth + 4, 0x444f4f47, resource, record_at.ptr());
	const uint32_t record = record_at.get();
	if (!record) {
		// A resource of no record is taken off the tile.
		::civ3::Tile(c, t).set_resource_at(c, depth, static_cast<int32_t>(0xffffffff));
		return;
	}
	self.draw_resource_icon_at(c, depth, biq::Resource(c, record).icon().get(), player, x, y, surface, px, py);
}

void map_renderer_draw_city_and_victory(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y,
                                        uint32_t surface, int32_t px, int32_t py) {
	constexpr uint32_t depth = 0xc;
	const auto tile = [&] { return Tile(c, ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, x, y).addr); };
	if (!direct_at<tile::has_city>(c, depth, tile())) return;
	self.draw_city_image_at(c, depth, player, x, y, surface, px, py);
	if (static_cast<uint8_t>(::civ3::Tile(c, tile().addr).has_victory_location_at(c, depth)))
		self.draw_victory_point_at(c, depth, player, x, y, surface, px, py);
}

void map_renderer_draw_pollution(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py) {
	// The generator of the pictures, 4 below the return address, where the
	// original's frame has it.
	constexpr uint32_t depth = 0x18;
	const Random rng = civ3::Frame(c).local<Random>(4);
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 21030 + u32(map.seed());
	}
	for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	const auto at = [&](int32_t tx, int32_t ty) {
		return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, tx, ty).addr;
	};
	// Craters and then pollution: a picture by the diagonal neighbours that
	// have them too, or of a lone one, one of ten drawn.
	const auto layer = [&](auto has, auto paint) {
		if (!static_cast<uint8_t>(has(Tile(c, at(x, y))))) return;
		uint32_t joined = 0;
		for (int32_t k = 0; k < 4; ++k) {
			const Map map = self.map();
			const int32_t nx = wrap_x(map, x + ((k + 1) & 2) - 1), ny = wrap_y(map, y + (k / 2) * 2 - 1);
			if (!on_map(map, nx, ny)) continue;
			if (static_cast<uint8_t>(has(Tile(c, at(nx, ny))))) joined |= 1u << k;
		}
		const uint32_t picture = joined ? joined + 9 : u32(direct_at<random::draw>(c, depth, rng, 10u) & 0xffff);
		paint(picture, surface, px, py);
	};
	layer([&](Tile tile) { return tile.has_craters_at(c, depth, player); }, [&](auto... args) { self.draw_craters_at(c, depth, args...); });
	layer([&](Tile tile) { return tile.has_pollution_at(c, depth, player); }, [&](auto... args) { self.draw_pollution_picture_at(c, depth, args...); });
}

void map_renderer_draw_buildings(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py) {
	// The generator of the ruins' and the huts' pictures, 4 below the
	// return address, where the original's frame has it.
	constexpr uint32_t depth = 0x14;
	const Random rng = civ3::Frame(c).local<Random>(4);
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 0x20c7d + u32(map.seed());
	}
	for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	const auto tile = [&] { return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, x, y).addr; };
	// A picture drawn of `n`, drawn below the picture's own three arguments.
	const auto drawn = [&](uint32_t n) { return u32(direct_at<random::draw>(c, depth + 0xc, rng, n) & 0xffff); };
	if (static_cast<uint32_t>(::civ3::Tile(c, tile()).get_unknown_24_at(c, depth)))
		self.draw_ruins_at(c, depth, static_cast<int32_t>(drawn(3)), surface, px, py);
	if (static_cast<uint8_t>(Tile(c, tile()).has_airfield_at(c, depth, 0))) self.draw_airfield_at(c, depth, player, x, y, surface, px, py);
	if (static_cast<uint8_t>(Tile(c, tile()).has_mine_at(c, depth, player))) ::civ3::MapRenderer(c, self.addr).mine_at(c, depth, surface, px, py);
	if (static_cast<uint8_t>(Tile(c, tile()).has_barricade_at(c, depth, player))) self.draw_barricade_at(c, depth, player, x, y, surface, px, py);
	else if (static_cast<uint8_t>(Tile(c, tile()).has_fortress_at(c, depth, player))) self.draw_fortress_at(c, depth, player, x, y, surface, px, py);
	if (static_cast<uint8_t>(Tile(c, tile()).has_goody_hut_at(c, depth, player)))
		self.draw_goody_hut_at(c, depth, static_cast<int32_t>(drawn(8)), surface, px, py);
	if (static_cast<uint8_t>(Tile(c, tile()).has_camp_at(c, depth, 0)) && static_cast<uint8_t>(Tile(c, tile()).has_camp_at(c, depth, player))) {
		const uint32_t t = tile();
		const uint32_t tribe = ::civ3::Tile(c, t).get_barbarian_tribe_at(c, depth + 0xc);
		::civ3::MapRenderer(c, self.addr).camp_at(c, depth, static_cast<int32_t>(tribe), surface, px, py);
	}
	if (direct_at<tile::has_colony>(c, depth, Tile(c, tile()))) self.draw_colony_at(c, depth, player, x, y, surface, px, py);
	if (static_cast<uint8_t>(Tile(c, tile()).has_radar_at(c, depth, 0))) self.draw_radar_at(c, depth, player, x, y, surface, px, py);
	if (static_cast<uint8_t>(Tile(c, tile()).has_outpost_at(c, depth, 0))) self.draw_outpost_at(c, depth, player, x, y, surface, px, py);
	if (static_cast<uint8_t>(::civ3::Tile(c, tile()).has_victory_location_at(c, depth)) &&
	    !direct_at<tile::has_city>(c, depth, Tile(c, tile())))
		self.draw_victory_point_at(c, depth, player, x, y, surface, px, py);
}

void map_renderer_draw_roads(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                             int32_t px, int32_t py) {
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 0x20;
	const auto dx = Frame(c).local<int32_t>(8), dy = Frame(c).local<int32_t>(4);
	const auto at = [&](int32_t tx, int32_t ty) {
		return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, tx, ty).addr;
	};
	if (!static_cast<uint8_t>(Tile(c, at(x, y)).has_road_at(c, depth, player))) return;
	// The roads to the eight neighbours, but where both tiles have railroads.
	uint32_t joined = 0;
	for (int32_t k = 1; k < 9; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const Map map = self.map();
		const int32_t nx = wrap_x(map, dx.get() + x);
		const int32_t ny = wrap_y(map, dy.get() + y);
		if (!on_map(map, nx, ny)) continue;
		if (!static_cast<uint8_t>(Tile(c, at(nx, ny)).has_road_at(c, depth, player))) continue;
		if (static_cast<uint8_t>(Tile(c, at(nx, ny)).has_railroad_at(c, depth, player)) && static_cast<uint8_t>(Tile(c, at(x, y)).has_railroad_at(c, depth, player))) continue;
		joined |= 1u << (k - 1);
	}
	// A lone road shows but on a city's tile or under a railroad.
	if (!joined && (direct_at<tile::has_city>(c, depth, Tile(c, at(x, y))) || Tile(c, at(x, y)).has_railroad_at(c, depth, 0)))
		return;
	::civ3::MapRenderer(c, self.addr).roads_picture_at(c, depth, static_cast<int32_t>(joined), surface, px, py);
}

void map_renderer_draw_railroads(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py) {
	// The generator and the neighbour's offsets, where the original's frame
	// has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x18;
	const Random rng = civ3::Frame(c).local<Random>(0xc);
	const auto dx = Frame(c).local<int32_t>(8), dy = Frame(c).local<int32_t>(4);
	const auto at = [&](int32_t tx, int32_t ty) {
		return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, tx, ty).addr;
	};
	if (!static_cast<uint8_t>(::civ3::Tile(c, at(x, y)).has_railroad_at(c, depth, u32(player)))) return;
	uint32_t joined = 0;
	for (int32_t k = 1; k < 9; ++k) {
		direct_at<map::neighbor_offset>(c, depth + 4, k, dx.ptr(), dy.ptr());
		const Map map = self.map();
		const int32_t nx = wrap_x(map, dx.get() + x);
		const int32_t ny = wrap_y(map, dy.get() + y);
		if (!on_map(map, nx, ny)) continue;
		if (static_cast<uint8_t>(::civ3::Tile(c, at(nx, ny)).has_railroad_at(c, depth + 4, u32(player))))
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
	::civ3::MapRenderer(c, self.addr).railroads_picture_at(c, depth, static_cast<int32_t>(picture), surface, px, py);
}

void map_renderer_draw_yields(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                              int32_t py) {
	// The generator of the pictures, 4 below the return address, where the
	// original's frame has it.
	constexpr uint32_t depth = 0x14;
	const Random rng = civ3::Frame(c).local<Random>(4);
	{
		const Map map = self.map();
		const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		rng.state() = index * 64536 + u32(map.seed());
	}
	for (int k = 0; k < 4; ++k) direct_at<random::step>(c, depth, rng);
	const auto at = [&] { return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, x, y).addr; };
	const uint32_t t = at();
	// One of three pictures of the terrain's, drawn below the picture's
	// other arguments; with whether the tile is a landmark, but tundra's and
	// flood plains'.
	const auto with_landmark = [&](auto paint) {
		const uint32_t landmark = ::civ3::Tile(c, t).is_landmark_at(c, depth);
		const uint32_t picture = u32(direct_at<random::draw>(c, depth + 0x10, rng, 3u) & 0xffff);
		paint(picture, surface, px, py, landmark);
	};
	const auto plain = [&](auto paint) {
		const uint32_t picture = u32(direct_at<random::draw>(c, depth + 0xc, rng, 3u) & 0xffff);
		paint(picture, surface, px, py);
	};
	switch (static_cast<uint32_t>(::civ3::Tile(c, t).terrain_type_at(c, depth))) {
	case Tile::desert: with_landmark([&](auto... args) { self.draw_yields_desert_at(c, depth, args...); }); break;
	case Tile::plains: with_landmark([&](auto... args) { self.draw_yields_plains_at(c, depth, args...); }); break;
	case Tile::grassland:
		if (static_cast<uint8_t>(Tile(c, at()).has_feature_16_at(c, depth)))
			with_landmark([&](auto... args) { self.draw_yields_shield_grassland_at(c, depth, args...); });
		else
			with_landmark([&](auto... args) { self.draw_yields_grassland_at(c, depth, args...); });
		break;
	case Tile::tundra: plain([&](auto... args) { self.draw_yields_tundra_at(c, depth, args...); }); break;
	case Tile::flood_plain: plain([&](auto... args) { self.draw_yields_flood_plain_at(c, depth, args...); }); break;
	default: break;
	}
}

void map_renderer_draw_territory(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                                 int32_t py) {
	constexpr uint32_t depth = 0x20;
	const auto at = [&](int32_t tx, int32_t ty) {
		return ::civ3::Map(c, self.map().addr).tile_xy_at(c, depth, tx, ty).addr;
	};
	const auto owner_of = [&](int32_t tx, int32_t ty) { return static_cast<uint32_t>(::civ3::Tile(c, at(tx, ty)).get_territory_at(c, depth)) & 0xff; };
	const auto terrain = [&](int32_t tx, int32_t ty) { return static_cast<int32_t>(::civ3::Tile(c, at(tx, ty)).terrain_type_at(c, depth)); };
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
		const int32_t raised = py - (static_cast<uint8_t>(::civ3::Map(c, self.map().addr).zoomed_at(c, depth)) ? 4 : 8);
		self.border_at(c, depth, owner, k, outer != 0, x, y, surface, px, raised);
	}
}

namespace {

// The renderer's arrays of sprites, as its constructor makes them and its
// destructor destroys them in reverse.
struct SpriteArray {
	SpriteAt at;
	int32_t count;
};
constexpr SpriteArray sprite_arrays[] = {
	{atlas_sprite<&MapRenderer::flood_plain_tiles>, 16},
	{atlas_sprite<&MapRenderer::fog_tiles>, 81},
	{atlas_sprite<&MapRenderer::polar_icecap_tiles>, 32},
	{atlas_sprite<&MapRenderer::railroad_tiles>, 272},
	{atlas_sprite<&MapRenderer::road_tiles>, 256},
	{atlas_sprite<&MapRenderer::airfields>, 2},
	{atlas_sprite<&MapRenderer::airfield_shadows>, 2},
	{atlas_sprite<&MapRenderer::colonies>, 4},
	{atlas_sprite<&MapRenderer::fortresses>, 4},
	{atlas_sprite<&MapRenderer::barricades>, 4},
	{atlas_sprite<&MapRenderer::goody_huts>, 8},
	{atlas_sprite<&MapRenderer::outpost_sprites>, 3},
	{atlas_sprite<&MapRenderer::outpost_shadows>, 3},
	{atlas_sprite<&MapRenderer::pollution_tiles>, 25},
	{atlas_sprite<&MapRenderer::crater_tiles>, 25},
	{atlas_sprite<&MapRenderer::radar_sprites>, 1},
	{atlas_sprite<&MapRenderer::radar_shadows>, 1},
	{atlas_sprite<&MapRenderer::desert_yields>, 3},
	{atlas_sprite<&MapRenderer::flood_plain_yields>, 3},
	{atlas_sprite<&MapRenderer::grassland_yields>, 3},
	{atlas_sprite<&MapRenderer::shield_grassland_yields>, 3},
	{atlas_sprite<&MapRenderer::plains_yields>, 3},
	{atlas_sprite<&MapRenderer::tundra_yields>, 3},
	{atlas_sprite<&MapRenderer::waterfall_tiles>, 4},
	{atlas_sprite<&MapRenderer::landmark_markers>, 7},
	{atlas_sprite<&MapRenderer::large_marsh>, 8},
	{atlas_sprite<&MapRenderer::small_marsh>, 12},
	{atlas_sprite<&MapRenderer::volcano_tiles>, 64},
	{atlas_sprite<&MapRenderer::large_forests>, 24},
	{atlas_sprite<&MapRenderer::small_forests>, 30},
	{atlas_sprite<&MapRenderer::pine_forests>, 36},
	{atlas_sprite<&MapRenderer::irrigation_tiles>, 64},
	{atlas_sprite<&MapRenderer::large_jungles>, 8},
	{atlas_sprite<&MapRenderer::small_jungles>, 12},
	{atlas_sprite<&MapRenderer::mountain_tiles>, 64},
	{atlas_sprite<&MapRenderer::hill_sprites>, 48},
	{atlas_sprite<&MapRenderer::terrain_sprites>, 729},
	{atlas_sprite<&MapRenderer::river_sprites>, 32},
	{atlas_sprite<&MapRenderer::border_sprites>, 8},
	{atlas_sprite<&MapRenderer::landmark_mountains>, 16},
	{atlas_sprite<&MapRenderer::landmark_large_forests>, 8},
	{atlas_sprite<&MapRenderer::landmark_small_forests>, 10},
	{atlas_sprite<&MapRenderer::landmark_pines>, 12},
	{atlas_sprite<&MapRenderer::landmark_hills>, 16},
	{atlas_sprite<&MapRenderer::landmark_terrain_sprites>, 729},
};
// Its three sprites of their own.
constexpr auto own_sprites = {&MapRenderer::camp_sprite, &MapRenderer::mine_sprite, &MapRenderer::victory_sprite};
// The names of the art files it read last, emptied: each one's first byte.
constexpr uint32_t loaded_names[] = {
	0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17,
	18, 36, 37, 39, 40, 41, 42, 43, 44, 45, 31, 32, 33, 34, 35,
};

} // namespace

MapRenderer map_renderer_construct(rc::Cpu& c, MapRenderer self) {
	constexpr uint32_t depth = 0x18;
	civ3::direct_at<civ3::ui::map_renderer_base_construct>(c, depth, civ3::MapRenderer(c, self.addr));
	for (const auto field : own_sprites) direct_at<engine::sprite_construct>(c, depth, (self.*field)());
	for (const SpriteArray& a : sprite_arrays)
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(a.at(self, 0).addr), sprite_size, a.count,
		                                               code_of<&engine::sprite_construct>().addr, code_of<&engine::sprite_destruct>().addr);
	self.vtable() = CIV3_VTABLE(map_renderer_vtable);
	self.city() = 0;
	self.unknown_3e98() = 0;
	civ3::platform_at<platform::rect::clear>(c, depth, self.area().addr);
	self.resource_sprites().set(0);
	self.resource_shadow_sprites().set(0);
	for (const uint32_t at : loaded_names) self.cached_art_paths()[at].bytes()[0] = 0;
	// The rivers' two names, and the terrain's: 81 a 0x104 apart from
	// 0x3570, which the original empties though the terrain's files are
	// nine, past them into its arrays of sprites made above.
	for (uint32_t k = 0; k < 2; ++k) self.cached_river_paths()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 0x51; ++k) self.cached_terrain_paths()[k].bytes()[0] = 0;
	return self;
}

void map_renderer_destruct(rc::Cpu& c, MapRenderer self) {
	constexpr uint32_t depth = 0x14;
	self.vtable() = CIV3_VTABLE(map_renderer_vtable);
	// The resources' arrays, through their first sprite's vector deleting
	// destructor, as map_renderer_free_resource_sprites does.
	for (auto sprites : {self.resource_sprites(), self.resource_shadow_sprites()}) {
		if (const uint32_t array = sprites.get()) {
			Sprite(c, array).delete_vector_at(c, depth, delete_array);
			sprites.set(0);
		}
	}
	destroy_map_renderer_sprites(c, self, depth);
}

// map_destruct (0x005dc3d4 onward) inlines the same teardown after its
// call of map_renderer_free_resource_sprites.
void destroy_map_renderer_sprites(rc::Cpu& c, MapRenderer self, uint32_t depth) {
	for (auto a = std::rbegin(sprite_arrays); a != std::rend(sprite_arrays); ++a)
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(a->at(self, 0).addr), sprite_size, a->count,
		                                              code_of<&engine::sprite_destruct>().addr);
	for (auto at = std::rbegin(own_sprites); at != std::rend(own_sprites); ++at) {
		const Sprite sprite = (self.**at)();
		sprite.vtable() = CIV3_VTABLE(sprite_vtable);
		direct_at<engine::sprite_release>(c, depth, sprite);
	}
	direct_at<engine::surface_destruct>(c, depth, self.surface());
}

MapRenderer map_renderer_delete(rc::Cpu& c, MapRenderer self, uint32_t flags) {
	civ3::direct_at<civ3::ui::map_renderer_destruct>(c, 4, civ3::MapRenderer(c, self.addr));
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
