// The map's renderer (civ3/include/civ3/ui/map_renderer.h): the slots that
// draw a tile's layers and the tiles.

#include "civ3/ui/city_form.h"
#include "civ3/ui/city_draw.h"
#include "civ3/engine/state.h"
#include "civ3/guest/global.h"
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

#include "civ3/engine/rectangle.h"
#include "platform/terrain_art.h"
#include "civ3/raw.h"
#include "civ3/text.h"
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
#include "civ3/game/biq/resource.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

struct MapArtNames {
	civ3::FixedString<0x1c> resource_shadows;
	civ3::FixedString<0x14> resources;
	civ3::FixedString<0x1c> victory;
	civ3::FixedString<0x30> airfields_shadows;
	civ3::FixedString<0x28> airfields;
	civ3::FixedString<0x18> craters;
	civ3::FixedString<0x1c> pollution;
	civ3::FixedString<0x24> buildings;
	civ3::FixedString<0x1c> huts;
	civ3::FixedString<0x14> yields;
	civ3::FixedString<0x24> landmarks;
	civ3::FixedString<0x20> tundra_forests;
	civ3::FixedString<0x20> plains_forests;
	civ3::FixedString<0x24> grassland_forests;
	civ3::FixedString<0x1c> landmark_forests;
	civ3::FixedString<0x1c> territory;
	civ3::FixedString<0x1c> railroads;
	civ3::FixedString<0x18> roads;
	civ3::FixedString<0x20> snow_mountains;
	civ3::FixedString<0x24> jungle_mountains;
	civ3::FixedString<0x24> forest_mountains;
	civ3::FixedString<0x1c> mountains;
	civ3::FixedString<0x1c> landmark_mountains;
	civ3::FixedString<0x18> marsh;
	civ3::FixedString<0x20> snow_volcanoes;
	civ3::FixedString<0x24> jungle_volcanoes;
	civ3::FixedString<0x24> forest_volcanoes;
	civ3::FixedString<0x1c> volcanoes;
	civ3::FixedString<0x24> tundra_irrigation;
	civ3::FixedString<0x1c> grass_irrigation;
	civ3::FixedString<0x24> plains_irrigation;
	civ3::FixedString<0x24> desert_irrigation;
	civ3::FixedString<0x1c> waterfalls;
	civ3::FixedString<0x1c> flood_plains;
	civ3::FixedString<0x1c> fog;
	civ3::FixedString<0x18> landmark_hills;
	civ3::FixedString<0x1c> jungle_hills;
	civ3::FixedString<0x20> forest_hills;
	civ3::FixedString<0x18> hills;
	civ3::FixedString<0x24> polar_icecaps;
	CIV3_FIELDS(resource_shadows, resources, victory, airfields_shadows, airfields, craters,
	            pollution, buildings, huts, yields, landmarks, tundra_forests,
	            plains_forests, grassland_forests, landmark_forests, territory, railroads, roads,
	            snow_mountains, jungle_mountains, forest_mountains, mountains, landmark_mountains, marsh,
	            snow_volcanoes, jungle_volcanoes, forest_volcanoes, volcanoes, tundra_irrigation, grass_irrigation,
	            plains_irrigation, desert_irrigation, waterfalls, flood_plains, fog, landmark_hills,
	            jungle_hills, forest_hills, hills, polar_icecaps)
};
static_assert(sizeof(MapArtNames) == 0x4c8);

CIV3_GLOBAL_INIT(art_names, art_names, MapArtNames, {
	{"Art\\resources_shadows.pcx"},
	{"Art\\resources.pcx"},
	{"Art\\Terrain\\x_victory.pcx"},
	{"Art\\Terrain\\X_AIRfields and detect_shadow.PCX"},
	{"Art\\Terrain\\x_airfields and detect.PCX"},
	{"Art\\Terrain\\craters.pcx"},
	{"Art\\Terrain\\pollution.pcx"},
	{"Art\\Terrain\\TerrainBuildings.PCX"},
	{"Art\\Terrain\\goodyhuts.pcx"},
	{"Art\\Terrain\\tnt.pcx"},
	{"Art\\Terrain\\landmark_terrain.pcx"},
	{"Art\\Terrain\\tundra forests.pcx"},
	{"Art\\Terrain\\plains forests.pcx"},
	{"Art\\Terrain\\grassland forests.pcx"},
	{"Art\\Terrain\\LMForests.pcx"},
	{"Art\\Terrain\\Territory.pcx"},
	{"Art\\Terrain\\railroads.pcx"},
	{"Art\\Terrain\\roads.pcx"},
	{"Art\\Terrain\\Mountains-snow.pcx"},
	{"Art\\Terrain\\mountain jungles.pcx"},
	{"Art\\Terrain\\mountain forests.pcx"},
	{"Art\\Terrain\\Mountains.pcx"},
	{"Art\\Terrain\\LMMountains.pcx"},
	{"Art\\Terrain\\marsh.pcx"},
	{"Art\\Terrain\\Volcanos-snow.pcx"},
	{"Art\\Terrain\\Volcanos jungles.pcx"},
	{"Art\\Terrain\\Volcanos forests.pcx"},
	{"Art\\Terrain\\Volcanos.pcx"},
	{"Art\\Terrain\\irrigation TUNDRA.pcx"},
	{"Art\\Terrain\\irrigation.pcx"},
	{"Art\\Terrain\\irrigation PLAINS.pcx"},
	{"Art\\Terrain\\irrigation DESETT.pcx"},
	{"Art\\Terrain\\waterfalls.pcx"},
	{"Art\\Terrain\\floodplains.pcx"},
	{"Art\\Terrain\\FogOfWar.pcx"},
	{"Art\\Terrain\\LMHills.pcx"},
	{"Art\\Terrain\\hill jungle.pcx"},
	{"Art\\Terrain\\hill forests.pcx"},
	{"Art\\Terrain\\xhills.pcx"},
	{"Art\\Terrain\\polarICEcaps-final.pcx"},
});

// A sprite's bytes, in the arrays of the resources' sprites.
constexpr uint32_t sprite_size = Sprite::size;
// The vector deleting destructor's flags for an array.
constexpr uint32_t delete_array = 3;

// The map's zoom (Map::zoomed_slot) and a tile's width and height on the
// screen by it, halved where it is zoomed out.
// With a depth, from below a frame whose locals the calls keep.
int32_t tile_width(Map* map) { return map->zoomed() ? 0x40 : 0x80; }
int32_t tile_height(Map* map) { return map->zoomed() ? 0x20 : 0x40; }

// A coordinate wrapped where the map wraps that way, once.
int32_t wrap_x(Map* map, int32_t x) { return civ3::map::wrap_coord(x, map->width, map->wrap_flags & Map::wraps_x); }
int32_t wrap_y(Map* map, int32_t y) { return civ3::map::wrap_coord(y, map->height, map->wrap_flags & Map::wraps_y); }

// Whether `player` has seen the tile at (x, y) of the game's map, by its
// index as the original inlines tile_at's: the bit of the player's id (its
// 0x1c, read as the original reads it) of the tile's 0x58; any tile for no
// player (0 and below).
bool seen(int32_t player, int32_t x, int32_t y) {
	if (player <= 0) return true;
	Map* map = &the_map();
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff);
	Tile* t = map->tile(index);
	return (t->explored & (1u << (civ3::player(player)->id & 31))) != 0;
}

// A diamond's four lines around the tile drawn at (px, py), as the
// originals compute them: the zoom asked anew for each of the line's
// sizes, of the game's map for the upper two and of the renderer's for the
// lower two.
void outline(MapRenderer* self, Surface* surface, int32_t px, int32_t py, uint32_t color) {
	const auto line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		engine::surface_draw_line(surface, static_cast<uint32_t>(x0), static_cast<uint32_t>(y0), static_cast<uint32_t>(x1), static_cast<uint32_t>(y1), color);
	};
	Map* game_map = &the_map(), *map = self->map();
	{
		const int32_t w = tile_width(game_map), h = tile_height(game_map);
		line(px, py + h / 2, px + w / 2, py);
	}
	{
		const int32_t h = tile_height(game_map), w = tile_width(game_map), w2 = tile_width(game_map);
		line(px + w2 / 2, py, px + w, py + h / 2);
	}
	{
		const int32_t h = tile_height(map), w = tile_width(map), h2 = tile_height(map), w2 = tile_width(map);
		line(px + w2 / 2, py + h2, px + w, py + h / 2);
	}
	{
		const int32_t h = tile_height(map), w = tile_width(map), h2 = tile_height(map);
		line(px, py + h2 / 2, px + w / 2, py + h);
	}
}

} // namespace

} // namespace civ3::ui

// A tile's layers drawn by `layers` (0x005f46e0, slot 19): the
// renderer's slots of each layer the tile's parity leaves, in their order.
void civ3::MapRenderer::draw_tile(int32_t player, int32_t px, int32_t py, Surface* surface, uint32_t neighbours, int32_t x, int32_t y, uint32_t layers) {
	MapRenderer* self = this;
	layers &= (static_cast<uint32_t>(x) + static_cast<uint32_t>(y)) & 1 ? MapRenderer::odd_layers : MapRenderer::even_layers;
	if (layers & 0x1) self->draw_terrain(x, y, surface, px, py, neighbours);
	if (layers & 0x4010) self->draw_mountains(x, y, surface, px, py, layers);
	if (layers & 0x800) self->draw_irrigation(player, x, y, surface, px, py);
	if (layers & 0xe) self->draw_rivers(x, y, surface, px, py, layers);
	if (layers & 0x40) self->draw_yields(x, y, surface, px, py);
	if (layers & 0x20) self->draw_forests(x, y, surface, px, py);
	if (layers & 0x60) {
		Tile* t = self->map()->tile_xy(x, y);
		if (static_cast<uint8_t>(t->is_landmark()))
			self->draw_landmark_terrain(t->terrain_type(), surface, px, py);
	}
	if (layers & 0x200) self->draw_territory(x, y, surface, px, py);
	if (layers & 0x400) {
		self->draw_roads(player, x, y, surface, px, py);
		self->draw_railroads(player, x, y, surface, px, py);
	}
	if (layers & 0x80) self->draw_buildings(player, x, y, surface, px, py);
	if (layers & 0x8000) self->draw_pollution(player, x, y, surface, px, py);
	if (layers & 0x1000) self->draw_resources(player, x, y, surface, px, py);
	if (layers & 0x2000) self->draw_city_and_victory(player, x, y, surface, px, py);
	if (layers & 0x10000) self->draw_layer_10000(player, x, y, surface, px, py);
	if (layers & 0x100) {
		self->draw_units(player, surface, x, y, px, py);
		self->draw_grid_outline(surface, x, y, px, py);
		self->draw_range_outline(surface, x, y, px, py);
		self->draw_fog(player, surface, x, y, px, py);
	}
}

