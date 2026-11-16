// The units' queries (civ3/include/civ3/game/unit.h): their abilities, those
// of the units in an army, their moves, hit points, strengths and sight, and
// a unit type's move points. Where the original passes the address of a local
// (the walks' next slots, neighbor_offset's offsets), it stays where the
// original has it, and the calls are below it.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(map_distance_sum);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_HAND_WRITTEN(city_upgrade_type);

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using civ3::units::Stack;
using rc::Cpu;

constexpr int32_t no_type = -1;
// Its moves left are clamped to this.
constexpr int32_t most_moves = 9999;
// The status bit of a unit that rested a turn without moving.
constexpr uint32_t rests = 1;
// The tiles around a unit that its tile's line of sight has a bit for, and
// those its sight looks at for a unit that detects the invisible: the tile
// and its first two rings.
constexpr int32_t sight_tiles = 25;
// The states of a sea unit that sees the water of its landmass farther
// (Unit::State): fortified and 0xf.
constexpr int32_t fortified = Unit::fortified, state_0f = 0x0f;
// The special action that lets a unit teleport, and the tech flag of a
// precision strike.
constexpr uint32_t teleport_action = 1u << 15;
constexpr uint32_t precision_strike_tech = 0x80;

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

// A coordinate plus an offset, in 32 bits, and wrapped once around a size as
// the original inlines it.
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t wrapped(int32_t v, int32_t size) { return v < 0 ? plus(v, size) : v >= size ? plus(v, -size) : v; }

bool type_has(Cpu& c, uint32_t depth, int32_t type, uint32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), static_cast<int32_t>(ability));
}

bool unit_has(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	return civ3::direct_at<civ3::units::has_ability>(c, depth, u, static_cast<int32_t>(ability));
}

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
// The walk's next slot is a local 8 below the entry esp (12 in the
// original's frame).
template <auto strength> int32_t army_strength(Cpu& c, const Unit& u) {
	constexpr uint32_t depth = 8;
	if (!unit_has(c, depth, u, UnitType::army)) return -1;
	int32_t sum = -1, count = 0;
	const Stack s{c, c.esp - depth};
	each_in_army(c, u, s, depth, false, [&](const Unit& other) {
		++count;
		const int32_t v = civ3::direct_at<strength>(c, depth, other);
		sum = sum == -1 ? v : static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(v));
	});
	return mean(sum, count);
}

// The escorters' vector: its slots, -1 for a free one.
uint32_t escorter_slots(const Unit& u) {
	return static_cast<uint32_t>(u.escorters().last().get() - u.escorters().first().get()) / 4;
}
int32_t escorter_at(const Unit& u, uint32_t k) { return u.escorters().first()[k]; }

} // namespace

