// The units' queries (civ3/include/civ3/game/unit.h, docs/re/units.md, "The
// queries"): their abilities, those of the units in an army, their moves, hit
// points, strengths and sight, and a unit type's move points. The code is the
// same in both releases but for the frames and registers below.
//
// The game's date is copied from a stack temporary that nothing sets in full
// (docs/re/stack.md, "What the reads change"), and in the stack audit's runs
// it holds bytes of the frames of has_ability, max_move_points,
// max_hit_points (Steam's) and the unit type's max_move_points
// (tools/recomp/data/kept.json). So those write, as they return, what the
// original's frame holds there: the registers it saved, what it pushed and
// the return addresses of its calls. The queries call at the original's
// depths, so that these find their frames where the original's are, and set
// the callee-saved registers that these save as the original holds them at
// the call (Holding).

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <optional>

CIV3_RECOMPILED(map_distance_sum);
CIV3_RECOMPILED(map_neighbor_index);

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr int32_t no_type = -1;
constexpr uint32_t army = UnitType::army;
// The tiles around a unit that its tile's line of sight has a bit for, and
// those its sight looks at for a unit that detects the invisible: the tile
// and its first two rings.
constexpr int32_t sight_tiles = 25;
// The states of a sea unit that sees the water of its landmass farther
// (Unit::State): fortified and 0xf.
constexpr int32_t fortified = Unit::fortified, state_0f = 0x0f;

UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[static_cast<uint32_t>(type)];
}
int32_t road_rate(const Cpu& c) { return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_road_movement_rate); }
Unit unit(const Cpu& c, int32_t id) { return civ3::find_unit(civ3::the_unit_list(c), id); }

// A player's race and its contact with another, as the original indexes
// them: from the first player's.
constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
int32_t race_of(const Cpu& c, int32_t player) {
	return civ3::Field<int32_t>(c.mem, civ3::globals::players_race + static_cast<uint32_t>(player) * player_size);
}
uint32_t contact_of(const Cpu& c, int32_t player, int32_t other) {
	return civ3::Field<uint32_t>(c.mem, civ3::globals::players_contact + static_cast<uint32_t>(player) * player_size +
	                                        4 * static_cast<uint32_t>(other));
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}

// The callee-saved registers as the original holds them at a call into a
// function that saves them where the date reads them (above), and into
// those that call one: set for the call, then the caller's again. Those not
// given keep what the caller holds.
struct Holding {
	std::optional<uint32_t> ebx = {}, esi = {}, edi = {}, ebp = {};
};

template <class F> auto holding(Cpu& c, const Holding& h, F&& f) {
	const uint32_t ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	if (h.ebx) c.ebx = *h.ebx;
	if (h.esi) c.esi = *h.esi;
	if (h.edi) c.edi = *h.edi;
	if (h.ebp) c.ebp = *h.ebp;
	const auto r = f();
	c.ebx = ebx;
	c.esi = esi;
	c.edi = edi;
	c.ebp = ebp;
	return r;
}

// What the original's frame holds at `at` from the entry esp as it returns,
// and an offset that differs between the releases' frames.
void keep(Cpu& c, int32_t at, uint32_t v) { rc::wr32(c.mem, c.esp + static_cast<uint32_t>(at), v); }
consteval int32_t at(int32_t steam, int32_t gog) { return civ3::release_is_gog ? gog : steam; }

// A coordinate plus an offset, in 32 bits, and wrapped once around a size as
// the original inlines it.
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t wrapped(int32_t v, int32_t size) { return v < 0 ? plus(v, size) : v >= size ? plus(v, -size) : v; }

bool type_has(Cpu& c, uint32_t depth, int32_t type, uint32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), static_cast<int32_t>(ability));
}

// has_ability from a query, `depth` below its entry esp, with the ebx
// (Steam's) and edi that the original holds at the call: has_ability saves
// them where the date reads them.
bool has_ability_at(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability, uint32_t ebx, uint32_t edi) {
	return holding(c, {.ebx = ebx, .edi = edi}, [&] {
		return civ3::direct_at<civ3::units::has_ability>(c, depth, u, static_cast<int32_t>(ability));
	});
}