// The tiles drawn (0x004c3210, slot 21): with (x, y) on the
// map, it and its neighbours, each with the neighbour it faces of the tile
// (px, py) is drawn at; else those under `rect` on the main screen, clipped
// to it, or with none the tiles the screen shows, each with the
// neighbours `player` sees (all for none). Wrapped, slot 19 of each.
void civ3::MapRenderer::tiles(int32_t player, int32_t px, int32_t py, Surface* surface, int32_t* rect, int32_t x, int32_t y, uint32_t layers) {
	MapRenderer* self = this;
	// The corners that the screen's tiles under the rectangle go into,
	// where the original's frame has them: the first's x and y, the last's.

	int32_t y0_storage{};
	int32_t x0_storage{};
	int32_t& x0 = x0_storage, &y0 = y0_storage;
	int32_t y1_storage{};
	int32_t x1_storage{};
	int32_t& x1 = x1_storage, &y1 = y1_storage;
	if (JglSurface* jgl = surface->jgl_surface) jgl->reset_clip();
	MainScreen* screen = &civ3::the_main_screen();
	const bool around = self->map()->in_bounds(x, y);
	if (around) {
		y1 = y + 1;
		y0 = y - 1;
		x0 = x - 1;
		x1 = y == self->map()->height - 1 ? x + 2 : x + 1;
	} else if (rect) {
		Clip* clip = reinterpret_cast<Clip*>(rect);
		screen->tile_from_point(clip->left, clip->top, &x0, &y0);
		screen->tile_from_point(clip->right, clip->bottom, &x1, &y1);
		engine::surface_set_clip(surface, reinterpret_cast<Clip*>(rect));
	} else {
		y1 = screen->screen_tile_bottom;
		y0 = screen->screen_tile_top;
		x0 = screen->screen_tile_left;
		x1 = screen->screen_tile_right;
	}
	for (int32_t ty = y0; ty <= y1; ++ty) {
		for (int32_t tx = x0; tx <= x1; ++tx) {
			Map* map = self->map();
			if (!map->in_bounds(ui::wrap_x(map, tx), ui::wrap_y(map, ty))) continue;
			uint32_t neighbours;
			int32_t sx, sy;
			if (around) {
				// Which neighbour of (x, y) the tile is, as the bits of a
				// tile's sides [guess].
				neighbours = tx < x ? 4 : 0xf;
				if (tx > x) neighbours &= 2;
				if (ty < y) neighbours &= 8;
				if (ty > y) neighbours &= 1;
				const int32_t w = ui::tile_width(map);
				sx = static_cast<int32_t>(static_cast<uint32_t>(px) + static_cast<uint32_t>(w / 2) * (static_cast<uint32_t>(tx) - static_cast<uint32_t>(x) - 1));
				const int32_t h = ui::tile_height(map);
				sy = static_cast<int32_t>(static_cast<uint32_t>(py) + static_cast<uint32_t>(h / 2) * (static_cast<uint32_t>(ty) - static_cast<uint32_t>(y) - 1));
			} else {
				const int32_t wx = ui::wrap_x(map, tx), wy = ui::wrap_y(map, ty);
				if (static_cast<uint32_t>(wx + wy) & 1) {
					// The four neighbours on the tile's sides, each that the
					// player has seen.
					neighbours = 0;
					for (int32_t k = 0; k < 4; ++k) {
						Map* m = self->map();
						const int32_t nx = ui::wrap_x(m, tx + k / 2 - (k & 1)), ny = ui::wrap_y(m, ty + (k + 1) / 2 - 1);
						if (m->in_bounds(nx, ny)) neighbours |= static_cast<uint32_t>(ui::seen(player, nx, ny)) << k;
					}
				} else {
					neighbours = ui::seen(player, wx, wy);
				}
				const int32_t w = ui::tile_width(map), cx = screen->scroll_x, cy = screen->scroll_y;
				const int32_t w2 = ui::tile_width(map);
				sx = static_cast<int32_t>((static_cast<uint32_t>(tx) - static_cast<uint32_t>(screen->screen_tile_left) - 1) * static_cast<uint32_t>(w / 2) - static_cast<uint32_t>(cx % (w2 / 2)));
				const int32_t h = ui::tile_height(map), h2 = ui::tile_height(map);
				sy = static_cast<int32_t>((static_cast<uint32_t>(ty) - static_cast<uint32_t>(screen->screen_tile_top) - 1) * static_cast<uint32_t>(h / 2) - static_cast<uint32_t>(cy % (h2 / 2)));
			}
			Map* m = self->map();
			const int32_t tile_x = ui::wrap_x(m, tx), tile_y = ui::wrap_y(m, ty);
			self->draw_tile(player, sx, sy, surface, neighbours, tile_x, tile_y, layers);
		}
	}
}

