// The map and its tiles. The map is part of the scenario
// (civ3/game/scenario.h), and the
// coordinate helpers (civ3/game/map.cpp, civ3::map) take it as `this`. The
// tiles' methods are in civ3/game/tile.cpp and civ3/game/tile_methods.cpp
// (civ3/game/tile.h).
#pragma once

#include "civ3/engine/map_renderer_storage.h"

#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/guest/virtual.h"

namespace civ3 {

// A tile: a class with a base of its own, laid out flat. The base's fields
// (0x04 to 0x3b) are the tile's terrain and what is on it, the DataIO at
// 0x3c saves them with the tile's own (0x58 to 0xd7), which are the players'
// view of it. The base's constructor writes the base's fields, and reset
// (Tile::reset_slot) the tile's; the tile's constructor only its vtables, FOURCC
// and `effect`.
struct TileLayout {
	vptr vtable;                       // 0x00, Tile's, or TileBase's while the base's constructor runs
	uint8_t rivers;                    // 0x04, a bit per river edge [guess]; 0 for none
	uint8_t territory;                 // 0x05, the player whose territory it is, 0 for none
	int16_t unknown_06;                // 0x06, nothing of the tile's writes it; saved
	int32_t resource;                  // 0x08, a GOOD record's index, or -1
	int32_t unit;                      // 0x0c, the id of a unit on it, or -1
	int32_t art;                       // 0x10, 0 from reset [guess: the terrain art, sheet << 8 | sprite]
	uint32_t old_flags;                // 0x14, the flags of a record before version 4, which upgrade splits
	int16_t barbarian_tribe;           // 0x18, -1, or 0x4b where a camp is added [guess: the camp's tribe]
	int16_t city;                      // 0x1a, the id of the city on it, or -1
	int16_t building;                  // 0x1c, the id of the colony, airbase, radar tower or outpost on it, or -1
	int16_t landmass;                  // 0x1e, its CONT record's index
	int8_t version;                    // 0x20, the record's: Tile::current_version as written
	uint8_t unknown_21;                // 0x21, nothing of the tile's writes it; saved
	int16_t victory_location;          // 0x22, the id of the victory location on it (map_buildings.cpp's placement), -1 from reset
	int32_t unknown_24;                // 0x24, 0 from reset and wherever a city, building, camp or hut is added
	uint32_t flags[3];                 // 0x28, by Tile::Flags: Tile::overlays, terrain and features
	int32_t unknown_34;                // 0x34, 0 from reset and from the upgrade of a record before version 5
	int32_t shake;                     // 0x38, an index of volcano_shake, the sideways shake of an erupting volcano (volcano_offset); 0 from reset; not saved
	embed<DataIO> io;                  // 0x3c, "TILE": four records, 0x04 to 0x27, 0x28 to 0x33, 0x34 and 0x58 to 0xd7
	uint32_t explored;                 // 0x58, a bit per player: has explored it (players::reveal_tile)
	uint32_t visible[3];               // 0x5c, a bit per player in each: sees it now through its units, its
	                                   // colonies, airfields, radar towers and outposts, its territory
	uint32_t sight_mask;               // 0x68, a bit per tile of the 25 around it (neighbor_offset's 0 to 24) that a unit on it sees (map_refresh_tile)
	int16_t city_area;                 // 0x6c, the id of the city whose area it is in, or -1
	int16_t connected_city[32];        // 0x6e, per player, -1 from reset [guess: the city it is connected to]
	uint8_t seen_overlays[32];         // 0xae, per player, the low byte of the overlays they last saw
	uint8_t pad0[0xd0 - 0xce];
	uint32_t visible_by_recon;         // 0xd0, a bit per player: sees it now through air reconnaissance
	uint32_t radar_cover;              // 0xd4, a bit per player: one of its radar towers covers it
	gaddr<struct TileEffect> effect;   // 0xd8, an animated effect on it, which reset releases, or 0; not saved
};
// Original TileLayout.rivers = 0x04.
// Original TileLayout.territory = 0x05.
// Original TileLayout.unknown_06 = 0x06.
// Original TileLayout.resource = 0x08.
// Original TileLayout.unit = 0x0c.
// Original TileLayout.art = 0x10.
// Original TileLayout.old_flags = 0x14.
// Original TileLayout.barbarian_tribe = 0x18.
// Original TileLayout.city = 0x1a.
// Original TileLayout.building = 0x1c.
// Original TileLayout.landmass = 0x1e.
// Original TileLayout.version = 0x20.
// Original TileLayout.unknown_21 = 0x21.
// Original TileLayout.victory_location = 0x22.
// Original TileLayout.unknown_24 = 0x24.
// Original TileLayout.flags = 0x28.
// Original TileLayout.unknown_34 = 0x34.
// Original TileLayout.shake = 0x38.
// Original TileLayout.io = 0x3c.
// Original TileLayout.explored = 0x58.
// Original TileLayout.visible = 0x5c.
// Original TileLayout.sight_mask = 0x68.
// Original TileLayout.city_area = 0x6c.
// Original TileLayout.connected_city = 0x6e.
// Original TileLayout.seen_overlays = 0xae.
// Original TileLayout.visible_by_recon = 0xd0.
// Original TileLayout.radar_cover = 0xd4.
// Original TileLayout.effect = 0xd8.
// Original TileLayout size = 0xdc.
struct Tile : View<Tile, TileLayout> {
	using View::View;
	CIV3_FIELDS(vtable, rivers, territory, unknown_06, resource, unit, art, old_flags, barbarian_tribe, city,
	            building, landmass, version, unknown_21, victory_location, unknown_24, flags, unknown_34, shake, io,
	            explored, visible, sight_mask, city_area, connected_city, seen_overlays, visible_by_recon,
	            radar_cover, effect)
	CIV3_SAVE_FIELDS((rivers, 0x4, 0x1), (territory, 0x5, 0x1), (unknown_06, 0x6, 0x2), (resource, 0x8, 0x4), (unit, 0xc, 0x4),
	                 (art, 0x10, 0x4), (old_flags, 0x14, 0x4), (barbarian_tribe, 0x18, 0x2), (city, 0x1a, 0x2),
	                 (building, 0x1c, 0x2), (landmass, 0x1e, 0x2), (version, 0x20, 0x1), (unknown_21, 0x21, 0x1),
	                 (victory_location, 0x22, 0x2), (unknown_24, 0x24, 0x4), (flags, 0x28, 0xc), (unknown_34, 0x34, 0x4),
	                 (explored, 0x58, 0x4), (visible, 0x5c, 0xc), (sight_mask, 0x68, 0x4), (city_area, 0x6c, 0x2),
	                 (connected_city, 0x6e, 0x40), (seen_overlays, 0xae, 0x20), (visible_by_recon, 0xd0, 0x4),
	                 (radar_cover, 0xd4, 0x4))

