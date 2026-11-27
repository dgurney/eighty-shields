// The tile's methods: its vtable's and its base's slots, which game code
// calls through the vtable, and the few that it calls directly, native
// functions (civ3/guest/native.h) in civ3/game/tile_methods.cpp, and the resets in
// civ3/game/tile.cpp. Where the original calls a method
// through the vtable, so does its hand-written version (Tile::call_virtual),
// so that a base tile, whose constructor runs with the base's vtable, gets
// the base's method; hand-written callers do the same. The tile's set_flags,
// clear_flags and set_resource also recompute the city whose area it is in
// (civ3/game/city_yields.cpp).
//
// `player` is the player who looks, 0 for what is there: the tile's
// get_overlays answers one out of sight with what they last saw. A bool of
// the original's in al, which its callers test, is a bool here, and a word in
// ax an int16_t (overrides.toml's `returns`); `kind` indexes the flags
// unchecked, as the original does.
#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

CIV3_GLOBAL(tile_record_version, tile_record_version, int32_t);

struct Player;
struct Unit;

// The objects of the lists of the colonies, airbases, radar towers and
// outposts, by the tile's `building`, as far as the tile reads them.
struct MapBuildingLayout {
	static constexpr bool partial = true;

	embed<DataIO> io;                  // 0x00, its record
	vptr item_vtable;                  // 0x1c, the list-item base's, whose address its list holds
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
};
// Original MapBuildingLayout.item_vtable = 0x1c.
// Original MapBuildingLayout.id = 0x20.
// Original MapBuildingLayout.x = 0x24.
// Original MapBuildingLayout.y = 0x28.
// Original MapBuildingLayout.owner = 0x2c.
// Original MapBuildingLayout.airlifted = 0x30.
struct MapBuilding : View<MapBuilding, MapBuildingLayout> {
	using View::View;
	CIV3_FIELDS(io, item_vtable, id, x, y, owner, holder, airlifted)
	CIV3_SAVE_FIELDS((id, 0x20, 0x4), (x, 0x24, 0x2), (y, 0x28, 0x2), (owner, 0x2c, 0x1), (holder, 0x2c, 0x2),
	                 (airlifted, 0x30, 0x1))

	// Placement writes the full dwords of these saved fields.
	CIV3_FIELD(x_word)
	CIV3_FIELD(y_word)
	CIV3_FIELD(owner_word)
};

// The record's block of a colony, an outpost, a radar tower and a victory
// location: from its id to the owner's dword (a victory location's last
// field, which its place sets -1); an airbase's runs to the dword of
// `airlifted`.
inline constexpr SavedRange<MapBuilding> map_building_block = CIV3_SAVED_TO(MapBuilding, id, owner, 4);
inline constexpr SavedRange<MapBuilding> airbase_block = CIV3_SAVED_TO(MapBuilding, id, airlifted, 4);

