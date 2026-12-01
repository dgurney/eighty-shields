#pragma once

#include "civ3/game/map.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

// Tile queries for player 0 read the map directly. Other players may see remembered overlays.
// Changing flags or resources also updates yields for the local city.
namespace civ3 {

struct GameState;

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

	void reset_airlift();
	// The removals of the colonies, airbases, radar towers and outposts
	// (civ3/game/map_buildings.cpp): the tile's building and the building's
	// overlay bit off its tile, the game's and the owner's counts one less, its
	// slot of its list freed, and the owner's sight from it taken away where no
	// other building of its sees the tile; a colony's tile its road and railroad
	// where the owner lacks their worker jobs' techs; a radar tower's tiles
	// their radar cover where no other tower of the owner's covers them. With
	// `recompute`, the trade net recomputes the resources. A transfer gives an
	// airbase to another owner, or for player 0 removes it.
	void remove_colony(GameState&, bool recompute);
	void remove_airbase(GameState&, bool recompute);
	void transfer_airbase(GameState&, int32_t player);
	void remove_radar_tower(GameState&);
	void remove_outpost(GameState&);
	// A new colony's fields, and its tile's: roads and a railroad, no airfield,
	// radar tower or outpost; the trade net's resources recomputed with
	// `recompute`; the owner's sight of the 9 tiles around by its buildings.
	void place_colony(GameState&, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute);
	// A new airbase's, outpost's, radar tower's or victory location's fields
	// and its tile's overlay, and the owner's sight of the tiles around it by
	// its buildings: an airbase's 9 (and the trade net's resources with
	// `recompute`), an outpost's 9, 25 or 49 by its terrain, a radar tower's 25
	// with their radar cover. The victory location's alone: id, place and -1.
	void place_airbase(GameState&, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute);
	void place_outpost(GameState&, int32_t id, int32_t x, int32_t y, int32_t owner);
	void place_radar_tower(GameState&, int32_t id, int32_t x, int32_t y, int32_t owner);
	void place_victory_location(int32_t id, int32_t x, int32_t y);
};

struct VictoryLocation : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	VictoryLocation();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
};

struct RadarTower : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	RadarTower();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
};

struct Outpost : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	Outpost();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
};

struct Airfield : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	Airfield();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
};

struct Colony : MapBuilding {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	Colony();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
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

// The base's scalar deleting destructor.

} // namespace tile

} // namespace civ3

namespace civ3::game {

uint32_t tile_record_size(DataIO* io);
uint32_t tile_read(GameState&, DataIO* io, void* bytes);
uint32_t tile_write(DataIO* io, void* bytes);

} // namespace civ3::game
