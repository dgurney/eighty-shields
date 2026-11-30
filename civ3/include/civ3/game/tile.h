#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

// Tile queries for player 0 read the map directly. Other players may see remembered overlays.
// Changing flags or resources also updates yields for the local city.
namespace civ3 {

struct Player;
struct Unit;

// The objects of the lists of the colonies, airbases, radar towers and
// outposts, by the tile's `building`, as far as the tile reads them.
struct MapBuilding : DataIO, IdItem {
	static constexpr bool partial = true;

	// The DataIO base: 0x00, its record
	const DataIO& io() const { return *this; }
	MapBuilding(const char* fourcc, const SavedRange<MapBuilding>& block);
	// The list-item base: 0x1c, whose address its list holds
	Vtable item_vtable() const { return item_class(); }
	int32_t id;                        // 0x20, its slot in its list
	union {
		int16_t x;                     // 0x24
		int32_t x_word;
	};
	union {
		int16_t y;                     // 0x28
		int32_t y_word;
	};
	union {
		uint8_t owner;                 // 0x2c, a player
		int16_t holder;                // a victory location's holder (0x00538668 reads its low word, 0x0053866c sign-extends it)
		int32_t owner_word;
	};
	uint8_t airlifted;                 // 0x30, an airbase's: it has airlifted a unit this turn; its owner's turn clears it
	CIV3_FIELDS(io, item_vtable, id, x, y, owner, holder, airlifted)
	CIV3_SAVE_FIELDS((id, 0x20, 0x4), (x, 0x24, 0x2), (y, 0x28, 0x2), (owner, 0x2c, 0x1), (holder, 0x2c, 0x2),
	                 (airlifted, 0x30, 0x1))
};

struct VictoryLocation : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	VictoryLocation();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size() override;
};

struct RadarTower : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	RadarTower();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size() override;
};

struct Outpost : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	Outpost();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size() override;
};

struct Airfield : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	Airfield();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size() override;
};

struct Colony : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	Colony();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size() override;
};

// The record's block of a colony, an outpost, a radar tower and a victory
// location: from its id to the owner's dword (a victory location's last
// field, which its place sets -1); an airbase's runs to the dword of
// `airlifted`.
inline constexpr SavedRange<MapBuilding> map_building_block = CIV3_SAVED_TO(MapBuilding, id, owner, 4);
inline constexpr SavedRange<MapBuilding> airbase_block = CIV3_SAVED_TO(MapBuilding, id, airlifted, 4);

