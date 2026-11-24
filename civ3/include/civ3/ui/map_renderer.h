// The map's renderer (C3X's Map_Renderer): the object that draws the map a
// tile at a time, a layer of the tile at a time, through its virtual table
// of 73 slots.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/map.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct Surface;

// The renderer, as far as its hand-written methods read it.
struct MapRendererLayout {
	static constexpr bool partial = true;

	vptr vtable;                       // 0x000, MapRenderer::Slot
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
	uint8_t pad3[0x3ac - 0x2e4];
	char cached_art_paths[47][0x104];
	char cached_river_paths[2][0x104];
	char cached_terrain_paths[9][0x104];
	// The city of the open city screen (city_form_button sets the map's
	// renderer's, 0x0041b7a4; city_form_close clears it, 0x00421bfd), or
	// null: the fog leaves only the tiles it works lit.
	uint32_t city;                     // 0x3e94
	int32_t unknown_3e98;              // 0x3e98, 0 from its constructor
	// Its place on the screen, right and bottom exclusive, which its
	// start-up sets [guess: the map's area].
	int32_t area_left;                 // 0x3e9c
	int32_t area_top;                  // 0x3ea0
	int32_t area_right;                // 0x3ea4
	int32_t area_bottom;               // 0x3ea8
	// The resources' pictures (Art\resources.pcx) and their shadows
	// (Art\resources_shadows.pcx), cells of the heap's arrays of sprites
	// (0x2c bytes each) by a GOOD record's icon, or null
	// (map_renderer_load_images).
	gaddr<Sprite> resource_sprites;         // 0x3eac
	gaddr<Sprite> resource_shadow_sprites;  // 0x3eb0
	embed<Sprite> camp_sprite; // 0x3eb4
	embed<Sprite> mine_sprite; // 0x3ee0
	embed<Sprite> victory_sprite; // 0x3f0c
	embed<Sprite> flood_plain_tiles[16]; // 0x3f38
	embed<Sprite> fog_tiles[81]; // 0x41f8
	embed<Sprite> polar_icecap_tiles[32]; // 0x4fe4
	embed<Sprite> railroad_tiles[272]; // 0x5564
	embed<Sprite> road_tiles[256]; // 0x8424
	embed<Sprite> airfields[2]; // 0xb024
	embed<Sprite> airfield_shadows[2]; // 0xb07c
	embed<Sprite> colonies[4]; // 0xb0d4
	embed<Sprite> fortresses[4]; // 0xb184
	embed<Sprite> barricades[4]; // 0xb234
	embed<Sprite> goody_huts[8]; // 0xb2e4
	embed<Sprite> outpost_sprites[3]; // 0xb444
	embed<Sprite> outpost_shadows[3]; // 0xb4c8
	embed<Sprite> pollution_tiles[25]; // 0xb54c
	embed<Sprite> crater_tiles[25]; // 0xb998
	embed<Sprite> radar_sprites[1]; // 0xbde4
	embed<Sprite> radar_shadows[1]; // 0xbe10
	embed<Sprite> desert_yields[3]; // 0xbe3c
	embed<Sprite> flood_plain_yields[3]; // 0xbec0
	embed<Sprite> grassland_yields[3]; // 0xbf44
	embed<Sprite> shield_grassland_yields[3]; // 0xbfc8
	embed<Sprite> plains_yields[3]; // 0xc04c
	embed<Sprite> tundra_yields[3]; // 0xc0d0
	embed<Sprite> waterfall_tiles[4]; // 0xc154
	embed<Sprite> landmark_markers[7]; // 0xc204
	embed<Sprite> large_marsh[8]; // 0xc338
	embed<Sprite> small_marsh[12]; // 0xc498
	embed<Sprite> volcano_tiles[64]; // 0xc6a8
	embed<Sprite> large_forests[24]; // 0xd1a8
	embed<Sprite> small_forests[30]; // 0xd5c8
	embed<Sprite> pine_forests[36]; // 0xdaf0
	embed<Sprite> irrigation_tiles[64]; // 0xe120
	embed<Sprite> large_jungles[8]; // 0xec20
	embed<Sprite> small_jungles[12]; // 0xed80
	embed<Sprite> mountain_tiles[64]; // 0xef90
	embed<Sprite> hill_sprites[48]; // 0xfa90
	embed<Sprite> terrain_sprites[729]; // 0x102d0
	embed<Sprite> river_sprites[32]; // 0x1801c
	embed<Sprite> border_sprites[8]; // 0x1859c
	embed<Sprite> landmark_mountains[16]; // 0x186fc
	embed<Sprite> landmark_large_forests[8]; // 0x189bc
	embed<Sprite> landmark_small_forests[10]; // 0x18b1c
	embed<Sprite> landmark_pines[12]; // 0x18cd4
	embed<Sprite> landmark_hills[16]; // 0x18ee4
	embed<Sprite> landmark_terrain_sprites[729]; // 0x191a4
};
static_assert(offsetof(MapRendererLayout, grid) == 0x2b8);
static_assert(offsetof(MapRendererLayout, grid_color) == 0x2c0);
static_assert(offsetof(MapRendererLayout, unknown_2c4) == 0x2c4);
static_assert(offsetof(MapRendererLayout, range_color) == 0x2c8);
static_assert(offsetof(MapRendererLayout, unknown_2cc) == 0x2cc);
static_assert(offsetof(MapRendererLayout, range) == 0x2d0);
static_assert(offsetof(MapRendererLayout, range_y) == 0x2d8);
static_assert(offsetof(MapRendererLayout, map_at) == 0x2e0);
static_assert(offsetof(MapRendererLayout, city) == 0x3e94);
static_assert(offsetof(MapRendererLayout, area_left) == 0x3e9c);
static_assert(offsetof(MapRendererLayout, area_bottom) == 0x3ea8);
static_assert(offsetof(MapRendererLayout, resource_sprites) == 0x3eac);
static_assert(offsetof(MapRendererLayout, resource_shadow_sprites) == 0x3eb0);
static_assert(offsetof(MapRendererLayout, cached_art_paths) == 0x3ac);
static_assert(offsetof(MapRendererLayout, cached_river_paths) == 0x3368);
static_assert(offsetof(MapRendererLayout, cached_terrain_paths) == 0x3570);
static_assert(offsetof(MapRendererLayout, camp_sprite) == 0x3eb4);
static_assert(offsetof(MapRendererLayout, mine_sprite) == 0x3ee0);
static_assert(offsetof(MapRendererLayout, victory_sprite) == 0x3f0c);
static_assert(offsetof(MapRendererLayout, flood_plain_tiles) == 0x3f38);
static_assert(offsetof(MapRendererLayout, fog_tiles) == 0x41f8);
static_assert(offsetof(MapRendererLayout, polar_icecap_tiles) == 0x4fe4);
static_assert(offsetof(MapRendererLayout, railroad_tiles) == 0x5564);
static_assert(offsetof(MapRendererLayout, road_tiles) == 0x8424);
static_assert(offsetof(MapRendererLayout, airfields) == 0xb024);
static_assert(offsetof(MapRendererLayout, airfield_shadows) == 0xb07c);
static_assert(offsetof(MapRendererLayout, colonies) == 0xb0d4);
static_assert(offsetof(MapRendererLayout, fortresses) == 0xb184);
static_assert(offsetof(MapRendererLayout, barricades) == 0xb234);
static_assert(offsetof(MapRendererLayout, goody_huts) == 0xb2e4);
static_assert(offsetof(MapRendererLayout, outpost_sprites) == 0xb444);
static_assert(offsetof(MapRendererLayout, outpost_shadows) == 0xb4c8);
static_assert(offsetof(MapRendererLayout, pollution_tiles) == 0xb54c);
static_assert(offsetof(MapRendererLayout, crater_tiles) == 0xb998);
static_assert(offsetof(MapRendererLayout, radar_sprites) == 0xbde4);
static_assert(offsetof(MapRendererLayout, radar_shadows) == 0xbe10);
static_assert(offsetof(MapRendererLayout, desert_yields) == 0xbe3c);
static_assert(offsetof(MapRendererLayout, flood_plain_yields) == 0xbec0);
static_assert(offsetof(MapRendererLayout, grassland_yields) == 0xbf44);
static_assert(offsetof(MapRendererLayout, shield_grassland_yields) == 0xbfc8);
static_assert(offsetof(MapRendererLayout, plains_yields) == 0xc04c);
static_assert(offsetof(MapRendererLayout, tundra_yields) == 0xc0d0);
static_assert(offsetof(MapRendererLayout, waterfall_tiles) == 0xc154);
static_assert(offsetof(MapRendererLayout, landmark_markers) == 0xc204);
static_assert(offsetof(MapRendererLayout, large_marsh) == 0xc338);
static_assert(offsetof(MapRendererLayout, small_marsh) == 0xc498);
static_assert(offsetof(MapRendererLayout, volcano_tiles) == 0xc6a8);
static_assert(offsetof(MapRendererLayout, large_forests) == 0xd1a8);
static_assert(offsetof(MapRendererLayout, small_forests) == 0xd5c8);
static_assert(offsetof(MapRendererLayout, pine_forests) == 0xdaf0);
static_assert(offsetof(MapRendererLayout, irrigation_tiles) == 0xe120);
static_assert(offsetof(MapRendererLayout, large_jungles) == 0xec20);
static_assert(offsetof(MapRendererLayout, small_jungles) == 0xed80);
static_assert(offsetof(MapRendererLayout, mountain_tiles) == 0xef90);
static_assert(offsetof(MapRendererLayout, hill_sprites) == 0xfa90);
static_assert(offsetof(MapRendererLayout, terrain_sprites) == 0x102d0);
static_assert(offsetof(MapRendererLayout, river_sprites) == 0x1801c);
static_assert(offsetof(MapRendererLayout, border_sprites) == 0x1859c);
static_assert(offsetof(MapRendererLayout, landmark_mountains) == 0x186fc);
static_assert(offsetof(MapRendererLayout, landmark_large_forests) == 0x189bc);
static_assert(offsetof(MapRendererLayout, landmark_small_forests) == 0x18b1c);
static_assert(offsetof(MapRendererLayout, landmark_pines) == 0x18cd4);
static_assert(offsetof(MapRendererLayout, landmark_hills) == 0x18ee4);
static_assert(offsetof(MapRendererLayout, landmark_terrain_sprites) == 0x191a4);

