// The map and its tiles. The map is part of the scenario
// (civ3/game/scenario.h), and the
// coordinate helpers (civ3/game/map.cpp, civ3::map) take it as `this`. The
// tiles' methods are in civ3/game/tile.cpp and civ3/game/tile_methods.cpp
// (civ3/game/tile.h).
#pragma once

#include "civ3/engine/map_renderer.h"

#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/exe_names.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

namespace civ3 {

struct GameState;

// A tile's record, the tile's DataIO base at 0x3c (tile_dataio_vtable),
// whose methods take the tile from it.
struct TileIO : DataIO {
	Vtable dataio_class() const override;
	// The scalar deleting destructor of the tile whose DataIO is at `io` (the
	// DataIO's vtable's slot 0).
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
};

// A tile: a class with a base of its own and its record. The base's fields
// (0x04 to 0x3b) are the tile's terrain and what is on it, the DataIO at
// 0x3c saves them with the tile's own (0x58 to 0xd7), which are the players'
// view of it. The base's constructor writes the base's fields, and reset
// (Tile::reset_slot) the tile's; the tile's constructor only its vtables, FOURCC
// and `effect`.
struct Tile;
struct TileBase {
	// Its vtable: Tile's, or TileBase's while the base's constructor runs
	explicit TileBase(GameState&);
	// The base's destructor (0x005e9890) does nothing but restore its vtable.
	virtual ~TileBase();
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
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

	// The rivers' bits of `mask` cleared, and remove_river once none is left.
	virtual void clear_rivers(GameState&, uint8_t);
	virtual void set_art(int32_t);
	// Rivers added, and a desert made a flood plain.
	virtual void add_rivers(GameState&, uint8_t);
	virtual int32_t base_terrain();
	virtual int32_t building_owner(GameState&);
	// -1, after asking get_city or get_building.
	virtual int32_t city_owner(GameState&);
	// Clearing a road clears the railroad too.
	virtual void clear_flags(GameState&, int32_t, uint32_t, int32_t, int32_t);
	virtual int32_t get_art();
	// The renderer forwards the whole result to the camp slot (MapRenderer::draw_buildings).
	virtual uint32_t get_barbarian_tribe();
	virtual int16_t get_building();
	// city_dword forwards the upper bytes with its answer in al (ai_units.cpp).
	virtual uint32_t get_city();
	virtual uint32_t get_features();
	virtual int16_t get_landmass();
	virtual uint32_t get_overlays(uint32_t);
	virtual int32_t get_resource();
	virtual uint8_t get_rivers();
	virtual uint8_t get_territory();
	virtual int32_t get_unit();
	virtual int32_t get_unknown_24();
	virtual int32_t get_unknown_34();
	virtual int16_t get_victory_location();
	virtual uint8_t has_airfield(uint32_t);
	// get_building is not -1.
	virtual uint8_t has_building();
	virtual uint8_t has_camp(uint32_t);
	virtual uint8_t has_feature_15();
	virtual uint8_t has_feature_16();
	virtual uint8_t has_feature_19();
	virtual uint8_t has_fortress(uint32_t);
	virtual uint8_t has_goody_hut(uint32_t);
	virtual uint8_t has_irrigation(uint32_t);
	virtual uint8_t has_mine(uint32_t);
	virtual uint8_t has_pollution_or_craters(uint32_t);
	virtual uint8_t has_radar(uint32_t);
	virtual uint8_t has_railroad(GameState&, uint32_t);
	virtual uint8_t has_river();
	virtual uint8_t has_outpost(uint32_t);
	virtual uint8_t has_barricade(uint32_t);
	virtual uint8_t has_craters(uint32_t);
	virtual uint8_t has_pollution(uint32_t);
	virtual uint8_t has_road(GameState&, uint32_t);
	virtual uint8_t has_victory_location();
	// Bit 23 of the features: a tile without which its landmass would fall
	// apart (map::mark_chokepoints), which the AI asks of city sites and its
	// ships and units.
	virtual uint8_t is_chokepoint();
	virtual uint8_t is_hills_or_mountains();
	virtual uint32_t is_landmark();
	virtual uint8_t is_pine_forest();
	virtual uint8_t is_snowcapped();
	virtual uint8_t is_water();
	// No rivers nor their features, and a flood plain made desert.
	virtual void remove_river(GameState&);
	// The base's fields, the version and the terrain.
	virtual void reset(GameState&, int32_t);
	virtual TileBase* scalar_deleting_destructor(uint32_t);
	virtual void set_barbarian_tribe(int16_t);
	virtual void set_building(int16_t);
	// A city or building that is not -1 sets unknown_24 to 0 too.
	virtual void set_city(int16_t);
	// Setting an overlay sets or clears those it goes with or excludes.
	virtual void set_flags(GameState&, int32_t, uint32_t, int32_t, int32_t);
	// The base terrain: `type` where it is land below a flood plain, else
	// grassland; a water type, else coast below it and ocean above.
	virtual void set_land_base(GameState&, int32_t);
	virtual void set_landmark(bool);
	virtual void set_landmass(int16_t);
	virtual void set_resource(GameState&, int32_t);
	virtual void set_stage(int32_t);
	// The terrain type, or the base terrain for Tile::any.
	virtual void set_terrain(GameState&, int32_t);
	// The terrain and its base, then the map told of (x, y) unless both are -1.
	virtual void set_terrain_at(GameState&, int32_t, int32_t, int32_t);
	virtual void set_territory(uint8_t);
	virtual void set_unit(int32_t);
	virtual void set_unknown_24(int32_t);
	virtual void set_unknown_34(int32_t);
	virtual void set_victory_location(int16_t);
	virtual void set_water_base(GameState&, int32_t);
	virtual uint32_t terrain_flags();
	// The terrain that its terrain's worker job (TERR worker_job) makes of it,
	// the map's of that job [likely], and its pollution's (TERR
	// pollution_effect); the base terrain for Tile::any. The first is -1 without
	// a job, the second as the record has it.
	virtual int32_t terrain_rule_70(GameState&);
	virtual int32_t terrain_rule_74(GameState&);
	virtual int32_t terrain_type();
	// After reading a record of an older version (a scenario's old format with
	// `old_format`): flags split from old_flags, the terrain types of the old
	// format mapped to today's, and the version today's.
	virtual void upgrade(GameState&, bool);