namespace tile {

// The improvements by the index has_improvement, add_improvement and
// remove_improvement take: what is on the tile, each one's has_ method (a
// colony is a building that is none of the other three), and the field the
// last two are. add_improvement adds none of the river, the colony, the
// airfield, the radar tower, the outpost and victory_location.
enum Improvement : int32_t {
	river, goody_hut, camp, fortress, irrigation, mine, railroad, road, pollution, feature_19, colony, airfield,
	radar, outpost, barricade, victory_location, unknown_24, craters,
};

// The vtable's slots of both the tile and its base, in slot order. The
// has_ methods of overlays test a bit of get_overlays(player), and of
// features one of get_features().
uint32_t terrain_flags(Tile* t);
// The base terrain: `type` where it is land below a flood plain, else
// grassland; a water type, else coast below it and ocean above.
void set_land_base(Tile* t, int32_t type);
void set_water_base(Tile* t, int32_t type);
// The terrain type, or the base terrain for Tile::any.
void set_terrain(Tile* t, int32_t type);
// After reading a record of an older version (a scenario's old format with
// `old_format`): flags split from old_flags, the terrain types of the old
// format mapped to today's, and the version today's.
void upgrade(Tile* t, bool old_format);
bool has_airfield(Tile* t, uint32_t player);
bool has_camp(Tile* t, uint32_t player);
// Bit 23 of the features: a tile without which its landmass would fall
// apart (map::mark_chokepoints), which the AI asks of city sites and its
// ships and units.
bool is_chokepoint(Tile* t);
// The version where it is 2 to 4 (set_stage's), else 0 [what for: not known].
int32_t stage(Tile* t);
bool in_stage(Tile* t);
void set_stage(Tile* t, int32_t v);
bool is_pine_forest(Tile* t);
bool has_fortress(Tile* t, uint32_t player);
bool has_barricade(Tile* t, uint32_t player);
bool has_goody_hut(Tile* t, uint32_t player);
bool is_hills_or_mountains(Tile* t);
bool has_irrigation(Tile* t, uint32_t player);
bool has_mine(Tile* t, uint32_t player);
bool has_outpost(Tile* t, uint32_t player);
bool has_pollution(Tile* t, uint32_t player);
bool has_craters(Tile* t, uint32_t player);
bool has_pollution_or_craters(Tile* t, uint32_t player);
bool has_river(Tile* t);
// get_building is not -1.
bool has_building(Tile* t);
bool has_feature_16(Tile* t);
bool has_feature_15(Tile* t);
bool is_snowcapped(Tile* t);
bool is_landmark(Tile* t);
void set_landmark(Tile* t, bool on);
bool has_feature_19(Tile* t);
bool has_radar(Tile* t, uint32_t player);
bool has_victory_location(Tile* t);
bool is_water(Tile* t);
int32_t get_unknown_24(Tile* t);
uint8_t get_rivers(Tile* t);
uint8_t get_territory(Tile* t);
// get_unit (slot 0xa0) is DataIO's size(), which the linker
// folded with it (civ3/engine/dataio.cpp): the dword at 0x0c, the tile's
// `unit`.
int32_t get_art(Tile* t);
uint32_t get_features(Tile* t);
int16_t get_barbarian_tribe(Tile* t);
int16_t get_city(Tile* t);
int16_t get_landmass(Tile* t);
int16_t get_building(Tile* t);
int16_t get_victory_location(Tile* t);
int32_t base_terrain(Tile* t);
int32_t terrain_type(Tile* t);
// The rivers' bits of `mask` cleared, and remove_river once none is left.
void clear_rivers(Tile* t, uint8_t mask);
// No rivers nor their features, and a flood plain made desert.
void remove_river(Tile* t);
void set_art(Tile* t, int32_t v);
void set_barbarian_tribe(Tile* t, int16_t v);
// A city or building that is not -1 sets unknown_24 to 0 too.
void set_city(Tile* t, int16_t id);
void set_landmass(Tile* t, int16_t v);
void set_unknown_24(Tile* t, int32_t v);
// Rivers added, and a desert made a flood plain.
void add_rivers(Tile* t, uint8_t mask);
void set_building(Tile* t, int16_t id);
int32_t get_unknown_34(Tile* t);
void set_unknown_34(Tile* t, int32_t v);
void set_unit(Tile* t, int32_t id);
void set_territory(Tile* t, uint8_t player);
void set_victory_location(Tile* t, int16_t v);
// Whether it has the improvement (unsigned: none above craters), for player
// 0: the byte that its has_ method leaves in al, or 0 or 1.
uint8_t has_improvement(Tile* t, uint32_t which);
// The terrain that its terrain's worker job (TERR worker_job) makes of it,
// the map's of that job [likely], and its pollution's (TERR
// pollution_effect); the base terrain for Tile::any. The first is -1 without
// a job, the second as the record has it.
int32_t terrain_rule_70(Tile* t);
int32_t terrain_rule_74(Tile* t);
// Adds and removes an improvement through the flag methods.
void add_improvement(Tile* t, uint32_t which);
void remove_improvement(Tile* t, uint32_t which);

// The tile's own methods, where the base has others (tile::base below).
Tile* scalar_deleting_destructor(Tile* t, uint32_t flags);
// The scalar deleting destructor of the tile whose DataIO is at `io` (the
// DataIO's vtable's slot 0).
Tile* io_delete(DataIO* io, uint32_t flags);
// The destructor: its effect released, the DataIO's destructor, then the
// base's.
void destruct(Tile* t);
// None on a city's or a colony's tile whose owner lacks the tech of the
// road's or railroad's worker job; otherwise the base's.
bool has_railroad(Tile* t, uint32_t player);
bool has_road(Tile* t, uint32_t player);
// What the player knows of the overlays: the base's for player 0 or one who
// sees it now, else the low byte the player last saw.
uint32_t get_overlays(Tile* t, uint32_t player);
// The owner of the city or building on it, or -1.
int32_t city_owner(Tile* t);
int32_t building_owner(Tile* t);
// The base's, then the city whose area it is in recomputed and the map's
// tiles around (x, y) redrawn.
void set_terrain_at(Tile* t, int32_t type, int32_t x, int32_t y);
// The base's, then for a road of the overlays the trade network told at (x,
// y), for the overlays the yields count the city whose area it is in
// recomputed, and for pollution, at (x, y) on the map, that city stopping
// working the tile (set) or the cities of the tiles around recomputed
// (clear).
void clear_flags(Tile* t, int32_t kind, uint32_t mask, int32_t x, int32_t y);
void set_flags(Tile* t, int32_t kind, uint32_t mask, int32_t x, int32_t y);
// The base's, then the city whose area it is in recomputed.
void set_resource(Tile* t, int32_t v);
// The players' view of it cleared and its effect released, then the base's.
void reset(Tile* t, int32_t type);

// The base's.
namespace base {

void destruct(TileBase* t);
TileBase* scalar_deleting_destructor(TileBase* t, uint32_t flags);
bool has_railroad(TileBase* t, uint32_t player);
bool has_road(TileBase* t, uint32_t player);
uint32_t get_overlays(TileBase* t, uint32_t player);
// Clearing a road clears the railroad too.
void clear_flags(TileBase* t, int32_t kind, uint32_t mask, int32_t x, int32_t y);
// Setting an overlay sets or clears those it goes with or excludes.
void set_flags(TileBase* t, int32_t kind, uint32_t mask, int32_t x, int32_t y);
void set_resource(TileBase* t, int32_t v);
// -1, after asking get_city or get_building.
int32_t city_owner(TileBase* t);
int32_t building_owner(TileBase* t);
// The terrain and its base, then the map told of (x, y) unless both are -1.
void set_terrain_at(TileBase* t, int32_t type, int32_t x, int32_t y);
// The base's fields, the version and the terrain.
void reset(TileBase* t, int32_t type);

} // namespace base

// The tile's methods outside the vtable that the road methods and the path
// search call.
// get_city is not -1.
bool has_city(Tile* t);
// get_unit is not -1.
bool has_units(Tile* t);
// A building that is not an airfield, a radar tower or an outpost.
bool has_colony(Tile* t);
// Of its terrain's TERR record, or of the record's landmark for a landmark:
// the irrigation bonus, the movement cost and the defence bonus.
int32_t irrigation_bonus(Tile* t);
int32_t movement_cost(Tile* t);
int32_t defence_bonus(Tile* t);
// Its terrain's mining and road bonuses, the same way.
int32_t mining_bonus(Tile* t);
int32_t road_bonus(Tile* t);
// Its resource, or -1 where it has none or the player lacks the resource's
// tech.
int32_t resource_visible_to(Tile* t, int32_t player);
// The food, shields and commerce of its terrain alone, the same way.
int32_t base_food(Tile* t);
int32_t base_shields(Tile* t);
int32_t base_commerce(Tile* t);
// Whether its city is the one the player's unknown_1608 holds for its
// landmass.
bool is_landmass_city(Tile* t, int32_t player);
// Whether it has a road that the player may use: one outside the territory
// of a player at war with them.
bool has_road_for(Tile* t, uint8_t player);

} // namespace tile

} // namespace civ3