CIV3_GLOBAL(airbases, airbase_list, IdList);
CIV3_GLOBAL(colonies, colony_list, IdList);
CIV3_GLOBAL(radar_towers, radar_tower_list, IdList);
CIV3_GLOBAL(victory_locations, victory_location_list, IdList);
CIV3_GLOBAL(outposts, outpost_list, IdList);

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
uint32_t terrain_flags(rc::Cpu& c, Tile t);
// The base terrain: `type` where it is land below a flood plain, else
// grassland; a water type, else coast below it and ocean above.
void set_land_base(rc::Cpu& c, Tile t, int32_t type);
void set_water_base(rc::Cpu& c, Tile t, int32_t type);
// The terrain type, or the base terrain for Tile::any.
void set_terrain(rc::Cpu& c, Tile t, int32_t type);
// After reading a record of an older version (a scenario's old format with
// `old_format`): flags split from old_flags, the terrain types of the old
// format mapped to today's, and the version today's.
void upgrade(rc::Cpu& c, Tile t, bool old_format);
bool has_airfield(rc::Cpu& c, Tile t, uint32_t player);
bool has_camp(rc::Cpu& c, Tile t, uint32_t player);
// Bit 23 of the features: a tile without which its landmass would fall
// apart (map::mark_chokepoints), which the AI asks of city sites and its
// ships and units.
bool is_chokepoint(rc::Cpu& c, Tile t);
// The version where it is 2 to 4 (set_stage's), else 0 [what for: not known].
int32_t stage(rc::Cpu& c, Tile t);
bool in_stage(rc::Cpu& c, Tile t);
void set_stage(rc::Cpu& c, Tile t, int32_t v);
bool is_pine_forest(rc::Cpu& c, Tile t);
bool has_fortress(rc::Cpu& c, Tile t, uint32_t player);
bool has_barricade(rc::Cpu& c, Tile t, uint32_t player);
bool has_goody_hut(rc::Cpu& c, Tile t, uint32_t player);
bool is_hills_or_mountains(rc::Cpu& c, Tile t);
bool has_irrigation(rc::Cpu& c, Tile t, uint32_t player);
bool has_mine(rc::Cpu& c, Tile t, uint32_t player);
bool has_outpost(rc::Cpu& c, Tile t, uint32_t player);
bool has_pollution(rc::Cpu& c, Tile t, uint32_t player);
bool has_craters(rc::Cpu& c, Tile t, uint32_t player);
bool has_pollution_or_craters(rc::Cpu& c, Tile t, uint32_t player);
bool has_river(rc::Cpu& c, Tile t);
// get_building is not -1.
bool has_building(rc::Cpu& c, Tile t);
bool has_feature_16(rc::Cpu& c, Tile t);
bool has_feature_15(rc::Cpu& c, Tile t);
bool is_snowcapped(rc::Cpu& c, Tile t);
bool is_landmark(rc::Cpu& c, Tile t);
void set_landmark(rc::Cpu& c, Tile t, bool on);
bool has_feature_19(rc::Cpu& c, Tile t);
bool has_radar(rc::Cpu& c, Tile t, uint32_t player);
bool has_victory_location(rc::Cpu& c, Tile t);
bool is_water(rc::Cpu& c, Tile t);
int32_t get_unknown_24(rc::Cpu& c, Tile t);
uint8_t get_rivers(rc::Cpu& c, Tile t);
uint8_t get_territory(rc::Cpu& c, Tile t);
// get_unit (slot 0xa0) is DataIO's size(), which the linker
// folded with it (civ3/engine/dataio.cpp): the dword at 0x0c, the tile's
// `unit`.
int32_t get_art(rc::Cpu& c, Tile t);
uint32_t get_features(rc::Cpu& c, Tile t);
int16_t get_barbarian_tribe(rc::Cpu& c, Tile t);
int16_t get_city(rc::Cpu& c, Tile t);
int16_t get_landmass(rc::Cpu& c, Tile t);
int16_t get_building(rc::Cpu& c, Tile t);
int16_t get_victory_location(rc::Cpu& c, Tile t);
int32_t base_terrain(rc::Cpu& c, Tile t);
int32_t terrain_type(rc::Cpu& c, Tile t);
// The rivers' bits of `mask` cleared, and remove_river once none is left.
void clear_rivers(rc::Cpu& c, Tile t, uint8_t mask);
// No rivers nor their features, and a flood plain made desert.
void remove_river(rc::Cpu& c, Tile t);
void set_art(rc::Cpu& c, Tile t, int32_t v);
void set_barbarian_tribe(rc::Cpu& c, Tile t, int16_t v);
// A city or building that is not -1 sets unknown_24 to 0 too.
void set_city(rc::Cpu& c, Tile t, int16_t id);
void set_landmass(rc::Cpu& c, Tile t, int16_t v);
void set_unknown_24(rc::Cpu& c, Tile t, int32_t v);
// Rivers added, and a desert made a flood plain.
void add_rivers(rc::Cpu& c, Tile t, uint8_t mask);
void set_building(rc::Cpu& c, Tile t, int16_t id);
int32_t get_unknown_34(rc::Cpu& c, Tile t);
void set_unknown_34(rc::Cpu& c, Tile t, int32_t v);
void set_unit(rc::Cpu& c, Tile t, int32_t id);
void set_territory(rc::Cpu& c, Tile t, uint8_t player);
void set_victory_location(rc::Cpu& c, Tile t, int16_t v);
// Whether it has the improvement (unsigned: none above craters), for player
// 0: the byte that its has_ method leaves in al, or 0 or 1.
uint8_t has_improvement(rc::Cpu& c, Tile t, uint32_t which);
// The terrain that its terrain's worker job (TERR worker_job) makes of it,
// the map's of that job [likely], and its pollution's (TERR
// pollution_effect); the base terrain for Tile::any. The first is -1 without
// a job, the second as the record has it.
int32_t terrain_rule_70(rc::Cpu& c, Tile t);
int32_t terrain_rule_74(rc::Cpu& c, Tile t);
// Adds and removes an improvement through the flag methods.
void add_improvement(rc::Cpu& c, Tile t, uint32_t which);
void remove_improvement(rc::Cpu& c, Tile t, uint32_t which);