	int16_t landmass_of() { return get_landmass(); }
	int32_t terrain_of() { return terrain_type(); }
	bool has_valid_terrain(int32_t terrain_count);
	uint32_t overlays_seen_by(uint32_t player) { return get_overlays(player); }
};

// Its TILE record is its second base, after the base: four records, 0x04
// to 0x27, 0x28 to 0x33, 0x34 and 0x58 to 0xd7.
struct Tile : TileBase, TileIO {
	explicit Tile(GameState&);
	Vtable vtable() const { return TileBase::vtable(); }
	// 0x3c
	const TileIO& io() const { return *this; }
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
	struct TileEffect* effect;   // 0xd8, an animated effect on it, which reset releases, or 0; not saved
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

	Vtable class_vtable() const override;
	int32_t building_owner(GameState&) override;
	// The owner of the city or building on it, or -1.
	int32_t city_owner(GameState&) override;
	// The base's, then for a road of the overlays the trade network told at (x,
	// y), for the overlays the yields count the city whose area it is in
	// recomputed, and for pollution, at (x, y) on the map, that city stopping
	// working the tile (set) or the cities of the tiles around recomputed
	// (clear).
	void clear_flags(GameState&, int32_t, uint32_t, int32_t, int32_t) override;
	// What the player knows of the overlays: the base's for player 0 or one who
	// sees it now, else the low byte the player last saw.
	uint32_t get_overlays(uint32_t) override;
	// None on a city's or a colony's tile whose owner lacks the tech of the
	// road's or railroad's worker job; otherwise the base's.
	uint8_t has_railroad(GameState&, uint32_t) override;
	uint8_t has_road(GameState&, uint32_t) override;
	// The players' view of it cleared and its effect released, then the base's.
	void reset(GameState&, int32_t) override;
	Tile* scalar_deleting_destructor(uint32_t) override;
	void set_flags(GameState&, int32_t, uint32_t, int32_t, int32_t) override;
	// The base's, then the city whose area it is in recomputed.
	void set_resource(GameState&, int32_t) override;
	// The base's, then the city whose area it is in recomputed and the map's
	// tiles around (x, y) redrawn.
	void set_terrain_at(GameState&, int32_t, int32_t, int32_t) override;