namespace civ3::buildings {

void reset_airlift(MapBuilding* building);

// The removals of the colonies, airbases, radar towers and outposts
// (civ3/game/map_buildings.cpp): the tile's building and the building's
// overlay bit off its tile, the game's and the owner's counts one less, its
// slot of its list freed, and the owner's sight from it taken away where no
// other building of its sees the tile; a colony's tile its road and railroad
// where the owner lacks their worker jobs' techs; a radar tower's tiles
// their radar cover where no other tower of the owner's covers them. With
// `recompute`, the trade net recomputes the resources. A transfer gives an
// airbase to another owner, or for player 0 removes it.
void remove_colony(MapBuilding* b, bool recompute);
void remove_airbase(MapBuilding* b, bool recompute);
void transfer_airbase(MapBuilding* b, int32_t player);
void remove_radar_tower(MapBuilding* b);
void remove_outpost(MapBuilding* b);
// The player's new airbase, radar tower or outpost at (x, y): none where the
// tile has one already or where `id` names one of its list; else put in its
// list at `id`, or in a new slot for -1, the tile's building, the owner's and
// the game's counts one more, and the object placed (its own method: the
// overlay bit, the owner's sight and, for an airbase with `recompute`, the
// trade net's resources). The airbase's maker returns it.
MapBuilding* add_airbase(Player* p, int32_t x, int32_t y, int32_t id, bool recompute);
void add_radar_tower(Player* p, int32_t x, int32_t y, int32_t id);
void add_outpost(Player* p, int32_t x, int32_t y, int32_t id);
// The player's colony at (x, y) (player_add_colony), as add_airbase makes
// an airbase, where the tile has none; the colony placed by place_colony.
MapBuilding* add_colony(Player* p, int32_t x, int32_t y, int32_t id, bool recompute);
// A new colony's fields, and its tile's: roads and a railroad, no airfield,
// radar tower or outpost; the trade net's resources recomputed with
// `recompute`; the owner's sight of the 9 tiles around by its buildings.
void place_colony(MapBuilding* b, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute);
// A new airbase's, outpost's, radar tower's or victory location's fields
// and its tile's overlay, and the owner's sight of the tiles around it by
// its buildings: an airbase's 9 (and the trade net's resources with
// `recompute`), an outpost's 9, 25 or 49 by its terrain, a radar tower's 25
// with their radar cover. The victory location's alone: id, place and -1.
void place_airbase(MapBuilding* b, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute);
void place_outpost(MapBuilding* b, int32_t id, int32_t x, int32_t y, int32_t owner);
void place_radar_tower(MapBuilding* b, int32_t id, int32_t x, int32_t y, int32_t owner);
void place_victory_location(MapBuilding* b, int32_t id, int32_t x, int32_t y);

} // namespace civ3::buildings