// The tile's own methods, where the base has others (tile::base below).
Tile scalar_deleting_destructor(rc::Cpu& c, Tile t, uint32_t flags);
// The scalar deleting destructor of the tile whose DataIO is at `io` (the
// DataIO's vtable's slot 0).
Tile io_delete(rc::Cpu& c, DataIO io, uint32_t flags);
// The destructor: its effect released, the DataIO's destructor, then the
// base's.
void destruct(rc::Cpu& c, Tile t);
// None on a city's or a colony's tile whose owner lacks the tech of the
// road's or railroad's worker job; otherwise the base's.
bool has_railroad(rc::Cpu& c, Tile t, uint32_t player);
bool has_road(rc::Cpu& c, Tile t, uint32_t player);
// What the player knows of the overlays: the base's for player 0 or one who
// sees it now, else the low byte the player last saw.
uint32_t get_overlays(rc::Cpu& c, Tile t, uint32_t player);
// The owner of the city or building on it, or -1.
int32_t city_owner(rc::Cpu& c, Tile t);
int32_t building_owner(rc::Cpu& c, Tile t);
// The base's, then the city whose area it is in recomputed and the map's
// tiles around (x, y) redrawn.
void set_terrain_at(rc::Cpu& c, Tile t, int32_t type, int32_t x, int32_t y);
// The base's, then for a road of the overlays the trade network told at (x,
// y), for the overlays the yields count the city whose area it is in
// recomputed, and for pollution, at (x, y) on the map, that city stopping
// working the tile (set) or the cities of the tiles around recomputed
// (clear).
void clear_flags(rc::Cpu& c, Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y);
void set_flags(rc::Cpu& c, Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y);
// The base's, then the city whose area it is in recomputed.
void set_resource(rc::Cpu& c, Tile t, int32_t v);
// The players' view of it cleared and its effect released, then the base's.
void reset(rc::Cpu& c, Tile t, int32_t type);

// The base's.
namespace base {

void destruct(rc::Cpu& c, Tile t);
Tile scalar_deleting_destructor(rc::Cpu& c, Tile t, uint32_t flags);
bool has_railroad(rc::Cpu& c, Tile t, uint32_t player);
bool has_road(rc::Cpu& c, Tile t, uint32_t player);
uint32_t get_overlays(rc::Cpu& c, Tile t, uint32_t player);
// Clearing a road clears the railroad too.
void clear_flags(rc::Cpu& c, Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y);
// Setting an overlay sets or clears those it goes with or excludes.
void set_flags(rc::Cpu& c, Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y);
void set_resource(rc::Cpu& c, Tile t, int32_t v);
// -1, after asking get_city or get_building.
int32_t city_owner(rc::Cpu& c, Tile t);
int32_t building_owner(rc::Cpu& c, Tile t);
// The terrain and its base, then the map told of (x, y) unless both are -1.
void set_terrain_at(rc::Cpu& c, Tile t, int32_t type, int32_t x, int32_t y);
// The base's fields, the version and the terrain.
void reset(rc::Cpu& c, Tile t, int32_t type);

} // namespace base