	// The version where it is 2 to 4 (set_stage's), else 0 [what for: not known].
	int32_t stage();
	bool in_stage();
	// Whether it has the improvement (unsigned: none above craters), for player
	// 0: the byte that its has_ method leaves in al, or 0 or 1.
	uint8_t has_improvement(GameState&, uint32_t which);
	// Adds and removes an improvement through the flag methods.
	void add_improvement(GameState&, uint32_t which);
	void remove_improvement(GameState&, uint32_t which);
	// The destructor: its effect released, then its bases' (the DataIO's,
	// then the base's).
	~Tile() override;
	// The tile's methods outside the vtable that the road methods and the path
	// search call.
	// get_city is not -1.
	bool has_city();
	// get_unit is not -1.
	bool has_units();
	// A building that is not an airfield, a radar tower or an outpost.
	bool has_colony();
	// Of its terrain's TERR record, or of the record's landmark for a landmark:
	// the irrigation bonus, the movement cost and the defence bonus.
	int32_t irrigation_bonus(GameState&);
	int32_t movement_cost(GameState&);
	int32_t defence_bonus(GameState&);
	// Its terrain's mining and road bonuses, the same way.
	int32_t mining_bonus(GameState&);
	int32_t road_bonus(GameState&);
	// Its resource, or -1 where it has none or the player lacks the resource's
	// tech.
	int32_t resource_visible_to(GameState&, int32_t player);
	// The food, shields and commerce of its terrain alone, the same way.
	int32_t base_food(GameState&);
	int32_t base_shields(GameState&);
	int32_t base_commerce(GameState&);
	// Whether its city is the one the player's unknown_1608 holds for its
	// landmass.
	bool is_landmass_city(GameState&, int32_t player);
	// Whether it has a road that the player may use: one outside the territory
	// of a player at war with them.
	bool has_road_for(GameState&, uint8_t player);
	// Its animated effect of `kind` (civ3/game/tile_effects.cpp): the old one
	// removed, a new one made at (x, y), its art loaded and placed, from a
	// random frame of its kind 3 with `random_start`, and linked at the end of
	// the effects' list. The last argument is unread.
	void start_effect(GameState&, int32_t kind, int32_t x, int32_t y, uint8_t random_start, int32_t unread);
	// Its effect removed from the animator, and none.
	void stop_effect();
	// Whether its terrain is a volcano (0x005da570); and a volcano's erupting
	// effect (its smoke's or lava's art, 9 or 10) shaking `x` sideways by the
	// shake's offset by the tile's shake (0x005da590). The animator draws
	// what is on the tile there.
	bool is_volcano();
	void volcano_offset(int32_t* x, int32_t* y);
	// The overlay bits a worker's job adds (civ3/game/worker_jobs.cpp): for kind
	// 0, an airfield's, outpost's or radar tower's makes its object (the unit's
	// job's end, units::build_airfield and the others), then the tile's
	// set_flags.
	void set_flags_by(GameState&, int32_t kind, uint32_t mask, int32_t x, int32_t y, Unit* u);

	// A tile's BIQ record, its version set to Tile::current_version first.
	// Returns fseek's result.
	int32_t write_biq(CrtFile* file);
	// The tile reset to ocean and its record read, as far as the record holds
	// it; its version 2 where the record has none or the scenario's is below
	// 12.00 (`old_version`), then the record upgraded from it (with
	// `old_format`) and the version made current.
	int32_t read_biq(GameState&, CrtFile* file, int32_t old_format, bool old_version);
};
// Where the original offsets place its record: right after the base.
static_assert(offsetof(Tile, explored) == sizeof(TileBase) + sizeof(TileIO));

// A landmass, of land or water (a CONT record): what the queries of the
// cities read of it, and its list item's vtable, which the CONT section's
// reader puts back on its local record before the DataIO's destructor.
struct Continent : DataIO, IdItem {
	// The DataIO base: 0x00, "CONT"
	const DataIO& io() const { return *this; }
	Continent();
	Vtable dataio_class() const override;
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
	void vector_delete(uint32_t flags);
	// The list-item base: 0x1c
	Vtable item_vtable() const { return item_class(); }
	int32_t is_land;                   // 0x20, 1 for land, 0 for water: its reset's argument is whether it is water
	int32_t tile_count;                // 0x24, its tiles; a sea of more than 20 is no lake [likely]
	CIV3_FIELDS(io, item_vtable, is_land, tile_count)
	CIV3_SAVE_FIELDS((is_land, 0x20, 0x4), (tile_count, 0x24, 0x4))

	void reset(int32_t water);
	int32_t read_biq(CrtFile* file);

	// A landmass. Returns fseek's result.
	int32_t write_biq(CrtFile* file);
};

inline constexpr SavedRange<Continent> continent_block = CIV3_SAVED(Continent, is_land, tile_count);

// The WCHR record, the world's settings at the map's 0x04, each as chosen on
// the World Setup screen and as the map was made (map::finalize_settings),
// and the world's size. The names are conquests.ini's keys' (WorldAridity,
// ActualWorldAridity and so on). The WCHR section's reader sets each setting
// to 1 and the world size to 2 before it reads the record; its reader and
// its write take it as `this`.
struct WorldCharacteristics {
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
	CIV3_FIELDS(aridity, final_aridity, chosen_barbarian_activity, barbarian_activity, landmass, final_landmass,
	            ocean_coverage, final_ocean_coverage, temperature, final_temperature, age, final_age, world_size)

	// A chosen setting of 0 to 2 is one of the screen's three choices (from
	// the left but for the landmass and the temperature); this one is
	// "random", which the generation draws, as it does the barbarians' own.
	static constexpr int32_t random_choice = 3, random_barbarians = 4;
	// The landmass's values.
	enum Landmass : int32_t { archipelago, continents, pangaea };