	// The record version the game writes, which reading a record and reset
	// set. Reads skip the second record before version 3 and the third before
	// 5, and a record of version 6 from a saved game before minor 8 has 12
	// bytes more before the fourth.
	static constexpr int8_t current_version = 6;

	// The flags, by their index in `flags` (the methods' `kind`).
	enum Flags : uint32_t {
		overlays = 0, // what is built or found on it: Tile::Overlay; seen_overlays has the low byte
		terrain = 1,  // the terrain: the type in bits 12 to 15, the base in 8 to 11 (Tile::Terrain)
		features = 2, // bits 15 to 31: rivers (24 to 27, which reset clears), landmarks, pine forests [guess]
	};
	// Bits of the overlays, as their methods name them.
	enum Overlay : uint32_t {
		road = 1u << 0,
		railroad = 1u << 1,
		mine = 1u << 2,
		irrigation = 1u << 3,
		fortress = 1u << 4,
		goody_hut = 1u << 5,
		pollution = 1u << 6,
		camp = 1u << 7, // a barbarian camp
		craters = 1u << 8,
		barricade = 1u << 28,
		airfield = 1u << 29,
		radar = 1u << 30,
		outpost = 1u << 31,
	};
	// The terrain types, as the TERR records are ordered; set_terrain takes
	// `any` for the tile's base.
	enum Terrain : int32_t {
		desert, plains, grassland, tundra, flood_plain, hills, mountains, forest, jungle, marsh, volcano, coast,
		sea, ocean, any,
	};

	// The vtable's slots (thiscall), as their methods do. `player` is the
	// player who looks (0 for what is there), whose seen_overlays the tile's
	// overlays() answers with where it is out of that player's sight.
	enum Slot : uint32_t {
		terrain_flags_slot = 0x000,           // () -> flags[terrain]
		set_land_base_slot = 0x004,           // (type): the base, a land type below flood_plain, else grassland
		set_water_base_slot = 0x008,          // (type): the base, a water type, else coast below it, ocean above
		set_terrain_slot = 0x00c,             // (type), or `any` for the base
		scalar_deleting_destructor_slot = 0x010, // (flags)
		upgrade_slot = 0x014,                 // (old_format): after reading a record of an older version
		has_airfield_slot = 0x018,            // (player) -> bool
		has_camp_slot = 0x01c,                // (player) -> bool
		is_chokepoint_slot = 0x020,           // () -> bool, bit 23 of the features: map::mark_chokepoints
		stage = 0x024,                   // () -> `version` where it is 2 to 4, else 0 [what for: not known]
		in_stage = 0x028,                // () -> bool, `version` is 2 to 4
		set_stage_slot = 0x02c,               // (v): `version` = v where it is 2 to 4, else 0
		is_pine_forest_slot = 0x030,          // () -> 0 or 1, forest with bit 21 of the features
		has_fortress_slot = 0x034,            // (player) -> bool
		has_barricade_slot = 0x038,           // (player) -> bool
		has_goody_hut_slot = 0x03c,           // (player) -> bool
		is_hills_or_mountains_slot = 0x040,   // () -> 0 or 1
		has_irrigation_slot = 0x044,          // (player) -> bool
		has_mine_slot = 0x048,                // (player) -> bool
		has_outpost_slot = 0x04c,             // (player) -> bool
		has_pollution_slot = 0x050,           // (player) -> bool
		has_craters_slot = 0x054,             // (player) -> bool
		has_pollution_or_craters_slot = 0x058, // (player) -> 0 or 1
		has_railroad_slot = 0x05c,            // (player) -> bool; a tile's own: none on a city's or colony's whose owner lacks the tech
		has_river_slot = 0x060,               // () -> 0 or 1
		has_road_slot = 0x064,                // (player) -> bool; as has_railroad
		has_building_slot = 0x068,            // () -> bool
		has_feature_16_slot = 0x06c,          // () -> bool
		has_feature_15_slot = 0x070,          // () -> bool
		is_snowcapped_slot = 0x074,           // () -> 0 or 1, mountains with bit 20 of the features
		is_landmark_slot = 0x078,             // () -> 0 or 1, bit 29 of the features
		set_landmark_slot = 0x07c,            // (bool)
		has_feature_19_slot = 0x080,          // () -> bool
		has_radar_slot = 0x084,               // (player) -> bool
		has_victory_location_slot = 0x088,    // () -> bool, victory_location is not -1
		is_water_slot = 0x08c,                // () -> 0 or 1, coast, sea or ocean
		get_unknown_24_slot = 0x090,          // () -> unknown_24
		get_rivers_slot = 0x094,              // () -> rivers, in al
		get_territory_slot = 0x098,           // () -> territory, in al
		get_resource_slot = 0x09c,            // () -> resource
		get_unit_slot = 0x0a0,                // () -> unit
		get_art_slot = 0x0a4,                 // () -> art
		get_overlays_slot = 0x0a8,            // (player) -> the overlays as the player knows them (a byte if out of sight)
		get_features_slot = 0x0ac,            // () -> flags[features]
		get_barbarian_tribe_slot = 0x0b0,     // () -> barbarian_tribe, in ax
		get_city_slot = 0x0b4,                // () -> city, in ax
		get_landmass_slot = 0x0b8,            // () -> landmass, in ax
		get_building_slot = 0x0bc,            // () -> building, in ax
		get_victory_location_slot = 0x0c0,    // () -> victory_location, in ax
		base_terrain_slot = 0x0c4,            // () -> bits 8 to 11 of the terrain
		terrain_type_slot = 0x0c8,            // () -> bits 12 to 15 of the terrain
		clear_flags_slot = 0x0cc,             // (kind, mask, x, y); a tile's own updates the map's display at (x, y)
		clear_rivers_slot = 0x0d0,            // (mask): remove_river once none is left
		remove_river_slot = 0x0d4,            // (): rivers and their features, and a flood plain becomes desert
		set_art_slot = 0x0d8,                 // (v)
		set_barbarian_tribe_slot = 0x0dc,     // (v)
		set_flags_slot = 0x0e0,               // (kind, mask, x, y); as clear_flags
		set_city_slot = 0x0e4,                // (id): unknown_24 = 0 for one that is not -1
		set_landmass_slot = 0x0e8,            // (v)
		set_resource_slot = 0x0ec,            // (v); a tile's own updates the city whose area it is in
		set_unknown_24_slot = 0x0f0,          // (v)
		add_rivers_slot = 0x0f4,              // (mask): a desert becomes a flood plain
		set_building_slot = 0x0f8,            // (id): as set_city
		get_unknown_34_slot = 0x0fc,          // () -> unknown_34
		set_unknown_34_slot = 0x100,          // (v)
		set_unit_slot = 0x104,                // (id)
		set_territory_slot = 0x108,           // (player)
		set_victory_location_slot = 0x10c,    // (v)
		has_improvement = 0x110,         // (which, 0 to 0x11) -> bool, through the has_ methods for player 0
		city_owner_slot = 0x114,              // () -> the owner of the city on it, or -1; the base's -1
		building_owner_slot = 0x118,          // () -> the owner of the building on it, or -1; the base's -1
		terrain_rule_70_slot = 0x11c,         // () -> from the TERR record's 0x70 [what: not known]
		terrain_rule_74_slot = 0x120,         // () -> from the TERR record's 0x74 [what: not known]
		add_improvement = 0x124,         // (which, 1 to 0x11)
		set_terrain_at_slot = 0x128,          // (type, x, y): set_*_base and set_terrain, and the map told
		reset_slot = 0x12c,                   // (type): the tile's fields, then the base's (tile_base_reset)
		remove_improvement = 0x130,      // (which, 0 to 0x11)
	};
	static constexpr uint32_t slot_count = 0x134 / 4;