// The tile's methods outside the vtable that the road methods and the path
// search call.
// get_city is not -1.
bool has_city(rc::Cpu& c, Tile t);
// get_unit is not -1.
bool has_units(rc::Cpu& c, Tile t);
// A building that is not an airfield, a radar tower or an outpost.
bool has_colony(rc::Cpu& c, Tile t);
// Of its terrain's TERR record, or of the record's landmark for a landmark:
// the irrigation bonus, the movement cost and the defence bonus.
int32_t irrigation_bonus(rc::Cpu& c, Tile t);
int32_t movement_cost(rc::Cpu& c, Tile t);
int32_t defence_bonus(rc::Cpu& c, Tile t);
// Its terrain's mining and road bonuses, the same way.
int32_t mining_bonus(rc::Cpu& c, Tile t);
int32_t road_bonus(rc::Cpu& c, Tile t);
// Its resource, or -1 where it has none or the player lacks the resource's
// tech.
int32_t resource_visible_to(rc::Cpu& c, Tile t, int32_t player);
// The food, shields and commerce of its terrain alone, the same way.
int32_t base_food(rc::Cpu& c, Tile t);
int32_t base_shields(rc::Cpu& c, Tile t);
int32_t base_commerce(rc::Cpu& c, Tile t);
// Whether its city is the one the player's unknown_1608 holds for its
// landmass.
bool is_landmass_city(rc::Cpu& c, Tile t, int32_t player);
// Whether it has a road that the player may use: one outside the territory
// of a player at war with them.
bool has_road_for(rc::Cpu& c, Tile t, uint8_t player);

} // namespace tile

} // namespace civ3

namespace civ3::buildings {

void reset_airlift(rc::Cpu& c, MapBuilding building);

// The removals of the colonies, airbases, radar towers and outposts
// (civ3/game/map_buildings.cpp): the tile's building and the building's
// overlay bit off its tile, the game's and the owner's counts one less, its
// slot of its list freed, and the owner's sight from it taken away where no
// other building of its sees the tile; a colony's tile its road and railroad
// where the owner lacks their worker jobs' techs; a radar tower's tiles
// their radar cover where no other tower of the owner's covers them. With
// `recompute`, the trade net recomputes the resources. A transfer gives an
// airbase to another owner, or for player 0 removes it.
void remove_colony(rc::Cpu& c, MapBuilding b, bool recompute);
void remove_airbase(rc::Cpu& c, MapBuilding b, bool recompute);
void transfer_airbase(rc::Cpu& c, MapBuilding b, int32_t player);
void remove_radar_tower(rc::Cpu& c, MapBuilding b);
void remove_outpost(rc::Cpu& c, MapBuilding b);
// The player's new airbase, radar tower or outpost at (x, y): none where the
// tile has one already or where `id` names one of its list; else put in its
// list at `id`, or in a new slot for -1, the tile's building, the owner's and
// the game's counts one more, and the object placed (its own method: the
// overlay bit, the owner's sight and, for an airbase with `recompute`, the
// trade net's resources). The airbase's maker returns it.
MapBuilding add_airbase(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id, bool recompute);
void add_radar_tower(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id);
void add_outpost(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id);
// The player's colony at (x, y) (player_add_colony), as add_airbase makes
// an airbase, where the tile has none; the colony placed by place_colony.
MapBuilding add_colony(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id, bool recompute);
// A new colony's fields, and its tile's: roads and a railroad, no airfield,
// radar tower or outpost; the trade net's resources recomputed with
// `recompute`; the owner's sight of the 9 tiles around by its buildings.
void place_colony(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute);
// A new airbase's, outpost's, radar tower's or victory location's fields
// and its tile's overlay, and the owner's sight of the tiles around it by
// its buildings: an airbase's 9 (and the trade net's resources with
// `recompute`), an outpost's 9, 25 or 49 by its terrain, a radar tower's 25
// with their radar cover. The victory location's alone: id, place and -1.
void place_airbase(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute);
void place_outpost(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner);
void place_radar_tower(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner);
void place_victory_location(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y);

} // namespace civ3::buildings

