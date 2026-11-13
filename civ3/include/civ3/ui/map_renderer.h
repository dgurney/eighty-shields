// The map's renderer (C3X's Map_Renderer): the object that draws the map a
// tile at a time, a layer of the tile at a time, through its virtual table
// of 73 slots.
#pragma once

#include "civ3/game/map.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// The renderer, as far as its hand-written methods read it.
struct MapRendererLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x000, MapRenderer::Slot
	uint8_t pad0[0x2b8 - 0x4];
	int32_t grid;                      // 0x2b8, the map's grid shown (C3X's MapGrid_Flag)
	int32_t range_shown;               // 0x2bc, a mode's range around a tile shown (C3X's b_Action_Mode)
	uint32_t grid_color;               // 0x2c0
	int32_t unknown_2c4;               // 0x2c4, 1 from the base's constructor
	uint32_t range_color;              // 0x2c8
	int32_t unknown_2cc;               // 0x2cc, 1 from the base's constructor
	int32_t range;                     // 0x2d0, the mode's range (C3X's Action_Mode_Range)
	int32_t range_x;                   // 0x2d4, the tile it is around
	int32_t range_y;                   // 0x2d8
	uint32_t flags;                    // 0x2dc
	uint32_t map_at;                   // 0x2e0, the map it draws
	uint8_t pad3[0x3e94 - 0x2e4];
	int32_t unknown_3e94;              // 0x3e94, cleared by its start-up
	uint8_t pad4[0x3e9c - 0x3e98];
	// Its place on the screen, right and bottom exclusive, which its
	// start-up sets [guess: the map's area].
	int32_t area_left;                 // 0x3e9c
	int32_t area_top;                  // 0x3ea0
	int32_t area_right;                // 0x3ea4
	int32_t area_bottom;               // 0x3ea8
	// The resources' pictures and their shadows, cells of the heap's
	// arrays of sprites (0x2c bytes each) by a GOOD record's icon, or null
	// (map_renderer_load_images).
	uint32_t resource_shadow_sprites;  // 0x3eac
	uint32_t resource_sprites;         // 0x3eb0
};
static_assert(offsetof(MapRendererLayout, grid) == 0x2b8);
static_assert(offsetof(MapRendererLayout, grid_color) == 0x2c0);
static_assert(offsetof(MapRendererLayout, unknown_2c4) == 0x2c4);
static_assert(offsetof(MapRendererLayout, range_color) == 0x2c8);
static_assert(offsetof(MapRendererLayout, unknown_2cc) == 0x2cc);
static_assert(offsetof(MapRendererLayout, range) == 0x2d0);
static_assert(offsetof(MapRendererLayout, range_y) == 0x2d8);
static_assert(offsetof(MapRendererLayout, map_at) == 0x2e0);
static_assert(offsetof(MapRendererLayout, unknown_3e94) == 0x3e94);
static_assert(offsetof(MapRendererLayout, area_left) == 0x3e9c);
static_assert(offsetof(MapRendererLayout, area_bottom) == 0x3ea8);
static_assert(offsetof(MapRendererLayout, resource_shadow_sprites) == 0x3eac);
static_assert(offsetof(MapRendererLayout, resource_sprites) == 0x3eb0);

struct MapRenderer : View<MapRenderer, MapRendererLayout> {
	using View::View;
	CIV3_FIELDS(vtable, grid, range_shown, grid_color, unknown_2c4, range_color, unknown_2cc, range, range_x, range_y, flags, map_at,
	            unknown_3e94, area_left, area_top, area_right, area_bottom, resource_shadow_sprites, resource_sprites)

	Map map() const { return {mem, map_at()}; }