// A walk of the units on a tile as the original's: the first through the
// tile's get_unit and tile_units_get, with the walk's `next` a local of the
// frame at `next` (its address is passed), and the others as the original
// inlines tile_units_get. The calls are `depth` below the entry esp, the
// virtual one 4 lower: below tile_units_get's second argument, which the
// original pushes first.
struct Stack {
	Cpu& c;
	uint32_t next;

	int32_t first(const Tile& t, uint32_t depth) const {
		const auto slot = static_cast<int32_t>(civ3::virtual_at(c, depth + 4, t.addr, Tile::get_unit));
		return civ3::direct_at<civ3::tile_units::get>(c, depth, civ3::the_tile_units(c), slot,
		                                              civ3::gaddr<int32_t>(next));
	}
	int32_t after() const {
		return civ3::tile_units::get(c, civ3::the_tile_units(c), static_cast<int32_t>(rc::rd32(c.mem, next)),
		                             civ3::gaddr<int32_t>(next));
	}
};

// The units in an army: those on its tile whose container is its id. The
// tile is the one in_bounds lets through, as tile_at's (`tile_at`) or
// map_tile's; slot -1 for none.
template <class F> void each_in_army(Cpu& c, const Unit& u, const Stack& s, uint32_t depth, bool tile_at, F&& f) {
	const Map map = civ3::the_map(c);
	const int32_t x = u.x(), y = u.y();
	if (!civ3::direct_at<civ3::map::in_bounds>(c, depth, map, x, y)) return;
	const Tile t = tile_at ? civ3::direct_at<civ3::map::tile_at>(c, depth, x, y)
	                       : civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
	for (int32_t slot = s.first(t, depth); slot != -1; slot = s.after()) {
		const Unit other = unit(c, slot);
		if (other && other.container() == u.id()) f(other);
	}
}

// The mean of an army's units' strengths as the original rounds it: their
// sum plus half their count, divided by it, in 32 bits; -1 for a sum of -1,
// which is also that of no units.
int32_t mean(int32_t sum, int32_t count) {
	if (sum == -1) return -1;
	return static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(count / 2)) / count;
}

// attack_strength and defence_strength: an army's mean, or -1 for its type's.
template <auto strength> int32_t army_strength(Cpu& c, const Unit& u) {
	// GOG's walk pushes ebp in its loop, below which it asks the units.
	constexpr uint32_t depth = 24, nested = civ3::off(24, 28);
	const uint32_t edi = c.edi;
	if (!has_ability_at(c, depth, u, army, 0xFFFFFFFFu, edi)) return -1;
	int32_t sum = -1, count = 0;
	const Stack s{c, c.esp - civ3::off(8, 12)};
	each_in_army(c, u, s, depth, false, [&](const Unit& other) {
		++count;
		// Its has_ability saves edi: Steam's holds the army's id, GOG's
		// the count.
		const auto v = holding(c, {.edi = civ3::release_is_gog ? static_cast<uint32_t>(count)
		                                                         : static_cast<uint32_t>(u.id().get())},
		                       [&] { return civ3::direct_at<strength>(c, nested, other); });
		sum = sum == -1 ? v : static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(v));
	});
	return mean(sum, count);
}

} // namespace

