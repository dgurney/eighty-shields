// The path finder (0x00a46958, its vtable 0x0066c8f8): not a path search
// (that is the trade network's, trade_net.h) but a search of the tiles
// around a place for a target, which the commands' checks of a bombard,
// an airdrop, an airlift, a strike and a rebase ask of it, of three kinds
// by the flags of `kinds`: a unit there, a city there, or the tile's
// overlays. Each finds what the player has explored, and answers a player:
// the unit's owner as the player sees it, the city's owner, or the tile's
// territory.
#pragma once

#include "civ3/game/unit.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct PathFinderLayout {
	vptr vtable;                       // 0x00
	int32_t unit;                      // 0x04, the searching unit's id
	int32_t range;                     // 0x08, the search's (2 * range + 1)^2 places around (x, y)
	int32_t x;                         // 0x0c
	int32_t y;                         // 0x10
	int32_t player;                    // 0x14, who searches: whose sight and treaties count
	int32_t ability;                   // 0x18, the units' ability of PathFinder::with_ability, 0 from the initializer, which nothing else writes
	uint32_t improvement_flags;        // 0x1c, the cities' improvements' flag of PathFinder::with_improvement
	uint32_t kinds;                    // 0x20, PathFinder::Kind
	uint32_t relations;                // 0x24, PathFinder::Relation: whose units and cities count
};
static_assert(offsetof(PathFinderLayout, unit) == 0x04);
static_assert(offsetof(PathFinderLayout, range) == 0x08);
static_assert(offsetof(PathFinderLayout, x) == 0x0c);
static_assert(offsetof(PathFinderLayout, y) == 0x10);
static_assert(offsetof(PathFinderLayout, player) == 0x14);
static_assert(offsetof(PathFinderLayout, ability) == 0x18);
static_assert(offsetof(PathFinderLayout, improvement_flags) == 0x1c);
static_assert(offsetof(PathFinderLayout, kinds) == 0x20);
static_assert(offsetof(PathFinderLayout, relations) == 0x24);
static_assert(sizeof(PathFinderLayout) == 0x28);

struct PathFinder : View<PathFinder, PathFinderLayout> {
	using View::View;
	CIV3_FIELDS(vtable, unit, range, x, y, player, ability, improvement_flags, kinds, relations)

	enum Kind : uint32_t {
		units = 1,                     // a unit (find_unit)
		cities = 2,                    // a city (find_city)
		tiles = 4,                     // a tile's overlays (find_tile)
		armed = 0x100,                 // units: with an attack, a defence, a bombard or a nuke's ability
		not_allied = 0x200,            // no ally's (treaty bit 4); for units, a tile with one the bombard may hit
		carriers = 0x400,              // units: that can carry the searching unit
		with_ability = 0x800,          // units: of `ability`
		with_improvement = 0x1000,     // cities: with an improvement of `improvement_flags`
		no_city = 0x2000,              // tiles: without a city
	};
	enum Relation : uint32_t {
		own = 1,                       // the player's own (else never its own)
		at_war = 2,                    // a player it is at war with
		at_peace = 4,                  // a player it is not at war with
	};
};

CIV3_GLOBAL(the_path_finder, path_finder, PathFinder);

namespace path_finder {

// The search: the fields set, then
// the units', the cities' and the tiles' searches its kinds ask for, in that
// order, the first that finds one answering; -1 for none.
int32_t find(rc::Cpu& c, PathFinder f, uint32_t kinds, int32_t x, int32_t y, int32_t player, int32_t unit,
             int32_t range, uint32_t relations, uint32_t overlays, bool known_only);
// Whether (x, y) is one of the (2 * range + 1)^2 places around (from_x,
// from_y), on the map, as the map wraps.
bool in_range(rc::Cpu& c, PathFinder f, int32_t from_x, int32_t from_y, int32_t x, int32_t y, int32_t range);
// The searches: of the units, the highest owner as the player sees one
// (units::owner_seen_by) of those that count, -1 for none; of the cities,
// the first one's owner; of the tiles, the first one's territory, whose
// overlays have a bit of `overlays`, as the player knows them (with
// `known_only`), else those or its features.
int32_t find_unit(rc::Cpu& c, PathFinder f);
int32_t find_city(rc::Cpu& c, PathFinder f);
int32_t find_tile(rc::Cpu& c, PathFinder f, uint32_t overlays, bool known_only);

} // namespace path_finder

namespace units {

// Whether a bombard may hit it: with a defence, and a land unit or a ship
// with more than a hit point left unless the bombard is lethal to its
// class.
bool bombard_may_hit(rc::Cpu& c, Unit u, bool lethal_land, bool lethal_sea);

} // namespace units

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::path_finder::find, path_finder_find);
CIV3_NATIVE(thiscall, civ3::path_finder::in_range, path_finder_in_range);
CIV3_NATIVE(thiscall, civ3::path_finder::find_unit, path_finder_find_unit);
CIV3_NATIVE(thiscall, civ3::path_finder::find_city, path_finder_find_city);
CIV3_NATIVE(thiscall, civ3::path_finder::find_tile, path_finder_find_tile);
CIV3_NATIVE(thiscall, civ3::units::bombard_may_hit, unit_bombard_may_hit);