// The terrain (0x005f4990, slot 6): the art of the tile below
// (x, y) where it is on the map, by slot 24, with the neighbours and
// whether (x, y) is a landmark; then on a map that does not wrap north to
// south and has its flag 4, the polar caps on the two rows at each end, by
// the game's generator seeded from the tile (8 pictures a row).
void civ3::MapRenderer::draw_terrain(int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py, uint32_t neighbours) {
	MapRenderer* self = this;
	// The generator of the polar caps' pictures, a local where the
	// original's frame has it, 4 below the return address.
	Random rng_storage{};
	Random* rng = &rng_storage;
	const auto map = [&] () -> civ3::Map* { return self->map(); };
	const int32_t below = ui::wrap_y(map(), y + 1);
	if (x >= 0 && x < map()->width && below >= 0 && below < map()->height) {
		const uint32_t art = static_cast<uint32_t>((map()->tile_xy(x, ui::wrap_y(map(), y + 1)))->get_art());
		const uint32_t landmark =
		    static_cast<uint8_t>(map()->tile_xy(x, y)->is_landmark());
		self->draw_terrain_images(static_cast<int32_t>(art) >> 8, static_cast<int32_t>(art & 0xff), surface, px, py, neighbours, landmark);
	}
	// The polar caps, on a map that does not wrap north to south and has
	// its flag 4: on its two top and two bottom rows, a picture of eight
	// drawn by a generator seeded by the tile's index and the map's seed.
	const uint32_t flags = map()->wrap_flags;
	if (flags & Map::wraps_y || !(flags & 4)) return;
	const uint32_t index = (static_cast<uint32_t>(map()->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
	rng->state = index * 21031 + static_cast<uint32_t>(map()->seed);
	const int32_t r = rng->draw(8u) & 0xffff;
	if (y >= 0 && y < 2) {
		const int32_t h = ui::tile_height(map()), w = ui::tile_width(map());
		self->draw_polar_icecaps(r + (y == 1 ? 8 : 0), surface, px - w / 2, py - h / 2);
		return;
	}
	const int32_t height = map()->height;
	if (y < height - 2 || y >= height) return;
	const int32_t h = ui::tile_height(map()), w = ui::tile_width(map());
	self->draw_polar_icecaps(r + 0x10 + (y == height - 2 ? 8 : 0), surface, px - w / 2, py + h / 2);
}

// The forests, jungles and marshes (0x005f6370, slot 8): of
// a tile of one of them, a picture drawn by the game's generator seeded
// from the tile, small where a diagonal neighbour is coast or hills and the
// like, of a kind by the base terrain, by slots 28 to 30 (forests, with
// whether it is a landmark), 39 and 40 (jungles) and 43 and 44 (marshes).
void civ3::MapRenderer::draw_forests(int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	// The generator of the pictures, 0xc below the return address, where
	// the original's frame has it; the calls go below the frame.
	Random rng_storage{};
	Random* rng = &rng_storage;
	const auto at = [&](int32_t tx, int32_t ty) {
		return self->map()->tile_xy(tx, ty);
	};
	const auto terrain = [&](Tile* t) { return static_cast<int32_t>(t->terrain_type()); };
	const auto base = [&](Tile* t) { return static_cast<int32_t>(t->base_terrain()); };
	Tile* t = at(x, y);
	if (terrain(t) != Tile::forest && terrain(t) != Tile::jungle && terrain(t) != Tile::marsh) return;
	{
		Map* map = self->map();
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		rng->state = index * 1313 + static_cast<uint32_t>(map->seed);
	}
	for (int k = 0; k < 4; ++k) rng->step();
	// The small pictures where a diagonal neighbour is coast, or one of the
	// two to the east and the north is hills, a volcano or mountains.
	bool small = false;
	for (int32_t k = 0; k < 4; ++k) {
		Map* map = self->map();
		const int32_t nx = ui::wrap_x(map, x + 1 - 2 * (k / 2)), ny = ui::wrap_y(map, y - 1 + ((k + 1) & 2));
		if (!map->in_bounds(nx, ny)) continue;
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
		const uint32_t landmark = static_cast<uint8_t>(t->is_landmark());
		const auto picture = static_cast<uint32_t>(rng->draw(pictures) & 0xffff);
		paint(kind, picture, surface, px, py - 12, landmark);
	};
	const auto draw_other = [&](auto paint, uint32_t pictures) {
		const int32_t picture = rng->draw(pictures) & 0xffff;
		paint(kind, picture, surface, px, py - 12);
	};
	if (terrain(t) == Tile::forest) {
		if (static_cast<uint8_t>(t->is_pine_forest()))
			draw_forest([&](auto... args) { self->draw_forests_pines(args...); }, 12);
		else if (small)
			draw_forest([&](auto... args) { self->draw_forests_small(args...); }, 10);
		else
			draw_forest([&](auto... args) { self->draw_forests_large(args...); }, 8);
	} else if (terrain(t) == Tile::jungle) {
		if (small)
			draw_other([&](auto... args) { self->draw_jungles_small(args...); }, 12);
		else
			draw_other([&](auto... args) { self->draw_jungles_large(args...); }, 8);
	} else if (terrain(t) == Tile::marsh) {
		if (small)
			draw_other([&](auto... args) { self->draw_marsh_small(args...); }, 10);
		else
			draw_other([&](auto... args) { self->draw_marsh_large(args...); }, 8);
	}
}

namespace civ3::ui {

namespace {

// The midpoints' pattern that leaves some diagonal neighbours unjoined:
// the k-th neighbour's midpoint with the tile, by k.
bool unjoined(int32_t k, int32_t mx, int32_t my) {
	if (k == 1 || k == 2) return (3 * mx - my) % 7 == 0 || (mx + 2 * my) % 5 == 0 || (7 * mx + my) % 11 == 0;
	return (3 * mx - my) % 5 == 0 || (mx - 2 * my) % 5 == 0;
}

} // namespace

} // namespace civ3::ui

// The mountains, hills and volcanoes (0x005f4be0, slot 10): of
// a tile of one of them, its corners joined to its high diagonal neighbours
// (but for the midpoints' pattern, as irrigation's), its pictures' kind
// (snow-capped 3, else by the forests and jungles around it, a draw of the
// game's generator on a tie), and by `layers` slot 42, 37 or 45, raised.
void civ3::MapRenderer::draw_mountains(int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py, uint32_t layers) {
	MapRenderer* self = this;
	// The generator and the corners, where the original's frame has them;
	// the calls go below the frame.
	Random rng_storage{};
	Random* rng = &rng_storage;
	const auto at = [&](int32_t tx, int32_t ty) {
		return self->map()->tile_xy(tx, ty);
	};
	const auto terrain = [&](Tile* t) { return static_cast<int32_t>(t->terrain_type()); };
	const auto high = [&](int32_t tx, int32_t ty) {
		return terrain(at(tx, ty)) == Tile::mountains || terrain(at(tx, ty)) == Tile::hills ||
		       terrain(at(tx, ty)) == Tile::volcano;
	};
	if (!high(x, y)) return;
	// The corners joined to its high diagonal neighbours.
	uint32_t corners = 0;
	for (int32_t k = 0; k < 4; ++k) {
		Map* map = self->map();
		const int32_t nx = ui::wrap_x(map, x + 2 * (k & 1) - 1), ny = ui::wrap_y(map, y + 2 * (k / 2) - 1);
		if (!map->in_bounds(nx, ny) || !high(nx, ny) || ui::unjoined(k, (x + nx) / 2, (ny + y) / 2)) continue;
		corners |= 1u << k;
	}
	// The pictures' kind: snow-capped mountains 3; else by the diagonal
	// neighbours, 0 where one is other than forest, jungle or high, or none
	// is forest or jungle, 1 for more forests, 2 for more jungles, and a
	// draw of the generator seeded from the tile on a tie.
	int32_t kind;
	if (terrain(at(x, y)) == Tile::mountains &&
	    static_cast<uint8_t>(at(x, y)->is_snowcapped())) {
		kind = 3;
	} else {
		{
			Map* map = self->map();
			const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
			rng->state = index * 121472 + static_cast<uint32_t>(map->seed);
		}
		for (int k = 0; k < 4; ++k) rng->step();
		bool other = false;
		int32_t forests = 0, jungles = 0;
		for (int32_t k = 0; k < 4; ++k) {
			Map* map = self->map();
			const int32_t nx = ui::wrap_x(map, x + 1 - 2 * (k / 2)), ny = ui::wrap_y(map, y - 1 + ((k + 1) & 2));
			if (!map->in_bounds(nx, ny)) continue;
			Tile* t = at(nx, ny);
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
			kind = (rng->draw(2u) & 0xffff) ? 2 : 1;
	}
	Tile* t = at(x, y);
	// The picture raised by a part of a tile's height, less where zoomed out.
	const auto draw = [&](auto paint, int32_t raise, int32_t zoomed_raise) {
		const int32_t up = self->map()->zoomed() ? zoomed_raise : raise;
		const uint32_t landmark = static_cast<uint8_t>(t->is_landmark());
		paint(kind, corners, surface, px, py - up, landmark);
	};
	if (layers & 0x10 && terrain(t) == Tile::mountains) {
		draw([&](auto... args) { self->draw_mountains_picture(args...); }, 24, 12);
	} else if (layers & 0x4000 && terrain(t) == Tile::hills) {
		draw([&](auto... args) { self->draw_hills(args...); }, 8, 4);
	} else if (layers & 0x10 && terrain(t) == Tile::volcano) {
		// The volcano keeps its corners in the tile [guess: for its smoke].
		t->shake = static_cast<int32_t>(corners);
		const int32_t up = self->map()->zoomed() ? 12 : 24;
		self->volcano(kind, static_cast<int32_t>(corners), surface, px, py - up);
	}
}

// The rivers and flood plains (0x005f53d0, slot 15): the
// rivers of the four neighbours on its sides that run into the tile, the
// flood plains' among them by slot 27, then by `layers` (2 where nothing on
// the neighbours blocks them, 4 where something does) slot 51 of the
// rivers, picture by a draw of the game's generator seeded from the tile
// above, or the mouth where one river ends by the sea.
void civ3::MapRenderer::draw_rivers(int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py, uint32_t layers) {
	MapRenderer* self = this;
	// The generator, where the original's frame has it; the calls go below
	// the frame.
	Random rng_storage{};
	Random* rng = &rng_storage;
	const auto at = [&](int32_t tx, int32_t ty) {
		return self->map()->tile_xy(tx, ty);
	};
	{
		Map* map = self->map();
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * (static_cast<uint32_t>(y) - 1) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		rng->state = index * 0x845fed + static_cast<uint32_t>(map->seed);
	}
	for (int k = 0; k < 4; ++k) rng->step();
	int32_t variant = rng->draw(2u) & 0xffff;
	// The rivers of the four neighbours on its sides that run into the
	// tile, and of those the flood plains'; whether one has what a river
	// runs under (`blocked` [guess]: a city, a building, an improvement of
	// the tile's, a camp, a hut, or by some rivers mountains); whether one
	// is coast; and the features' bits 24 to 27 of their sides.
	uint32_t rivers = 0, floods = 0;
	bool blocked = false, coast = false, features = false;
	// What a river runs under on the neighbour (tx, ty).
	const auto under = [&](int32_t tx, int32_t ty, bool second_barricade) {
		bool b = (static_cast<uint8_t>(at(tx, ty)->has_airfield(0)) != 0);
		b |= (static_cast<uint8_t>(at(tx, ty)->has_radar(0)) != 0);
		b |= (static_cast<uint8_t>(at(tx, ty)->has_outpost(0)) != 0);
		b |= (static_cast<uint8_t>(at(tx, ty)->has_fortress(0)) != 0);
		b |= (static_cast<uint8_t>(at(tx, ty)->has_barricade(0)) != 0);
		b |= (static_cast<uint8_t>(at(tx, ty)->has_goody_hut(0)) != 0);
		b |= (static_cast<uint8_t>(at(tx, ty)->has_camp(0)) != 0);
		if (second_barricade) b |= (static_cast<uint8_t>(at(tx, ty)->has_barricade(0)) != 0);
		b |= at(tx, ty)->get_unknown_24() != 0;
		return b;
	};
	const auto city_or_colony = [&](int32_t tx, int32_t ty) {
		const bool city = at(tx, ty)->has_city();
		return at(tx, ty)->has_colony() || city;
	};
	const auto high = [&](int32_t tx, int32_t ty) {
		const auto t = static_cast<int32_t>(at(tx, ty)->terrain_type());
		return t == Tile::mountains || t == Tile::volcano;
	};
	const auto river_bits = [&](int32_t tx, int32_t ty) { return static_cast<uint8_t>(at(tx, ty)->get_rivers()); };
	const auto flood = [&](int32_t tx, int32_t ty) { return at(tx, ty)->terrain_type() == Tile::flood_plain; };
	const auto coastal = [&](int32_t tx, int32_t ty) { return at(tx, ty)->base_terrain() == Tile::coast; };
	const auto feature = [&](int32_t tx, int32_t ty, uint32_t bit) { return (at(tx, ty)->get_features() >> bit & 1) != 0; };
	Map* map = self->map();
	// North (x, y - 1).
	if (int32_t tx = ui::wrap_x(map, x), ty = ui::wrap_y(map, y - 1); map->in_bounds(tx, ty)) {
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
	if (int32_t tx = ui::wrap_x(self->map(), x - 1), ty = ui::wrap_y(self->map(), y); self->map()->in_bounds(tx, ty)) {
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
	if (int32_t tx = ui::wrap_x(self->map(), x + 1), ty = ui::wrap_y(self->map(), y); self->map()->in_bounds(tx, ty)) {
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
	if (int32_t tx = ui::wrap_x(self->map(), x), ty = ui::wrap_y(self->map(), y + 1); self->map()->in_bounds(tx, ty)) {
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
		const bool here = at(tx, ty)->terrain_type() == Tile::mountains ||
		                  at(tx, ty)->terrain_type() == Tile::volcano ||
		                  at(tx, ty)->has_city();
		blocked |= at(tx, ty)->has_colony() || here;
		blocked |= under(tx, ty, false);
		coast |= coastal(tx, ty);
		features |= feature(tx, ty, 24);
	}
	if (floods) {
		if (layers & 0x8) self->flood_plains(static_cast<int32_t>(floods), surface, px, py);
		variant = 0;
	}
	// A river's end (one side only) is its mouth where no neighbour is coast.
	const uint32_t picture = std::popcount(rivers) == 1 ? !coast : static_cast<uint32_t>(variant);
	if (!rivers && !features) return;
	if ((layers & 0x2 && !blocked) || (layers & 0x4 && blocked))
		self->rivers_picture(static_cast<int32_t>(rivers), static_cast<int32_t>(picture), surface, px, py);
}

namespace civ3::ui {

namespace {

// The map's art (slot 72): each file of the terrain's, its name's place in
// the exe (in one of its three tables of names, or after the names'
// first, art_names), the renderer's
// copy of the name it last read, what more the file needs, and its runs of
// sprites.
enum class Special : uint8_t { none, fog, territory };
using ArtPath = const char* (*)();
template <auto Field> const char* named_art() {
	return static_cast<const char*>((art_names().*Field).ptr());
}
template <auto Files, uint32_t Index> const char* terrain_art() {
	return reinterpret_cast<const char*>((Files->ptr() + static_cast<int32_t>(Index)));
}

using CachedPath = civ3::FixedString<0x104>& (*)(MapRenderer*);
template <auto Field, uint32_t Index> civ3::FixedString<0x104>& cached_path(MapRenderer* renderer) {
	return (renderer->*Field)[static_cast<int32_t>(Index)];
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
using SpriteAt = Sprite* (*)(MapRenderer*, uint32_t);

// The sprite `index` places from an array's first, which can be past its
// end: the original cuts and draws runs of sprites on into the arrays that
// follow (large_marsh's into small_marsh, for one).
template <size_t N> Sprite* sprite_at(Sprite (&sprites)[N], int32_t index) { return std::data(sprites) + index; }

template <auto Field> Sprite* atlas_sprite(MapRenderer* renderer, uint32_t index) {
	return sprite_at(renderer->*Field, static_cast<int32_t>(index));
}

template <auto Field> Sprite* individual_sprite(MapRenderer* renderer, uint32_t) {
	return &(renderer->*Field);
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

} // namespace civ3::ui

// The map's art read (0x004c5a10, slot 72, C3X's
// Map_Renderer_load_images): of each of the terrain's files that the
// scenario resolves to another than it read last, the picture read and cut
// into the renderer's sprites (the fog's pixels the exe's own, the
// territory's two colours transparent); then the resources' and their
// shadows' cells anew, where the scenario has goods.
void civ3::MapRenderer::load_images() {
	MapRenderer* self = this;
	// The picture's surface, where the original's frame has it; the calls go
	// below the frame.
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	engine::surface_construct(surface);
	const auto read = [&](char* path) { return engine::pcx_read(surface, path, nullptr, 0, 0x100, 2); };
	const auto resolve = [&](const char* file) {
		return civ3::the_scenario().resolve(file, true);
	};
	const auto cut = [&](Sprite* sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		engine::sprite_from_surface(sprite, surface, x, y, w, h, 1, 1);
	};
	const ui::Run* run = ui::runs;
	for (const ui::Art& art : ui::arts) {
		char* const path = resolve(art.file());
		civ3::FixedString<0x104>& loaded = art.loaded(self);
		// A file the renderer has read last keeps its sprites.
		if (crt::same_ignoring_case(path, loaded.ptr())) {
			run += art.runs;
			continue;
		}
		cstr::copy((art.kept ? art.kept(self).ptr() : loaded.ptr()), cstr::view(path));
		const uint32_t result = read(path);
		if (art.special == ui::Special::fog) {
			// The original keeps the scenario file's palette and dimensions
			// and replaces only its pixel indices (0xa2000 bytes at 0x00686468,
			// identical to the decoded base install's FogOfWar.pcx).
			JglSurface* jgl = surface->jgl_surface;
			// Without a jgl surface, the original writes at the read's result,
			// taken as an address, where nothing here is: that ends the game.
			if (!jgl && result) platform::fatal("offset into a null byte buffer");
			uint8_t* const target = jgl ? raw_bytes(jgl->lock_pixels()) : nullptr;
			const auto indices = platform::terrain_art::fog_indices();
			std::memmove(target, indices.data(), indices.size());
		} else if (art.special == ui::Special::territory) {
			// Its first two colours transparent [guess].
			engine::surface_set_transparent(surface, 0, 0xff);
			engine::surface_set_transparent(surface, 1, 0xff);
		}
		for (uint32_t k = 0; k < art.runs; ++k, ++run)
			for (int32_t r = 0; r < run->rows; ++r)
				for (int32_t col = 0; col < run->cols; ++col)
					cut(run->sprite(self, run->first + static_cast<uint32_t>(r) * run->row_step + static_cast<uint32_t>(col) * run->col_step), run->x + col * run->w,
					    run->y + r * run->h, run->w, run->h);
	}
	// The resources' sprites anew, where the scenario has goods: cells of 49
	// pixels a 50 apart, as many as the pictures hold, in arrays of the
	// heap, the old ones deleted.
	for (Sprite** sprites : {&self->resource_sprites, &self->resource_shadow_sprites}) {
		if (Sprite* old = *sprites) {
			old->delete_with(ui::delete_array);
			*sprites = nullptr;
		}
	}
	if (civ3::the_scenario().resource_count) {
		// The shadows take the pictures' count of cells.
		read(resolve(ui::art_names().resources.ptr()));
		JglSurface* jgl = surface->jgl_surface;
		const int32_t cols = static_cast<int32_t>(jgl ? jgl->get_width() : 0) / 50;
		JglSurface* jgl2 = surface->jgl_surface;
		const int32_t rows = static_cast<int32_t>(jgl2 ? jgl2->get_height() : 0) / 50;
		const auto cells = [&](Sprite*& at) {
			if (!cols || !rows) return;
			const uint32_t count = static_cast<uint32_t>(cols) * static_cast<uint32_t>(rows);
			void* const block = crt::operator_new(count * ui::sprite_size + SpriteArray::header_size);
			Sprite* sprites = nullptr;
			if (block) {
				// new[]'s block: the count in the dword before the sprites.
				(static_cast<civ3::crt::ArrayHeader*>(block))->count = static_cast<int32_t>(count);
				sprites = reinterpret_cast<Sprite*>((static_cast<uint8_t*>(block) + static_cast<int32_t>(SpriteArray::header_size)));
				crt::eh_vector_constructor_iterator(sprites, ui::sprite_size, static_cast<int32_t>(count), &engine::sprite_construct, &engine::sprite_destruct);
			}
			at = sprites;
			for (int32_t r = 0; r < rows; ++r)
				for (int32_t col = 0; col < cols; ++col)
					cut(&at[r * static_cast<uint32_t>(cols) + static_cast<uint32_t>(col)], 1 + 50 * col, 1 + 50 * r, 0x31, 0x31);
		};
		cells(self->resource_sprites);
		read(resolve(ui::art_names().resource_shadows.ptr()));
		cells(self->resource_shadow_sprites);
	}
	engine::surface_release(surface);
	engine::surface_destruct(surface);
}

// Irrigation (0x005f61a0, slot 11, C3X's
// Map_Renderer_m11_Draw_Tile_Irrigation): where `player` sees irrigation on
// (x, y), slot 38 of its base terrain with the corners joined to its
// irrigated diagonal neighbours, but for some of them by their middles'
// coordinates [guess: to break the pattern up].
void civ3::MapRenderer::draw_irrigation(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	const auto irrigated = [&](int32_t tx, int32_t ty) {
		return static_cast<uint8_t>(self->map()->tile_xy(tx, ty)->has_irrigation(static_cast<uint32_t>(player))) != 0;
	};
	if (!irrigated(x, y)) return;
	uint32_t corners = 0;
	for (int32_t k = 0; k < 4; ++k) {
		Map* map = self->map();
		const int32_t nx = ui::wrap_x(map, x + 2 * (k & 1) - 1), ny = ui::wrap_y(map, y + 2 * (k / 2) - 1);
		if (!map->in_bounds(nx, ny) || !irrigated(nx, ny)) continue;
		if (ui::unjoined(k, (nx + x) / 2, (ny + y) / 2)) continue;
		corners |= 1u << k;
	}
	Tile* t = self->map()->tile_xy(x, y);
	self->draw_irrigation_picture(t->base_terrain(), static_cast<int32_t>(corners), surface, px, py);
}

// The tile's outline, of the grid (0x004c5570, slot 35) where
// it is shown (or the achievements' byte outside a network game [guess]),
// and of a mode's range (0x004c57a0, slot 36) where it is
// shown and the tile is within it: four lines of a diamond of the zoom's
// size.
void civ3::MapRenderer::draw_grid_outline(Surface* surface, int32_t, int32_t, int32_t px, int32_t py) {
	MapRenderer* self = this;
	if (!self->grid && (static_cast<uint8_t>(civ3::net::is_multiplayer()) || !the_tutorial().on))
		return;
	ui::outline(self, surface, px, py, self->grid_color);
}

void civ3::MapRenderer::draw_range_outline(Surface* surface, int32_t x, int32_t y, int32_t px, int32_t py) {
	MapRenderer* self = this;
	if (!self->range_shown) return;
	const int32_t range = self->range;
	if (the_map().distance_sum(self->range_x, self->range_y, x, y) > range)
		return;
	ui::outline(self, surface, px, py, self->range_color);
}

civ3::Sprite* civ3::MapRenderer::resource_sprite(int32_t icon, bool shadow) {
	MapRenderer* self = this;
	const auto sprites = shadow ? self->resource_shadow_sprites : self->resource_sprites;
	return &sprites[icon];
}

// The pictures' first, each array through its first sprite's vector
// deleting destructor.
void civ3::MapRenderer::free_resource_sprites() {
	MapRenderer* self = this;
	for (Sprite** sprites : {&self->resource_sprites, &self->resource_shadow_sprites}) {
		if (Sprite* array = *sprites) {
			array->delete_with(ui::delete_array);
			*sprites = nullptr;
		}
	}
}

// The base's destructor: its surface's, which it is (a jump to it).
void civ3::MapRenderer::base_destruct() {
	MapRenderer* self = this;
	engine::surface_destruct(self->surface());
}

void civ3::MapRenderer::base_toggle() {
	MapRenderer* self = this;
	self->grid = self->grid ^ 1;
}

civ3::MapRenderer* civ3::MapRenderer::base_delete(uint32_t flags) {
	MapRenderer* self = this;
	self->base_destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

namespace civ3::ui {

// A surface with the base's vtable, no grid nor range shown, both colours
// none (-1), no tile to show the range around and no map.
MapRenderer* map_renderer_base_construct(MapRenderer* self) {
	engine::surface_construct(self);
	self->grid = 0;
	self->range_shown = 0;
	self->grid_color = 0xffffffffu;
	self->unknown_2c4 = 1;
	self->range_color = 0xffffffffu;
	self->unknown_2cc = 1;
	self->range = 0;
	self->range_x = -1;
	self->range_y = -1;
	self->flags = 0x1ae80;
	self->map_at = 0;
	return self;
}

namespace {

// The renderer's pictures: the sprite `index` of the cut at `base`, and one
// drawn scaled by map_zoomed, `depth` below the caller's entry.
uint32_t scale() { return civ3::the_scenario().map_zoomed ? 2 : 1; }
void draw(Sprite* sprite, Surface* surface, int32_t px, int32_t py) {
	engine::sprite_draw_scaled(sprite, surface, static_cast<uint32_t>(px), static_cast<uint32_t>(py), 1, 1, scale(), nullptr);
}
void draw_shaded(Sprite* sprite, Surface* surface, int32_t px, int32_t py) {
	engine::sprite_draw_shaded_scaled(sprite, surface, static_cast<uint32_t>(px), static_cast<uint32_t>(py), civ3::resource_shade(), 1, 1, scale(), nullptr);
}

// The debug bits, which a network game clears its 4 and 8 of first; 8
// shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
uint32_t debug_bits() {
	Game* game = &the_game();
	if (civ3::net::is_multiplayer()) game->debug_bits &= ~network_cleared;
	return game->debug_bits;
}

// A tile's index on the game's map as the original inlines tile_at's, and
// the tile.
uint32_t tile_index(int32_t x, int32_t y) {
	return (static_cast<uint32_t>(the_map().width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
}
Tile* tile_of(int32_t x, int32_t y) {
	return the_map().tile(static_cast<int32_t>(tile_index(x, y)));
}

bool yields_shown() { return (the_game().preferences & Game::yields_shown) != 0; }

// The owner of the building of the list on (x, y), by the tile's
// `building`, else `player`.
int32_t building_owner(IdList* list, int32_t player, int32_t x, int32_t y) {
	Tile* t = tile_of(x, y);
	const auto id = static_cast<int16_t>(t->get_building());
	MapBuilding* building = static_cast<MapBuilding*>(list->object(id));
	return building ? building->owner : player;
}

// A building raised by half a tile, its shadow shaded first.
void draw_raised(Sprite* shadow, Sprite* picture, Surface* surface, int32_t px, int32_t py) {
	const int32_t y = py - 0x40 / static_cast<int32_t>(scale());
	draw_shaded(shadow, surface, px, y);
	draw(picture, surface, px, y);
}

int32_t era(int32_t player) { return civ3::player(player)->era; }

} // namespace

} // namespace civ3::ui

bool civ3::MapRenderer::shows_clean_map() {
	return (ui::debug_bits() & 1) != 0;
}

// Slot 20: the tiles' layers in their passes (map_renderer_base_draw_layers) for
// `player`, for none where the debug bits show everything, then the
// surface's jgl surface's slot 0xc4 [guess: its update].
void civ3::MapRenderer::draw_area(int32_t player, int32_t a1, int32_t a2, Surface* surface, int32_t* a4, int32_t a5, int32_t a6) {
	MapRenderer* self = this;
	const int32_t who = (ui::debug_bits() & ui::reveal_all) == ui::reveal_all ? 0 : player;
	self->base_draw_layers(who, a1, a2, surface, a4, a5, a6);
	if (JglSurface* jgl = surface->jgl_surface) jgl->reset_clip();
}

// Slot 22: the airfield, its shadow shaded first: the second picture in the
// player's fourth era, else the first.
void civ3::MapRenderer::draw_airfield(int32_t player, int32_t, int32_t, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	const int32_t index = (ui::era(player) - 1) / 2;
	ui::draw_shaded(&self->airfield_shadows[index], surface, px, py);
	ui::draw(ui::sprite_at(self->airfields, index), surface, px, py);
}

// Slot 23: the barbarian camp.
void civ3::MapRenderer::camp(int32_t, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(&self->camp_sprite, surface, px, py);
}

void civ3::MapRenderer::terrain_images(int32_t file, int32_t picture, Surface* surface, int32_t px, int32_t py, uint32_t neighbours, bool landmark) {
	MapRenderer* self = this;
	Clip rect_value{};
	// The tile's rectangle and the surface's clip as it was, where the
	// original's frame has them, as their addresses are passed on.
	Clip old_storage{};
	Clip* rect = &rect_value, *old = &old_storage;
	const bool clip = !(neighbours & 1);
	if (clip) {
		if (JglSurface* jgl = surface->jgl_surface) jgl->get_clip(old);
		Map* map = self->map();
		const int32_t w = ui::tile_width(map), h = ui::tile_height(map);
		rect->left = px;
		rect->top = py;
		rect->right = px + w;
		rect->bottom = py + h;
		civ3::set_rect(rect, civ3::get_rect(rect).intersect(civ3::get_rect(old)));
		engine::surface_set_clip(surface, rect);
	}
	ui::draw(landmark ? ui::sprite_at(self->landmark_terrain_sprites, file * 81 + picture) : ui::sprite_at(self->terrain_sprites, file * 81 + picture), surface, px, py);
	if (clip) engine::surface_set_clip(surface, old);
}

// Slot 25: the city at (x, y), framed, where `player` has explored its tile
// or the debug bits show everything.
void civ3::MapRenderer::draw_city_image(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	City* city = map::city_at(x, y);
	if (!city) return;
	if ((ui::debug_bits() & ui::reveal_all) != ui::reveal_all) {
		// The city's tile by its coordinates' words, unsigned.
		const auto cx = static_cast<uint16_t>(city->x), cy = static_cast<uint16_t>(city->y);
		Tile* t = ui::tile_of(cx, cy);
		if (!(t->explored & (1u << (civ3::player(static_cast<uint32_t>(player) & 0xff)->id & 31)))) return;
	}
	const int32_t h = ui::tile_height(&the_map()) / 2, w = ui::tile_width(&the_map()) / 2;
	civ3::ui::draw_framed(city, surface, px + w, py + h, 0, 1, 1, static_cast<int32_t>(ui::scale()));
}

// Slots 26, 31 and 32: the colony, fortress and barricade of the player's
// era.
void civ3::MapRenderer::draw_colony(int32_t player, int32_t, int32_t, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->colonies, ui::era(player)), surface, px, py);
}

void civ3::MapRenderer::draw_fortress(int32_t player, int32_t, int32_t, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->fortresses, ui::era(player)), surface, px, py);
}

void civ3::MapRenderer::draw_barricade(int32_t player, int32_t, int32_t, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->barricades, ui::era(player)), surface, px, py);
}

// Slots 27, 34, 47 to 50, 52 and 67: a picture of the flood plains, the goody
// huts, the polar caps, pollution, craters, railroads, roads and waterfalls.
void civ3::MapRenderer::flood_plains(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->flood_plain_tiles, picture), surface, px, py);
}

void civ3::MapRenderer::draw_goody_hut(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->goody_huts, picture), surface, px, py);
}

void civ3::MapRenderer::draw_polar_icecaps(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->polar_icecap_tiles, picture), surface, px, py);
}