	// The world's settings and size (map+4). Returns fseek's result.
	int32_t write_biq(CrtFile* file);
	// Its 13 fields, as far as the record holds them.
	int32_t read_biq(CrtFile* file);
};
static_assert(offsetof(WorldCharacteristics, final_aridity) == 0x04);
static_assert(offsetof(WorldCharacteristics, chosen_barbarian_activity) == 0x08);
static_assert(offsetof(WorldCharacteristics, barbarian_activity) == 0x0c);
static_assert(offsetof(WorldCharacteristics, landmass) == 0x10);
static_assert(offsetof(WorldCharacteristics, final_landmass) == 0x14);
static_assert(offsetof(WorldCharacteristics, ocean_coverage) == 0x18);
static_assert(offsetof(WorldCharacteristics, final_ocean_coverage) == 0x1c);
static_assert(offsetof(WorldCharacteristics, temperature) == 0x20);
static_assert(offsetof(WorldCharacteristics, final_temperature) == 0x24);
static_assert(offsetof(WorldCharacteristics, age) == 0x28);
static_assert(offsetof(WorldCharacteristics, final_age) == 0x2c);
static_assert(offsetof(WorldCharacteristics, world_size) == 0x30);
static_assert(sizeof(WorldCharacteristics) == 0x34);

// The map's record of a worker job, by the job's index (biq::WorkerJob::Job):
// the overlay bits it adds and those it takes off, the bits the tile must
// have for it, its TFRM record, and where not -1, that it changes the
// terrain (the tile's TERR record's worker_job names it).
struct MapJob {
	uint32_t adds;                     // 0x00
	uint32_t removes;                  // 0x04
	uint32_t needs;                    // 0x08
	int32_t worker_job;                // 0x0c, a TFRM index
	int32_t changes_terrain;           // 0x10, -1 for none [guess: what the other values are]
	CIV3_FIELDS(adds, removes, needs, worker_job, changes_terrain)
};
static_assert(offsetof(MapJob, removes) == 0x04);
static_assert(offsetof(MapJob, needs) == 0x08);
static_assert(offsetof(MapJob, worker_job) == 0x0c);
static_assert(offsetof(MapJob, changes_terrain) == 0x10);
static_assert(sizeof(MapJob) == 0x14);

// A row holds width / 2 tiles (tiles exist where x + y is even, most
// likely: Civ3's diamond map). The map is the scenario's from 0x3e64 to its end,
// 0x21104 to 0x21124 bytes; the fields are declared up to the start of its
// renderer. The WMAP record is the fields from 0x14c to 0x1f3. A class with
// a base of its own (0x000 to 0x1f3, vtable 0x006707d0) and its record: the
// base's constructor (map::construct_base) writes the settings, the worker
// jobs and the sizes, the map's (map::construct) its DataIO, its list of
// landmasses and its renderer.
// The map's WRLD record (map_io_vtable), whose methods take the map from it.
struct WorldRecord : DataIO {
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	// WRLD record serialization; io is the map's WorldRecord base.
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
};

struct MapBase {
	static constexpr bool partial = true;

	// Its vtable: the map's (0x00670120) but while its base is built or destroyed
	explicit MapBase(GameState&);
	// Its resource counts and tiles freed: from here the map is its base,
	// whose methods its calls reach.
	virtual ~MapBase();
	// The map the tiles' methods ask (globals::tile_map, 0x005ea600), which
	// its constructor sets. It gives the map back.
	MapBase* set_tile_map(GameState&);
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	WorldCharacteristics world; // 0x004, the WCHR record
	// The generation's regions, while Map_impl_generate has them allocated:
	// per landmass, the count of its regions; per tile, its region of its
	// landmass, 0xffff for none.
	uint16_t* landmass_regions;  // 0x038
	uint16_t* tile_regions;      // 0x03c
	uint16_t tile_count;               // 0x040, unsigned in every compare
	uint8_t pad2[0x044 - 0x042];
	MapJob jobs[13];            // 0x044, one per worker job
	Tile** tiles;          // 0x148, tile_count of them, or null
	int32_t* resource_counts;    // 0x14c, one per GOOD record [community: C3X's name], or null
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

	// wrap_flags: the map wraps around east to west, and north to south. The
	// constructor sets 5, so bit 2 is set too; what it means is not known.
	static constexpr uint32_t wraps_x = 1u << 0;
	static constexpr uint32_t wraps_y = 1u << 1;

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
		// (): the terrain's fixes after a reset (0x005ebe80).
		fix_terrain_slot = 0x080,
		// (index) -> &continents[index], unchecked (Map::continent).
		continent_slot = 0x084,
		// () -> the count of the landmasses (continent_count).
		continent_count_slot = 0x088,
		// (tag, index, void** out): the game's scenario's record accessor,
		// whatever map it is called on; for an index of -1, the section's
		// count, out left alone.
		scenario_record_slot = 0x08c,
	};