namespace civ3::map {

// The radar tower's or outpost's removal at (x, y), where the tile has one
// and its list the building its id names.
void remove_radar_tower(rc::Cpu& c, Map m, int32_t x, int32_t y);
void remove_outpost(rc::Cpu& c, Map m, int32_t x, int32_t y);
// A victory location at (x, y) of the list's slot `id` (or the first free
// for -1, none where `id` holds one), counted and given to the tile; it, or
// none.
MapBuilding add_victory_location(rc::Cpu& c, Map m, int32_t x, int32_t y, int32_t id);
// The terrain of (x, y) changed (civ3/game/worker_jobs.cpp): set (the tile's
// set_terrain_at), and where its base terrain changes, set back unless each
// of the four groups of tiles whose corner it is has four base terrains;
// else its neighbours drawn anew.
void change_tile_terrain(rc::Cpu& c, Map m, int32_t terrain, int32_t x, int32_t y);
// How many base terrains the four tiles around the corner at (x, y) have:
// those at (x, y - 1), (x - 1, y), (x + 1, y) and (x, y + 1), a coast's
// (11) where off the map, unwrapped.
int32_t corner_base_terrains(rc::Cpu& c, Map m, int32_t x, int32_t y);

} // namespace civ3::map

namespace civ3::tile {

// Its animated effect of `kind` (civ3/game/tile_effects.cpp): the old one
// removed, a new one made at (x, y), its art loaded and placed, from a
// random frame of its kind 3 with `random_start`, and linked at the end of
// the effects' list. The last argument is unread.
void start_effect(rc::Cpu& c, Tile t, int32_t kind, int32_t x, int32_t y, uint8_t random_start, int32_t unread);
// Its effect removed from the animator, and none.
void stop_effect(rc::Cpu& c, Tile t);
// Whether its terrain is a volcano (0x005da570); and a volcano's erupting
// effect (its smoke's or lava's art, 9 or 10) shaking `x` sideways by the
// shake's offset by the tile's shake (0x005da590). The animator draws
// what is on the tile there.
bool is_volcano(rc::Cpu& c, Tile t);
void volcano_offset(rc::Cpu& c, Tile t, gaddr<int32_t> x, gaddr<int32_t> y);

// The overlay bits a worker's job adds (civ3/game/worker_jobs.cpp): for kind
// 0, an airfield's, outpost's or radar tower's makes its object (the unit's
// job's end, units::build_airfield and the others), then the tile's
// set_flags.
void set_flags_by(rc::Cpu& c, Tile t, int32_t kind, uint32_t mask, int32_t x, int32_t y, Unit u);

} // namespace civ3::tile

