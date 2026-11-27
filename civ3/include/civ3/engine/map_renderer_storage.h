#pragma once

#include "civ3/engine/pcx.h"

namespace civ3 {
struct City;
struct Map;
// The renderer, as far as its hand-written methods read it.
struct MapRendererLayout {
	static constexpr bool partial = true;

	embed<Surface> surface;            // 0x000, the base surface with the map renderer's methods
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
	gaddr<Map> map_at;                 // 0x2e0, the map it draws
	uint8_t pad3[0x3ac - 0x2e4];
	char cached_art_paths[47][0x104];
	char cached_river_paths[2][0x104];
	char cached_terrain_paths[9][0x104];
	// The city of the open city screen (city_form_button sets the map's
	// renderer's, 0x0041b7a4; city_form_close clears it, 0x00421bfd), or
	// null: the fog leaves only the tiles it works lit.
	gaddr<City> city;                  // 0x3e94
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
// Original MapRendererLayout.grid = 0x2b8.
// Original MapRendererLayout.grid_color = 0x2c0.
// Original MapRendererLayout.unknown_2c4 = 0x2c4.
// Original MapRendererLayout.range_color = 0x2c8.
// Original MapRendererLayout.unknown_2cc = 0x2cc.
// Original MapRendererLayout.range = 0x2d0.
// Original MapRendererLayout.range_y = 0x2d8.
// Original MapRendererLayout.map_at = 0x2e0.
// Original MapRendererLayout.city = 0x3e94.
// Original MapRendererLayout.area_left = 0x3e9c.
// Original MapRendererLayout.area_bottom = 0x3ea8.
// Original MapRendererLayout.resource_sprites = 0x3eac.
// Original MapRendererLayout.resource_shadow_sprites = 0x3eb0.
// Original MapRendererLayout.cached_art_paths = 0x3ac.
// Original MapRendererLayout.cached_river_paths = 0x3368.
// Original MapRendererLayout.cached_terrain_paths = 0x3570.
// Original MapRendererLayout.camp_sprite = 0x3eb4.
// Original MapRendererLayout.mine_sprite = 0x3ee0.
// Original MapRendererLayout.victory_sprite = 0x3f0c.
// Original MapRendererLayout.flood_plain_tiles = 0x3f38.
// Original MapRendererLayout.fog_tiles = 0x41f8.
// Original MapRendererLayout.polar_icecap_tiles = 0x4fe4.
// Original MapRendererLayout.railroad_tiles = 0x5564.
// Original MapRendererLayout.road_tiles = 0x8424.
// Original MapRendererLayout.airfields = 0xb024.
// Original MapRendererLayout.airfield_shadows = 0xb07c.
// Original MapRendererLayout.colonies = 0xb0d4.
// Original MapRendererLayout.fortresses = 0xb184.
// Original MapRendererLayout.barricades = 0xb234.
// Original MapRendererLayout.goody_huts = 0xb2e4.
// Original MapRendererLayout.outpost_sprites = 0xb444.
// Original MapRendererLayout.outpost_shadows = 0xb4c8.
// Original MapRendererLayout.pollution_tiles = 0xb54c.
// Original MapRendererLayout.crater_tiles = 0xb998.
// Original MapRendererLayout.radar_sprites = 0xbde4.
// Original MapRendererLayout.radar_shadows = 0xbe10.
// Original MapRendererLayout.desert_yields = 0xbe3c.
// Original MapRendererLayout.flood_plain_yields = 0xbec0.
// Original MapRendererLayout.grassland_yields = 0xbf44.
// Original MapRendererLayout.shield_grassland_yields = 0xbfc8.
// Original MapRendererLayout.plains_yields = 0xc04c.
// Original MapRendererLayout.tundra_yields = 0xc0d0.
// Original MapRendererLayout.waterfall_tiles = 0xc154.
// Original MapRendererLayout.landmark_markers = 0xc204.
// Original MapRendererLayout.large_marsh = 0xc338.
// Original MapRendererLayout.small_marsh = 0xc498.
// Original MapRendererLayout.volcano_tiles = 0xc6a8.
// Original MapRendererLayout.large_forests = 0xd1a8.
// Original MapRendererLayout.small_forests = 0xd5c8.
// Original MapRendererLayout.pine_forests = 0xdaf0.
// Original MapRendererLayout.irrigation_tiles = 0xe120.
// Original MapRendererLayout.large_jungles = 0xec20.
// Original MapRendererLayout.small_jungles = 0xed80.
// Original MapRendererLayout.mountain_tiles = 0xef90.
// Original MapRendererLayout.hill_sprites = 0xfa90.
// Original MapRendererLayout.terrain_sprites = 0x102d0.
// Original MapRendererLayout.river_sprites = 0x1801c.
// Original MapRendererLayout.border_sprites = 0x1859c.
// Original MapRendererLayout.landmark_mountains = 0x186fc.
// Original MapRendererLayout.landmark_large_forests = 0x189bc.
// Original MapRendererLayout.landmark_small_forests = 0x18b1c.
// Original MapRendererLayout.landmark_pines = 0x18cd4.
// Original MapRendererLayout.landmark_hills = 0x18ee4.
// Original MapRendererLayout.landmark_terrain_sprites = 0x191a4.
struct MapRendererStorage : View<MapRendererStorage, MapRendererLayout> {
	using View::View;
	CIV3_FIELDS(surface)
};
} // namespace civ3