	// The slots as methods.
	// The map table at 0x00670120 reaches map_city_site_value (0x005d3830),
	// map_progress_step (0x005d16e0), map_resource_site_ok (0x005f3320)
	// and map_hut_site_ok (0x005f2c60) at these offsets.
	virtual int32_t city_site_value(GameState&, int32_t, int32_t);
	virtual uint8_t resource_site_ok(GameState&, int32_t, int32_t, int32_t, uint8_t);
	virtual uint8_t hut_site_ok(int32_t, int32_t);
	virtual void progress();
	virtual void tile_changed(int32_t, int32_t);
	virtual uint8_t make_tiles(GameState&, Tile**);
	virtual void reset_terrain(GameState&, int32_t, bool);
	virtual void reorder_continents(const int32_t*);
	virtual bool zoomed(GameState&);
	virtual Tile* tile_xy(int32_t, int32_t);
	// The map's vtable's lookups, which check nothing: the tile at an index of
	// the map's tiles, and at (x, y) by tile_at's index, through the vtable.
	virtual Tile* tile_unchecked(int32_t);
	virtual Continent* continent(int32_t);
	virtual int32_t continent_count();
	virtual Continent* add_continent(GameState&, Continent*);
	virtual uint32_t allocate_tiles_for_size(GameState&);
	// map_allocate_tiles_for_size forwards the whole result (0x005dc190).
	virtual uint32_t allocate_tiles(GameState&, uint32_t);
	// Zero if the dimensions cannot describe a map with a 16-bit tile count.
	uint16_t tile_count_for_dimensions() const;
	virtual void clear_continents();
	virtual int32_t colony_block(GameState&, Tile*, int32_t, bool);
	virtual void find_landmasses(GameState&);
	virtual void finish_sorted_continents(GameState&);
	virtual void fix_terrain(GameState&);
	virtual void free_tiles();
	virtual uint8_t has_fresh_water(int32_t, int32_t);
	virtual uint8_t lake_within(int32_t, int32_t, int32_t);
	// The number (neighbor_offset's) of (x2, y2) around (x, y), the shorter way
	// round, whether or not the map wraps; -1 if it is not among the first
	// `limit`.
	virtual int32_t neighbor_index(int32_t, int32_t, int32_t, int32_t, int32_t);
	virtual uint8_t prepare_generation(GameState&);
	// The record of a tag's index, its address written to `out`, or for -1
	// the section's count.
	virtual uint32_t scenario_record(GameState&, uint32_t, int32_t, void**);
	// The record lookup of the map's class now, called later on a receiver
	// (the original loads the slot before its other calls).
	auto capture_scenario_record(GameState&) const;
};

struct MapBuilding;
namespace biq {
struct City;
struct Colony;
struct Unit;
} // namespace biq

namespace map {

// A place on the map, as Map::tile_coords gives a tile index back.
struct TileCoords {
	int32_t x, y;
};
// Single-step coordinate wrap matching the original map wrapping arithmetic.
inline int32_t wrap_coord(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return static_cast<int32_t>(static_cast<uint32_t>(v) + static_cast<uint32_t>(size));
	return v >= size ? static_cast<int32_t>(static_cast<uint32_t>(v) - static_cast<uint32_t>(size)) : v;
}

} // namespace map

// Its WRLD record is its second base, after the base, with the tiles'
// after it; the save's after the players' (before them from minor 9).
struct Map : MapBase, WorldRecord {
	explicit Map(GameState&);
	Vtable vtable() const { return MapBase::vtable(); }
	// 0x1f4
	const WorldRecord& world_record() const { return *this; }
	uint8_t unknown_210;               // 0x210, a new city's replay entry is of kind 0 with it set, else 1
	uint8_t pad6[0x214 - 0x211];
	Continent* continents;       // 0x214, one per landmass, by a tile's `landmass`
	// The landmasses, by id (vtable 0x0066a668, whose one slot is the list's
	// scalar deleting destructor). The original count at 0x005dc360 uses
	// stored_continent_count when positive and last - free_count + 1 while
	// the list is being built. Clearing the list sets free_count to 0 and last to -1.
	LandmassList landmasses;    // 0x218
	uint16_t stored_continent_count;   // 0x230, set before allocating the array at 0x005d8bd9
	uint8_t pad5[0x234 - 0x232];
	// Its renderer (civ3/include/civ3/engine/map_renderer.h), a member in
	// place past the fields above, the global map_renderer of the scenario's
	// map; made last and ended first of its members.
	MapRenderer renderer;       // 0x234
	CIV3_FIELDS(vtable, world, landmass_regions, tile_regions, tile_count, jobs, tiles, resource_counts, largest_sea,
	            height, civ_distance, civ_count, unknown_160, unknown_164, width, start_locations, seed, wrap_flags,
	            world_record, unknown_210, continents, landmasses, stored_continent_count, renderer)
	CIV3_SAVE_FIELDS((world, 0x4, 0x34), (largest_sea, 0x150, 0x4), (height, 0x154, 0x4), (civ_distance, 0x158, 0x4),
	                 (civ_count, 0x15c, 0x4), (unknown_160, 0x160, 0x4), (unknown_164, 0x164, 0x4), (width, 0x168, 0x4),
	                 (start_locations, 0x16c, 0x80), (seed, 0x1ec, 0x4), (wrap_flags, 0x1f0, 0x4),
	                 (stored_continent_count, 0x230, 0x2))