CIV3_NATIVE(thiscall, civ3::tile::start_effect, tile_start_effect);
CIV3_NATIVE(thiscall, civ3::tile::stop_effect, tile_stop_effect);
CIV3_NATIVE(thiscall, civ3::tile::is_volcano, tile_is_volcano);
CIV3_NATIVE(thiscall, civ3::tile::volcano_offset, volcano_offset);
CIV3_NATIVE(thiscall, civ3::buildings::reset_airlift, airbase_reset_airlift);
CIV3_NATIVE(thiscall, civ3::buildings::remove_colony, colony_remove);
CIV3_NATIVE(thiscall, civ3::buildings::add_colony, player_add_colony);
CIV3_NATIVE(thiscall, civ3::buildings::place_colony, colony_place);
CIV3_NATIVE(thiscall, civ3::buildings::remove_airbase, airfield_remove);
CIV3_NATIVE(thiscall, civ3::buildings::transfer_airbase, airfield_transfer);
CIV3_NATIVE(thiscall, civ3::buildings::remove_radar_tower, radar_tower_remove);
CIV3_NATIVE(thiscall, civ3::buildings::remove_outpost, outpost_remove);
CIV3_NATIVE(thiscall, civ3::map::remove_radar_tower, map_remove_radar_tower);
CIV3_NATIVE(thiscall, civ3::map::remove_outpost, map_remove_outpost);
CIV3_NATIVE(thiscall, civ3::buildings::add_airbase, player_add_airbase);
CIV3_NATIVE(thiscall, civ3::buildings::add_radar_tower, player_add_radar_tower);
CIV3_NATIVE(thiscall, civ3::buildings::add_outpost, player_add_outpost);
CIV3_NATIVE(thiscall, civ3::buildings::place_airbase, airfield_place);
CIV3_NATIVE(thiscall, civ3::buildings::place_outpost, outpost_place);
CIV3_NATIVE(thiscall, civ3::buildings::place_radar_tower, radar_tower_place);
CIV3_NATIVE(thiscall, civ3::buildings::place_victory_location, victory_location_place);
CIV3_NATIVE(thiscall, civ3::map::add_victory_location, map_add_victory_location);
CIV3_NATIVE(thiscall, civ3::map::change_tile_terrain, map_change_tile_terrain);
CIV3_NATIVE(thiscall, civ3::map::corner_base_terrains, map_corner_base_terrains);
CIV3_NATIVE(thiscall, civ3::tile::set_flags_by, tile_set_flags_by);
CIV3_NATIVE(thiscall, civ3::tile::terrain_flags, tile_terrain_flags);
CIV3_NATIVE(thiscall, civ3::tile::set_land_base, tile_set_land_base);
CIV3_NATIVE(thiscall, civ3::tile::set_water_base, tile_set_water_base);
CIV3_NATIVE(thiscall, civ3::tile::set_terrain, tile_set_terrain);
CIV3_NATIVE(thiscall, civ3::tile::upgrade, tile_upgrade);
CIV3_NATIVE(thiscall, civ3::tile::has_airfield, tile_has_airfield);
CIV3_NATIVE(thiscall, civ3::tile::has_camp, tile_has_camp);
CIV3_NATIVE(thiscall, civ3::tile::is_chokepoint, tile_is_chokepoint);
CIV3_NATIVE(thiscall, civ3::tile::stage, tile_stage);
CIV3_NATIVE(thiscall, civ3::tile::in_stage, tile_in_stage);
CIV3_NATIVE(thiscall, civ3::tile::set_stage, tile_set_stage);
CIV3_NATIVE(thiscall, civ3::tile::is_pine_forest, tile_is_pine_forest);
CIV3_NATIVE(thiscall, civ3::tile::has_fortress, tile_has_fortress);
CIV3_NATIVE(thiscall, civ3::tile::has_barricade, tile_has_barricade);
CIV3_NATIVE(thiscall, civ3::tile::has_goody_hut, tile_has_goody_hut);
CIV3_NATIVE(thiscall, civ3::tile::is_hills_or_mountains, tile_is_hills_or_mountains);
CIV3_NATIVE(thiscall, civ3::tile::has_irrigation, tile_has_irrigation);
CIV3_NATIVE(thiscall, civ3::tile::has_mine, tile_has_mine);
CIV3_NATIVE(thiscall, civ3::tile::has_outpost, tile_has_outpost);
CIV3_NATIVE(thiscall, civ3::tile::has_pollution, tile_has_pollution);
CIV3_NATIVE(thiscall, civ3::tile::has_craters, tile_has_craters);
CIV3_NATIVE(thiscall, civ3::tile::has_pollution_or_craters, tile_has_pollution_or_craters);
CIV3_NATIVE(thiscall, civ3::tile::has_river, tile_has_river);
CIV3_NATIVE(thiscall, civ3::tile::has_building, tile_has_building);
CIV3_NATIVE(thiscall, civ3::tile::has_feature_16, tile_has_feature_16);
CIV3_NATIVE(thiscall, civ3::tile::has_feature_15, tile_has_feature_15);
CIV3_NATIVE(thiscall, civ3::tile::is_snowcapped, tile_is_snowcapped);
CIV3_NATIVE(thiscall, civ3::tile::is_landmark, tile_is_landmark);
CIV3_NATIVE(thiscall, civ3::tile::set_landmark, tile_set_landmark);
CIV3_NATIVE(thiscall, civ3::tile::has_feature_19, tile_has_feature_19);
CIV3_NATIVE(thiscall, civ3::tile::has_radar, tile_has_radar);
CIV3_NATIVE(thiscall, civ3::tile::has_victory_location, tile_has_victory_location);
CIV3_NATIVE(thiscall, civ3::tile::is_water, tile_is_water);
CIV3_NATIVE(thiscall, civ3::tile::get_unknown_24, tile_get_unknown_24);
CIV3_NATIVE(thiscall, civ3::tile::get_rivers, tile_get_rivers);
CIV3_NATIVE(thiscall, civ3::tile::get_territory, tile_get_territory);
CIV3_NATIVE(thiscall, civ3::tile::get_art, tile_get_art);
CIV3_NATIVE(thiscall, civ3::tile::get_features, tile_get_features);
CIV3_NATIVE(thiscall, civ3::tile::get_barbarian_tribe, tile_get_barbarian_tribe);
CIV3_NATIVE(thiscall, civ3::tile::get_city, tile_get_city);
CIV3_NATIVE(thiscall, civ3::tile::get_landmass, tile_get_landmass);
CIV3_NATIVE(thiscall, civ3::tile::get_building, tile_get_building);
CIV3_NATIVE(thiscall, civ3::tile::get_victory_location, tile_get_victory_location);
CIV3_NATIVE(thiscall, civ3::tile::base_terrain, tile_base_terrain);
CIV3_NATIVE(thiscall, civ3::tile::terrain_type, tile_terrain_type);
CIV3_NATIVE(thiscall, civ3::tile::clear_rivers, tile_clear_rivers);
CIV3_NATIVE(thiscall, civ3::tile::remove_river, tile_remove_river);
CIV3_NATIVE(thiscall, civ3::tile::set_art, tile_set_art);
CIV3_NATIVE(thiscall, civ3::tile::set_barbarian_tribe, tile_set_barbarian_tribe);
CIV3_NATIVE(thiscall, civ3::tile::set_city, tile_set_city);
CIV3_NATIVE(thiscall, civ3::tile::set_landmass, tile_set_landmass);
CIV3_NATIVE(thiscall, civ3::tile::set_unknown_24, tile_set_unknown_24);
CIV3_NATIVE(thiscall, civ3::tile::add_rivers, tile_add_rivers);
CIV3_NATIVE(thiscall, civ3::tile::set_building, tile_set_building);
CIV3_NATIVE(thiscall, civ3::tile::get_unknown_34, tile_get_unknown_34);
CIV3_NATIVE(thiscall, civ3::tile::set_unknown_34, tile_set_unknown_34);
CIV3_NATIVE(thiscall, civ3::tile::set_unit, tile_set_unit);
CIV3_NATIVE(thiscall, civ3::tile::set_territory, tile_set_territory);
CIV3_NATIVE(thiscall, civ3::tile::set_victory_location, tile_set_victory_location);
CIV3_NATIVE(thiscall, civ3::tile::has_improvement, tile_has_improvement);
CIV3_NATIVE(thiscall, civ3::tile::terrain_rule_70, tile_terrain_rule_70);
CIV3_NATIVE(thiscall, civ3::tile::terrain_rule_74, tile_terrain_rule_74);
CIV3_NATIVE(thiscall, civ3::tile::add_improvement, tile_add_improvement);
CIV3_NATIVE(thiscall, civ3::tile::remove_improvement, tile_remove_improvement);
CIV3_NATIVE(thiscall, civ3::tile::scalar_deleting_destructor, tile_scalar_deleting_destructor);
CIV3_NATIVE(thiscall, civ3::tile::io_delete, tile_io_delete);
CIV3_NATIVE(thiscall, civ3::tile::destruct, tile_destruct);
CIV3_NATIVE(thiscall, civ3::tile::has_units, tile_has_units);
CIV3_NATIVE(thiscall, civ3::tile::mining_bonus, tile_mining_bonus);
CIV3_NATIVE(thiscall, civ3::tile::road_bonus, tile_road_bonus);
CIV3_NATIVE(thiscall, civ3::tile::resource_visible_to, tile_resource_visible_to);
CIV3_NATIVE(thiscall, civ3::tile::has_railroad, tile_has_railroad);
CIV3_NATIVE(thiscall, civ3::tile::has_road, tile_has_road);
CIV3_NATIVE(thiscall, civ3::tile::get_overlays, tile_get_overlays);
CIV3_NATIVE(thiscall, civ3::tile::city_owner, tile_city_owner);
CIV3_NATIVE(thiscall, civ3::tile::building_owner, tile_building_owner);
CIV3_NATIVE(thiscall, civ3::tile::set_terrain_at, tile_set_terrain_at);
CIV3_NATIVE(thiscall, civ3::tile::clear_flags, tile_clear_flags);
CIV3_NATIVE(thiscall, civ3::tile::set_flags, tile_set_flags);
CIV3_NATIVE(thiscall, civ3::tile::set_resource, tile_set_resource);
CIV3_NATIVE(thiscall, civ3::tile::reset, tile_reset);
CIV3_NATIVE(thiscall, civ3::tile::base::destruct, tile_base_destruct);
CIV3_NATIVE(thiscall, civ3::tile::base::scalar_deleting_destructor, tile_base_scalar_deleting_destructor);
CIV3_NATIVE(thiscall, civ3::tile::base::has_railroad, tile_base_has_railroad);
CIV3_NATIVE(thiscall, civ3::tile::base::has_road, tile_base_has_road);
CIV3_NATIVE(thiscall, civ3::tile::base::get_overlays, tile_base_get_overlays);
CIV3_NATIVE(thiscall, civ3::tile::base::clear_flags, tile_base_clear_flags);
CIV3_NATIVE(thiscall, civ3::tile::base::set_flags, tile_base_set_flags);
CIV3_NATIVE(thiscall, civ3::tile::base::set_resource, method_set_dword_at_8);
CIV3_NATIVE(thiscall, civ3::tile::base::city_owner, tile_base_city_owner);
CIV3_NATIVE(thiscall, civ3::tile::base::building_owner, tile_base_building_owner);
CIV3_NATIVE(thiscall, civ3::tile::base::set_terrain_at, tile_base_set_terrain_at);
CIV3_NATIVE(thiscall, civ3::tile::base::reset, tile_base_reset);
CIV3_NATIVE(thiscall, civ3::tile::has_city, tile_has_city);
CIV3_NATIVE(thiscall, civ3::tile::has_colony, tile_has_colony);
CIV3_NATIVE(thiscall, civ3::tile::irrigation_bonus, tile_irrigation_bonus);
CIV3_NATIVE(thiscall, civ3::tile::movement_cost, tile_movement_cost);
CIV3_NATIVE(thiscall, civ3::tile::defence_bonus, tile_defence_bonus);
CIV3_NATIVE(thiscall, civ3::tile::base_food, tile_base_food);
CIV3_NATIVE(thiscall, civ3::tile::base_shields, tile_base_shields);
CIV3_NATIVE(thiscall, civ3::tile::base_commerce, tile_base_commerce);
CIV3_NATIVE(thiscall, civ3::tile::is_landmass_city, tile_is_landmass_city);
CIV3_NATIVE(thiscall, civ3::tile::has_road_for, tile_has_road_for);
