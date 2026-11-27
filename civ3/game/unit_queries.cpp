// The units' queries (civ3/include/civ3/game/unit.h): their abilities, those
// of the units in an army, their moves, hit points, strengths and sight, and
// a unit type's move points. Where the original passes the address of a local
// (the walks' next slots, neighbor_offset's offsets), it stays where the
// original has it, and the calls are below it.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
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

namespace {
namespace source_literals {

CIV3_LITERAL(float_one_sixth, float, 0x1.5555560000000p-3f);

} // namespace source_literals
} // namespace

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using civ3::units::Stack;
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

UnitType type_of(int32_t type) {
	return civ3::the_scenario().unit_types()[static_cast<uint32_t>(type)];
}
int32_t road_rate() { return civ3::the_scenario().rules().road_movement_rate(); }
Unit unit(int32_t id) { return civ3::find_unit(civ3::the_unit_list(), id); }

// A player's race and its contact with another, as the original indexes
// them: from the first player's.
int32_t race_of(int32_t player) {
	return civ3::player(static_cast<uint32_t>(player)).race();
}
uint32_t contact_of(int32_t player, int32_t other) {
	return civ3::player(static_cast<uint32_t>(player)).contact()[static_cast<uint32_t>(other)];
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

bool type_has(int32_t type, uint32_t ability) {
	return civ3::biq::unit_type::has_ability(type_of(type), static_cast<int32_t>(ability));
}

bool unit_has(const Unit& u, uint32_t ability) {
	return civ3::units::has_ability(u, static_cast<int32_t>(ability));
}

// The units in an army: those on its tile whose container is its id. The
// tile is the one in_bounds lets through, as tile_at's (`tile_at`) or
// map_tile's; slot -1 for none.
template <class F> void each_in_army(const Unit& u, const Stack& s, bool tile_at, F&& f) {
	const Map map = civ3::the_map();
	const int32_t x = u.x(), y = u.y();
	if (!civ3::map::in_bounds(map, x, y)) return;
	const Tile t = tile_at ? civ3::map::tile_at(x, y)
	                       : civ3::map::tile(map, tile_index(map, x, y));
	for (int32_t slot = s.first(t); slot != -1; slot = s.after()) {
		const Unit other = unit(slot);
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
template <auto strength> int32_t army_strength(const Unit& u) {
	if (!unit_has(u, UnitType::army)) return -1;
	int32_t sum = -1, count = 0;
	civ3::storage_t<int32_t> s_storage{};
	const Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	each_in_army(u, s, false, [&](const Unit& other) {
		++count;
		const int32_t v = strength(other);
		sum = sum == -1 ? v : static_cast<int32_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(v));
	});
	return mean(sum, count);
}

// The escorters' vector: its slots, -1 for a free one.
uint32_t escorter_slots(const Unit& u) {
	return static_cast<uint32_t>(u.escorters().last().get().as<uint8_t>() - u.escorters().first().get().as<uint8_t>()) / 4;
}
int32_t escorter_at(const Unit& u, uint32_t k) { return u.escorters().first()[k]; }

} // namespace

namespace civ3::units {

bool has_ability(Unit u, int32_t ability) {
	const int32_t of_army = static_cast<uint32_t>(ability) != UnitType::army ? army_type(u) : no_type;
	if (type_has(u.type(), static_cast<uint32_t>(ability))) return true;
	return of_army != no_type && type_has(of_army, static_cast<uint32_t>(ability));
}

// The original reads the type's byte unchecked, and passes it on as it is
// for a unit outside an army.
uint8_t ignores_movement_cost(Unit u, int32_t terrain) {
	const int32_t of_army = army_type(u);
	const uint8_t own = type_of(u.type()).ignore_movement_cost()[static_cast<uint32_t>(terrain)];
	if (of_army == no_type) return own;
	return own || type_of(of_army).ignore_movement_cost()[static_cast<uint32_t>(terrain)];
}

// The units in the army are those that army_type's own test of the army
// ability finds the army through, but for the army itself. A unit off the
// map has none. The walk's next slot is a local 8 below the entry esp.
int32_t army_type(Unit u) {
	if (!unit_has(u, UnitType::army)) return no_type;
	const Map map = the_map();
	const int32_t x = u.x(), y = u.y();
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return no_type;
	const Tile t = map::tile(map, tile_index(map, x, y));
	civ3::storage_t<int32_t> s_storage{};
	const Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	int32_t type = no_type;
	for (int32_t slot = s.first(t); slot != -1; slot = s.after()) {
		const Unit other = unit(slot);
		if (!other || other == u) continue;
		const Unit container = unit(other.container());
		if (!container || !unit_has(container, UnitType::army) || container != u) continue;
		if (type == no_type) type = other.type();
		else if (type != other.type()) return no_type;
	}
	return type;
}

Unit containing_army(Unit u) {
	const Unit container = unit(u.container());
	if (container && type_has(container.type(), UnitType::army)) return container;
	return Unit::none();
}

int32_t escortee(Unit u) { return u.escortee(); }

// A slot's id that names no unit of the list does not count.
int32_t escorter_count(Unit u, bool here) {
	int32_t n = 0;
	if (!u.escorters().first().get()) return 0;
	for (uint32_t k = 0; k < escorter_slots(u); ++k) {
		const int32_t id = escorter_at(u, k);
		if (id == -1) continue;
		const Unit other = unit(id);
		if (!other) continue;
		if (!here || (u.x() == other.x() && u.y() == other.y())) ++n;
	}
	return n;
}

// Its callers read the upper half of ecx, which the original leaves at the
// vector's elements where it finds one.
int32_t next_escorter(Unit u, gaddr<int32_t> walk, bool first) {
	civ3::Local<int32_t> slot = civ3::deref(walk);
	if (first) slot = -1;
	if (u.escorters().first().get()) {
		for (uint32_t k = static_cast<uint32_t>(slot.get()) + 1; k < escorter_slots(u); ++k) {
			if (escorter_at(u, k) == -1) continue;
			slot = static_cast<int32_t>(k);
			return escorter_at(u, k);
		}
	}
	slot = -1;
	return -1;
}

bool has_escorter(Unit u, int32_t id) {
	if (!u.escorters().first().get()) return false;
	for (uint32_t k = 0; k < escorter_slots(u); ++k)
		if (escorter_at(u, k) == id) return true;
	return false;
}

// A tenth by `tenth`, rounded toward zero.
int32_t shield_cost(Unit u, bool tenth) {
	const int32_t cost = type_of(u.type()).shield_cost();
	return tenth ? cost / 10 : cost;
}

bool may_teleport(Unit u) {
	return u.container() == -1 && (type_of(u.type()).actions()[UnitType::special_actions] & teleport_action) != 0;
}

bool can_precision_strike(Unit u) {
	return players::knows_tech_with_flags(player(static_cast<uint32_t>(u.owner())), precision_strike_tech);
}

// The fewest is the first unit's and then each one's that is no more than
// the fewest so far, which the original asks again. An army without units
// has a move less than none. The walk's next slot is a local 4 below the
// entry esp (8 in the original's frame).
int32_t max_move_points(Unit u) {
	civ3::storage_t<int32_t> s_storage{};
	const Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	const auto by_type = [&] {
		return biq::unit_type::max_move_points(type_of(u.type()), u.owner().get());
	};
	if (!unit_has(u, UnitType::army)) return by_type();
	int32_t fewest = -1;
	each_in_army(u, s, false, [&](const Unit& other) {
		const auto moves = [&] { return max_move_points(other); };
		if (fewest == -1) {
			fewest = moves();
		} else if (fewest >= moves()) {
			fewest = moves();
		}
	});
	const int32_t moves = static_cast<int32_t>(static_cast<uint32_t>(fewest) + static_cast<uint32_t>(road_rate()));
	return moves == -1 ? by_type() : moves;
}

// An army's are the sum of its units', a unit's the base of its experience
// level's; either plus its type's bonus. The walk's next slot is a local 4
// below the entry esp (8 in the original's frame).
int32_t max_hit_points(Unit u) {
	int32_t hp = -1;
	if (unit_has(u, UnitType::army)) {
		civ3::storage_t<int32_t> s_storage{};
		const Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
		each_in_army(u, s, true, [&](const Unit& other) {
			const int32_t v = max_hit_points(other);
			hp = hp == -1 ? v : static_cast<int32_t>(static_cast<uint32_t>(hp) + static_cast<uint32_t>(v));
		});
	}
	if (hp == -1) {
		const auto levels = civ3::the_scenario().experience();
		hp = levels[static_cast<uint32_t>(u.experience().get())].base_hit_points();
	}
	const int32_t full =
		static_cast<int32_t>(static_cast<uint32_t>(hp) + static_cast<uint32_t>(type_of(u.type()).hit_point_bonus()));
	return full > 1 ? full : 1;
}

int32_t attack_strength(Unit u) {
	const int32_t mean = army_strength<attack_strength>(u);
	return mean != -1 ? mean : type_of(u.type()).attack();
}

// The halving is of the type's defence only, not of an army's mean.
int32_t defence_strength(Unit u) {
	const int32_t mean = army_strength<defence_strength>(u);
	if (mean != -1) return mean;
	const int32_t d = type_of(u.type()).defence();
	return u.unknown_1ed() && d > 1 ? d >> 1 : d;
}

// The original looks up the target's tile before the unit's for the
// landmasses; the look-ups change nothing, so the order doesn't matter.
bool can_see_tile(Unit u, int32_t x, int32_t y) {
	const Map map = the_map();
	const int32_t ux = u.x(), uy = u.y();
	const auto d = civ3::map::distance_sum(map, ux, uy, x, y);
	const UnitType type = type_of(u.type());
	if (type.unit_class() == UnitType::sea && (u.state() == fortified || u.state() == state_0f) && d <= 3) {
		const auto tile = [&](int32_t tx, int32_t ty) { return map::tile(map, tile_index(map, tx, ty)); };
		const auto landmass = [&](const Tile& t) { return static_cast<int16_t>(t.get_landmass()); };
		if (static_cast<uint8_t>(tile(x, y).is_water())) {
			if (landmass(tile(x, y)) == landmass(tile(ux, uy))) return true;
		}
	}
	if (d > 2) return false;
	const int32_t of_army = army_type(u);
	if (type_has(u.type(), UnitType::radar)) return true;
	if (of_army != no_type && type_has(of_army, UnitType::radar)) return true;
	const uint32_t sight = map::tile(map, tile_index(map, ux, uy)).sight_mask();
	const uint32_t n = static_cast<uint32_t>(civ3::map::neighbor_index(map, ux, uy, x, y, sight_tiles));
	return (sight & 1u << (n & 31)) != 0;
}

// The original keeps dx and dy, which neighbor_offset writes, at the top of
// its frame, below which it calls, and the walk's next slot in the slot of
// its last argument.
bool is_visible_to(Unit u, int32_t player, uint32_t unused) {
	civ3::storage_t<int32_t> s_storage = static_cast<int32_t>(unused);
	if (u.owner() == player) return true;
	const IdList units = the_unit_list();
	if (u.container() != -1) {
		const Unit container = find_unit(units, u.container());
		if (!container) return true;
		return is_visible_to(container, player, unused);
	}
	const auto detects = [&](const Unit& v, uint32_t ability, int32_t of_army) {
		if (of_army == no_type) return type_has(v.type(), ability);
		return type_has(v.type(), ability) || type_has(of_army, ability);
	};
	const int32_t of_army = army_type(u);
	if (!detects(u, UnitType::invisible, of_army)) return true;
	if (player == -1) return false;
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	const int32_t owner = u.owner();
	if (biq::game_setup::civ_alliance(setup, race_of(owner))) {
		const int32_t ours = biq::game_setup::civ_alliance(setup, race_of(owner));
		if (biq::game_setup::civ_alliance(setup, race_of(player)) == ours) return true;
	}
	if (contact_of(player, owner) & Player::military_map) return true;
	const Map map = the_map();
	const int32_t ux = u.x(), uy = u.y();
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	for (int32_t n = 1; n < sight_tiles; ++n) {
		map::neighbor_offset(n, dx.ptr(), dy.ptr());
		// Wrapped once, inline.
		int32_t x = plus(ux, dx.get()), y = plus(uy, dy.get());
		const int32_t w = map.width(), h = map.height();
		if (map.wrap_flags() & Map::wraps_x) x = wrapped(x, w);
		if (map.wrap_flags() & Map::wraps_y) y = wrapped(y, h);
		if (x < 0 || x >= w || y < 0 || y >= h || !map::in_bounds(map, x, y)) continue;
		const Tile t = map::tile(map, tile_index(map, x, y));
		for (int32_t slot = s.first(t); slot != -1; slot = s.after()) {
			const Unit other = find_unit(units, slot);
			if (!other || other.owner() != player) continue;
			const int32_t its_army = army_type(other);
			if (!detects(other, UnitType::detects_invisible, its_army)) continue;
			if (can_see_tile(other, ux, uy)) return true;
		}
	}
	return false;
}

// The outermost army it is in fights for it: its class, tile, orders and
// moves decide.
int32_t fortification_bonus(Unit u) {
	Unit outer = u;
	for (Unit a = containing_army(outer); a; a = containing_army(outer)) outer = a;
	if (type_of(outer.type()).unit_class() != UnitType::land) return 0;
	const Map map = the_map();
	const Tile t = map::tile(map, tile_index(map, outer.x(), outer.y()));
	if (static_cast<uint8_t>(t.is_water())) return 0;
	if (outer.state() != Unit::fortified) return 0;
	if (moves_left(outer) <= 0) return 0;
	return civ3::the_scenario().rules().fortification_defence_bonus();
}

int32_t moves_left(Unit u) {
	const int32_t used = u.moves_used();
	const auto v = static_cast<int32_t>(static_cast<uint32_t>(max_move_points(u)) - static_cast<uint32_t>(used));
	return v < 0 ? 0 : v > most_moves ? most_moves : v;
}

bool is_leader(Unit u) {
	const int32_t of_army = army_type(u);
	if (type_has(u.type(), UnitType::great_leader)) return true;
	return of_army != no_type && type_has(of_army, UnitType::great_leader);
}

bool is_at(Unit u, int32_t x, int32_t y) { return u.x() == x && u.y() == y; }

bool owner_on_military_map_of(Unit u, int32_t player) {
	return (contact_of(player, u.owner()) & Player::military_map) != 0;
}

bool can_move(Unit u) {
	if (!(the_game().human_players() & 1u << (player(static_cast<uint32_t>(u.owner().get())).id() & 31))) return false;
	if (u.automated() || u.state() != Unit::no_orders) return false;
	if (moves_left(u) == 0) return false;
	return !u.group_move();
}

// A unit that has lost hit points and not moved rests (status bit 0), and
// its moves are used up.
void skip_turn(Unit u) {
	if (u.damage() > 0 && u.moves_used() == 0) u.status() |= rests;
	u.moves_used() = max_move_points(u);
}

int32_t upgrade_type(Unit u) {
	const City city = map::city_at(u.x(), u.y());
	if (!city) return no_type;
	return civ3::cities::upgrade_type(city, u.type().get());
}

// The army: the unit, or the army it is in. Its units are those on the
// unit's tile whose container it is, and the sum of their strengths is a
// float of the original's, rounded to a float at each step. The walk's next
// slot is a local 0xc below the entry esp.
int32_t army_bonus(Unit u, bool defending) {
	Unit a = u;
	if (!unit_has(u, UnitType::army)) {
		const Unit container = unit(u.container());
		if (!container || !unit_has(container, UnitType::army)) return 0;
		a = unit(u.container());
	}
	if (!a) return 0;
	const Map map = the_map();
	const int32_t x = u.x(), y = u.y();
	if (!map::in_bounds(map, x, y)) return 0;
	civ3::storage_t<int32_t> s_storage{};
	const Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	const Tile t = map::tile(map, tile_index(map, x, y));
	float sum = 0;
	int32_t count = 0;
	for (int32_t slot = s.first(t); slot != -1; slot = s.after()) {
		const Unit v = unit(slot);
		if (!v || v.container() != a.id()) continue;
		++count;
		const int32_t strength =
			defending ? defence_strength(v) : attack_strength(v);
		sum = static_cast<float>(static_cast<double>(strength) + static_cast<double>(sum));
	}
	if (count == 0) return 0;
	return civ3::ftol(static_cast<double>(sum) * static_cast<double>(::source_literals::float_one_sixth.get()));
}

} // namespace civ3::units

namespace civ3::biq::unit_type {

// Each move it adds is the rule's move points, read again.
int32_t max_move_points(UnitType t, int32_t owner) {
	uint32_t moves = static_cast<uint32_t>(t.movement()) * static_cast<uint32_t>(road_rate());
	if (owner > 0 && t.unit_class() == UnitType::sea) {
		const Player p = civ3::player(static_cast<uint32_t>(owner));
		const civ3::City any(0);
		if (players::count_wonders_with_flag(p, uint32_t{Building::plus_one_ship_movement}, any) > 0)
			moves += static_cast<uint32_t>(road_rate());
		if (players::count_wonders_with_flag(p, uint32_t{Building::plus_two_ship_movement}, any) > 0)
			moves += 2 * static_cast<uint32_t>(road_rate());
		const Civilization civ =
			civ3::the_scenario().civilizations()[static_cast<uint32_t>(race_of(owner))];
		if (static_cast<uint8_t>(civ.has_trait(static_cast<int32_t>(Civilization::seafaring))))
			moves += static_cast<uint32_t>(road_rate());
	}
	return static_cast<int32_t>(moves);
}

} // namespace civ3::biq::unit_type