	// The vtable's slots (thiscall), by C3X's names where it has them. The
	// tile's layers take the player who looks, the tile, the surface and the
	// tile's place on it; the pictures' slots the surface, the place and
	// what to draw.
	enum Slot : uint32_t {
		terrain = 0x018,               // 6 (x, y, surface, px, py, neighbours)
		city_and_victory = 0x01c,      // 7 (player, x, y, surface, px, py)
		forests = 0x020,               // 8 (x, y, surface, px, py)
		resources = 0x024,             // 9 (player, x, y, surface, px, py)
		mountains = 0x028,             // 10 (x, y, surface, px, py, layers)
		irrigation = 0x02c,            // 11 (player, x, y, surface, px, py)
		buildings = 0x030,             // 12 (player, x, y, surface, px, py)
		pollution = 0x034,             // 13 (player, x, y, surface, px, py)
		railroads = 0x038,             // 14 (player, x, y, surface, px, py)
		rivers = 0x03c,                // 15 (x, y, surface, px, py, layers)
		roads = 0x040,                 // 16 (player, x, y, surface, px, py)
		territory = 0x044,             // 17 (x, y, surface, px, py)
		tnt = 0x048,                   // 18 (x, y, surface, px, py)
		tile = 0x04c,                  // 19 (player, px, py, surface, neighbours, x, y, layers)
		tiles = 0x054,                 // 21 (player, px, py, surface, rect, x, y, layers)
		terrain_images = 0x060,        // 24 (art's high bits, art's low byte, surface, px, py, neighbours, landmark)
		flood_plains = 0x06c,          // 27 (sides, surface, px, py)
		forests_large = 0x070,         // 28 (kind, picture, surface, px, py, landmark)
		forests_pines = 0x074,         // 29
		forests_small = 0x078,         // 30
		grid_outline = 0x08c,          // 35 (surface, x, y, px, py)
		range_outline = 0x090,         // 36 (surface, x, y, px, py)
		hills = 0x094,                 // 37 (kind, corners, surface, px, py, landmark)
		irrigation_picture = 0x098,    // 38 (base terrain, corners, surface, px, py)
		jungles_large = 0x09c,         // 39 (kind, picture, surface, px, py)
		jungles_small = 0x0a0,         // 40
		mountains_picture = 0x0a8,     // 42 (kind, corners, surface, px, py, landmark)
		marsh_large = 0x0ac,           // 43 (kind, picture, surface, px, py)
		marsh_small = 0x0b0,           // 44
		volcano = 0x0b4,               // 45 (kind, corners, surface, px, py)
		polar_icecaps = 0x0bc,         // 47 (picture, surface, px, py)
		rivers_picture = 0x0cc,        // 51 (sides, picture, surface, px, py)
		units = 0x0d8,                 // 54 (player, surface, x, y, px, py)
		fog = 0x0e0,                   // 56 (player, surface, x, y, px, py)
		landmark_terrain = 0x0e8,      // 58 (terrain, surface, px, py)
		layer_10000 = 0x104,           // 65 (player, x, y, surface, px, py)
		toggle_grid = 0x110,           // 68 (): the grid flipped (0x004c39a0) and its preference written
		set_map = 0x114,               // 69 (map): the grid's and the range's colours by jgl's pixels, and the map
		draw_screen = 0x11c,           // 71 (player, surface, 0): the tiles the screen shows (C3X's Draw_Tiles)
	};
	// The tile's layers (the `layers` of slots 19 and 21), of which tiles of
	// an odd x + y take the first four and those of an even one the rest
	// [guess: the two halves of a tile's diamond].
	static constexpr uint32_t odd_layers = 0xfffe000f, even_layers = 0xfffffff0;
};