	Vtable class_vtable() const override;
	int32_t city_site_value(GameState&, int32_t, int32_t) override;
	void progress() override;
	uint8_t make_tiles(GameState&, Tile**) override;
	void reorder_continents(const int32_t*) override;
	bool zoomed(GameState&) override;
	// The vtable's record of a landmass, by a tile's `landmass`.
	Continent* continent(int32_t) override;
	int32_t continent_count() override;
	Continent* add_continent(GameState&, Continent*) override;
	void clear_continents() override;
	// The landmasses put in order (civ3/game/map_continents.cpp): the map's
	// slot finish_sorted_continents_slot, which copies the list's landmasses into
	// the map's records and empties the list, then the base map's, which sorts
	// their numbers (map_compare_continents' order) and renumbers the tiles.
	void finish_sorted_continents(GameState&) override;
	uint8_t prepare_generation(GameState&) override;
	uint32_t scenario_record(GameState&, uint32_t, int32_t, void**) override;

	// A row holds width / 2 tiles, so the index is (width / 2) * y + x / 2; the
	// original halves the width with an arithmetic shift and x's low word, and
	// keeps the index's low word, whatever that makes of coordinates outside the
	// map. (Only bit 31 tells the arithmetic shift from a logical one, and no bit
	// of the product above 15 reaches the index.)
	int32_t tile_index(int32_t x, int32_t y) {
		return static_cast<int32_t>(
			(static_cast<uint32_t>(width >> 1) * static_cast<uint32_t>(y) +
			 ((static_cast<uint32_t>(x) & 0xFFFFu) >> 1)) &
			0xFFFFu);
	}
	// Inverse of tile_index for a 16-bit tile index.
	map::TileCoords tile_coords(int32_t index, const char* fn) {
		const int32_t half = width >> 1;
		if (half == 0) divide_error(fn);
		const int32_t i = index & 0xFFFF;
		const int32_t y = i / half;
		return {static_cast<int32_t>(static_cast<uint32_t>(y & 1) + static_cast<uint32_t>(i % half) * 2u), y};
	}
	// x wrapped around a map that wraps east to west, and y around one that wraps
	// north to south.
	int32_t wrap_x(int32_t x) { return map::wrap_coord(x, width, wrap_flags & wraps_x); }
	int32_t wrap_y(int32_t y) { return map::wrap_coord(y, height, wrap_flags & wraps_y); }
	// Whether (x, y) is on the map, unwrapped.
	bool in_bounds(int32_t x, int32_t y) { return x >= 0 && x < width && y >= 0 && y < height; }
	// The tile at an index of the map's tiles, or the dummy tile for an index
	// outside them, or for a map without its tiles; and at (x, y)
	// (civ3/game/state.h).
	Tile* tile(GameState&, int32_t index);
	Tile* tile_at(GameState&, int32_t x, int32_t y);