namespace civ3::map {

// The radar tower's or outpost's removal at (x, y), where the tile has one
// and its list the building its id names.
void remove_radar_tower(Map* m, int32_t x, int32_t y);
void remove_outpost(Map* m, int32_t x, int32_t y);
// A victory location at (x, y) of the list's slot `id` (or the first free
// for -1, none where `id` holds one), counted and given to the tile; it, or
// none.
MapBuilding* add_victory_location(Map* m, int32_t x, int32_t y, int32_t id);
// The terrain of (x, y) changed (civ3/game/worker_jobs.cpp): set (the tile's
// set_terrain_at), and where its base terrain changes, set back unless each
// of the four groups of tiles whose corner it is has four base terrains;
// else its neighbours drawn anew.
void change_tile_terrain(Map* m, int32_t terrain, int32_t x, int32_t y);
// How many base terrains the four tiles around the corner at (x, y) have:
// those at (x, y - 1), (x - 1, y), (x + 1, y) and (x, y + 1), a coast's
// (11) where off the map, unwrapped.
int32_t corner_base_terrains(Map* m, int32_t x, int32_t y);

} // namespace civ3::map

namespace civ3::tile {

// Its animated effect of `kind` (civ3/game/tile_effects.cpp): the old one
// removed, a new one made at (x, y), its art loaded and placed, from a
// random frame of its kind 3 with `random_start`, and linked at the end of
// the effects' list. The last argument is unread.
void start_effect(Tile* t, int32_t kind, int32_t x, int32_t y, uint8_t random_start, int32_t unread);
// Its effect removed from the animator, and none.
void stop_effect(Tile* t);
// Whether its terrain is a volcano (0x005da570); and a volcano's erupting
// effect (its smoke's or lava's art, 9 or 10) shaking `x` sideways by the
// shake's offset by the tile's shake (0x005da590). The animator draws
// what is on the tile there.
bool is_volcano(Tile* t);
void volcano_offset(Tile* t, int32_t* x, int32_t* y);

// The overlay bits a worker's job adds (civ3/game/worker_jobs.cpp): for kind
// 0, an airfield's, outpost's or radar tower's makes its object (the unit's
// job's end, units::build_airfield and the others), then the tile's
// set_flags.
void set_flags_by(Tile* t, int32_t kind, uint32_t mask, int32_t x, int32_t y, Unit* u);

} // namespace civ3::tile

namespace civ3::game {

civ3::Tile* tile_construct(civ3::Tile* t);
uint32_t tile_record_size(DataIO* io);
uint32_t tile_read(DataIO* io, void* bytes);
uint32_t tile_write(DataIO* io, void* bytes);

} // namespace civ3::game