struct MapRenderer : View<MapRenderer, MapRendererLayout> {
	using View::View;
	CIV3_FIELDS(vtable, grid, range_shown, grid_color, unknown_2c4, range_color, unknown_2cc, range, range_x, range_y, flags, map_at,
	            city, unknown_3e98, area_left, area_top, area_right, area_bottom, resource_sprites, resource_shadow_sprites,
	            cached_art_paths, cached_river_paths, cached_terrain_paths, camp_sprite, mine_sprite,
	            victory_sprite, flood_plain_tiles, fog_tiles, polar_icecap_tiles, railroad_tiles,
	            road_tiles, airfields, airfield_shadows, colonies, fortresses,
	            barricades, goody_huts, outpost_sprites, outpost_shadows, pollution_tiles,
	            crater_tiles, radar_sprites, radar_shadows, desert_yields, flood_plain_yields,
	            grassland_yields, shield_grassland_yields, plains_yields, tundra_yields, waterfall_tiles,
	            landmark_markers, large_marsh, small_marsh, volcano_tiles, large_forests,
	            small_forests, pine_forests, irrigation_tiles, large_jungles, small_jungles,
	            mountain_tiles, hill_sprites, terrain_sprites, river_sprites, border_sprites,
	            landmark_mountains, landmark_large_forests, landmark_small_forests, landmark_pines, landmark_hills,
	            landmark_terrain_sprites)