void civ3::MapRenderer::draw_pollution_picture(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->pollution_tiles, picture), surface, px, py);
}

void civ3::MapRenderer::draw_craters(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->crater_tiles, picture), surface, px, py);
}

void civ3::MapRenderer::railroads_picture(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->railroad_tiles, picture), surface, px, py);
}

void civ3::MapRenderer::roads_picture(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->road_tiles, picture), surface, px, py);
}

void civ3::MapRenderer::draw_waterfall(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->waterfall_tiles, picture), surface, px, py);
}

void civ3::MapRenderer::forests_large(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py, bool landmark) {
	MapRenderer* self = this;
	ui::draw(landmark ? ui::sprite_at(self->landmark_large_forests, picture) : ui::sprite_at(self->large_forests, kind * 8 + picture), surface, px, py);
}

void civ3::MapRenderer::forests_pines(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py, bool landmark) {
	MapRenderer* self = this;
	ui::draw(landmark ? ui::sprite_at(self->landmark_pines, picture) : ui::sprite_at(self->pine_forests, kind * 12 + picture), surface, px, py);
}

void civ3::MapRenderer::forests_small(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py, bool landmark) {
	MapRenderer* self = this;
	ui::draw(landmark ? ui::sprite_at(self->landmark_small_forests, picture) : ui::sprite_at(self->small_forests, kind * 10 + picture), surface, px, py);
}

