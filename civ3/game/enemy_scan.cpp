// The players' scan for an enemy near a tile (docs/re/players.md, "The enemy
// scan"), which the path search's movement cost calls for every tile it
// explores (#63). The two releases' code differs only in the registers it
// keeps its variables in.

#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/override.h"

CIV3_RECOMPILED(neighbor_offset);
CIV3_RECOMPILED(city_owner_at);
CIV3_RECOMPILED(building_owner_at);
CIV3_RECOMPILED(combat_occupier_at);
CIV3_RECOMPILED(occupier_at);
CIV3_RECOMPILED(count_units_at);

namespace {

using civ3::Tile;
using rc::Cpu;

// dx and dy, which neighbor_offset writes, are in the frame, and the calls
// below them; but the queries of who occupies a tile and how many units are
// on it are at the original's depth, as the game's date reads later what
// their callees leave in their frames (the save class's,
// tools/recomp/data/kept.json).
constexpr uint32_t dx_at = 0x14, dy_at = 0x10, depth = dx_at, occupier_depth = 0x2c;
// What count_units_at takes for any unit kind.
constexpr uint32_t any = 0xFFFFFFFFu;
constexpr uint32_t barbarians = 0;

// The tile at (x, y), as tile_at computes its index: the original inlines it.
Tile tile(Cpu& c, const civ3::Map& map, uint32_t x, uint32_t y) {
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * y + ((x & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}

int16_t landmass(Cpu& c, const Tile& t) { return static_cast<int16_t>(civ3::call_virtual(c, t.addr, Tile::get_landmass)); }

bool has_camp(Cpu& c, const Tile& t, uint32_t player) {
	return static_cast<uint8_t>(civ3::call_virtual(c, t.addr, Tile::has_camp, {player})) != 0;
}

} // namespace

// find_enemy_near(x, y, by_sight, at_war_only, at_peace_only, barbarians,
// camps_need_units, neighbours, int* found): whether a tile of the first
// `neighbours` around (x, y) (in neighbor_offset's order, (x, y) itself not
// among them), on the same landmass, is held by a player other than this one
// that the flags let count, and its index in `found`. A human player sees
// only the tiles it has explored, and on those it does not see now only
// cities, buildings and barbarian camps; the others see every unit,
// `by_sight` as their combat would. A camp counts with `camps_need_units`
// only where more than one unit holds it. The result is in al; the rest of
// eax is what the original leaves there.
CIV3_THISCALL(player_find_enemy_near, 9) {
	const civ3::Player p(c, c.ecx);
	const uint32_t x = A(0), y = A(1);
	const bool by_sight = static_cast<uint8_t>(A(2)), at_war_only = static_cast<uint8_t>(A(3)),
	           at_peace_only = static_cast<uint8_t>(A(4)), with_barbarians = static_cast<uint8_t>(A(5)),
	           camps_need_units = static_cast<uint8_t>(A(6));
	const auto neighbours = static_cast<int32_t>(A(7));
	const uint32_t found = A(8);
	const uint32_t dx = c.esp - dx_at, dy = c.esp - dy_at;
	const civ3::Map map = civ3::the_map(c);
	const civ3::Game game = civ3::the_game(c);
	if (found) rc::wr32(c.mem, found, 0);
	const int16_t home = landmass(c, tile(c, map, x, y));
	int32_t i = 1;
	for (; i < neighbours; ++i) {
		civ3::call_at(c, depth, civ3_neighbor_offset, {static_cast<uint32_t>(i), dx, dy});
		const auto nx = static_cast<uint32_t>(
			civ3::direct_at<civ3::map::wrap_x>(c, depth, map, static_cast<int32_t>(x + rc::rd32(c.mem, dx))));
		const auto ny = static_cast<uint32_t>(
			civ3::direct_at<civ3::map::wrap_y>(c, depth, map, static_cast<int32_t>(y + rc::rd32(c.mem, dy))));
		if (static_cast<int32_t>(nx) < 0 || static_cast<int32_t>(nx) >= map.width() || static_cast<int32_t>(ny) < 0 ||
		    static_cast<int32_t>(ny) >= map.height())
			continue;
		if (landmass(c, tile(c, map, nx, ny)) != home) continue;
		const uint32_t id = static_cast<uint32_t>(p.id().get());
		const uint32_t bit = 1u << (id & 31);
		const bool human = game.human_players() & bit;
		if (human && !(tile(c, map, nx, ny).explored() & bit)) continue;
		uint32_t owner;
		bool in_sight = !human;
		if (human) {
			// The tile's sight, from tile_at's calls.
			const auto x_at = static_cast<int32_t>(nx), y_at = static_cast<int32_t>(ny);
			const uint32_t v0 = tile(c, map, nx, ny).visible()[0];
			const uint32_t v1 = civ3::direct<civ3::map::tile_at>(c, x_at, y_at).visible()[1];
			const uint32_t v2 = civ3::direct<civ3::map::tile_at>(c, x_at, y_at).visible()[2];
			in_sight = (v0 | v1 | v2 | civ3::direct<civ3::map::tile_at>(c, x_at, y_at).visible_too()) & bit;
		}
		if (in_sight) {
			owner = civ3::call_at(c, occupier_depth, by_sight ? civ3_combat_occupier_at : civ3_occupier_at,
			                      {nx, ny, id, 1});
			if (owner == 0xFFFFFFFFu) continue;
		} else {
			owner = civ3::call(c, civ3_city_owner_at, {nx, ny});
			if (owner == 0xFFFFFFFFu) owner = civ3::call(c, civ3_building_owner_at, {nx, ny});
			if (owner == 0xFFFFFFFFu) {
				if (!has_camp(c, tile(c, map, nx, ny), id)) continue;
				owner = barbarians;
			}
		}
		if (owner == id) continue;
		if (at_war_only && !p.at_war()[owner]) continue;
		if (at_peace_only && p.at_war()[owner]) continue;
		if (!with_barbarians && owner == barbarians) continue;
		if (camps_need_units && owner == barbarians && has_camp(c, tile(c, map, nx, ny), barbarians) &&
		    static_cast<int32_t>(civ3::call_at(c, occupier_depth, civ3_count_units_at,
		                                       {nx, ny, barbarians, any, any, any})) <= 1)
			continue;
		if (found) rc::wr32(c.mem, found, static_cast<uint32_t>(i));
		return (found & 0xFFFFFF00u) | 1;
	}
	// i, at the loop's end, or 1 if it never ran.
	return static_cast<uint32_t>(i) & 0xFFFFFF00u;
}