namespace civ3::units {

bool has_ability(rc::Cpu& c, Unit u, int32_t ability) {
	const int32_t of_army = static_cast<uint32_t>(ability) != UnitType::army ? direct<army_type>(c, u) : no_type;
	if (type_has(c, 0, u.type(), static_cast<uint32_t>(ability))) return true;
	return of_army != no_type && type_has(c, 0, of_army, static_cast<uint32_t>(ability));
}

// The original reads the type's byte unchecked, and passes it on as it is
// for a unit outside an army.
uint8_t ignores_movement_cost(rc::Cpu& c, Unit u, int32_t terrain) {
	const int32_t of_army = direct<army_type>(c, u);
	const uint8_t own = type_of(c, u.type()).ignore_movement_cost()[static_cast<uint32_t>(terrain)];
	if (of_army == no_type) return own;
	return own || type_of(c, of_army).ignore_movement_cost()[static_cast<uint32_t>(terrain)];
}

// The units in the army are those that army_type's own test of the army
// ability finds the army through, but for the army itself. A unit off the
// map has none. The walk's next slot is a local 8 below the entry esp.
int32_t army_type(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	if (!unit_has(c, depth, u, UnitType::army)) return no_type;
	const Map map = the_map(c);
	const int32_t x = u.x(), y = u.y();
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return no_type;
	const Tile t = direct_at<map::tile>(c, depth, map, tile_index(map, x, y));
	const Stack s{c, c.esp - depth};
	int32_t type = no_type;
	for (int32_t slot = s.first(t, depth); slot != -1; slot = s.after()) {
		const Unit other = unit(c, slot);
		if (!other || other.addr == u.addr) continue;
		const Unit container = unit(c, other.container());
		if (!container || !unit_has(c, depth, container, UnitType::army) || container.addr != u.addr) continue;
		if (type == no_type) type = other.type();
		else if (type != other.type()) return no_type;
	}
	return type;
}

Unit containing_army(rc::Cpu& c, Unit u) {
	const Unit container = unit(c, u.container());
	if (container && type_has(c, 0, container.type(), UnitType::army)) return container;
	return {c, 0};
}

int32_t escortee(rc::Cpu&, Unit u) { return u.escortee(); }

// A slot's id that names no unit of the list does not count.
int32_t escorter_count(rc::Cpu& c, Unit u, bool here) {
	int32_t n = 0;
	if (!u.escorters().first().get()) return 0;
	for (uint32_t k = 0; k < escorter_slots(u); ++k) {
		const int32_t id = escorter_at(u, k);
		if (id == -1) continue;
		const Unit other = unit(c, id);
		if (!other) continue;
		if (!here || (u.x() == other.x() && u.y() == other.y())) ++n;
	}
	return n;
}

// Its callers read the upper half of ecx, which the original leaves at the
// vector's elements where it finds one.
int32_t next_escorter(rc::Cpu& c, Unit u, gaddr<int32_t> walk, bool first) {
	Field<int32_t> slot(u.mem, walk.addr);
	if (first) slot = -1;
	if (u.escorters().first().get()) {
		for (uint32_t k = static_cast<uint32_t>(slot.get()) + 1; k < escorter_slots(u); ++k) {
			if (escorter_at(u, k) == -1) continue;
			slot = static_cast<int32_t>(k);
			c.ecx = u.escorters().first().get();
			return escorter_at(u, k);
		}
	}
	slot = -1;
	return -1;
}

bool has_escorter(rc::Cpu&, Unit u, int32_t id) {
	if (!u.escorters().first().get()) return false;
	for (uint32_t k = 0; k < escorter_slots(u); ++k)
		if (escorter_at(u, k) == id) return true;
	return false;
}

// A tenth by `tenth`, rounded toward zero.
int32_t shield_cost(rc::Cpu& c, Unit u, bool tenth) {
	const int32_t cost = type_of(c, u.type()).shield_cost();
	return tenth ? cost / 10 : cost;
}

bool may_teleport(rc::Cpu& c, Unit u) {
	return u.container() == -1 && (type_of(c, u.type()).actions()[UnitType::special_actions] & teleport_action) != 0;
}

bool can_precision_strike(rc::Cpu& c, Unit u) {
	return direct<players::knows_tech_with_flags>(c, player(c, static_cast<uint32_t>(u.owner())), precision_strike_tech);
}

// The fewest is the first unit's and then each one's that is no more than
// the fewest so far, which the original asks again. An army without units
// has a move less than none. The walk's next slot is a local 4 below the
// entry esp (8 in the original's frame).
int32_t max_move_points(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	const Stack s{c, c.esp - depth};
	const auto by_type = [&] {
		return direct_at<biq::unit_type::max_move_points>(c, depth, type_of(c, u.type()), u.owner().get());
	};
	if (!unit_has(c, depth, u, UnitType::army)) return by_type();
	int32_t fewest = -1;
	each_in_army(c, u, s, depth, false, [&](const Unit& other) {
		const auto moves = [&] { return direct_at<max_move_points>(c, depth, other); };
		if (fewest == -1) {
			fewest = moves();
		} else if (fewest >= moves()) {
			fewest = moves();
		}
	});
	const int32_t moves = static_cast<int32_t>(static_cast<uint32_t>(fewest) + static_cast<uint32_t>(road_rate(c)));
	return moves == -1 ? by_type() : moves;
}

// An army's are the sum of its units', a unit's the base of its experience
// level's; either plus its type's bonus. The walk's next slot is a local 4
// below the entry esp (8 in the original's frame).
int32_t max_hit_points(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	int32_t hp = -1;
	if (unit_has(c, depth, u, UnitType::army)) {
		const Stack s{c, c.esp - depth};
		each_in_army(c, u, s, depth, true, [&](const Unit& other) {
			const int32_t v = direct_at<max_hit_points>(c, depth, other);
			hp = hp == -1 ? v : static_cast<int32_t>(static_cast<uint32_t>(hp) + static_cast<uint32_t>(v));
		});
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

// The original looks up the target's tile before the unit's for the
// landmasses; the look-ups change nothing, so the order doesn't matter.
bool can_see_tile(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const int32_t ux = u.x(), uy = u.y();
	const auto d = static_cast<int32_t>(call_method(c, civ3_map_distance_sum, map.addr,
	                                                {static_cast<uint32_t>(ux), static_cast<uint32_t>(uy),
	                                                 static_cast<uint32_t>(x), static_cast<uint32_t>(y)}));
	const UnitType type = type_of(c, u.type());
	if (type.unit_class() == UnitType::sea && (u.state() == fortified || u.state() == state_0f) && d <= 3) {
		const auto tile = [&](int32_t tx, int32_t ty) { return direct<map::tile>(c, map, tile_index(map, tx, ty)); };
		const auto landmass = [&](const Tile& t) { return static_cast<int16_t>(call_virtual(c, t.addr, Tile::get_landmass)); };
		if (static_cast<uint8_t>(call_virtual(c, tile(x, y).addr, Tile::is_water))) {
			if (landmass(tile(x, y)) == landmass(tile(ux, uy))) return true;
		}
	}
	if (d > 2) return false;
	const int32_t of_army = direct<army_type>(c, u);
	if (type_has(c, 0, u.type(), UnitType::radar)) return true;
	if (of_army != no_type && type_has(c, 0, of_army, UnitType::radar)) return true;
	const uint32_t sight = direct<map::tile>(c, map, tile_index(map, ux, uy)).sight_mask();
	const uint32_t n = call_method(c, civ3_map_neighbor_index, map.addr,
	                               {static_cast<uint32_t>(ux), static_cast<uint32_t>(uy), static_cast<uint32_t>(x),
	                                static_cast<uint32_t>(y), static_cast<uint32_t>(sight_tiles)});
	return (sight & 1u << (n & 31)) != 0;
}

// The original keeps dx and dy, which neighbor_offset writes, at the top of
// its frame, below which it calls, and the walk's next slot in the slot of
// its last argument.
bool is_visible_to(rc::Cpu& c, Unit u, int32_t player, uint32_t unused) {
	constexpr uint32_t depth = 8;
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
	const int32_t of_army = direct_at<army_type>(c, depth, u);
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
			const int32_t its_army = direct_at<army_type>(c, depth, other);
			if (!detects(other, UnitType::detects_invisible, its_army)) continue;
			if (direct_at<can_see_tile>(c, depth, other, ux, uy)) return true;
		}
	}
	return false;
}

// The outermost army it is in fights for it: its class, tile, orders and
// moves decide.
int32_t fortification_bonus(rc::Cpu& c, Unit u) {
	Unit outer = u;
	for (Unit a = direct<containing_army>(c, outer); a; a = direct<containing_army>(c, outer)) outer = a;
	if (type_of(c, outer.type()).unit_class() != UnitType::land) return 0;
	const Map map = the_map(c);
	const Tile t = direct<map::tile>(c, map, tile_index(map, outer.x(), outer.y()));
	if (static_cast<uint8_t>(call_virtual(c, t.addr, Tile::is_water))) return 0;
	if (outer.state() != Unit::fortified) return 0;
	if (direct<moves_left>(c, outer) <= 0) return 0;
	return Field<int32_t>(c.mem, globals::scenario_fortification_defence_bonus);
}

int32_t moves_left(rc::Cpu& c, Unit u) {
	const int32_t used = u.moves_used();
	const auto v = static_cast<int32_t>(static_cast<uint32_t>(direct<max_move_points>(c, u)) - static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}

bool is_leader(rc::Cpu& c, Unit u) {
	const int32_t of_army = direct<army_type>(c, u);
	if (type_has(c, 0, u.type(), UnitType::great_leader)) return true;
	return of_army != no_type && type_has(c, 0, of_army, UnitType::great_leader);
}

bool is_at(rc::Cpu&, Unit u, int32_t x, int32_t y) { return u.x() == x && u.y() == y; }

bool owner_on_military_map_of(rc::Cpu& c, Unit u, int32_t player) {
	return (contact_of(c, player, u.owner()) & Player::military_map) != 0;
}

bool can_move(rc::Cpu& c, Unit u) {
	if (!(the_game(c).human_players() & 1u << (player(c, static_cast<uint32_t>(u.owner().get())).id() & 31))) return false;
	if (u.automated() || u.state() != Unit::no_orders) return false;
	if (direct<moves_left>(c, u) == 0) return false;
	return !u.group_move();
}

// A unit that has lost hit points and not moved rests (status bit 0), and
// its moves are used up.
void skip_turn(rc::Cpu& c, Unit u) {
	if (u.damage() > 0 && u.moves_used() == 0) u.status() |= rests;
	u.moves_used() = direct<max_move_points>(c, u);
}

int32_t upgrade_type(rc::Cpu& c, Unit u) {
	const City city = direct<map::city_at>(c, u.x(), u.y());
	if (!city) return no_type;
	return static_cast<int32_t>(call_method(c, civ3_city_upgrade_type, city.addr, {static_cast<uint32_t>(u.type().get())}));
}

// The army: the unit, or the army it is in. Its units are those on the
// unit's tile whose container it is, and the sum of their strengths is a
// float of the original's, rounded to a float at each step. The walk's next
// slot is a local 0xc below the entry esp.
int32_t army_bonus(rc::Cpu& c, Unit u, bool defending) {
	constexpr uint32_t depth = 0xc;
	Unit a = u;
	if (!unit_has(c, depth, u, UnitType::army)) {
		const Unit container = unit(c, u.container());
		if (!container || !unit_has(c, depth, container, UnitType::army)) return 0;
		a = unit(c, u.container());
	}
	if (!a) return 0;
	const Map map = the_map(c);
	const int32_t x = u.x(), y = u.y();
	if (!direct_at<map::in_bounds>(c, depth, map, x, y)) return 0;
	const Stack s{c, c.esp - depth};
	const Tile t = direct_at<map::tile>(c, depth, map, tile_index(map, x, y));
	float sum = 0;
	int32_t count = 0;
	for (int32_t slot = s.first(t, depth); slot != -1; slot = s.after()) {
		const Unit v = unit(c, slot);
		if (!v || v.container() != a.id()) continue;
		++count;
		const int32_t strength =
			defending ? direct_at<defence_strength>(c, depth, v) : direct_at<attack_strength>(c, depth, v);
		rc::fpush(c, static_cast<double>(strength));
		rc::farith(c, 0, static_cast<double>(sum), '+', false);
		sum = static_cast<float>(FST(0));
		rc::fpop(c);
	}
	if (count == 0) return 0;
	rc::fpush(c, static_cast<double>(sum));
	rc::farith(c, 0, rc::ldf32(c.mem, globals::float_one_sixth), '*', false);
	return static_cast<int32_t>(direct_at<crt::_ftol>(c, depth));
}

} // namespace civ3::units

namespace civ3::biq::unit_type {

// Each move it adds is the rule's move points, read again.
int32_t max_move_points(rc::Cpu& c, UnitType t, int32_t owner) {
	uint32_t moves = static_cast<uint32_t>(t.movement()) * static_cast<uint32_t>(road_rate(c));
	if (owner > 0 && t.unit_class() == UnitType::sea) {
		const Player p = civ3::player(c, static_cast<uint32_t>(owner));
		const civ3::City any(c, 0);
		if (direct<players::count_wonders_with_flag>(c, p, uint32_t{Building::plus_one_ship_movement}, any) > 0)
			moves += static_cast<uint32_t>(road_rate(c));
		if (direct<players::count_wonders_with_flag>(c, p, uint32_t{Building::plus_two_ship_movement}, any) > 0)
			moves += 2 * static_cast<uint32_t>(road_rate(c));
		const Civilization civ =
			Ptr<Civilization>(c.mem, globals::scenario_civilizations)[static_cast<uint32_t>(race_of(c, owner))];
		if (static_cast<uint8_t>(call_virtual(c, civ.addr, Civilization::has_trait, {Civilization::seafaring})))
			moves += static_cast<uint32_t>(road_rate(c));
	}
	return static_cast<int32_t>(moves);
}

} // namespace civ3::biq::unit_type

CIV3_ADAPTER(unit_has_ability, civ3::units::has_ability);
CIV3_ADAPTER(unit_ignores_movement_cost, civ3::units::ignores_movement_cost);
CIV3_ADAPTER(unit_army_type, civ3::units::army_type);
CIV3_ADAPTER(unit_containing_army, civ3::units::containing_army);
CIV3_ADAPTER(unit_escortee, civ3::units::escortee);
CIV3_ADAPTER(unit_escorter_count, civ3::units::escorter_count);
CIV3_ADAPTER(unit_next_escorter, civ3::units::next_escorter);
CIV3_ADAPTER(unit_has_escorter, civ3::units::has_escorter);
CIV3_ADAPTER(unit_shield_cost, civ3::units::shield_cost);
CIV3_ADAPTER(unit_may_teleport, civ3::units::may_teleport);
CIV3_ADAPTER(unit_can_precision_strike, civ3::units::can_precision_strike);
CIV3_ADAPTER(unit_max_move_points, civ3::units::max_move_points);
CIV3_ADAPTER(unit_max_hit_points, civ3::units::max_hit_points);
CIV3_ADAPTER(unit_attack_strength, civ3::units::attack_strength);
CIV3_ADAPTER(unit_defence_strength, civ3::units::defence_strength);
CIV3_ADAPTER(unit_can_see_tile, civ3::units::can_see_tile);
CIV3_ADAPTER(unit_is_visible_to, civ3::units::is_visible_to);
CIV3_ADAPTER(unit_army_bonus, civ3::units::army_bonus);
CIV3_ADAPTER(unit_fortification_bonus, civ3::units::fortification_bonus);
CIV3_ADAPTER(unit_moves_left, civ3::units::moves_left);
CIV3_ADAPTER(unit_is_leader, civ3::units::is_leader);
CIV3_ADAPTER(unit_is_at, civ3::units::is_at);
CIV3_ADAPTER(unit_owner_on_military_map_of, civ3::units::owner_on_military_map_of);
CIV3_ADAPTER(unit_can_move, civ3::units::can_move);
CIV3_ADAPTER(unit_skip_turn, civ3::units::skip_turn);
CIV3_ADAPTER(unit_upgrade_type, civ3::units::upgrade_type);
CIV3_ADAPTER(unit_type_max_move_points, civ3::biq::unit_type::max_move_points);