namespace ui {

// The sprite of a resource's icon, or of its shadow where `picture` is
// false; unchecked.
uint32_t map_renderer_resource_sprite(rc::Cpu& c, MapRenderer self, int32_t icon, bool picture);
// The arrays of the resources' sprites deleted (the map's destructor).
void map_renderer_free_resource_sprites(rc::Cpu& c, MapRenderer self);
// The constructor of the renderer's base class, which the renderer's own
// calls first.
MapRenderer map_renderer_base_construct(rc::Cpu& c, MapRenderer self);
void map_renderer_base_destruct(rc::Cpu& c, MapRenderer self);

// A tile's layers drawn by `layers` (0x005f46e0, slot 19): the
// renderer's slots of each layer the tile's parity leaves, in their order.
void map_renderer_draw_tile(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py, uint32_t surface,
                            uint32_t neighbours, int32_t x, int32_t y, uint32_t layers);

// The tiles drawn (0x004c3210, slot 21): with (x, y) on the
// map, it and its neighbours, each with the neighbour it faces of the tile
// (px, py) is drawn at; else those under `rect` on the main screen, clipped
// to it, or with none the tiles the screen shows, each with the
// neighbours `player` sees (all for none). Wrapped, slot 19 of each.
void map_renderer_draw_tiles(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py, uint32_t surface,
                             gaddr<int32_t> rect, int32_t x, int32_t y, uint32_t layers);

// The map's art read (0x004c5a10, slot 72, C3X's
// Map_Renderer_load_images): of each of the terrain's files that the
// scenario resolves to another than it read last, the picture read and cut
// into the renderer's sprites (the fog's pixels the exe's own, the
// territory's two colours transparent); then the resources' and their
// shadows' cells anew, where the scenario has goods.
void map_renderer_load_images(rc::Cpu& c, MapRenderer self);

// The terrain (0x005f4990, slot 6): the art of the tile below
// (x, y) where it is on the map, by slot 24, with the neighbours and
// whether (x, y) is a landmark; then on a map that does not wrap north to
// south and has its flag 4, the polar caps on the two rows at each end, by
// the game's generator seeded from the tile (8 pictures a row).
void map_renderer_draw_terrain(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                               int32_t py, uint32_t neighbours);

// The forests, jungles and marshes (0x005f6370, slot 8): of
// a tile of one of them, a picture drawn by the game's generator seeded
// from the tile, small where a diagonal neighbour is coast or hills and the
// like, of a kind by the base terrain, by slots 28 to 30 (forests, with
// whether it is a landmark), 39 and 40 (jungles) and 43 and 44 (marshes).
void map_renderer_draw_forests(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                               int32_t py);

// The mountains, hills and volcanoes (0x005f4be0, slot 10): of
// a tile of one of them, its corners joined to its high diagonal neighbours
// (but for the midpoints' pattern, as irrigation's), its pictures' kind
// (snow-capped 3, else by the forests and jungles around it, a draw of the
// game's generator on a tie), and by `layers` slot 42, 37 or 45, raised.
void map_renderer_draw_mountains(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                                 int32_t py, uint32_t layers);

// The rivers and flood plains (0x005f53d0, slot 15): the
// rivers of the four neighbours on its sides that run into the tile, the
// flood plains' among them by slot 27, then by `layers` (2 where nothing on
// the neighbours blocks them, 4 where something does) slot 51 of the
// rivers, picture by a draw of the game's generator seeded from the tile
// above, or the mouth where one river ends by the sea.
void map_renderer_draw_rivers(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                              int32_t py, uint32_t layers);

// Irrigation (0x005f61a0, slot 11, C3X's
// Map_Renderer_m11_Draw_Tile_Irrigation): where `player` sees irrigation on
// (x, y), slot 38 of its base terrain with the corners joined to its
// irrigated diagonal neighbours, but for some of them by their middles'
// coordinates [guess: to break the pattern up].
void map_renderer_draw_irrigation(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                  int32_t px, int32_t py);

// The tile's outline, of the grid (0x004c5570, slot 35) where
// it is shown (or the achievements' byte outside a network game [guess]),
// and of a mode's range (0x004c57a0, slot 36) where it is
// shown and the tile is within it: four lines of a diamond of the zoom's
// size.
void map_renderer_draw_grid(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t x, int32_t y, int32_t px,
                            int32_t py);
void map_renderer_draw_range(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t x, int32_t y, int32_t px,
                             int32_t py);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_tile, map_renderer_draw_tile);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_tiles, map_renderer_draw_tiles);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_load_images, map_renderer_load_images);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_resource_sprite, map_resource_sprite);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_free_resource_sprites, map_renderer_free_resource_sprites);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_base_construct, map_renderer_base_construct);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_base_destruct, map_renderer_base_destruct);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_terrain, map_renderer_draw_terrain);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_forests, map_renderer_draw_forests);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_mountains, map_renderer_draw_mountains);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_rivers, map_renderer_draw_rivers);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_irrigation, map_renderer_draw_irrigation);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_grid, map_renderer_draw_grid);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_range, map_renderer_draw_range);