// Slot 33: the resource's icon `icon`, its shadow shaded first, centred on
// the tile, where `player` sees the tile's resource or the debug bits show
// everything.
void civ3::MapRenderer::draw_resource_icon(int32_t icon, int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	// The original keeps `self` in a slot of its frame.
	if ((ui::debug_bits() & ui::reveal_all) != ui::reveal_all &&
	    ui::tile_of(x, y)->resource_visible_to(player) == -1)
		return;
	const auto at = [&](Sprite* sprite, bool shaded) {
		const int32_t h = ui::tile_height(&the_map()) / 2, w = ui::tile_width(&the_map()) / 2;
		// The icons are 49 pixels square, halved zoomed out.
		const int32_t half = 0x31 / (civ3::the_scenario().map_zoomed ? 4 : 2);
		if (shaded) ui::draw_shaded(sprite, surface, px + w - half, py + h - half);
		else ui::draw(sprite, surface, px + w - half, py + h - half);
	};
	at(&self->resource_shadow_sprites[icon], true);
	at(&self->resource_sprites[icon], false);
}

void civ3::MapRenderer::hills(int32_t kind, int32_t corners, Surface* surface, int32_t px, int32_t py, bool landmark) {
	MapRenderer* self = this;
	ui::draw(landmark ? ui::sprite_at(self->landmark_hills, corners) : ui::sprite_at(self->hill_sprites, kind * 16 + corners), surface, px, py);
}

void civ3::MapRenderer::mountains_picture(int32_t kind, int32_t corners, Surface* surface, int32_t px, int32_t py, bool landmark) {
	MapRenderer* self = this;
	ui::draw(landmark ? ui::sprite_at(self->landmark_mountains, corners) : ui::sprite_at(self->mountain_tiles, kind * 16 + corners), surface, px, py);
}

void civ3::MapRenderer::volcano(int32_t kind, int32_t corners, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->volcano_tiles, kind * 16 + corners), surface, px, py);
}

// Slot 38: irrigation of a base terrain (above 3 the third's) by the
// corners joined.
void civ3::MapRenderer::draw_irrigation_picture(int32_t terrain, int32_t corners, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	const int32_t kind = terrain >= 4 ? 2 : terrain;
	ui::draw(ui::sprite_at(self->irrigation_tiles, kind * 16 + corners), surface, px, py);
}

// Slots 39, 40, 43 and 44: the jungles' and marshes' pictures of a kind.
void civ3::MapRenderer::draw_jungles_large(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->large_jungles, kind * 8 + picture), surface, px, py);
}

void civ3::MapRenderer::draw_jungles_small(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->small_jungles, kind * 12 + picture), surface, px, py);
}

void civ3::MapRenderer::draw_marsh_large(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->large_marsh, kind * 8 + picture), surface, px, py);
}

void civ3::MapRenderer::draw_marsh_small(int32_t kind, int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(ui::sprite_at(self->small_marsh, kind * 12 + picture), surface, px, py);
}

// Slot 41: the mine.
void civ3::MapRenderer::mine(Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(&self->mine_sprite, surface, px, py);
}