	Surface surface() const { return {mem, addr}; }
	Clip area() const { return {mem, area_left().addr}; }
	Map map() const { return {mem, map_at()}; }

	// The vtable's slots (thiscall), by C3X's names where it has them. The
	// tile's layers take the player who looks, the tile, the surface and the
	// tile's place on it; the pictures' slots the surface, the place and
	// what to draw.
	enum Slot : uint32_t {
		clean_map_slot = 0x014,             // 5 () -> bool in al: the clean map is shown (map_renderer_clean_map)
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
		draw_area_slot = 0x050,             // 20 (player, px, py, surface, rect, x, y): the layers' passes, the player cleared where the debug bits show everything
		tiles_slot = 0x054,                 // 21 (player, px, py, surface, rect, x, y, layers)
		terrain_images = 0x060,        // 24 (art's high bits, art's low byte, surface, px, py, neighbours, landmark)
		flood_plains_slot = 0x06c,          // 27 (sides, surface, px, py)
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
		volcano_slot = 0x0b4,               // 45 (kind, corners, surface, px, py)
		polar_icecaps = 0x0bc,         // 47 (picture, surface, px, py)
		rivers_picture_slot = 0x0cc,        // 51 (sides, picture, surface, px, py)
		units = 0x0d8,                 // 54 (player, surface, x, y, px, py)
		fog = 0x0e0,                   // 56 (player, surface, x, y, px, py)
		landmark_terrain = 0x0e8,      // 58 (terrain, surface, px, py)
		layer_10000 = 0x104,           // 65 (player, x, y, surface, px, py)
		toggle_grid_slot = 0x110,           // 68 (): the grid flipped (0x004c39a0) and its preference written
		set_map = 0x114,               // 69 (map): the grid's and the range's colours by jgl's pixels, and the map
		airfield = 0x058,              // 22 (player, x, y, surface, px, py)
		camp_slot = 0x05c,                  // 23 (tribe, surface, px, py)
		city_image = 0x064,            // 25 (player, x, y, surface, px, py)
		colony = 0x068,                // 26 (player, x, y, surface, px, py)
		fortress = 0x07c,              // 31 (player, x, y, surface, px, py)
		barricade = 0x080,             // 32 (player, x, y, surface, px, py)
		resource_icon = 0x084,         // 33 (icon, player, x, y, surface, px, py)
		goody_hut = 0x088,             // 34 (picture, surface, px, py)
		mine_slot = 0x0a4,                  // 41 (surface, px, py)
		outpost = 0x0b8,               // 46 (player, x, y, surface, px, py)
		pollution_picture = 0x0c0,     // 48 (picture, surface, px, py)
		craters = 0x0c4,               // 49 (picture, surface, px, py)
		railroads_picture_slot = 0x0c8,     // 50 (picture, surface, px, py)
		roads_picture_slot = 0x0d0,         // 52 (picture, surface, px, py)
		ruins = 0x0d4,                 // 53 (picture, surface, px, py)
		border_slot = 0x0dc,                // 55 (player, side, outer, x, y, surface, px, py)
		radar = 0x0e4,                 // 57 (player, x, y, surface, px, py)
		yields_desert = 0x0ec,         // 59 (picture, surface, px, py, landmark)
		yields_flood_plain = 0x0f0,    // 60 (picture, surface, px, py)
		yields_grassland = 0x0f4,      // 61 (picture, surface, px, py, landmark)
		yields_shield_grassland = 0x0f8, // 62
		yields_plains = 0x0fc,         // 63
		yields_tundra = 0x100,         // 64 (picture, surface, px, py)
		victory_point = 0x108,         // 66 (player, x, y, surface, px, py)
		draw_info_tile_slot = 0x118,  // 70 (player, px, py, surface, x, y)
		load_images_slot = 0x120,     // 72 (): map_renderer_load_images
		draw_screen_slot = 0x11c,           // 71 (player, surface, 0): the tiles the screen shows (C3X's Draw_Tiles)
	};
	// Where the renderer's own surface (it derives from one) keeps its jgl
	// surface, and its area's rectangle.
	static constexpr uint32_t jgl_surface_at = 0x4, area_at = 0x3e9c;
	// The tile's layers (the `layers` of slots 19 and 21), of which tiles of
	// an odd x + y take the first four and those of an even one the rest
	// [guess: the two halves of a tile's diamond].
	static constexpr uint32_t odd_layers = 0xfffe000f, even_layers = 0xfffffff0;
	CIV3_VIRTUAL(border, border_slot, void(int32_t, int32_t, bool, int32_t, int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(camp, camp_slot, void(int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(clean_map, clean_map_slot, uint8_t())
	CIV3_VIRTUAL(draw_area, draw_area_slot, void(int32_t, int32_t, int32_t, uint32_t, int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(draw_info_tile, draw_info_tile_slot, void(int32_t, int32_t, int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(load_images, load_images_slot, void())
	CIV3_VIRTUAL(draw_screen, draw_screen_slot, void(int32_t, uint32_t, int32_t))
	CIV3_VIRTUAL(flood_plains, flood_plains_slot, void(int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(mine, mine_slot, void(uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(railroads_picture, railroads_picture_slot, void(int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(rivers_picture, rivers_picture_slot, void(int32_t, int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(roads_picture, roads_picture_slot, void(int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(tiles, tiles_slot, void(int32_t, int32_t, int32_t, uint32_t, gaddr<int32_t>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(toggle_grid, toggle_grid_slot, void())
	CIV3_VIRTUAL(volcano, volcano_slot, void(int32_t, int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(draw_city_and_victory, city_and_victory, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_resources, resources, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_irrigation, irrigation, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_buildings, buildings, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_pollution, pollution, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_railroads, railroads, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_roads, roads, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_airfield, airfield, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_city_image, city_image, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_colony, colony, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_fortress, fortress, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_barricade, barricade, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_outpost, outpost, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_radar, radar, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_victory_point, victory_point, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_layer_10000, layer_10000, void(int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_forests, forests, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_territory, territory, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_yields, tnt, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_grid_outline, grid_outline, void(gaddr<Surface>, int32_t, int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(draw_range_outline, range_outline, void(gaddr<Surface>, int32_t, int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(draw_mountains, mountains, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_rivers, rivers, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_terrain, terrain, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_units, units, void(int32_t, gaddr<Surface>, int32_t, int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(draw_fog, fog, void(int32_t, gaddr<Surface>, int32_t, int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(draw_tile, tile, void(int32_t, int32_t, int32_t, gaddr<Surface>, uint32_t, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_terrain_images, terrain_images, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(draw_forests_large, forests_large, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_forests_pines, forests_pines, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_forests_small, forests_small, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_hills, hills, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_mountains_picture, mountains_picture, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_jungles_small, jungles_small, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_jungles_large, jungles_large, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_marsh_small, marsh_small, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_marsh_large, marsh_large, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_irrigation_picture, irrigation_picture, void(int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_polar_icecaps, polar_icecaps, void(int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_goody_hut, goody_hut, void(int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_pollution_picture, pollution_picture, void(int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_craters, craters, void(int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_ruins, ruins, void(int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_landmark_terrain, landmark_terrain, void(int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_yields_flood_plain, yields_flood_plain, void(int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_yields_tundra, yields_tundra, void(int32_t, gaddr<Surface>, int32_t, int32_t))
	CIV3_VIRTUAL(draw_yields_desert, yields_desert, void(int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_yields_plains, yields_plains, void(int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_yields_grassland, yields_grassland, void(int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_yields_shield_grassland, yields_shield_grassland, void(int32_t, gaddr<Surface>, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(draw_resource_icon, resource_icon, void(int32_t, int32_t, int32_t, int32_t, gaddr<Surface>, int32_t, int32_t))
};

CIV3_GLOBAL(the_map_renderer, map_renderer, MapRenderer);

namespace ui {

// The sprite of a resource's icon, or of its shadow where `shadow` is set;
// unchecked.
uint32_t map_renderer_resource_sprite(rc::Cpu& c, MapRenderer self, int32_t icon, bool shadow);
// The arrays of the resources' sprites deleted (the map's destructor).
void map_renderer_free_resource_sprites(rc::Cpu& c, MapRenderer self);
// The constructor of the renderer's base class, which the renderer's own
// calls first.
MapRenderer map_renderer_base_construct(rc::Cpu& c, MapRenderer self);
void map_renderer_base_destruct(rc::Cpu& c, MapRenderer self);
// The base's own slots, which nothing calls (civ3/overrides.toml): its
// flag at 0x2b8 flipped (0x110), and its deleting destructor (0xc), its
// base destroyed and deleted for flag 1.
void map_renderer_base_toggle(rc::Cpu& c, MapRenderer self);
MapRenderer map_renderer_base_delete(rc::Cpu& c, MapRenderer self, uint32_t flags);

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

// The slots that draw one of the renderer's pictures (C3X's names by slot
// number), at (px, py) on `surface`, scaled by map_zoomed, each where the
// original reads it: the picture's index and the cuts it indexes
// (map_renderer_load_images) are the callers'. The arguments the original
// takes and does not read are kept for its stack.

// Slot 5: whether the clean map (Game::debug_bits' 1) is shown, after a
// network game clears its debug bits 4 and 8.
bool map_renderer_clean_map(rc::Cpu& c, MapRenderer self);
// Slot 20: the tiles' layers in their passes (map_renderer_base_draw_layers) for
// `player`, for none where the debug bits show everything, then the
// surface's jgl surface's slot 0xc4 [guess: its update].
void map_renderer_draw_view(rc::Cpu& c, MapRenderer self, int32_t player, int32_t a1, int32_t a2, uint32_t surface,
                            int32_t a4, int32_t a5, int32_t a6);
// Slot 22: the airfield, its shadow shaded first: the second picture in the
// player's fourth era, else the first.
void map_renderer_draw_airfield(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                int32_t px, int32_t py);
// Slot 23: the barbarian camp.
void map_renderer_draw_camp(rc::Cpu& c, MapRenderer self, int32_t unused, uint32_t surface, int32_t px, int32_t py);
// Slot 24: the terrain's art: of the landmark's file or the plain one, of
// the file `file` the picture `picture` (81 a file); clipped to the tile
// unless `neighbours`' bit 0.
void map_renderer_draw_terrain_images(rc::Cpu& c, MapRenderer self, int32_t file, int32_t picture, uint32_t surface,
                                      int32_t px, int32_t py, uint32_t neighbours, bool landmark);
// Slot 25: the city at (x, y), framed, where `player` has explored its tile
// or the debug bits show everything.
void map_renderer_draw_city(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                            int32_t px, int32_t py);
// Slots 26, 31 and 32: the colony, fortress and barricade of the player's
// era.
void map_renderer_draw_colony(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                              int32_t px, int32_t py);
void map_renderer_draw_fortress(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                int32_t px, int32_t py);
void map_renderer_draw_barricade(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py);
// Slots 27, 34, 47 to 50, 52 and 67: a picture of the flood plains, the goody
// huts, the polar caps, pollution, craters, railroads, roads and waterfalls.
void map_renderer_draw_flood_plains(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                    int32_t py);
void map_renderer_draw_goody_hut(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                 int32_t py);
void map_renderer_draw_polar_icecaps(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py);
void map_renderer_draw_pollution_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                         int32_t py);
void map_renderer_draw_craters(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px, int32_t py);
void map_renderer_draw_railroads_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                         int32_t py);
void map_renderer_draw_roads_picture(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py);
void map_renderer_draw_waterfall(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                 int32_t py);
// Slots 28 to 30: the forests' pictures of a kind (grassland, plains,
// tundra), or the landmark's.
void map_renderer_draw_forests_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark);
void map_renderer_draw_forests_pines(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark);
void map_renderer_draw_forests_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py, bool landmark);
// Slot 33: the resource's icon `icon`, its shadow shaded first, centred on
// the tile, where `player` sees the tile's resource or the debug bits show
// everything.
void map_renderer_draw_resource(rc::Cpu& c, MapRenderer self, int32_t icon, int32_t player, int32_t x, int32_t y,
                                uint32_t surface, int32_t px, int32_t py);
// Slots 37, 42 and 45: the hills', mountains' and volcanoes' pictures of a
// kind by the corners joined; the landmark's for the first two.
void map_renderer_draw_hills(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface, int32_t px,
                             int32_t py, bool landmark);
void map_renderer_draw_mountains_picture(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface,
                                         int32_t px, int32_t py, bool landmark);
void map_renderer_draw_volcano(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t corners, uint32_t surface,
                               int32_t px, int32_t py);
// Slot 38: irrigation of a base terrain (above 3 the third's) by the
// corners joined.
void map_renderer_draw_irrigation_picture(rc::Cpu& c, MapRenderer self, int32_t terrain, int32_t corners,
                                          uint32_t surface, int32_t px, int32_t py);
// Slots 39, 40, 43 and 44: the jungles' and marshes' pictures of a kind.
void map_renderer_draw_jungles_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py);
void map_renderer_draw_jungles_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                     int32_t px, int32_t py);
void map_renderer_draw_marsh_large(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                   int32_t px, int32_t py);
void map_renderer_draw_marsh_small(rc::Cpu& c, MapRenderer self, int32_t kind, int32_t picture, uint32_t surface,
                                   int32_t px, int32_t py);
// Slot 41: the mine.
void map_renderer_draw_mine(rc::Cpu& c, MapRenderer self, uint32_t surface, int32_t px, int32_t py);
// Slots 46 and 57: the outpost (of the owner's era, at most the third) and
// the radar tower (the first picture, for an owner of any era) on (x, y),
// their shadows shaded first, raised by half a tile; the owner is the
// building's in its list by the tile's `building`, else `player`.
void map_renderer_draw_outpost(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                               int32_t px, int32_t py);
void map_renderer_draw_radar(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                             int32_t px, int32_t py);
// Slot 51: the rivers' picture by the sides they run on (none for 0) and
// the picture (the delta's or the mountains').
void map_renderer_draw_rivers_picture(rc::Cpu& c, MapRenderer self, int32_t sides, int32_t picture, uint32_t surface,
                                      int32_t px, int32_t py);
// Slot 53: the ruins' sprite `index` of the destroyed cities' (their
// global array), centred on the tile.
void map_renderer_draw_ruins(rc::Cpu& c, MapRenderer self, int32_t index, uint32_t surface, int32_t px, int32_t py);
// Slot 55: the border of the territory of `player` on the side `side`
// (`outer` its other half), blended in the player's colours: the player's
// palette's entries 0x40 and 0x41 copied into a palette of its own.
void map_renderer_draw_border(rc::Cpu& c, MapRenderer self, int32_t player, int32_t side, bool outer, int32_t x,
                              int32_t y, uint32_t surface, int32_t px, int32_t py);
// Slots 54 and 56, and slot 65 (the tile's layer 0x10000): nothing.
void map_renderer_draw_none(rc::Cpu& c, MapRenderer self, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t);
void map_renderer_draw_layer_10000(rc::Cpu& c, MapRenderer self, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t);
// Slot 58: landmark terrain's marker by the terrain type, where the map
// shows the yields (Game::yields_shown); none for floodplains, marsh,
// volcanoes, coast and ocean.
void map_renderer_draw_landmark_terrain(rc::Cpu& c, MapRenderer self, int32_t terrain, uint32_t surface, int32_t px,
                                        int32_t py);
// Slots 59 to 64: a picture of the yields (tnt.pcx's) of a terrain, by
// the yields' layer (0x005f5f80): desert's (row 3), flood plains' (5),
// grassland's (0), with its shield (1), plains' (2) and tundra's (4), where
// the map shows them (Game::yields_shown); with the shield's slot drawing
// desert's where it does not. `landmark` is whether the tile is one, which
// they do not read.
void map_renderer_draw_yields_desert(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py, int32_t landmark);
void map_renderer_draw_yields_flood_plain(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                          int32_t py);
void map_renderer_draw_yields_grassland(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                        int32_t py, int32_t landmark);
void map_renderer_draw_yields_shield_grassland(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface,
                                               int32_t px, int32_t py, int32_t landmark);
void map_renderer_draw_yields_plains(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py, int32_t landmark);
void map_renderer_draw_yields_tundra(rc::Cpu& c, MapRenderer self, int32_t picture, uint32_t surface, int32_t px,
                                     int32_t py);
// Slot 66: the victory point's marker.
void map_renderer_draw_victory_point(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y,
                                     uint32_t surface, int32_t px, int32_t py);
// Slot 68: the grid flipped and its preference ("GridOn") written.
void map_renderer_toggle_grid(rc::Cpu& c, MapRenderer self);
// Slot 71: the screen's tiles drawn on the renderer, its area cleared first
// where a city's screen is open, then the city's display and the colonies'
// labels on it where the clean map is not shown, and the changed rectangles
// copied to `surface` within the area.
void map_renderer_draw_screen(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, int32_t a2);
// The animator's redraw of the tiles on the main screen's list to redraw
// (0x004c4c50): with the debug bits showing everything, the whole of the
// renderer copied to `surface`; else, where the list holds a tile, the
// rectangle of its tiles (from an empty one: docs/re/departures.md, "The
// map's changed tiles' rectangle"), within the renderer's surface, copied
// and fogged.
void map_renderer_draw_changed(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface);
// The fog over the tiles under `rect` on the main screen, or the screen's
// tiles for none (0x004c4ef0), unless the debug bits show everything: each
// tile of an odd x + y by its four neighbours' corners, explored and lit
// (seen now, or explored under the clean map; with a city screen open, the
// city's worked tiles alone lit); then the surface's jgl surface's slot
// 0xc4.
void map_renderer_draw_fog(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, gaddr<int32_t> rect);
// A tile's fog (0x004c4e40) by its corners (top, left, right and bottom,
// bits 0 to 3): a picture of FogOfWar.pcx's 81 by each corner's 0
// (unexplored), 1 (explored) or 2 (lit), none for all lit.
void map_renderer_draw_fog_tile(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py, uint32_t surface,
                                uint32_t explored, uint32_t lit, int32_t x, int32_t y);
// The renderer base's slot 20's body (0x005f4570): where the map has its
// tiles, slot 21 for the layers 9, 4, 0x1fef0 and 2 in turn, each less the
// renderer's flags where the clean map is shown, then 0x100 (the units).
void map_renderer_base_draw_layers(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py,
                                   uint32_t surface, int32_t rect, int32_t x, int32_t y);
// Slot 20 for all the tiles the screen shows (0x005f4550): no place, no
// tile, -1s.
void map_renderer_base_forward(rc::Cpu& c, MapRenderer self, int32_t player, uint32_t surface, int32_t a2);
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
void map_renderer_draw_resources(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py);
void map_renderer_draw_city_and_victory(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y,
                                        uint32_t surface, int32_t px, int32_t py);
void map_renderer_draw_pollution(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py);
void map_renderer_draw_buildings(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py);
void map_renderer_draw_roads(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                             int32_t px, int32_t py);
void map_renderer_draw_railroads(rc::Cpu& c, MapRenderer self, int32_t player, int32_t x, int32_t y, uint32_t surface,
                                 int32_t px, int32_t py);
void map_renderer_draw_yields(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                              int32_t py);
void map_renderer_draw_territory(rc::Cpu& c, MapRenderer self, int32_t x, int32_t y, uint32_t surface, int32_t px,
                                 int32_t py);
// Slot 69 (0x005f44b0): the grid's and the range's colours by jgl's pixel
// format (its slot 0xb4), each with its 1, and the map.
void map_renderer_set_map(rc::Cpu& c, MapRenderer self, uint32_t map);
// Slot 70 (0x005f4520, C3X's m70_Draw_Info_Dialog_Tile): slot 20 with no
// rectangle.
void map_renderer_draw_info_tile(rc::Cpu& c, MapRenderer self, int32_t player, int32_t px, int32_t py, uint32_t surface,
                                 int32_t x, int32_t y);
// The renderer made (0x004c2980): its base, its sprites and arrays of
// sprites, no city, its area empty, no resources' arrays and the names of
// the art it read last emptied; and destroyed (0x004c7ae0): the resources'
// arrays deleted, its sprites destroyed in reverse, then its surface.
MapRenderer map_renderer_construct(rc::Cpu& c, MapRenderer self);
void map_renderer_destruct(rc::Cpu& c, MapRenderer self);
void destroy_map_renderer_sprites(rc::Cpu& c, MapRenderer self, uint32_t depth);
// Slot 3: the renderer destroyed (map_renderer_destruct), and deleted for
// flag 1.
MapRenderer map_renderer_delete(rc::Cpu& c, MapRenderer self, uint32_t flags);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_tile, map_renderer_draw_tile);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_tiles, map_renderer_draw_tiles);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_load_images, map_renderer_load_images);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_resource_sprite, map_resource_sprite);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_free_resource_sprites, map_renderer_free_resource_sprites);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_base_construct, map_renderer_base_construct);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_base_destruct, map_renderer_base_destruct);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_base_toggle, map_renderer_base_toggle);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_base_delete, map_renderer_base_delete);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_terrain, map_renderer_draw_terrain);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_forests, map_renderer_draw_forests);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_mountains, map_renderer_draw_mountains);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_rivers, map_renderer_draw_rivers);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_irrigation, map_renderer_draw_irrigation);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_grid, map_renderer_draw_grid);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_range, map_renderer_draw_range);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_clean_map, map_renderer_clean_map);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_view, map_renderer_draw_view);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_airfield, map_renderer_draw_airfield);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_camp, map_renderer_draw_camp);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_terrain_images, map_renderer_draw_terrain_images);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_city, map_renderer_draw_city);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_colony, map_renderer_draw_colony);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_fortress, map_renderer_draw_fortress);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_barricade, map_renderer_draw_barricade);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_flood_plains, map_renderer_draw_flood_plains);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_goody_hut, map_renderer_draw_goody_hut);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_polar_icecaps, map_renderer_draw_polar_icecaps);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_pollution_picture, map_renderer_draw_pollution_picture);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_craters, map_renderer_draw_craters);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_railroads_picture, map_renderer_draw_railroads_picture);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_roads_picture, map_renderer_draw_roads_picture);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_waterfall, map_renderer_draw_waterfall);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_forests_large, map_renderer_draw_forests_large);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_forests_pines, map_renderer_draw_forests_pines);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_forests_small, map_renderer_draw_forests_small);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_resource, map_renderer_draw_resource);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_hills, map_renderer_draw_hills);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_mountains_picture, map_renderer_draw_mountains_picture);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_volcano, map_renderer_draw_volcano);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_irrigation_picture, map_renderer_draw_irrigation_picture);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_jungles_large, map_renderer_draw_jungles_large);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_jungles_small, map_renderer_draw_jungles_small);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_marsh_large, map_renderer_draw_marsh_large);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_marsh_small, map_renderer_draw_marsh_small);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_mine, map_renderer_draw_mine);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_outpost, map_renderer_draw_outpost);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_radar, map_renderer_draw_radar);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_rivers_picture, map_renderer_draw_rivers_picture);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_ruins, map_renderer_draw_ruins);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_border, map_renderer_draw_border);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_none, map_renderer_draw_none);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_layer_10000, map_renderer_draw_layer_10000);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_landmark_terrain, map_renderer_draw_landmark_terrain);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_yields_desert, map_renderer_draw_yields_desert);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_yields_flood_plain, map_renderer_draw_yields_flood_plain);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_yields_grassland, map_renderer_draw_yields_grassland);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_yields_shield_grassland, map_renderer_draw_yields_shield_grassland);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_yields_plains, map_renderer_draw_yields_plains);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_yields_tundra, map_renderer_draw_yields_tundra);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_victory_point, map_renderer_draw_victory_point);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_toggle_grid, map_renderer_toggle_grid);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_screen, map_renderer_draw_screen);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_delete, map_renderer_delete);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_changed, map_renderer_draw_changed);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_fog, map_renderer_draw_fog);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_fog_tile, map_renderer_draw_fog_tile);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_base_forward, map_renderer_base_forward);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_base_draw_layers, map_renderer_base_draw_layers);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_set_map, map_renderer_set_map);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_info_tile, map_renderer_draw_info_tile);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_resources, map_renderer_draw_resources);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_city_and_victory, map_renderer_draw_city_and_victory);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_pollution, map_renderer_draw_pollution);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_buildings, map_renderer_draw_buildings);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_roads, map_renderer_draw_roads);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_railroads, map_renderer_draw_railroads);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_yields, map_renderer_draw_yields);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_draw_territory, map_renderer_draw_territory);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_construct, map_renderer_construct);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_destruct, map_renderer_destruct);