	CIV3_VIRTUAL(clear_rivers, clear_rivers_slot, void(uint8_t))
	CIV3_VIRTUAL(set_art, set_art_slot, void(int32_t))
	CIV3_VIRTUAL(add_rivers, add_rivers_slot, void(uint8_t))
	CIV3_VIRTUAL(base_terrain, base_terrain_slot, int32_t())
	CIV3_VIRTUAL(building_owner, building_owner_slot, int32_t())
	CIV3_VIRTUAL(city_owner, city_owner_slot, int32_t())
	CIV3_VIRTUAL(clear_flags, clear_flags_slot, void(int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(get_art, get_art_slot, int32_t())
	// The renderer forwards the whole result to the camp slot (map_renderer_draw_buildings).
	CIV3_VIRTUAL(get_barbarian_tribe, get_barbarian_tribe_slot, uint32_t())
	CIV3_VIRTUAL(get_building, get_building_slot, int16_t())
	// city_dword forwards the upper bytes with its answer in al (ai_units.cpp).
	CIV3_VIRTUAL(get_city, get_city_slot, uint32_t())
	CIV3_VIRTUAL(get_features, get_features_slot, uint32_t())
	CIV3_VIRTUAL(get_landmass, get_landmass_slot, int16_t())
	// tutorial_nearest_city puts its search's last three words on the stack
	// before the tile's landmass call, whose callee leaves them there.
	CIV3_VIRTUAL(landmass_before_city_search, get_landmass_slot, int16_t(int32_t, int32_t, City))
	CIV3_VIRTUAL(get_overlays, get_overlays_slot, uint32_t(uint32_t))
	CIV3_VIRTUAL(get_resource, get_resource_slot, int32_t())
	CIV3_VIRTUAL(get_rivers, get_rivers_slot, uint8_t())
	CIV3_VIRTUAL(get_territory, get_territory_slot, uint8_t())
	CIV3_VIRTUAL(get_unit, get_unit_slot, int32_t())
	CIV3_VIRTUAL(get_unknown_24, get_unknown_24_slot, int32_t())
	CIV3_VIRTUAL(get_unknown_34, get_unknown_34_slot, int32_t())
	CIV3_VIRTUAL(get_victory_location, get_victory_location_slot, int16_t())
	CIV3_VIRTUAL(has_airfield, has_airfield_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_building, has_building_slot, uint8_t())
	CIV3_VIRTUAL(has_camp, has_camp_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_feature_15, has_feature_15_slot, uint8_t())
	CIV3_VIRTUAL(has_feature_16, has_feature_16_slot, uint8_t())
	CIV3_VIRTUAL(has_feature_19, has_feature_19_slot, uint8_t())
	CIV3_VIRTUAL(has_fortress, has_fortress_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_goody_hut, has_goody_hut_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_irrigation, has_irrigation_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_mine, has_mine_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_pollution_or_craters, has_pollution_or_craters_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_radar, has_radar_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_railroad, has_railroad_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_river, has_river_slot, uint8_t())
	CIV3_VIRTUAL(has_outpost, has_outpost_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_barricade, has_barricade_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_craters, has_craters_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_pollution, has_pollution_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_road, has_road_slot, uint8_t(uint32_t))
	CIV3_VIRTUAL(has_victory_location, has_victory_location_slot, uint8_t())
	CIV3_VIRTUAL(is_chokepoint, is_chokepoint_slot, uint8_t())
	CIV3_VIRTUAL(is_hills_or_mountains, is_hills_or_mountains_slot, uint8_t())
	CIV3_VIRTUAL(is_landmark, is_landmark_slot, uint32_t())
	CIV3_VIRTUAL(is_pine_forest, is_pine_forest_slot, uint8_t())
	CIV3_VIRTUAL(is_snowcapped, is_snowcapped_slot, uint8_t())
	CIV3_VIRTUAL(is_water, is_water_slot, uint8_t())
	CIV3_VIRTUAL(remove_river, remove_river_slot, void())
	CIV3_VIRTUAL(reset, reset_slot, void(int32_t))
	CIV3_VIRTUAL(scalar_deleting_destructor, scalar_deleting_destructor_slot, Tile(uint32_t))
	CIV3_VIRTUAL(set_barbarian_tribe, set_barbarian_tribe_slot, void(int16_t))
	CIV3_VIRTUAL(set_building, set_building_slot, void(int16_t))
	CIV3_VIRTUAL(set_city, set_city_slot, void(int16_t))
	CIV3_VIRTUAL(set_flags, set_flags_slot, void(int32_t, uint32_t, int32_t, int32_t))
	CIV3_VIRTUAL(set_land_base, set_land_base_slot, void(int32_t))
	CIV3_VIRTUAL(set_landmark, set_landmark_slot, void(bool))
	CIV3_VIRTUAL(set_landmass, set_landmass_slot, void(int16_t))
	CIV3_VIRTUAL(set_resource, set_resource_slot, void(int32_t))
	CIV3_VIRTUAL(set_stage, set_stage_slot, void(int32_t))
	CIV3_VIRTUAL(set_terrain, set_terrain_slot, void(int32_t))
	CIV3_VIRTUAL(set_terrain_at, set_terrain_at_slot, void(int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(set_territory, set_territory_slot, void(uint8_t))
	CIV3_VIRTUAL(set_unit, set_unit_slot, void(int32_t))
	CIV3_VIRTUAL(set_unknown_24, set_unknown_24_slot, void(int32_t))
	CIV3_VIRTUAL(set_unknown_34, set_unknown_34_slot, void(int32_t))
	CIV3_VIRTUAL(set_victory_location, set_victory_location_slot, void(int16_t))
	CIV3_VIRTUAL(set_water_base, set_water_base_slot, void(int32_t))
	CIV3_VIRTUAL(terrain_flags, terrain_flags_slot, uint32_t())
	CIV3_VIRTUAL(terrain_rule_70, terrain_rule_70_slot, int32_t())
	CIV3_VIRTUAL(terrain_rule_74, terrain_rule_74_slot, int32_t())
	CIV3_VIRTUAL(terrain_type, terrain_type_slot, int32_t())
	CIV3_VIRTUAL(upgrade, upgrade_slot, void(bool))

	int16_t landmass_of(rc::Cpu& c) const { return get_landmass(c); }
	int32_t terrain_of(rc::Cpu& c) const { return terrain_type(c); }
	uint32_t overlays_seen_by(rc::Cpu& c, uint32_t player) const { return get_overlays(c, player); }
};

// A landmass, of land or water (a CONT record): what the queries of the
// cities read of it, and its list item's vtable, which the CONT section's
// reader puts back on its local record before the DataIO's destructor.
struct ContinentLayout {
	embed<DataIO> io;                  // 0x00, "CONT"
	vptr item_vtable;                  // 0x1c, the list-item base's
	int32_t is_land;                   // 0x20, 1 for land, 0 for water: its reset's argument is whether it is water
	int32_t tile_count;                // 0x24, its tiles; a sea of more than 20 is no lake [likely]
};
// Original ContinentLayout.item_vtable = 0x1c.
// Original ContinentLayout.is_land = 0x20.
// Original ContinentLayout.tile_count = 0x24.
// Original ContinentLayout size = 0x28.
struct Continent : View<Continent, ContinentLayout> {
	using View::View;
	CIV3_FIELDS(io, item_vtable, is_land, tile_count)
	CIV3_SAVE_FIELDS((is_land, 0x20, 0x4), (tile_count, 0x24, 0x4))
	CIV3_VIRTUAL(delete_vector, DataIO::scalar_deleting_destructor, Continent(uint32_t))
};

inline constexpr SavedRange<Continent> continent_block = CIV3_SAVED(Continent, is_land, tile_count);

// The WCHR record, the world's settings at the map's 0x04, each as chosen on
// the World Setup screen and as the map was made (map::finalize_settings),
// and the world's size. The names are conquests.ini's keys' (WorldAridity,
// ActualWorldAridity and so on). The WCHR section's reader sets each setting
// to 1 and the world size to 2 before it reads the record; its reader and
// its write take it as `this`.
struct WorldCharacteristicsLayout {
	int32_t aridity;                   // 0x00 (the map's 0x004), the climate: arid, normal, wet
	int32_t final_aridity;             // 0x04
	int32_t chosen_barbarian_activity; // 0x08, none (-1), sedentary, roaming, restless, raging, random (4)
	int32_t barbarian_activity;        // 0x0c, the final one
	int32_t landmass;                  // 0x10, archipelago, continents, pangaea (the screen's right to left)
	int32_t final_landmass;            // 0x14
	int32_t ocean_coverage;            // 0x18, 80%, 70%, 60% water; 4 gives 40%, which no screen offers
	int32_t final_ocean_coverage;      // 0x1c
	int32_t temperature;               // 0x20, cool, temperate, warm (the screen's right to left)
	int32_t final_temperature;         // 0x24
	int32_t age;                       // 0x28, 3, 4, 5 billion years
	int32_t final_age;                 // 0x2c
	int32_t world_size;                // 0x30, a WSIZ index
};
static_assert(offsetof(WorldCharacteristicsLayout, final_aridity) == 0x04);
static_assert(offsetof(WorldCharacteristicsLayout, chosen_barbarian_activity) == 0x08);
static_assert(offsetof(WorldCharacteristicsLayout, barbarian_activity) == 0x0c);
static_assert(offsetof(WorldCharacteristicsLayout, landmass) == 0x10);
static_assert(offsetof(WorldCharacteristicsLayout, final_landmass) == 0x14);
static_assert(offsetof(WorldCharacteristicsLayout, ocean_coverage) == 0x18);
static_assert(offsetof(WorldCharacteristicsLayout, final_ocean_coverage) == 0x1c);
static_assert(offsetof(WorldCharacteristicsLayout, temperature) == 0x20);
static_assert(offsetof(WorldCharacteristicsLayout, final_temperature) == 0x24);
static_assert(offsetof(WorldCharacteristicsLayout, age) == 0x28);
static_assert(offsetof(WorldCharacteristicsLayout, final_age) == 0x2c);
static_assert(offsetof(WorldCharacteristicsLayout, world_size) == 0x30);
static_assert(sizeof(WorldCharacteristicsLayout) == 0x34);

struct WorldCharacteristics : View<WorldCharacteristics, WorldCharacteristicsLayout> {
	using View::View;
	CIV3_FIELDS(aridity, final_aridity, chosen_barbarian_activity, barbarian_activity, landmass, final_landmass,
	            ocean_coverage, final_ocean_coverage, temperature, final_temperature, age, final_age, world_size)

	// A chosen setting of 0 to 2 is one of the screen's three choices (from
	// the left but for the landmass and the temperature); this one is
	// "random", which the generation draws, as it does the barbarians' own.
	static constexpr int32_t random_choice = 3, random_barbarians = 4;
	// The landmass's values.
	enum Landmass : int32_t { archipelago, continents, pangaea };
};

// The map's record of a worker job, by the job's index (biq::WorkerJob::Job):
// the overlay bits it adds and those it takes off, the bits the tile must
// have for it, its TFRM record, and where not -1, that it changes the
// terrain (the tile's TERR record's worker_job names it).
struct MapJobLayout {
	uint32_t adds;                     // 0x00
	uint32_t removes;                  // 0x04
	uint32_t needs;                    // 0x08
	int32_t worker_job;                // 0x0c, a TFRM index
	int32_t changes_terrain;           // 0x10, -1 for none [guess: what the other values are]
};
static_assert(offsetof(MapJobLayout, removes) == 0x04);
static_assert(offsetof(MapJobLayout, needs) == 0x08);
static_assert(offsetof(MapJobLayout, worker_job) == 0x0c);
static_assert(offsetof(MapJobLayout, changes_terrain) == 0x10);
static_assert(sizeof(MapJobLayout) == 0x14);

struct MapJob : View<MapJob, MapJobLayout> {
	using View::View;
	CIV3_FIELDS(adds, removes, needs, worker_job, changes_terrain)
};

// A row holds width / 2 tiles (tiles exist where x + y is even, most
// likely: Civ3's diamond map). The map is the scenario's from 0x3e64 to its end,
// 0x21104 to 0x21124 bytes; the fields are declared up to the start of its
// renderer. The WMAP record is the fields from 0x14c to 0x1f3. A class with
// a base of its own (0x000 to 0x1f3, vtable 0x006707d0), laid out flat: the
// base's constructor (map::construct_base) writes the settings, the worker
// jobs and the sizes, the map's (map::construct) its DataIO, its list of
// landmasses and its renderer.
struct MapLayout {
	static constexpr bool partial = true;

	vptr vtable;                       // 0x000, the map's (0x00670120) but while its base is built or destroyed
	embed<WorldCharacteristics> world; // 0x004, the WCHR record
	// The generation's regions, while Map_impl_generate has them allocated:
	// per landmass, the count of its regions; per tile, its region of its
	// landmass, 0xffff for none.
	gaddr<uint16_t> landmass_regions;  // 0x038
	gaddr<uint16_t> tile_regions;      // 0x03c
	uint16_t tile_count;               // 0x040, unsigned in every compare
	uint8_t pad2[0x044 - 0x042];
	embed<MapJob> jobs[13];            // 0x044, one per worker job
	gaddr<gaddr<Tile>> tiles;          // 0x148, tile_count of them, or null
	gaddr<int32_t> resource_counts;    // 0x14c, one per GOOD record [community: C3X's name], or null
	int32_t largest_sea;               // 0x150, WMAP's: the first sea of the landmasses in order, land first and the largest first (map_reorder_continents); the landmasses' clear sets -1, which CONT's reader undoes
	int32_t height;                    // 0x154
	int32_t civ_distance;              // 0x158, as WSIZ's [community: C3X's name]
	int32_t civ_count;                 // 0x15c, as WSIZ's [community: C3X's name]
	int32_t unknown_160;               // 0x160 [community: a tile count, C3X's TileCount_Stat]
	int32_t unknown_164;               // 0x164
	int32_t width;                     // 0x168
	int32_t start_locations[32];       // 0x16c, -1 from WMAP's reset [community: C3X's Starting_Locations]
	int32_t seed;                      // 0x1ec [community: the map's random seed, C3X's Seed]
	uint32_t wrap_flags;               // 0x1f0, Map::wraps_x and wraps_y
	embed<DataIO> world_record;        // 0x1f4, the WRLD record with the tiles' after it, the save's after the players' (before them from minor 9)
	uint8_t unknown_210;               // 0x210, a new city's replay entry is of kind 0 with it set, else 1
	uint8_t pad6[0x214 - 0x211];
	gaddr<Continent> continents;       // 0x214, one per landmass, by a tile's `landmass`
	// The landmasses, by id (vtable 0x0066a668, whose one slot is the list's
	// scalar deleting destructor). The original count at 0x005dc360 uses
	// stored_continent_count when positive and last - free_count + 1 while
	// the list is being built. Clearing the list sets free_count to 0 and last to -1.
	embed<IdList> landmasses;          // 0x218
	uint16_t stored_continent_count;   // 0x230, set before allocating the array at 0x005d8bd9
	uint8_t pad5[0x234 - 0x232];
	embed<MapRendererStorage> renderer; // 0x234, where the map's renderer starts (civ3/ui/map_renderer.h): its vtable
};
// Original MapLayout.world = 0x004.
// Original MapLayout.landmass_regions = 0x038.
// Original MapLayout.tile_regions = 0x03c.
// Original MapLayout.tile_count = 0x040.
// Original MapLayout.jobs = 0x044.
// Original MapLayout.tiles = 0x148.
// Original MapLayout.resource_counts = 0x14c.
// Original MapLayout.largest_sea = 0x150.
// Original MapLayout.height = 0x154.
// Original MapLayout.civ_distance = 0x158.
// Original MapLayout.civ_count = 0x15c.
// Original MapLayout.unknown_160 = 0x160.
// Original MapLayout.unknown_164 = 0x164.
// Original MapLayout.width = 0x168.
// Original MapLayout.start_locations = 0x16c.
// Original MapLayout.seed = 0x1ec.
// Original MapLayout.wrap_flags = 0x1f0.
// Original MapLayout.world_record = 0x1f4.
// Original MapLayout.unknown_210 = 0x210.
// Original MapLayout.continents = 0x214.
// Original MapLayout.landmasses = 0x218.
// Original MapLayout.stored_continent_count = 0x230.
// Original MapLayout.renderer = 0x234.

struct Map : View<Map, MapLayout> {
	using View::View;
	CIV3_FIELDS(vtable, world, landmass_regions, tile_regions, tile_count, jobs, tiles, resource_counts, largest_sea,
	            height, civ_distance, civ_count, unknown_160, unknown_164, width, start_locations, seed, wrap_flags,
	            world_record, unknown_210, continents, landmasses, stored_continent_count, renderer)
	CIV3_SAVE_FIELDS((world, 0x4, 0x34), (largest_sea, 0x150, 0x4), (height, 0x154, 0x4), (civ_distance, 0x158, 0x4),
	                 (civ_count, 0x15c, 0x4), (unknown_160, 0x160, 0x4), (unknown_164, 0x164, 0x4), (width, 0x168, 0x4),
	                 (start_locations, 0x16c, 0x80), (seed, 0x1ec, 0x4), (wrap_flags, 0x1f0, 0x4),
	                 (stored_continent_count, 0x230, 0x2))

	// wrap_flags: the map wraps around east to west, and north to south. The
	// constructor sets 5, so bit 2 is set too; what it means is not known.
	static constexpr uint32_t wraps_x = 1u << 0;
	static constexpr uint32_t wraps_y = 1u << 1;

	// Its renderer (civ3/include/civ3/ui/map_renderer.h), a member in place
	// past the fields above, the global map_renderer of the scenario's
	// map.
	static constexpr uint32_t renderer_at = offsetof(Layout, renderer);

	// The vtable's slots (thiscall) that hand-written code calls.
	enum Slot : uint32_t {
		// (count) -> bool in al: the map's tiles made for `count`
		// (map_allocate_tiles).
		allocate_tiles_slot = 0x000,
		// () -> bool in al: the tiles made for the map's width and height
		// (map_allocate_tiles_for_size).
		allocate_tiles_for_size_slot = 0x004,
		// (): the tiles deleted (map_free_tiles).
		free_tiles_slot = 0x010,
		// (): the list of landmasses completed, as the CONT section's reader
		// completes it (map_finish_continents), and sorted, the land's first
		// and the largest first (map_finish_sorted_continents; the base
		// map's, map_sort_continents).
		finish_sorted_continents_slot = 0x014,
		// (Continent*): a copy of the landmass added to the list.
		add_continent_slot = 0x018,
		// (): the list of landmasses emptied (map_clear_continents).
		clear_continents_slot = 0x01c,
		// (int* order): the landmasses' records put in that order of their
		// numbers (map_reorder_continents).
		reorder_continents_slot = 0x020,
		// () -> bool, in al: the map is shown zoomed out [guess], which
		// halves a tile's size on the screen.
		zoomed_slot = 0x028,
		// (x, y) -> the tile at (x, y) by tile_unchecked, of tile_at's index
		// but unchecked.
		tile_xy_slot = 0x030,
		// (index) -> tiles[index], unchecked.
		tile_unchecked_slot = 0x034,
		// () -> bool in al: the map made ready for a new generation
		// (map_prepare_generation).
		prepare_generation_slot = 0x050,
		// (x, y, count) -> bool in al: a lake among the first `count` tiles
		// around (x, y) (map_lake_within).
		lake_within_slot = 0x054,
		// (tiles) -> bool in al: a tile made for each of the map's into the
		// array (map_make_tiles, the base's map_base_make_tiles).
		make_tiles_slot = 0x04c,
		// (x, y) -> bool in al: fresh water at or near (x, y)
		// (map_has_fresh_water).
		has_fresh_water_slot = 0x060,
		// (tile, player, colonies) -> what keeps a colony off the tile
		// (map_colony_block).
		colony_block_slot = 0x068,
		// (x, y, x2, y2, limit) -> the number (neighbor_offset's) of the
		// place (x2, y2) around (x, y), the shorter way round whether or not
		// the map wraps (map_neighbor_index).
		neighbor_index_slot = 0x070,
		// (): the landmasses found again (map::find_landmasses).
		find_landmasses_slot = 0x07c,
		// (): the terrain's fixes after a reset (0x005ebe80,
		// #222).
		fix_terrain_slot = 0x080,
		// (index) -> &continents[index], unchecked (map::continent_at).
		continent_slot = 0x084,
		// () -> the count of the landmasses (continent_count).
		continent_count_slot = 0x088,
		// (tag, index, void** out): the game's scenario's record accessor,
		// whatever map it is called on; for an index of -1, the section's
		// count, out left alone.
		scenario_record_slot = 0x08c,
	};

	// The slots as methods (civ3/guest/virtual.h).
	// The map table at 0x00670120 reaches map_city_site_value (0x005d3830),
	// map_progress_step (0x005d16e0), map_resource_site_ok (0x005f3320)
	// and map_hut_site_ok (0x005f2c60) at these offsets.
	CIV3_VIRTUAL(city_site_value, 0x008, int32_t(int32_t, int32_t))
	CIV3_VIRTUAL(advance_progress, 0x00c, uint32_t())
	CIV3_VIRTUAL(resource_site_ok, 0x044, uint8_t(int32_t, int32_t, int32_t, uint8_t))
	CIV3_VIRTUAL(hut_site_ok, 0x048, uint8_t(int32_t, int32_t))
	CIV3_VIRTUAL(evaluate_site, 0x008, int32_t(int32_t, int32_t))
	CIV3_VIRTUAL(progress, 0x00c, void())
	CIV3_VIRTUAL(tile_changed, 0x03c, void(int32_t, int32_t))
	CIV3_VIRTUAL(make_tiles, make_tiles_slot, uint8_t(gaddr<gaddr<Tile>>))
	CIV3_VIRTUAL(reset_terrain, 0x078, void(int32_t, bool))
	CIV3_VIRTUAL(reorder_continents, reorder_continents_slot, void(gaddr<const int32_t>))
	CIV3_VIRTUAL(zoomed, zoomed_slot, bool())
	CIV3_VIRTUAL(tile_xy, tile_xy_slot, Tile(int32_t, int32_t))
	CIV3_VIRTUAL(tile_unchecked, tile_unchecked_slot, Tile(int32_t))
	CIV3_VIRTUAL(continent, continent_slot, Continent(int32_t))
	CIV3_VIRTUAL(continent_count, continent_count_slot, int32_t())
	CIV3_VIRTUAL(add_continent, add_continent_slot, Continent(Continent))
	CIV3_VIRTUAL(allocate_tiles_for_size, allocate_tiles_for_size_slot, uint32_t())
	// map_allocate_tiles_for_size forwards the whole result (0x005dc190).
	CIV3_VIRTUAL(allocate_tiles, allocate_tiles_slot, uint32_t(uint32_t))
	CIV3_VIRTUAL(clear_continents, clear_continents_slot, void())
	CIV3_VIRTUAL(colony_block, colony_block_slot, int32_t(Tile, int32_t, bool))
	CIV3_VIRTUAL(find_landmasses, find_landmasses_slot, void())
	CIV3_VIRTUAL(finish_sorted_continents, finish_sorted_continents_slot, void())
	CIV3_VIRTUAL(fix_terrain, fix_terrain_slot, void())
	CIV3_VIRTUAL(free_tiles, free_tiles_slot, void())
	CIV3_VIRTUAL(has_fresh_water, has_fresh_water_slot, uint8_t(int32_t, int32_t))
	CIV3_VIRTUAL(lake_within, lake_within_slot, uint8_t(int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(neighbor_index, neighbor_index_slot, int32_t(int32_t, int32_t, int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(prepare_generation, prepare_generation_slot, uint8_t())
	// The record of a tag's index, its address written to `out`, or for -1
	// the section's count.
	CIV3_VIRTUAL(scenario_record, scenario_record_slot, uint32_t(uint32_t, int32_t, gaddr<gaddr<void>>))
	CIV3_CAPTURE_VIRTUAL(capture_scenario_record, scenario_record_slot, uint32_t(uint32_t, int32_t, gaddr<gaddr<void>>))
};

// The game's map, and the tile that the lookups return for an index outside
// the map.
CIV3_GLOBAL(the_map, map, Map);
CIV3_GLOBAL(dummy_tile, dummy_tile, Tile);
CIV3_GLOBAL(tile_rules_map, tile_map, gaddr<Map>);

// The count of the map's landmasses, compared signed by the original's callers.
inline int32_t continent_count(const Map& map) {
	if (const uint16_t n = map.stored_continent_count()) return n;
	const uint32_t free = static_cast<uint32_t>(map.landmasses().free_count().get());
	const uint32_t last = static_cast<uint32_t>(map.landmasses().last().get());
	return static_cast<int32_t>(last - free + 1);
}

// The coordinate and tile helpers (civ3/game/map.cpp), native functions
// (civ3/guest/native.h).
namespace map {

// The tile at an index of the map's tiles, or the dummy tile for an index
// outside them, or for a map without its tiles.
Tile tile(rc::Cpu& c, Map map, int32_t index);
// The tile at (x, y) on the game's map.
Tile tile_at(rc::Cpu& c, int32_t x, int32_t y);
// The map's vtable's lookups, which check nothing: the tile at an index of
// the map's tiles, and at (x, y) by tile_at's index, through the vtable.
Tile tile_unchecked(rc::Cpu& c, Map map, int32_t index);
Tile tile_xy(rc::Cpu& c, Map map, int32_t x, int32_t y);
// The vtable's record of a landmass, by a tile's `landmass`.
Continent continent_at(rc::Cpu& c, Map map, int32_t index);
// x wrapped around a map that wraps east to west, and y around one that wraps
// north to south.
int32_t wrap_x(rc::Cpu& c, Map map, int32_t x);
int32_t wrap_y(rc::Cpu& c, Map map, int32_t y);
// Whether (x, y) is on the map, unwrapped.
bool in_bounds(rc::Cpu& c, Map map, int32_t x, int32_t y);
// The resource at (x, y) running out, told where `tell`, and a strategic
// one put elsewhere (civ3/game/world_turn.cpp).
void resource_runs_out(rc::Cpu& c, Map map, int32_t x, int32_t y, bool tell);
// The offset of the n-th tile around a tile (0 for the tile itself), ring by
// ring: the 8 neighbours, then the 16 around them and so on, the ring of
// distance r from n = (2r - 1)^2 on.
void neighbor_offset(rc::Cpu& c, int32_t n, gaddr<int32_t> dx, gaddr<int32_t> dy);
int32_t neighbor_index_of_offset(rc::Cpu& c, int32_t dx, int32_t dy, int32_t count);
int32_t direction_of_offset(rc::Cpu& c, int32_t dx, int32_t dy);
int32_t neighbor_direction(rc::Cpu& c, int32_t n);
// How far apart two x or two y coordinates are, the short way round where the
// map wraps that way.
int32_t distance_x(rc::Cpu& c, Map map, int32_t x1, int32_t x2);
int32_t distance_y(rc::Cpu& c, Map map, int32_t y1, int32_t y2);
// How far apart two places are, in moves between neighbouring tiles.
int32_t distance(rc::Cpu& c, Map map, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
// The city at (x, y) on the game's map, or none.
City city_at(rc::Cpu& c, int32_t x, int32_t y);
// Half the sum of distance_x and distance_y.
int32_t distance_sum(rc::Cpu& c, Map map, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
// The number (neighbor_offset's) of (x2, y2) around (x, y), the shorter way
// round, whether or not the map wraps; -1 if it is not among the first
// `limit`.
int32_t neighbor_index(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t x2, int32_t y2, int32_t limit);
// (x, y) on a picture of the game's map `width` by `height` (the advisors'
// maps); 1 for a place off the map, else 0.
int32_t minimap_place(rc::Cpu& c, int32_t x, int32_t y, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t width,
                      int32_t height);
// The tile at a point of such a picture, and the point's remainders where
// asked (0x0057a660): 1 off the map.
int32_t minimap_tile(rc::Cpu& c, int32_t px, int32_t py, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t width,
                     int32_t height, gaddr<int32_t> rem_x, gaddr<int32_t> rem_y);
// The first unit on (x, y) of the game's map in the tile units' list, and its
// next; -1 off the map.
int32_t first_unit_at(rc::Cpu& c, int32_t x, int32_t y, gaddr<int32_t> next);

// Who holds (x, y) on the game's map (civ3/game/occupancy.cpp), as player
// ids, -1 for none. The owner of the city there, and of the colony (or other
// building) there.
int32_t city_owner_at(rc::Cpu& c, int32_t x, int32_t y);
int32_t building_owner_at(rc::Cpu& c, int32_t x, int32_t y);
// The owner of the first unit there that a combat would meet, one with an
// attack or a defence, of those the player sees where `by_sight`: a unit of
// hidden nationality not the player's counts as the barbarians', and the
// barbarians' only where no one else's unit is there.
int32_t combat_occupier_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player, bool by_sight);
// The same of any unit there.
int32_t occupier_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player, bool by_sight);
// The holder of (x, y) as the player sees it: the owner of the city there;
// else that of the first unit there that the player sees, where `by_sight`,
// as units::owner_seen_by gives it, the barbarians only where theirs are all
// there is, and on a building's tile the building's owner where it sees none;
// and for none the barbarians (0) where the tile has a camp.
int32_t holder_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player, bool by_sight);
// The units at (x, y) that pass a filter of three arguments,
// or with some filters what they carry.
int32_t count_units_at(rc::Cpu& c, int32_t x, int32_t y, uint32_t filter, int32_t a, int32_t b, int32_t d);
// The defence bonus of the buildings at (x, y) (civ3/game/city_queries.cpp):
// a city's, by its level and its buildings, none where some of its citizens
// resist; else a fortress's, or a barricade's twice that. 25 more where
// `player` (0 to 31) has the tile's bit of radar_cover.
int32_t building_defence_bonus_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player);

// The landmasses put in order (civ3/game/map_continents.cpp): the map's
// slot finish_sorted_continents_slot, which copies the list's landmasses into
// the map's records and empties the list, then the base map's, which sorts
// their numbers (map_compare_continents' order) and renumbers the tiles.
void finish_sorted_continents(rc::Cpu& c, Map map);
void sort_continents(rc::Cpu& c, Map map);
// qsort's comparison of two landmasses' numbers, of the map at
// landmass_sort_map, which sort_continents sets: -1 where a's comes first
// (land before water, then the larger), 1 where b's does, else 0.
int32_t compare_continents(rc::Cpu& c, gaddr<const void> a, gaddr<const void> b);
} // namespace map

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::map::tile, map_tile);
CIV3_NATIVE(cdecl, civ3::map::tile_at, tile_at);
CIV3_NATIVE(thiscall, civ3::map::tile_unchecked, map_tile_unchecked);
CIV3_NATIVE(thiscall, civ3::map::tile_xy, map_tile_xy);
CIV3_NATIVE(thiscall, civ3::map::continent_at, map_continent);
CIV3_NATIVE(thiscall, civ3::map::wrap_x, map_wrap_x);
CIV3_NATIVE(thiscall, civ3::map::finish_sorted_continents, map_finish_sorted_continents);
CIV3_NATIVE(thiscall, civ3::map::sort_continents, map_sort_continents);
CIV3_NATIVE(cdecl, civ3::map::compare_continents, map_compare_continents);
CIV3_NATIVE(thiscall, civ3::map::wrap_y, map_wrap_y);
CIV3_NATIVE(thiscall, civ3::map::in_bounds, map_in_bounds);
CIV3_NATIVE(cdecl, civ3::map::neighbor_offset, neighbor_offset);
CIV3_NATIVE(thiscall, civ3::map::distance_x, map_distance_x);
CIV3_NATIVE(thiscall, civ3::map::distance_y, map_distance_y);
CIV3_NATIVE(thiscall, civ3::map::distance, map_distance);
CIV3_NATIVE(cdecl, civ3::map::city_at, city_at);
CIV3_NATIVE(thiscall, civ3::map::distance_sum, map_distance_sum);
CIV3_NATIVE(thiscall, civ3::map::neighbor_index, map_neighbor_index);
CIV3_NATIVE(cdecl, civ3::map::minimap_place, map_minimap_place);
CIV3_NATIVE(cdecl, civ3::map::minimap_tile, map_minimap_tile);
CIV3_NATIVE(cdecl, civ3::map::first_unit_at, tile_first_unit_at);
CIV3_NATIVE(cdecl, civ3::map::city_owner_at, city_owner_at);
CIV3_NATIVE(cdecl, civ3::map::building_owner_at, building_owner_at);
CIV3_NATIVE(cdecl, civ3::map::combat_occupier_at, combat_occupier_at);
CIV3_NATIVE(cdecl, civ3::map::occupier_at, occupier_at);
CIV3_NATIVE(cdecl, civ3::map::holder_at, holder_at);
CIV3_NATIVE(cdecl, civ3::map::count_units_at, count_units_at);
CIV3_NATIVE(cdecl, civ3::map::building_defence_bonus_at, building_defence_bonus_at);
CIV3_NATIVE(thiscall, civ3::map::resource_runs_out, map_resource_runs_out);

CIV3_NATIVE(cdecl, civ3::map::neighbor_index_of_offset, neighbor_index_of_offset);
CIV3_NATIVE(cdecl, civ3::map::direction_of_offset, direction_of_offset);
CIV3_NATIVE(cdecl, civ3::map::neighbor_direction, neighbor_direction);