namespace civ3::units {

// The original's frame holds as it returns: the ability pushed for the
// type's test, below its return address, and ebx and edi saved.
bool has_ability(rc::Cpu& c, Unit u, int32_t ability) {
	constexpr uint32_t depth = 12;
	const uint32_t ebx = c.ebx, edi = c.edi;
	int32_t of_army = no_type;
	if (static_cast<uint32_t>(ability) != army)
		of_army = holding(c, {.edi = static_cast<uint32_t>(ability)}, [&] { return direct_at<army_type>(c, depth, u); });
	bool has;
	uint32_t returned_to;
	if (of_army == no_type) {
		has = type_has(c, depth, u.type(), static_cast<uint32_t>(ability));
		returned_to = off(0x005cb4af, 0x005bc92f);
	} else if (type_has(c, depth, u.type(), static_cast<uint32_t>(ability))) {
		has = true;
		returned_to = off(0x005cb464, 0x005bc8e4);
	} else {
		has = type_has(c, depth, of_army, static_cast<uint32_t>(ability));
		returned_to = off(0x005cb47f, 0x005bc8ff);
	}
	keep(c, -0x14, returned_to);
	keep(c, -0x0c, edi);
	// Steam's date reads the top three bytes of the saved ebx.
	if constexpr (!release_is_gog)
		for (uint32_t k = 1; k < 4; ++k) rc::wr8(c.mem, c.esp - 4 + k, static_cast<uint8_t>(ebx >> 8 * k));
	return has;
}

// The original reads the type's byte unchecked, and passes it on as it is
// for a unit outside an army.
uint8_t ignores_movement_cost(rc::Cpu& c, Unit u, int32_t terrain) {
	const int32_t of_army = direct_at<army_type>(c, 4, u);
	const uint8_t own = type_of(c, u.type()).ignore_movement_cost()[static_cast<uint32_t>(terrain)];
	if (of_army == no_type) return own;
	return own || type_of(c, of_army).ignore_movement_cost()[static_cast<uint32_t>(terrain)];
}

// The units in the army are those that army_type's own test of the army
// ability finds the army through, but for the army itself. A unit off the
// map has none.
int32_t army_type(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 24;
	if (!has_ability_at(c, depth, u, army, c.ebx, c.edi)) return no_type;
	const Map map = the_map(c);
	const int32_t x = u.x(), y = u.y();
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return no_type;
	const Tile t = direct_at<map::tile>(c, depth, map, tile_index(map, x, y));
	const Stack s{c, c.esp - 8};
	int32_t type = no_type;
	for (int32_t slot = s.first(t, depth); slot != -1; slot = s.after()) {
		const Unit other = unit(c, slot);
		if (!other || other.addr == u.addr) continue;
		// Its army, as has_ability's test finds it: ebx holds the tiles'
		// units' slots in Steam, the army in GOG.
		const Unit container = unit(c, other.container());
		const uint32_t ebx = release_is_gog ? u.addr : the_tile_units(c).slots().get();
		if (!container || !has_ability_at(c, depth, container, army, ebx, other.addr) || container.addr != u.addr)
			continue;
		if (type == no_type) type = other.type();
		else if (type != other.type()) return no_type;
	}
	return type;
}

Unit containing_army(rc::Cpu& c, Unit u) {
	const Unit container = unit(c, u.container());
	if (container && type_has(c, 4, container.type(), army)) return container;
	return {c, 0};
}

int32_t escortee(rc::Cpu&, Unit u) { return u.escortee(); }

// The fewest is the first unit's and then each one's that is no more than
// the fewest so far, which the original asks again. An army without units
// has a move less than none. The original's frame holds as it returns, from
// its entry esp down: this, ebx and ebp saved; then for the army's walk esi
// and edi saved, and y, the walk's local or the last call's return address;
// or for the type's the owner, the type and the call's return address.
int32_t max_move_points(rc::Cpu& c, Unit u) {
	const uint32_t ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	// Steam's frame: this, ebx and ebp pushed, then esi and edi, its local
	// in this's slot. GOG's: two locals, then ebx and ebp, this in the upper
	// local.
	constexpr uint32_t depth = off(12, 16), walk_depth = off(20, 24);
	constexpr int32_t this_at = -4, ebx_at = at(-8, -12), ebp_at = at(-12, -16), esi_at = at(-16, -20),
	                  edi_at = at(-20, -24), last_at = at(-24, -28);
	const Stack s{c, c.esp - off(4, 8)};
	const auto by_type = [&] {
		const UnitType t = type_of(c, u.type());
		const int32_t moves = direct_at<biq::unit_type::max_move_points>(c, depth, t, u.owner().get());
		keep(c, last_at, off(0x005cd16d, 0x005be592));
		keep(c, ebp_at, ebp);
		keep(c, ebx_at, ebx);
		return moves;
	};
	if (!has_ability_at(c, depth, u, army, 0xFFFFFFFFu, edi)) {
		keep(c, this_at, u.addr);
		return by_type();
	}
	// The walk's local starts as this's slot.
	keep(c, this_at, u.addr);
	int32_t fewest = -1;
	uint32_t returned_to = 0;
	each_in_army(c, u, s, walk_depth, false, [&](const Unit& other) {
		const auto moves = [&](uint32_t to) {
			returned_to = to;
			return holding(c, {.ebx = static_cast<uint32_t>(fewest), .esi = other.addr,
			                   .edi = release_is_gog ? 0xFFFFFFFFu : static_cast<uint32_t>(u.y().get()),
			                   .ebp = u.addr},
			               [&] { return direct_at<max_move_points>(c, walk_depth, other); });
		};
		if (release_is_gog) {
			const int32_t m = moves(0x005be524);
			if (fewest == -1 || fewest >= m) fewest = fewest == -1 ? m : moves(0x005be533);
		} else if (fewest == -1) {
			fewest = moves(0x005cd0f0);
		} else if (fewest >= moves(0x005cd0e5)) {
			fewest = moves(0x005cd0f0);
		}
	});
	if (returned_to) keep(c, last_at, returned_to);
	const int32_t moves = static_cast<int32_t>(static_cast<uint32_t>(fewest) + static_cast<uint32_t>(road_rate(c)));
	if (moves == -1) return by_type();
	keep(c, edi_at, edi);
	keep(c, esi_at, esi);
	keep(c, ebp_at, ebp);
	keep(c, ebx_at, ebx);
	return moves;
}

// Steam's frame holds as it returns, from its entry esp down: this and ebx
// and ebp saved, which no run reads, then esi and edi saved, and below them
// 0x12 and the ability's return address, or for an army y and x, the walk's
// local and first slot, or the last call's return address.
int32_t max_hit_points(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 20;
	const uint32_t esi = c.esi, edi = c.edi;
	int32_t hp = -1;
	if (has_ability_at(c, depth, u, army, c.ebx, edi)) {
		const Stack s{c, c.esp - off(4, 8)};
		uint32_t returned_to = 0;
		each_in_army(c, u, s, depth, true, [&](const Unit& other) {
			// Its has_ability and Steam's frame save ebx, esi and edi as
			// the original's walk holds them.
			const Holding h = release_is_gog
			                      ? Holding{.edi = static_cast<uint32_t>(u.id().get())}
			                      : Holding{.ebx = static_cast<uint32_t>(u.id().get()), .esi = static_cast<uint32_t>(hp),
			                                .edi = the_tile_units(c).slots().get()};
			returned_to = hp == -1 ? 0x005cd224 : 0x005cd22d;
			const int32_t v = holding(c, h, [&] { return direct_at<max_hit_points>(c, depth, other); });
			hp = hp == -1 ? v : static_cast<int32_t>(static_cast<uint32_t>(hp) + static_cast<uint32_t>(v));
		});
		if (!release_is_gog && returned_to) keep(c, -0x18, returned_to);
	} else if constexpr (!release_is_gog) {
		keep(c, -0x1c, 0x005cd191);
	}
	if constexpr (!release_is_gog) {
		keep(c, -0x14, edi);
		keep(c, -0x10, esi);
	}
	if (hp == -1) {
		const auto levels = Ptr<biq::Experience>(c.mem, globals::scenario_experience);
		hp = levels[static_cast<uint32_t>(u.experience().get())].base_hit_points();
	}
	const int32_t full =
		static_cast<int32_t>(static_cast<uint32_t>(hp) + static_cast<uint32_t>(type_of(c, u.type()).hit_point_bonus()));
	return full > 1 ? full : 1;
}

int32_t attack_strength(rc::Cpu& c, Unit u) {
	const int32_t mean = army_strength<attack_strength>(c, u);
	return mean != -1 ? mean : type_of(c, u.type()).attack();
}

// The halving is of the type's defence only, not of an army's mean.
int32_t defence_strength(rc::Cpu& c, Unit u) {
	const int32_t mean = army_strength<defence_strength>(c, u);
	if (mean != -1) return mean;
	const int32_t d = type_of(c, u.type()).defence();
	return u.unknown_1ed() && d > 1 ? d >> 1 : d;
}

// The original keeps what it compares in edi, which army_type's has_ability
// saves: the caller's, x halved in its low word for the sea unit's test, or
// the target's landmass (Steam's) or tile (GOG's) once it is water.
bool can_see_tile(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 16;
	const Map map = the_map(c);
	const int32_t ux = u.x(), uy = u.y();
	const auto d = static_cast<int32_t>(method_at(c, depth, civ3_map_distance_sum, map.addr,
	                                              {static_cast<uint32_t>(ux), static_cast<uint32_t>(uy),
	                                               static_cast<uint32_t>(x), static_cast<uint32_t>(y)}));
	const UnitType type = type_of(c, u.type());
	uint32_t edi = release_is_gog ? static_cast<uint32_t>(x) : c.edi;
	if (type.unit_class() == UnitType::sea && (u.state() == fortified || u.state() == state_0f) && d <= 3) {
		edi = (edi & 0xFFFF0000) | (static_cast<uint32_t>(x) & 0xFFFF) >> 1;
		const auto tile = [&](int32_t tx, int32_t ty) { return direct_at<map::tile>(c, depth, map, tile_index(map, tx, ty)); };
		const auto landmass = [&](const Tile& t) {
			return static_cast<int16_t>(virtual_at(c, depth, t.addr, Tile::get_landmass));
		};
		if (static_cast<uint8_t>(virtual_at(c, depth, tile(x, y).addr, Tile::is_water))) {
			int16_t there, here;
			if constexpr (release_is_gog) {
				const Tile target = tile(x, y);
				here = landmass(tile(ux, uy));
				there = landmass(target);
				edi = target.addr;
			} else {
				there = landmass(tile(x, y));
				here = landmass(tile(ux, uy));
				edi = static_cast<uint32_t>(static_cast<int32_t>(there));
			}
			if (there == here) return true;
		}
	}
	if (d > 2) return false;
	const int32_t of_army = holding(c, {.ebx = static_cast<uint32_t>(y), .edi = edi},
	                                [&] { return direct_at<army_type>(c, depth, u); });
	if (type_has(c, depth, u.type(), UnitType::radar)) return true;
	if (of_army != no_type && type_has(c, depth, of_army, UnitType::radar)) return true;
	const uint32_t sight = direct_at<map::tile>(c, depth, map, tile_index(map, ux, uy)).unknown_68();
	const uint32_t n = method_at(c, depth, civ3_map_neighbor_index, map.addr,
	                             {static_cast<uint32_t>(ux), static_cast<uint32_t>(uy), static_cast<uint32_t>(x),
	                              static_cast<uint32_t>(y), static_cast<uint32_t>(sight_tiles)});
	return (sight & 1u << (n & 31)) != 0;
}

// The original keeps the walk's local in the slot of its last argument, and
// dx and dy at the top of its frame. Its calls hold in ebx and edi, which
// army_type's has_ability saves and can_see_tile passes on: the player, then
// in the walk Steam y and the unit list's slots, GOG the tiles' units' slots,
// and the army's type for can_see_tile.
bool is_visible_to(rc::Cpu& c, Unit u, int32_t player, uint32_t unused) {
	constexpr uint32_t depth = off(32, 36);
	if (u.owner() == player) return true;
	const IdList units = the_unit_list(c);
	if (u.container() != -1) {
		const Unit container = find_unit(units, u.container());
		if (!container) return true;
		return direct_at<is_visible_to>(c, depth, container, player, unused);
	}
	const auto detects = [&](const Unit& v, uint32_t ability, int32_t of_army) {
		if (of_army == no_type) return type_has(c, depth, v.type(), ability);
		return type_has(c, depth, v.type(), ability) || type_has(c, depth, of_army, ability);
	};
	const int32_t of_army = holding(c, {.ebx = static_cast<uint32_t>(player)}, [&] { return direct_at<army_type>(c, depth, u); });
	if (!detects(u, UnitType::invisible, of_army)) return true;
	if (player == -1) return false;
	const biq::GameSetup setup(c, globals::game_setup);
	const int32_t owner = u.owner();
	if (direct_at<biq::game_setup::civ_alliance>(c, depth, setup, race_of(c, owner))) {
		const int32_t ours = direct_at<biq::game_setup::civ_alliance>(c, depth, setup, race_of(c, owner));
		if (direct_at<biq::game_setup::civ_alliance>(c, depth, setup, race_of(c, player)) == ours) return true;
	}
	if (contact_of(c, player, owner) & Player::military_map) return true;
	const Map map = the_map(c);
	const int32_t ux = u.x(), uy = u.y();
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	const Stack s{c, c.esp + 8};
	for (int32_t n = 1; n < sight_tiles; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		// Wrapped once, inline.
		int32_t x = plus(ux, static_cast<int32_t>(rc::rd32(c.mem, dx))), y = plus(uy, static_cast<int32_t>(rc::rd32(c.mem, dy)));
		const int32_t w = map.width(), h = map.height();
		if (map.wrap_flags() & Map::wraps_x) x = wrapped(x, w);
		if (map.wrap_flags() & Map::wraps_y) y = wrapped(y, h);
		if (x < 0 || x >= w || y < 0 || y >= h || !direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
		const Tile t = direct_at<map::tile>(c, depth, map, tile_index(map, x, y));
		for (int32_t slot = s.first(t, depth); slot != -1; slot = s.after()) {
			const Unit other = find_unit(units, slot);
			if (!other || other.owner() != player) continue;
			const uint32_t ebx = release_is_gog ? static_cast<uint32_t>(player) : static_cast<uint32_t>(uy);
			const uint32_t edi = release_is_gog ? the_tile_units(c).slots().get() : units.slots().get();
			const int32_t its_army =
				holding(c, {.ebx = ebx, .edi = edi}, [&] { return direct_at<army_type>(c, depth, other); });
			if (!detects(other, UnitType::detects_invisible, its_army)) continue;
			if (holding(c, {.edi = static_cast<uint32_t>(its_army)},
			            [&] { return direct_at<can_see_tile>(c, depth, other, ux, uy); }))
				return true;
		}
	}
	return false;
}

} // namespace civ3::units

namespace civ3::biq::unit_type {

// Each move it adds is the rule's move points, read again. The original's
// frame holds edi saved as it returns.
int32_t max_move_points(rc::Cpu& c, UnitType t, int32_t owner) {
	constexpr uint32_t depth = 12;
	const uint32_t edi = c.edi;
	uint32_t moves = static_cast<uint32_t>(t.movement()) * static_cast<uint32_t>(road_rate(c));
	if (owner > 0 && t.unit_class() == UnitType::sea) {
		const Player p = civ3::player(c, static_cast<uint32_t>(owner));
		const City any(c, 0);
		if (direct_at<players::count_wonders_with_flag>(c, depth, p, uint32_t{Building::plus_one_ship_movement}, any) > 0)
			moves += static_cast<uint32_t>(road_rate(c));
		if (direct_at<players::count_wonders_with_flag>(c, depth, p, uint32_t{Building::plus_two_ship_movement}, any) > 0)
			moves += 2 * static_cast<uint32_t>(road_rate(c));
		const Civilization civ =
			Ptr<Civilization>(c.mem, globals::scenario_civilizations)[static_cast<uint32_t>(race_of(c, owner))];
		if (static_cast<uint8_t>(virtual_at(c, depth, civ.addr, Civilization::has_trait, {Civilization::seafaring})))
			moves += static_cast<uint32_t>(road_rate(c));
	}
	keep(c, -4, edi);
	return static_cast<int32_t>(moves);
}

} // namespace civ3::biq::unit_type

CIV3_ADAPTER(unit_has_ability, civ3::units::has_ability);
CIV3_ADAPTER(unit_ignores_movement_cost, civ3::units::ignores_movement_cost);
CIV3_ADAPTER(unit_army_type, civ3::units::army_type);
CIV3_ADAPTER(unit_containing_army, civ3::units::containing_army);
CIV3_ADAPTER(unit_escortee, civ3::units::escortee);
CIV3_ADAPTER(unit_max_move_points, civ3::units::max_move_points);
CIV3_ADAPTER(unit_max_hit_points, civ3::units::max_hit_points);
CIV3_ADAPTER(unit_attack_strength, civ3::units::attack_strength);
CIV3_ADAPTER(unit_defence_strength, civ3::units::defence_strength);
CIV3_ADAPTER(unit_can_see_tile, civ3::units::can_see_tile);
CIV3_ADAPTER(unit_is_visible_to, civ3::units::is_visible_to);
CIV3_ADAPTER(unit_type_max_move_points, civ3::biq::unit_type::max_move_points);