// Slots 46 and 57: the outpost (of the owner's era, at most the third) and
// the radar tower (the first picture, for an owner of any era) on (x, y),
// their shadows shaded first, raised by half a tile; the owner is the
// building's in its list by the tile's `building`, else `player`.
void civ3::MapRenderer::draw_outpost(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	const int32_t owner = ui::building_owner(&the_outpost_list(), player, x, y);
	const uint32_t index = static_cast<uint32_t>(std::min(ui::era(owner), 2));
	ui::draw_raised(&self->outpost_shadows[static_cast<int32_t>(index)], &self->outpost_sprites[static_cast<int32_t>(index)], surface, px, py);
}

void civ3::MapRenderer::draw_radar(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	const int32_t owner = ui::building_owner(&the_radar_tower_list(), player, x, y);
	const int32_t owner_era = ui::era(owner);
	const uint32_t index = static_cast<uint32_t>(owner_era > 0 ? 0 : owner_era);
	ui::draw_raised(&self->radar_shadows[static_cast<int32_t>(index)], &self->radar_sprites[static_cast<int32_t>(index)], surface, px, py);
}

// Slot 51: the rivers' picture by the sides they run on (none for 0) and
// the picture (the delta's or the mountains').
void civ3::MapRenderer::rivers_picture(int32_t sides, int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	if (sides) ui::draw(ui::sprite_at(self->river_sprites, sides * 2 + picture), surface, px, py);
}

// Slot 53: the ruins' sprite `index` of the destroyed cities' (their
// global array), centred on the tile.
void civ3::MapRenderer::draw_ruins(int32_t index, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	Map* map = self->map();
	Sprite* sprite = &art_assets::destroyed_city_sprites()[index];
	const int32_t h = ui::tile_height(map) / 2, w = ui::tile_width(map) / 2;
	const int32_t div = civ3::the_scenario().map_zoomed ? 4 : 2;
	ui::draw(sprite, surface, px + w - sprite->width / div, py + h - sprite->height / div);
}

// Slot 55: the border of the territory of `player` on the side `side`
// (`outer` its other half), blended in the player's colours: the player's
// palette's entries 0x40 and 0x41 copied into a palette of its own.
void civ3::MapRenderer::border(int32_t player, int32_t side, bool outer, int32_t, int32_t, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	// The palette and the two colours, where the original's frame has them,
	// as their addresses are passed on.
	Palette palette_storage{};
	Palette* palette = &palette_storage;
	uint8_t colours_storage[8]{};
	const auto colours = colours_storage;
	engine::palette_construct(palette);
	Palette* own = ui::player_palette(civ3::player(player)->colour);
	if (JglPalette* jgl = own->jgl_palette) jgl->get_entries(colours, 0x40, 2);
	if (!palette->jgl_palette) palette->make_palette();
	static_cast<JglPalette*>(palette->jgl_palette)->set_entries(colours, 0x40, 2);
	Sprite* sprite = &self->border_sprites[side * 2 + outer];
	uint8_t* const shades = civ3::the_scenario().explosion_palette;
	if (!civ3::the_scenario().map_zoomed)
		engine::sprite_draw_blended(sprite, surface, surface, static_cast<uint32_t>(px), static_cast<uint32_t>(py), shades, palette);
	else
		engine::sprite_draw_blended_scaled(sprite, surface, surface, static_cast<uint32_t>(px), static_cast<uint32_t>(py), 1, 1, 2, shades, palette);
	engine::palette_destruct(palette);
}

// Slot 58: landmark terrain's marker by the terrain type, where the map
// shows the yields (Game::yields_shown); none for floodplains, marsh,
// volcanoes, coast and ocean.
void civ3::MapRenderer::draw_landmark_terrain(int32_t terrain, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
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
	if (ui::yields_shown()) ui::draw(ui::sprite_at(self->landmark_markers, marker), surface, px, py);
}

void civ3::MapRenderer::yields_desert(int32_t picture, Surface* surface, int32_t px, int32_t py, int32_t) {
	MapRenderer* self = this;
	if (ui::yields_shown()) ui::draw(ui::sprite_at(self->desert_yields, picture), surface, px, py);
}

void civ3::MapRenderer::draw_yields_flood_plain(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	if (ui::yields_shown()) ui::draw(ui::sprite_at(self->flood_plain_yields, picture), surface, px, py);
}

void civ3::MapRenderer::yields_grassland(int32_t picture, Surface* surface, int32_t px, int32_t py, int32_t) {
	MapRenderer* self = this;
	if (ui::yields_shown()) ui::draw(ui::sprite_at(self->grassland_yields, picture), surface, px, py);
}

void civ3::MapRenderer::yields_shield_grassland(int32_t picture, Surface* surface, int32_t px, int32_t py, int32_t) {
	MapRenderer* self = this;
	ui::draw(&(ui::yields_shown() ? self->shield_grassland_yields[picture] : self->desert_yields[picture]), surface, px, py);
}

void civ3::MapRenderer::yields_plains(int32_t picture, Surface* surface, int32_t px, int32_t py, int32_t) {
	MapRenderer* self = this;
	if (ui::yields_shown()) ui::draw(ui::sprite_at(self->plains_yields, picture), surface, px, py);
}

void civ3::MapRenderer::draw_yields_tundra(int32_t picture, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	if (ui::yields_shown()) ui::draw(ui::sprite_at(self->tundra_yields, picture), surface, px, py);
}

// Slot 66: the victory point's marker.
void civ3::MapRenderer::draw_victory_point(int32_t, int32_t, int32_t, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	ui::draw(&self->victory_sprite, surface, px, py);
}

// Slot 68: the grid flipped and its preference ("GridOn") written.
void civ3::MapRenderer::toggle_grid() {
	MapRenderer* self = this;
	self->grid = self->grid ^ 1;
	prefs::write_int(::civ3::source_literals::str_grid_on.ptr(), self->grid ? 1u : 0u, 0);
}

// Slot 71: the screen's tiles drawn on the renderer, its area cleared first
// where a city's screen is open, then the city's display and the colonies'
// labels on it where the clean map is not shown, and the changed rectangles
// copied to `surface` within the area.
void civ3::MapRenderer::draw_screen(int32_t player, Surface* surface, int32_t* a2) {
	MapRenderer* self = this;
	Clip* area = self->area();
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	if (the_city_form().is_open) engine::surface_fill_rect(self->surface(), area, 0x80000000);
	self->base_forward(player, self->surface(), a2);
	if (!static_cast<uint8_t>(self->clean_map())) {
		civ3::the_main_screen().draw_city_hud(self->surface());
		civ3::the_main_screen().draw_colony_labels(self->surface());
	}
	JglSurface* jgl = self->surface()->jgl_surface;
	Clip* changed = jgl ? jgl->bounds_rect() : nullptr;
	engine::surface_copy_rects(self->surface(), surface, changed, area);
}

void civ3::MapRenderer::draw_changed(int32_t player, Surface* surface) {
	MapRenderer* self = this;
	Clip rect_value{};
	// The tiles' rectangle, the place of each and its rectangle, where the
	// original's frame has them, as their addresses are passed on.

	Clip joined_storage{};
	Clip* joined = &joined_storage, *rect = &rect_value;
	int32_t py_storage{};
	int32_t px_storage{};
	int32_t& px = px_storage, &py = py_storage;
	if ((ui::debug_bits() & ui::reveal_all) == ui::reveal_all) {
		engine::surface_copy_same_area(self->surface(), surface, 0, 0, static_cast<uint32_t>(civ3::the_scenario().screen_width), static_cast<uint32_t>(civ3::the_scenario().screen_height));
		return;
	}
	MainScreen* screen = &the_main_screen();
	biq::IntVector* changed = reinterpret_cast<biq::IntVector*>(&screen->map_list);
	int32_t* const first = changed->first;
	if (!first || changed->last == first) return;
	Map* game_map = &the_map();
	joined->left = 0;
	joined->top = 0;
	joined->right = 0;
	joined->bottom = 0;
	for (int32_t* at = first; at != changed->last; at = (at + 1)) {
		Point16* tile(reinterpret_cast<Point16*>(at));
		screen->tile_to_point(tile->x, tile->y, &px, &py);
		const int32_t w = ui::tile_width(game_map), h = ui::tile_height(game_map) / 2;
		const int32_t hw = ui::tile_width(game_map) / 2, th = ui::tile_height(game_map);
		const int32_t left = px - hw, top = py - h;
		rect->left = left;
		rect->top = top;
		rect->right = left + w;
		rect->bottom = top + th;
		civ3::set_rect(joined, civ3::get_rect(joined).united(civ3::get_rect(rect)));
	}
	const uint32_t right = joined->right;
	joined->right = static_cast<int32_t>(right + static_cast<uint32_t>(ui::tile_width(game_map)));
	const uint32_t bottom = joined->bottom;
	joined->bottom = static_cast<int32_t>(bottom + static_cast<uint32_t>(ui::tile_height(game_map)));
	JglSurface* jgl = surface->jgl_surface;
	Clip* bounds = jgl ? jgl->clip_rect() : nullptr;
	civ3::set_rect(joined, civ3::get_rect(joined).intersect(civ3::get_rect(bounds)));
	engine::surface_copy_same_rect(self->surface(), surface, joined);
	self->draw_screen_fog(player, surface, reinterpret_cast<int32_t*>(joined));
}

