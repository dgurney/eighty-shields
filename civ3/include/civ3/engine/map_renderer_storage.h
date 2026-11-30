#pragma once

#include "civ3/engine/pcx.h"

namespace civ3 {
struct City;
struct Map;
struct MapRendererStorage {
	static constexpr bool partial = true;

	Surface surface;            // 0x000, the base surface with the map renderer's methods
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
	Map* map_at;                 // 0x2e0, the map it draws
	uint8_t pad3[0x3ac - 0x2e4];
	FixedString<0x104> cached_art_paths[47];
	FixedString<0x104> cached_river_paths[2];
	FixedString<0x104> cached_terrain_paths[9];
	// The city of the open city screen (city_form_button sets the map's
	// renderer's, 0x0041b7a4; city_form_close clears it, 0x00421bfd), or
	// null: the fog leaves only the tiles it works lit.
	City* city;                  // 0x3e94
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
	Sprite* resource_sprites;         // 0x3eac
	Sprite* resource_shadow_sprites;  // 0x3eb0
	Sprite camp_sprite; // 0x3eb4
	Sprite mine_sprite; // 0x3ee0
	Sprite victory_sprite; // 0x3f0c
	Sprite flood_plain_tiles[16]; // 0x3f38
	Sprite fog_tiles[81]; // 0x41f8
	Sprite polar_icecap_tiles[32]; // 0x4fe4
	Sprite railroad_tiles[272]; // 0x5564
	Sprite road_tiles[256]; // 0x8424
	Sprite airfields[2]; // 0xb024
	Sprite airfield_shadows[2]; // 0xb07c
	Sprite colonies[4]; // 0xb0d4
	Sprite fortresses[4]; // 0xb184
	Sprite barricades[4]; // 0xb234
	Sprite goody_huts[8]; // 0xb2e4
	Sprite outpost_sprites[3]; // 0xb444
	Sprite outpost_shadows[3]; // 0xb4c8
	Sprite pollution_tiles[25]; // 0xb54c
	Sprite crater_tiles[25]; // 0xb998
	Sprite radar_sprites[1]; // 0xbde4
	Sprite radar_shadows[1]; // 0xbe10
	Sprite desert_yields[3]; // 0xbe3c
	Sprite flood_plain_yields[3]; // 0xbec0
	Sprite grassland_yields[3]; // 0xbf44
	Sprite shield_grassland_yields[3]; // 0xbfc8
	Sprite plains_yields[3]; // 0xc04c
	Sprite tundra_yields[3]; // 0xc0d0
	Sprite waterfall_tiles[4]; // 0xc154
	Sprite landmark_markers[7]; // 0xc204
	Sprite large_marsh[8]; // 0xc338
	Sprite small_marsh[12]; // 0xc498
	Sprite volcano_tiles[64]; // 0xc6a8
	Sprite large_forests[24]; // 0xd1a8
	Sprite small_forests[30]; // 0xd5c8
	Sprite pine_forests[36]; // 0xdaf0
	Sprite irrigation_tiles[64]; // 0xe120
	Sprite large_jungles[8]; // 0xec20
	Sprite small_jungles[12]; // 0xed80
	Sprite mountain_tiles[64]; // 0xef90
	Sprite hill_sprites[48]; // 0xfa90
	Sprite terrain_sprites[729]; // 0x102d0
	Sprite river_sprites[32]; // 0x1801c
	Sprite border_sprites[8]; // 0x1859c
	Sprite landmark_mountains[16]; // 0x186fc
	Sprite landmark_large_forests[8]; // 0x189bc
	Sprite landmark_small_forests[10]; // 0x18b1c
	Sprite landmark_pines[12]; // 0x18cd4
	Sprite landmark_hills[16]; // 0x18ee4
	Sprite landmark_terrain_sprites[729]; // 0x191a4
	CIV3_FIELDS(surface)
};
} // namespace civ3