	// Recomputes the 25-tile line-of-sight mask around (x, y).
	void refresh_tile(GameState&, int32_t x, int32_t y);
	Map* scalar_deleting_destructor(uint32_t flags);
	// Tile yields for player/city; assume_improved counts missing irrigation, mine, or road.
	int32_t food_yield_at(GameState&, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved, City* city);
	int32_t shield_yield_at(GameState&, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved, City* city);
	void free_all();
	int32_t commerce_yield_at(GameState&, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved, City* city);
	Tile* tile_xy_forward(int32_t x, int32_t y);
	// 0x005d1840
	void set_up_scenario(GameState&, int32_t player_count, int32_t* player_civs);
	// 0x005d1980
	void place_scenario_start_locations(GameState&, int32_t player_count, int32_t* player_civs);
	// 0x005d1ea0
	void place_scenario_things(GameState&);
	int32_t resource_count(int32_t resource);
	void set_resource_count(int32_t resource, int32_t count);
	// 0x005d21e0
	void place_scenario_camps(GameState&);
	void alloc_resource_counts(GameState&);
	// 0x005d2370
	void place_scenario_colonies(GameState&);
	bool sea_direction(GameState&, int32_t x, int32_t y, int32_t player, int32_t* out_direction, int32_t* out_landmass);
	// 0x005d24b0
	void place_scenario_colony(GameState&, int32_t player, biq::Colony* record);
	int32_t largest_adjacent_sea(int32_t x, int32_t y);
	bool river_within(int32_t x, int32_t y, int32_t count);
	// 0x005d25f0
	void place_scenario_cities(GameState&);
	bool water_within(int32_t x, int32_t y, int32_t count);
	int32_t city_site_blocked(GameState&, int32_t x, int32_t y, int32_t player, bool check_city);
	// 0x005d2b20
	void place_scenario_city(GameState&, int32_t player, int32_t civ, biq::City* record);
	bool camp_site_ok(int32_t x, int32_t y);
	bool near_fresh_water(int32_t x, int32_t y, bool through_cities);
	bool territory_near(GameState&, int32_t x, int32_t y, int32_t player);
	// 0x005d2cc0
	void place_scenario_units(GameState&);
	int32_t colony_block_at(GameState&, int32_t x, int32_t y, int32_t player, uint32_t colonies);
	// 0x005d2e40
	void place_scenario_unit(GameState&, int32_t player, biq::Unit* record);
	// 0x005f22a0
	void place_resources(GameState&, int32_t multiplier);
	void make_continents(int32_t count);
	int32_t colony_blocked(GameState&, int32_t x, int32_t y, int32_t player);
	// 0x005d3030
	void reveal(GameState&, bool all);
	// 0x005f21b0
	void place_huts(GameState&, int32_t multiplier);
	void finish_continents(GameState&);
	// 0x005eeee0
	void place_start_locations(GameState&, bool reset, int32_t seed_offset, int32_t middle_slot, bool group_landmasses, int32_t coastal);
	void finalize_settings();
	void make_land(GameState&);
	void separate_continents(GameState&);
	void make_coasts(GameState&);
	// Rivers trace edges on a half-tile grid: tile (x, y) is at (2x, 2y), corners at
	// (2x +- 2, 2y) / (2x, 2y +- 2), edge midpoints at (2x +- 1, 2y +- 1).
	void make_lakes(GameState&);
	void make_rivers(GameState&);
	bool river_course(GameState&, int32_t x, int32_t y, int32_t direction, int32_t length, int32_t since_fork, int32_t turn, int32_t straight);
	bool river_fork(GameState&, int32_t x, int32_t y, int32_t direction, int32_t length, int32_t since_fork, int32_t turn, int32_t straight, int32_t* scores);
	int32_t river_edge_appeal(int32_t x, int32_t y, int32_t direction, int32_t length, int32_t divisor);
	int32_t river_tile_appeal(int32_t x, int32_t y, int32_t length, int32_t rank);
	// The map's slot 0x74 (0x005eb580, C3X's Map_impl_generate):
	// the generation's steps in order, each
	// followed by a step of the progress dialog. `several_people`: a
	// multiplayer or hotseat game, whose start locations are spread out;
	// `seafaring`: the players whose civilization is seafaring, whose start
	// locations are on the coast.
	void generate(GameState&, int32_t seed, bool several_people, int32_t seafaring);
	void add_river_edge(GameState&, int32_t x, int32_t y, bool ne_sw);
	void clear_river_edge(GameState&, int32_t x, int32_t y, bool ne_sw);
	bool river_crosses(int32_t x, int32_t y, int32_t x2, int32_t y2);
	// A generated map (0x005d16f0): under the busy cursor, the map
	// generated from `seed` (timeGetTime() for 0), its chokepoints marked, the
	// tiles refreshed and the game's array per landmass sized.
	void generate_world(GameState&, int32_t seed, int32_t seafaring);
	// The chokepoints (0x005d3100): bit 23 of the features
	// (Tile::chokepoint) of each tile without which its landmass would fall
	// apart into parts of more than 25 tiles.
	void mark_chokepoints(GameState&);
	void make_hills(GameState&);
	void make_regions();
	void grow_region(int32_t x, int32_t y, uint16_t region);
	void make_climate(GameState&);
	void spread_terrain(GameState&, int32_t x, int32_t y, int32_t terrain, uint8_t* visited);
	void add_bonus_grassland(GameState&, int32_t factor);
	void fix_tundra_and_coasts(GameState&);
	void choose_terrain_art(GameState&);
	// The radar tower's or outpost's removal at (x, y), where the tile has one
	// and its list the building its id names.
	void remove_radar_tower(GameState&, int32_t x, int32_t y);
	void remove_outpost(GameState&, int32_t x, int32_t y);
	// A victory location at (x, y) of the list's slot `id` (or the first free
	// for -1, none where `id` holds one), counted and given to the tile; it, or
	// none.
	MapBuilding* add_victory_location(GameState&, int32_t x, int32_t y, int32_t id);
	// The terrain of (x, y) changed (civ3/game/worker_jobs.cpp): set (the tile's
	// set_terrain_at), and where its base terrain changes, set back unless each
	// of the four groups of tiles whose corner it is has four base terrains;
	// else its neighbours drawn anew.
	void change_tile_terrain(GameState&, int32_t terrain, int32_t x, int32_t y);
	// How many base terrains the four tiles around the corner at (x, y) have:
	// those at (x, y - 1), (x - 1, y), (x + 1, y) and (x, y + 1), a coast's
	// (11) where off the map, unwrapped.
	int32_t corner_base_terrains(int32_t x, int32_t y);
	// The resource at (x, y) running out, told where `tell`, and a strategic
	// one put elsewhere (civ3/game/world_turn.cpp).
	void resource_runs_out(GameState&, int32_t x, int32_t y, bool tell);
	// How far apart two x or two y coordinates are, the short way round where the
	// map wraps that way.
	int32_t distance_x(int32_t x1, int32_t x2);
	int32_t distance_y(int32_t y1, int32_t y2);
	// How far apart two places are, in moves between neighbouring tiles.
	int32_t distance(int32_t x1, int32_t y1, int32_t x2, int32_t y2);
	// Half the sum of distance_x and distance_y.
	int32_t distance_sum(int32_t x1, int32_t y1, int32_t x2, int32_t y2);

