// The players' scan for an enemy near a tile (docs/re/players.md, "The enemy
// scan"), which the path search's movement cost calls for every tile it
// explores (#63).
//
// The two releases' code differs only in the registers it keeps its
// variables in, which its callees save in bytes that the tester compares: so
// this keeps the player, x, half of x and y where the original does, through
// the loop, and the other values it holds there at each call.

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

// The registers of the player, x and half of x (y is in esi in both): Steam's
// edi, ebp and bx, GOG's ebx, edi and bp.
constexpr uint32_t Cpu::*player_reg = civ3::release_is_gog ? &Cpu::ebx : &Cpu::edi;
constexpr uint32_t Cpu::*x_reg = civ3::release_is_gog ? &Cpu::edi : &Cpu::ebp;
constexpr uint32_t Cpu::*half_x_reg = civ3::release_is_gog ? &Cpu::ebp : &Cpu::ebx;

// The calls are below the saved registers and 0x1c bytes of locals, of which
// neighbor_offset writes the neighbour's offset, dx and dy.
constexpr uint32_t depth = 0x2c;
constexpr uint32_t dx_at = 0x14, dy_at = 0x10;
// What count_units_at takes for any unit kind.
constexpr uint32_t any = 0xFFFFFFFFu;
constexpr uint32_t barbarians = 0;

// The tile at (x, y), as tile_at computes its index: the original inlines it.
Tile tile(Cpu& c, const civ3::Map& map, uint32_t x, uint32_t y) {
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * y + ((x & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::direct_at<civ3::map::tile>(c, depth, map, static_cast<int32_t>(index));
}

// The landmass, from the call at `offset` in the original, whose return
// address later code reads where it is the last call.
int16_t landmass(Cpu& c, const Tile& t, uint32_t offset) {
	return static_cast<int16_t>(
		civ3::virtual_at(c, depth, t.addr, Tile::get_landmass, {}, civ3::entries::player_find_enemy_near + offset));
}

bool has_camp(Cpu& c, const Tile& t, uint32_t player) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::has_camp, {player})) != 0;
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
	const civ3::Holding ebx(c, &Cpu::ebx, c.ebx), esi(c, &Cpu::esi, c.esi), edi(c, &Cpu::edi, c.edi),
		ebp(c, &Cpu::ebp, c.ebp);
	// GOG's saved edi, which later code reads.
	if constexpr (civ3::release_is_gog) civ3::leave(c, -0x2c, c.edi);
	c.*player_reg = p.addr;
	if (found) rc::wr32(c.mem, found, 0);
	const int16_t home = landmass(c, tile(c, map, x, y), 0x4b);
	int32_t i = 1;
	for (; i < neighbours; ++i) {
		civ3::call_at(c, depth, civ3_neighbor_offset, {static_cast<uint32_t>(i), dx, dy});
		const uint32_t nx = c.*x_reg = static_cast<uint32_t>(
			civ3::direct_at<civ3::map::wrap_x>(c, depth, map, static_cast<int32_t>(x + rc::rd32(c.mem, dx))));
		const uint32_t ny = c.esi = static_cast<uint32_t>(
			civ3::direct_at<civ3::map::wrap_y>(c, depth, map, static_cast<int32_t>(y + rc::rd32(c.mem, dy))));
		if (static_cast<int32_t>(nx) < 0 || static_cast<int32_t>(nx) >= map.width() || static_cast<int32_t>(ny) < 0 ||
		    static_cast<int32_t>(ny) >= map.height())
			continue;
		c.*half_x_reg = (c.*half_x_reg & 0xFFFF0000u) | ((nx & 0xFFFF) >> 1);
		if (landmass(c, tile(c, map, nx, ny), 0xf8) != home) continue;
		const uint32_t id = static_cast<uint32_t>(p.id().get());
		const uint32_t bit = 1u << (id & 31);
		const bool human = game.human_players() & bit;
		if (human && !(tile(c, map, nx, ny).explored() & bit)) continue;
		uint32_t owner;
		bool in_sight = !human;
		if (human) {
			// The tile's sight, from tile_at's calls one below another, as the
			// original pushes their arguments without popping them between.
			const Tile t = tile(c, map, nx, ny);
			const uint32_t v0 = t.visible()[0];
			if constexpr (civ3::release_is_gog) c.ebx = v0;
			const auto x_at = static_cast<int32_t>(nx), y_at = static_cast<int32_t>(ny);
			const uint32_t v1 = civ3::direct_at<civ3::map::tile_at>(c, depth, x_at, y_at).visible()[1];
			const uint32_t v2 = civ3::direct_at<civ3::map::tile_at>(c, depth + 8, x_at, y_at).visible()[2];
			if constexpr (!civ3::release_is_gog) c.edi = v2;
			const uint32_t mask =
				v0 | v1 | v2 | civ3::direct_at<civ3::map::tile_at>(c, depth + 0x10, x_at, y_at).visible_too();
			in_sight = mask & bit;
			if (!in_sight && !civ3::release_is_gog) c.edi = mask;
		}
		if (in_sight) {
			c.*player_reg = p.addr;
			owner = civ3::call_at(c, depth, by_sight ? civ3_combat_occupier_at : civ3_occupier_at, {nx, ny, id, 1});
			if (owner == 0xFFFFFFFFu) continue;
		} else {
			owner = civ3::call_at(c, depth, civ3_city_owner_at, {nx, ny});
			if (owner == 0xFFFFFFFFu) owner = civ3::call_at(c, depth, civ3_building_owner_at, {nx, ny});
			if (owner == 0xFFFFFFFFu) {
				c.*player_reg = id;
				const bool camp = has_camp(c, tile(c, map, nx, ny), id);
				c.*player_reg = p.addr;
				if (!camp) continue;
				owner = barbarians;
			}
			c.*player_reg = p.addr;
		}
		if (owner == id) continue;
		if (at_war_only && !p.at_war()[owner]) continue;
		if (at_peace_only && p.at_war()[owner]) continue;
		if (!with_barbarians && owner == barbarians) continue;
		if (camps_need_units && owner == barbarians && has_camp(c, tile(c, map, nx, ny), barbarians) &&
		    static_cast<int32_t>(civ3::call_at(c, depth, civ3_count_units_at, {nx, ny, barbarians, any, any, any})) <= 1)
			continue;
		if (found) rc::wr32(c.mem, found, static_cast<uint32_t>(i));
		return (found & 0xFFFFFF00u) | 1;
	}
	// i, at the loop's end, or 1 if it never ran.
	return static_cast<uint32_t>(i) & 0xFFFFFF00u;
}
