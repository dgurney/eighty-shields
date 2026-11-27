// Target search around a tile for bombard, airdrop, airlift, strike, and rebase (0x00a46958).
#pragma once

#include "civ3/game/unit.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct PathFinderLayout {
	vptr vtable;                       // 0x00
	int32_t unit;                      // 0x04, searching unit id
	int32_t range;                     // 0x08, searches (2 * range + 1)^2 tiles
	int32_t x;                         // 0x0c
	int32_t y;                         // 0x10
	int32_t player;                    // 0x14, searching player
	int32_t ability;                   // 0x18, required ability for PathFinder::with_ability
	uint32_t improvement_flags;        // 0x1c, required flags for PathFinder::with_improvement
	uint32_t kinds;                    // 0x20, PathFinder::Kind
	uint32_t relations;                // 0x24, PathFinder::Relation
};
struct PathFinder : View<PathFinder, PathFinderLayout> {
	using View::View;
	CIV3_FIELDS(vtable, unit, range, x, y, player, ability, improvement_flags, kinds, relations)

	enum Kind : uint32_t {
		units = 1,
		cities = 2,
		tiles = 4,
		armed = 0x100,                 // attack, defence, bombard, or nuke ability
		not_allied = 0x200,            // excludes allies; for units, checks bombard eligibility
		carriers = 0x400,              // units that can carry the searching unit
		with_ability = 0x800,
		with_improvement = 0x1000,
		no_city = 0x2000,
	};
	enum Relation : uint32_t {
		own = 1,
		at_war = 2,
		at_peace = 4,
	};
};

CIV3_GLOBAL(the_path_finder, path_finder, PathFinder);

namespace path_finder {

int32_t find(PathFinder f, uint32_t kinds, int32_t x, int32_t y, int32_t player, int32_t unit, int32_t range, uint32_t relations, uint32_t overlays, bool known_only);
bool in_range(PathFinder f, int32_t from_x, int32_t from_y, int32_t x, int32_t y, int32_t range);
int32_t find_unit(PathFinder f);
int32_t find_city(PathFinder f);
int32_t find_tile(PathFinder f, uint32_t overlays, bool known_only);

} // namespace path_finder

namespace units {

bool bombard_may_hit(Unit u, bool lethal_land, bool lethal_sea);

} // namespace units

} // namespace civ3