	City* stronger_claim(GameState&, City* a, City* b);
	int32_t claimant_at(GameState&, int32_t x, int32_t y);
	// Owner assigned by border hole-filling; index > 0 previews a settler's borders.
	int32_t hole_owner(GameState&, int32_t x, int32_t y, int32_t index, int32_t owner);
	void give_tile(GameState&, int32_t x, int32_t y, int32_t player);
	void recompute_borders(GameState&);

	// The map's resources' count, as the map's lookup gives the game's GOOD
	// count, its counts of each where it has both, and its fields from 0x150
	// to the wrap flags. Returns fseek's result.
	int32_t write_biq(GameState&, CrtFile* file);
	// Its fields as WMAP's reset leaves them: 100 by 100, the players' distance
	// 1 and count 8, wrapping both ways with flag 4 (5), no seed or
	// unknown_164, and no start locations.
	void reset_biq();
	// The resources' count, the counts made anew of it (zeros) and read, the
	// fields from 0x150 to the width, the start locations and the seed and wrap
	// flags, as far as the record holds them.
	int32_t read_biq(CrtFile* file);
};
// Where the original offsets place its record: right after the base.
static_assert(offsetof(Map, unknown_210) == sizeof(MapBase) + sizeof(WorldRecord));
inline auto MapBase::capture_scenario_record(GameState& rules_state) const {
	const bool whole = class_vtable() == CIV3_VTABLE(map_vtable);
	return [whole, &rules_state](MapBase& receiver, uint32_t tag, int32_t index, void** out) {
		return whole ? static_cast<Map&>(receiver).Map::scenario_record(rules_state, tag, index, out) : receiver.MapBase::scenario_record(rules_state, tag, index, out);
	};
}

namespace map {

// The offset of the n-th tile around a tile (0 for the tile itself), ring by
// ring: the 8 neighbours, then the 16 around them and so on, the ring of
// distance r from n = (2r - 1)^2 on.
void neighbor_offset(int32_t n, int32_t* dx, int32_t* dy);
int32_t neighbor_index_of_offset(int32_t dx, int32_t dy, int32_t count);
int32_t direction_of_offset(int32_t dx, int32_t dy);
int32_t neighbor_direction(int32_t n);
// The city at (x, y) on the game's map, or none.
City* city_at(GameState&, int32_t x, int32_t y);
// (x, y) on a picture of the game's map `width` by `height` (the advisors'
// maps); 1 for a place off the map, else 0.
int32_t minimap_place(GameState&, int32_t x, int32_t y, int32_t* out_x, int32_t* out_y, int32_t width, int32_t height);
// The tile at a point of such a picture, and the point's remainders where
// asked (0x0057a660): 1 off the map.
int32_t minimap_tile(GameState&, int32_t px, int32_t py, int32_t* out_x, int32_t* out_y, int32_t width, int32_t height, int32_t* rem_x, int32_t* rem_y);
// The first unit on (x, y) of the game's map in the tile units' list, and its
// next; -1 off the map.
int32_t first_unit_at(GameState&, int32_t x, int32_t y, int32_t* next);

// Who holds (x, y) on the game's map (civ3/game/occupancy.cpp), as player
// ids, -1 for none. The owner of the city there, and of the colony (or other
// building) there.
int32_t city_owner_at(GameState&, int32_t x, int32_t y);
int32_t building_owner_at(GameState&, int32_t x, int32_t y);
// The owner of the first unit there that a combat would meet, one with an
// attack or a defence, of those the player sees where `by_sight`: a unit of
// hidden nationality not the player's counts as the barbarians', and the
// barbarians' only where no one else's unit is there.
int32_t combat_occupier_at(GameState&, int32_t x, int32_t y, int32_t player, bool by_sight);
// The same of any unit there.
int32_t occupier_at(GameState&, int32_t x, int32_t y, int32_t player, bool by_sight);
// The holder of (x, y) as the player sees it: the owner of the city there;
// else that of the first unit there that the player sees, where `by_sight`,
// as units::owner_seen_by gives it, the barbarians only where theirs are all
// there is, and on a building's tile the building's owner where it sees none;
// and for none the barbarians (0) where the tile has a camp.
int32_t holder_at(GameState&, int32_t x, int32_t y, int32_t player, bool by_sight);
// The units at (x, y) that pass a filter of three arguments,
// or with some filters what they carry.
int32_t count_units_at(GameState&, int32_t x, int32_t y, uint32_t filter, int32_t a, int32_t b, int32_t d);
// The defence bonus of the buildings at (x, y) (civ3/game/city_queries.cpp):
// a city's, by its level and its buildings, none where some of its citizens
// resist; else a fortress's, or a barricade's twice that. 25 more where
// `player` (0 to 31) has the tile's bit of radar_cover.
int32_t building_defence_bonus_at(GameState&, int32_t x, int32_t y, int32_t player);

// qsort's comparison of two landmasses' numbers, of the map at
// landmass_sort_map, which MapBase::finish_sorted_continents sets: -1 where a's comes first
// (land before water, then the larger), 1 where b's does, else 0.
int32_t compare_continents(const void* a, const void* b);
} // namespace map

} // namespace civ3