void civ3::MapRenderer::draw_screen_fog(int32_t player, Surface* surface, int32_t* rect) {
	MapRenderer* self = this;
	if ((ui::debug_bits() & ui::reveal_all) == ui::reveal_all) return;
	// The corners' tiles, where the original's frame has them, as their
	// addresses are passed on.

	int32_t y0_at_storage{};
	int32_t x0_at_storage{};
	int32_t& x0_at = x0_at_storage, &y0_at = y0_at_storage;
	int32_t y1_at_storage{};
	int32_t x1_at_storage{};
	int32_t& x1_at = x1_at_storage, &y1_at = y1_at_storage;
	MainScreen* screen = &the_main_screen();
	const int32_t left = screen->screen_tile_left, right = screen->screen_tile_right;
	const int32_t top = screen->screen_tile_top, bottom = screen->screen_tile_bottom;
	int32_t x0 = left, x1 = right, y0 = top, y1 = bottom;
	if (rect) {
		Clip* clip = reinterpret_cast<Clip*>(rect);
		civ3::the_main_screen().tile_from_point(clip->left, clip->top, &x0_at, &y0_at);
		civ3::the_main_screen().tile_from_point(clip->right, clip->bottom, &x1_at, &y1_at);
		x0 = ui::wrap_x(self->map(), x0_at - 1);
		y0 = ui::wrap_y(self->map(), y0_at - 1);
		x1 = ui::wrap_x(self->map(), x1_at + 1);
		y1 = ui::wrap_y(self->map(), y1_at + 1);
		engine::surface_set_clip(surface, reinterpret_cast<Clip*>(rect));
		// A range that wraps is taken on the side the screen is.
		const int32_t width = self->map()->width, height = self->map()->height;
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
	Map* game_map = &the_map();
	const auto bit = [&] { return 1u << (civ3::player(player)->id & 31); };
	const auto index = [&](int32_t x, int32_t y) {
		return static_cast<int32_t>((static_cast<uint32_t>(game_map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff);
	};
	for (int32_t y = y0; y <= y1; ++y)
		for (int32_t x = x0; x <= x1; ++x) {
			const int32_t wx = game_map->wrap_x(x);
			if (!((wx + game_map->wrap_y(y)) & 1)) continue;
			uint32_t explored = 0, lit = 0;
			// The neighbours on the tile's corners: above, left, right and
			// below.
			for (int32_t k = 0; k < 4; ++k) {
				const int32_t nx = game_map->wrap_x(x + (k >> 1) - (k & 1));
				const int32_t ny = game_map->wrap_y((k + 1) / 2 + y - 1);
				Map* map = self->map();
				if (nx < 0 || nx >= map->width || ny < 0 || ny >= map->height) continue;
				const uint32_t corner = 1u << k;
				if (player <= 0) explored |= corner;
				else if (game_map->tile(index(nx, ny))->explored & bit()) explored |= corner;
				if (City* city{self->city}) {
					const auto n = map->neighbor_index(city->x, city->y, nx, ny, 0x15);
					if (n != -1 && city->controls_tile(n, false)) {
						lit |= corner;
						explored |= corner;
					}
				} else if (player <= 0) {
					lit |= corner;
				} else {
					// Seen now by any of the tile's ways, or explored under the
					// clean map.
					uint32_t seen = game_map->tile(index(nx, ny))->visible[0];
					seen |= map::tile_at(nx, ny)->visible[1];
					seen |= map::tile_at(nx, ny)->visible[2];
					seen |= map::tile_at(nx, ny)->visible_by_recon;
					bool on = (seen & bit()) != 0;
					if (!on && (ui::debug_bits() & 1) == 1)
						on = (game_map->tile(index(nx, ny))->explored & bit()) != 0;
					if (on) lit |= corner;
				}
			}
			// Where the tile is on the renderer: by the main screen's scroll,
			// a half tile at a time.
			MainScreen* screen = &the_main_screen();
			const int32_t hw = ui::tile_width(self->map()) / 2, hw2 = ui::tile_width(self->map()) / 2;
			const int32_t px = (x - left - 1) * hw - screen->scroll_x % hw2;
			const int32_t hh = ui::tile_height(self->map()) / 2, hh2 = ui::tile_height(self->map()) / 2;
			const int32_t py = (y - top - 1) * hh - screen->scroll_y % hh2;
			self->draw_fog_tile(player, px, py, surface, explored, lit, ui::wrap_x(self->map(), x), ui::wrap_y(self->map(), y));
		}
	if (JglSurface* jgl = surface->jgl_surface) jgl->reset_clip();
}

void civ3::MapRenderer::draw_fog_tile(int32_t, int32_t px, int32_t py, Surface* surface, uint32_t explored, uint32_t lit, int32_t, int32_t) {
	MapRenderer* self = this;
	// Each corner a digit of base 3, the top's the lowest.
	uint8_t picture = 0;
	uint8_t weight = 1;
	for (uint32_t k = 0; k < 4; ++k, weight *= 3) {
		if (lit & (1u << k)) picture += 2 * weight;
		else if (explored & (1u << k)) picture += weight;
	}
	if (picture >= 80) return;
	engine::sprite_draw_filtered_scaled(&self->fog_tiles[picture], surface, static_cast<uint32_t>(px), static_cast<uint32_t>(py), civ3::the_scenario().explosion_palette, 1, 1, ui::scale(), nullptr);
}

void civ3::MapRenderer::base_forward(int32_t player, Surface* surface, int32_t* a2) {
	MapRenderer* self = this;
	self->draw_area(player, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff), surface, a2, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
}

void civ3::MapRenderer::base_draw_layers(int32_t player, int32_t px, int32_t py, Surface* surface, int32_t* rect, int32_t x, int32_t y) {
	MapRenderer* self = this;
	if (!self->map()->tiles) return;
	// Each pass's layers, less those the clean map hides (the renderer's
	// flags) where it is shown; the last pass's, the units', always.
	const auto pass = [&](uint32_t layers) {
		self->tiles(player, px, py, surface, rect, x, y, layers);
	};
	const auto shown = [&](uint32_t layers) {
		return static_cast<uint8_t>(self->clean_map()) ? ~self->flags & layers : layers;
	};
	for (const uint32_t layers : {0x9u, 0x4u, 0x1fef0u, 0x2u}) pass(shown(layers));
	self->clean_map();
	pass(0x100);
}

void civ3::MapRenderer::set_map(Map* map) {
	MapRenderer* self = this;
	// The grid's and the range's colours as RGB555 pixels, with the 1 after
	// each: the original asks jgl's IsRGB565 (slot 0xb4) for each, which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	self->unknown_2c4 = 1;
	self->grid_color = 0x8000318cu;
	self->unknown_2cc = 1;
	self->range_color = 0x80007c00u;
	self->map_at = map;
}

// Slot 70 (0x005f4520, C3X's m70_Draw_Info_Dialog_Tile): slot 20 with no
// rectangle.
void civ3::MapRenderer::draw_info_tile(int32_t player, int32_t px, int32_t py, Surface* surface, int32_t x, int32_t y) {
	MapRenderer* self = this;
	self->draw_area(player, px, py, surface, nullptr, x, y);
}

// The renderer's layers of a tile (the `layers` of slots 19 and 21), its
// slots 9, 7, 13, 12, 16, 14, 18 and 17: the resource's icon of the tile's
// GOOD record, where it has one (a resource of none taken off the tile);
// the city and the victory point on a city's tile; craters and pollution,
// each by its diagonal neighbours' or one of ten drawn; the buildings and
// such (ruins, airfield, mine, barricade or fortress, goody hut, camp,
// colony, radar, outpost and a victory point off a city); the roads and the
// railroads by their eight neighbours'; the yields by the terrain; and the
// territory's borders with the diagonal neighbours of other owners. Their
// pictures' draws are of a generator seeded from the tile's index and the
// map's seed.
void civ3::MapRenderer::draw_resources(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	void* record_at{};
	Map* map = self->map();
	Tile* t = map->tile_xy(x, y);
	const auto resource = static_cast<int32_t>(t->get_resource());
	if (resource == -1) return;
	// The GOOD record, written in y's argument slot as the original has it.
	map->scenario_record(0x444f4f47, resource, &record_at);
	biq::Resource* const record = static_cast<biq::Resource*>(record_at);
	if (!record) {
		// A resource of no record is taken off the tile.
		t->set_resource(static_cast<int32_t>(0xffffffff));
		return;
	}
	self->draw_resource_icon(record->icon, player, x, y, surface, px, py);
}

void civ3::MapRenderer::draw_city_and_victory(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	const auto tile = [&] { return self->map()->tile_xy(x, y); };
	if (!tile()->has_city()) return;
	self->draw_city_image(player, x, y, surface, px, py);
	if (static_cast<uint8_t>(tile()->has_victory_location()))
		self->draw_victory_point(player, x, y, surface, px, py);
}

void civ3::MapRenderer::draw_pollution(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	// The generator of the pictures, 4 below the return address, where the
	// original's frame has it.
	Random rng_storage{};
	Random* rng = &rng_storage;
	{
		Map* map = self->map();
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		rng->state = index * 21030 + static_cast<uint32_t>(map->seed);
	}
	for (int k = 0; k < 4; ++k) rng->step();
	const auto at = [&](int32_t tx, int32_t ty) {
		return self->map()->tile_xy(tx, ty);
	};
	// Craters and then pollution: a picture by the diagonal neighbours that
	// have them too, or of a lone one, one of ten drawn.
	const auto layer = [&](auto has, auto paint) {
		if (!static_cast<uint8_t>(has(at(x, y)))) return;
		uint32_t joined = 0;
		for (int32_t k = 0; k < 4; ++k) {
			Map* map = self->map();
			const int32_t nx = ui::wrap_x(map, x + ((k + 1) & 2) - 1), ny = ui::wrap_y(map, y + (k / 2) * 2 - 1);
			if (!map->in_bounds(nx, ny)) continue;
			if (static_cast<uint8_t>(has(at(nx, ny)))) joined |= 1u << k;
		}
		const uint32_t picture = joined ? joined + 9 : static_cast<uint32_t>(rng->draw(10u) & 0xffff);
		paint(picture, surface, px, py);
	};
	layer([&](Tile* tile) { return tile->has_craters(player); }, [&](auto... args) { self->draw_craters(args...); });
	layer([&](Tile* tile) { return tile->has_pollution(player); }, [&](auto... args) { self->draw_pollution_picture(args...); });
}

void civ3::MapRenderer::draw_buildings(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	// The generator of the ruins' and the huts' pictures, 4 below the
	// return address, where the original's frame has it.
	Random rng_storage{};
	Random* rng = &rng_storage;
	{
		Map* map = self->map();
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		rng->state = index * 0x20c7d + static_cast<uint32_t>(map->seed);
	}
	for (int k = 0; k < 4; ++k) rng->step();
	const auto tile = [&] { return self->map()->tile_xy(x, y); };
	// A picture drawn of `n`, drawn below the picture's own three arguments.
	const auto drawn = [&](uint32_t n) { return static_cast<uint32_t>(rng->draw(n) & 0xffff); };
	if (static_cast<uint32_t>(tile()->get_unknown_24()))
		self->draw_ruins(static_cast<int32_t>(drawn(3)), surface, px, py);
	if (static_cast<uint8_t>(tile()->has_airfield(0))) self->draw_airfield(player, x, y, surface, px, py);
	if (static_cast<uint8_t>(tile()->has_mine(player))) self->mine(surface, px, py);
	if (static_cast<uint8_t>(tile()->has_barricade(player))) self->draw_barricade(player, x, y, surface, px, py);
	else if (static_cast<uint8_t>(tile()->has_fortress(player))) self->draw_fortress(player, x, y, surface, px, py);
	if (static_cast<uint8_t>(tile()->has_goody_hut(player)))
		self->draw_goody_hut(static_cast<int32_t>(drawn(8)), surface, px, py);
	if (static_cast<uint8_t>(tile()->has_camp(0)) && static_cast<uint8_t>(tile()->has_camp(player))) {
		Tile* t = tile();
		const uint32_t tribe = t->get_barbarian_tribe();
		self->camp(static_cast<int32_t>(tribe), surface, px, py);
	}
	if (tile()->has_colony()) self->draw_colony(player, x, y, surface, px, py);
	if (static_cast<uint8_t>(tile()->has_radar(0))) self->draw_radar(player, x, y, surface, px, py);
	if (static_cast<uint8_t>(tile()->has_outpost(0))) self->draw_outpost(player, x, y, surface, px, py);
	if (static_cast<uint8_t>(tile()->has_victory_location()) &&
	    !tile()->has_city())
		self->draw_victory_point(player, x, y, surface, px, py);
}

void civ3::MapRenderer::draw_roads(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	const auto at = [&](int32_t tx, int32_t ty) {
		return self->map()->tile_xy(tx, ty);
	};
	if (!static_cast<uint8_t>(at(x, y)->has_road(player))) return;
	// The roads to the eight neighbours, but where both tiles have railroads.
	uint32_t joined = 0;
	for (int32_t k = 1; k < 9; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		Map* map = self->map();
		const int32_t nx = ui::wrap_x(map, dx + x);
		const int32_t ny = ui::wrap_y(map, dy + y);
		if (!map->in_bounds(nx, ny)) continue;
		if (!static_cast<uint8_t>(at(nx, ny)->has_road(player))) continue;
		if (static_cast<uint8_t>(at(nx, ny)->has_railroad(player)) && static_cast<uint8_t>(at(x, y)->has_railroad(player))) continue;
		joined |= 1u << (k - 1);
	}
	// A lone road shows but on a city's tile or under a railroad.
	if (!joined && (at(x, y)->has_city() || at(x, y)->has_railroad(0)))
		return;
	self->roads_picture(static_cast<int32_t>(joined), surface, px, py);
}

void civ3::MapRenderer::draw_railroads(int32_t player, int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	// The generator and the neighbour's offsets, where the original's frame
	// has them, as their addresses are passed on.
	Random rng_storage{};
	Random* rng = &rng_storage;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	const auto at = [&](int32_t tx, int32_t ty) {
		return self->map()->tile_xy(tx, ty);
	};
	if (!static_cast<uint8_t>(at(x, y)->has_railroad(static_cast<uint32_t>(player)))) return;
	uint32_t joined = 0;
	for (int32_t k = 1; k < 9; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		Map* map = self->map();
		const int32_t nx = ui::wrap_x(map, dx + x);
		const int32_t ny = ui::wrap_y(map, dy + y);
		if (!map->in_bounds(nx, ny)) continue;
		if (static_cast<uint8_t>(at(nx, ny)->has_railroad(static_cast<uint32_t>(player))))
			joined |= 1u << (k - 1);
	}
	// A lone railroad shows but on a city's tile.
	if (!joined && at(x, y)->has_city()) return;
	{
		Map* map = self->map();
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		rng->state = index * 15221 + static_cast<uint32_t>(map->seed);
	}
	for (int k = 0; k < 3; ++k) rng->step();
	// All eight joined: one of 17 pictures from there.
	uint32_t picture = joined;
	if (joined == 0xff) picture += static_cast<uint32_t>(rng->draw(0x11u) & 0xffff);
	self->railroads_picture(static_cast<int32_t>(picture), surface, px, py);
}

void civ3::MapRenderer::draw_yields(int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	// The generator of the pictures, 4 below the return address, where the
	// original's frame has it.
	Random rng_storage{};
	Random* rng = &rng_storage;
	{
		Map* map = self->map();
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		rng->state = index * 64536 + static_cast<uint32_t>(map->seed);
	}
	for (int k = 0; k < 4; ++k) rng->step();
	const auto at = [&] { return self->map()->tile_xy(x, y); };
	Tile* t = at();
	// One of three pictures of the terrain's, drawn below the picture's
	// other arguments; with whether the tile is a landmark, but tundra's and
	// flood plains'.
	const auto with_landmark = [&](auto paint) {
		const uint32_t landmark = t->is_landmark();
		const uint32_t picture = static_cast<uint32_t>(rng->draw(3u) & 0xffff);
		paint(picture, surface, px, py, landmark);
	};
	const auto plain = [&](auto paint) {
		const uint32_t picture = static_cast<uint32_t>(rng->draw(3u) & 0xffff);
		paint(picture, surface, px, py);
	};
	switch (static_cast<uint32_t>(t->terrain_type())) {
	case Tile::desert: with_landmark([&](auto... args) { self->draw_yields_desert(args...); }); break;
	case Tile::plains: with_landmark([&](auto... args) { self->draw_yields_plains(args...); }); break;
	case Tile::grassland:
		if (static_cast<uint8_t>(at()->has_feature_16()))
			with_landmark([&](auto... args) { self->draw_yields_shield_grassland(args...); });
		else
			with_landmark([&](auto... args) { self->draw_yields_grassland(args...); });
		break;
	case Tile::tundra: plain([&](auto... args) { self->draw_yields_tundra(args...); }); break;
	case Tile::flood_plain: plain([&](auto... args) { self->draw_yields_flood_plain(args...); }); break;
	default: break;
	}
}

void civ3::MapRenderer::draw_territory(int32_t x, int32_t y, Surface* surface, int32_t px, int32_t py) {
	MapRenderer* self = this;
	const auto at = [&](int32_t tx, int32_t ty) {
		return self->map()->tile_xy(tx, ty);
	};
	const auto owner_of = [&](int32_t tx, int32_t ty) { return static_cast<uint32_t>(at(tx, ty)->get_territory()) & 0xff; };
	const auto terrain = [&](int32_t tx, int32_t ty) { return static_cast<int32_t>(at(tx, ty)->terrain_type()); };
	const uint32_t owner = owner_of(x, y);
	// Hills, volcanoes and mountains, each asked anew in that order.
	const bool high = terrain(x, y) == Tile::hills || terrain(x, y) == Tile::volcano || terrain(x, y) == Tile::mountains;
	if (!owner) return;
	// Each diagonal neighbour of another owner (none counts): the border on
	// its side, raised a little; between two high tiles, outer or not by a
	// pattern of their middle's coordinates [guess: to break up the line].
	for (int32_t k = 0; k < 4; ++k) {
		Map* map = self->map();
		const int32_t nx = ui::wrap_x(map, x + (k & 1) * 2 - 1), ny = ui::wrap_y(map, y + (k / 2) * 2 - 1);
		if (!map->in_bounds(nx, ny)) continue;
		if (owner_of(nx, ny) == owner) continue;
		bool outer = false;
		if (high && (terrain(nx, ny) == Tile::mountains || terrain(nx, ny) == Tile::volcano || terrain(nx, ny) == Tile::hills)) {
			const int32_t mx = (x + nx) / 2, my = (y + ny) / 2;
			if (k == 1 || k == 2)
				outer = (3 * mx - my) % 7 != 0 && (mx + 2 * my) % 5 != 0 && (7 * mx + my) % 11 != 0;
			else
				outer = (3 * mx - my) % 5 != 0 && (mx - 2 * my) % 5 != 0;
		}
		const int32_t raised = py - (static_cast<uint8_t>(self->map()->zoomed()) ? 4 : 8);
		self->border(owner, k, outer != 0, x, y, surface, px, raised);
	}
}

namespace civ3::ui {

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

MapRenderer* map_renderer_construct(MapRenderer* self) {
	civ3::ui::map_renderer_base_construct(self);
	for (const auto field : own_sprites) engine::sprite_construct(&(self->*field));
	for (const SpriteArray& a : sprite_arrays)
		crt::eh_vector_constructor_iterator(a.at(self, 0), sprite_size, a.count, &engine::sprite_construct, &engine::sprite_destruct);
	new (self) MapRenderer;
	self->city = 0;
	self->unknown_3e98 = 0;
	civ3::set_rect(self->area(), {});
	self->resource_sprites = 0;
	self->resource_shadow_sprites = 0;
	for (const uint32_t at : loaded_names) self->cached_art_paths[at][0] = 0;
	// The rivers' two names, and the terrain's: 81 a 0x104 apart from
	// 0x3570, which the original empties though the terrain's files are
	// nine, past them into its arrays of sprites made above.
	for (uint32_t k = 0; k < 2; ++k) self->cached_river_paths[k][0] = 0;
	uint8_t* const terrain_paths = civ3::raw_bytes(&self->cached_terrain_paths);
	for (uint32_t k = 0; k < 0x51; ++k) terrain_paths[k * sizeof(self->cached_terrain_paths[0])] = 0;
	return self;
}

} // namespace civ3::ui

void civ3::MapRenderer::destruct() {
	MapRenderer* self = this;
	// The resources' arrays, through their first sprite's vector deleting
	// destructor, as map_renderer_free_resource_sprites does.
	for (Sprite** sprites : {&self->resource_sprites, &self->resource_shadow_sprites}) {
		if (Sprite* array = *sprites) {
			array->delete_with(ui::delete_array);
			*sprites = nullptr;
		}
	}
	self->destroy_sprites();
}

// map_destruct (0x005dc3d4 onward) inlines the same teardown after its
// call of map_renderer_free_resource_sprites.
void civ3::MapRenderer::destroy_sprites() {
	MapRenderer* self = this;
	for (auto a = std::rbegin(ui::sprite_arrays); a != std::rend(ui::sprite_arrays); ++a)
		crt::eh_vector_destructor_iterator(a->at(self, 0), ui::sprite_size, a->count, &engine::sprite_destruct);
	for (auto at = std::rbegin(ui::own_sprites); at != std::rend(ui::own_sprites); ++at) {
		Sprite* sprite = &(self->**at);
		engine::sprite_release(sprite);
	}
	engine::surface_destruct(self->surface());
}

// Slot 3: the renderer destroyed, and deleted for flag 1.
void civ3::MapRenderer::delete_owned(uint32_t flags) {
	destruct();
	if (flags & 1) crt::operator_delete(this);
}

