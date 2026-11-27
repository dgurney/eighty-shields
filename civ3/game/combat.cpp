// The battle's choice of defender, its odds, whether the screen shows it and
// its set-up (civ3/include/civ3/game/fighter.h).
// The originals ask some queries twice over, and some whose results they
// drop (a unit's hit points, its army's fortification); those read and
// write nothing, so they are asked once or not at all.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"

#include <algorithm>
#include <cstdint>
#include <array>

namespace {

using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr int32_t barbarians = 0;
// The wonder flag of the Great Wall, which doubles the defence against
// barbarians.
constexpr uint32_t against_barbarians = 4;
// The unit's status bits: its attack this turn, and one
// that keeps a bombarder from the defensive bombard [what: not known].
constexpr uint32_t attacked = 0x04, status_40 = 0x40;
// The game's preferences: the battles of a unit class shown, and those of
// the moves of the other players' units, friends' and enemies'.
constexpr uint32_t show_battles = 0x400, show_friendly_moves = 0x800000, show_enemy_moves = 0x1000000;
// The debug bits (Game::debug_bits) that a network game clears, and the
// one that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
// The contact bit that shows a player's units to another [guess].
constexpr uint32_t contact_sees_units = 6;
// The special action of a stealth attack (UnitType::actions[1], C3X's
// UCV_Stealth_Attack), which picks the weakest defender in a network game.
constexpr uint32_t stealth_attack = 0x10010000;
// The best strength the choice of the weakest defender starts from.
constexpr int32_t weakest_start = 1000;
constexpr int32_t most_hit_points = 9999;

UnitType type_of(const Unit& u) {
	return civ3::the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
}
int32_t class_of(const Unit& u) { return type_of(u).unit_class(); }

int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)); }
int32_t hit_points_left(const Unit& u) {
	return plus(civ3::units::max_hit_points(u), -u.damage());
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
// Both asked from `depth` below the entry esp, below the caller's kept
// locals.
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}
bool is_water(const Tile& t) {
	return static_cast<uint8_t>(t.is_water()) != 0;
}

// The bonus of a player's difficulty against barbarians, and the Great
// Wall's.
int32_t barbarian_bonus(int32_t player) {
	const int32_t level = civ3::player(static_cast<uint32_t>(player)).difficulty();
	int32_t bonus = civ3::the_scenario().difficulties()[static_cast<uint32_t>(level)]
	                    .barbarian_attack_bonus();
	const civ3::Player p = civ3::player(static_cast<uint32_t>(player));
	if (civ3::players::count_wonders_with_flag(p, against_barbarians, civ3::City{0}) > 0)
		bonus = plus(bonus, 100);
	return bonus;
}

uint32_t contact(int32_t player, int32_t other) {
	return civ3::player(static_cast<uint32_t>(player)).contact()[static_cast<uint32_t>(other)];
}
uint32_t preferences_for(int32_t unit_class) {
	return civ3::game::preferences_for(civ3::the_game(), unit_class);
}
// Whether the debug bits show everything, which a network game clears in
// the game first, each time the original asks.
bool reveals_all() {
	const civ3::Game game = civ3::the_game();
	if (civ3::net::is_multiplayer()) game.debug_bits() = game.debug_bits() & ~network_cleared;
	return (game.debug_bits() & reveal_all) != 0;
}
// Whether the screen player is shown the moves of a unit of the class.
bool moves_shown(int32_t screen, const Unit& u) {
	const auto enemy = static_cast<uint8_t>(
		static_cast<uint32_t>(civ3::players::is_enemy_unit(civ3::player(static_cast<uint32_t>(screen)), u)));
	return (preferences_for(class_of(u)) & (enemy ? show_enemy_moves : show_friendly_moves)) != 0;
}
bool in_contact(int32_t screen, const Unit& u) {
	return (contact(screen, u.owner()) >> contact_sees_units & 1) != 0;
}

bool has(Unit u, int32_t ability) { return civ3::units::has_ability(u, ability); }

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

// The walk of a tile's units for its defender, as both choices make it: of
// the units that can defend (x, y), each with a strength of its hit points
// (0 to 9999), its defence and its fortification's percentage, the one
// `prefer` takes over the best so far, from `start`; with `skip_zero`, none
// of strength 0. The walk's next slot is a local 0xc below the entry esp.
// The original despawns a unit with a defence and no hit
// points left for a network game, as fighter_can_defend does, which has
// refused it already.
template <class Prefer>
Unit walk_defenders(civ3::Fighter f, int32_t x, int32_t y, int32_t start, bool skip_zero, Prefer prefer) {
	const Map map = civ3::the_map();
	Unit best{0};
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return best;
	civ3::storage_t<int32_t> s_storage{};
	const civ3::units::Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	int32_t slot = s.first(civ3::map::tile(map, tile_index(map, x, y)));
	const civ3::IdList units = civ3::the_unit_list();
	int32_t best_strength = start;
	for (; slot != -1; slot = s.after()) {
		const Unit u = civ3::find_unit(units, slot);
		if (!u ||!civ3::fighter::can_defend(f, u, x, y)) continue;
		const int32_t left = plus(civ3::units::max_hit_points(u), -u.damage());
		const int32_t hit_points = left < 0 ? 0 : left > most_hit_points ? most_hit_points : left;
		const auto fortified = civ3::units::fortification_bonus(u);
		const int32_t strength =
			times(times(plus(fortified, 100), civ3::units::defence_strength(u)), hit_points) /
			100;
		if (skip_zero && strength == 0) continue;
		if (prefer(u, strength, best, best_strength)) {
			best_strength = strength;
			best = u;
		}
	}
	return best;
}

// The rest of a battle's set-up, once it has its units and places: whether
// each may retreat, which needs more moves than a road's and only one of
// them, the defender none into a city, and the screen's start of the battle
// where it shows it. `begin` is Fighter_begin's, which a network game's
// battle of a player's own units ends, which releases a defender that moves
// with the units it escorts, and which turns the screen to the tile.
void set_up(civ3::Fighter f, bool begin) {
	const Unit a = *f.attacker(), d = *f.defender();
	if (!d) return;
	if (begin && multiplayer() && a.owner() == d.owner()) return;
	if (begin && d.group_move()) civ3::units::leave_group(d);
	const auto rate = [&] { return civ3::the_scenario().rules().road_movement_rate(); };
	f.attacker_may_retreat() = civ3::units::max_move_points(a) > rate();
	f.defender_may_retreat() = civ3::units::max_move_points(d) > rate();
	if (f.attacker_may_retreat() && f.defender_may_retreat()) {
		f.attacker_may_retreat() = 0;
		f.defender_may_retreat() = 0;
	}
	if (f.defender_may_retreat() && civ3::tile::has_city(tile_there(f.defender_x(), f.defender_y())))
		f.defender_may_retreat() = 0;
	const bool shows = civ3::fighter::shows_battle(f, a, d, false);
	f.play_animations() = shows;
	if (!shows) return;
	civ3::the_animator().battle_shown() = civ3::the_animator().battle_shown() | 1;
	a.unknown_1dc() = 1;
	d.unknown_1dc() = 1;
	civ3::ui::animator_collect_units(civ3::the_animator());
	if (begin && !multiplayer())
		civ3::ui::main_screen_show_tile(civ3::the_main_screen(), f.defender_x().get(), f.defender_y().get());
	civ3::ui::animator_run(civ3::the_animator());
}

// The attacker, its place and the directions of a battle.
void set_attacker(civ3::Fighter f, const Unit& a, int32_t direction) {
	f.attack_direction() = direction;
	f.defence_direction() = ::civ3::source_literals::path_opposite.get()[static_cast<uint32_t>(direction)];
	f.attacker_x() = a.x();
	f.attacker_y() = a.y();
}

// An army carries nothing of its own here: its units are in it, not aboard.
int32_t carried(Unit u) {
	return has(u, UnitType::army) ? 0 : civ3::units::carried_count(u);
}

int32_t bombard_strength(Unit u) { return type_of(u).bombard_strength(); }

} // namespace

namespace civ3::fighter {

bool prefer_defender(Fighter, Unit u, int32_t strength, Unit best, int32_t best_strength, bool positive) {
	if (best && strength > 0) {
		const bool u_king = has(u, UnitType::king), best_king = has(best, UnitType::king);
		if (u_king != best_king) return best_king;
	}
	if (strength > best_strength) return true;
	if (strength == best_strength && strength == 0 && has(u, UnitType::king)) return true;
	if (!(positive ? best_strength > 0 : best_strength >= 0) || strength != best_strength) return false;
	if (!best) return true;
	const int32_t u_carried = carried(u), best_carried = carried(best);
	if (u_carried != best_carried) return u_carried < best_carried;
	const int32_t u_attack = units::attack_strength(u), best_attack = units::attack_strength(best);
	if (u_attack != best_attack) return u_attack < best_attack;
	const int32_t u_bombard = bombard_strength(u), best_bombard = bombard_strength(best);
	if (u_bombard != best_bombard) return u_bombard < best_bombard;
	return units::max_hit_points(u) < units::max_hit_points(best);
}

// The original asks the strengths of a tie again before it tests them.
bool prefer_attacker(Fighter, Unit u, int32_t strength, Unit best, int32_t best_strength, bool positive) {
	if (strength > best_strength) return true;
	if (!(positive ? best_strength > 0 : best_strength >= 0) || strength != best_strength) return false;
	if (!best) return true;
	if (units::defence_strength(u) < units::defence_strength(best)) return true;
	if (units::defence_strength(u) != units::defence_strength(best)) return false;
	const int32_t u_bombard = bombard_strength(u), best_bombard = bombard_strength(best);
	if (u_bombard != best_bombard) return u_bombard < best_bombard;
	return units::max_hit_points(u) < units::max_hit_points(best);
}

// The original asks whether the unit is a king again before its second
// test, and the attacks of a tie again.
bool prefer_weaker_defender(Fighter, Unit u, int32_t strength, Unit best, int32_t best_strength, bool positive) {
	if (best && strength > 0) {
		if (has(u, UnitType::king) && !has(best, UnitType::king)) return true;
		if (!has(u, UnitType::king) && has(best, UnitType::king)) return false;
	}
	if (strength < best_strength) return true;
	if (strength == best_strength && strength == 0 && has(u, UnitType::king)) return true;
	if (!(positive ? best_strength > 0 : best_strength >= 0) || strength != best_strength) return false;
	if (!best) return true;
	const int32_t u_carried = carried(u), best_carried = carried(best);
	if (u_carried != best_carried) return u_carried > best_carried;
	if (units::attack_strength(u) > units::attack_strength(best)) return true;
	if (units::attack_strength(u) != units::attack_strength(best)) return false;
	const int32_t u_bombard = bombard_strength(u), best_bombard = bombard_strength(best);
	if (u_bombard != best_bombard) return u_bombard > best_bombard;
	return units::max_hit_points(u) > units::max_hit_points(best);
}

int32_t odds(Fighter, Unit attacker, Unit defender, bool bombarding, bool ignore_bonuses) {
	const int32_t attack = bombarding ? bombard_strength(attacker) : units::attack_strength(attacker);
	const int32_t defence = units::defence_strength(defender);
	const int32_t x = defender.x(), y = defender.y();
	int32_t defence_bonus = 0;
	if (!ignore_bonuses) {
		const int32_t owner = bombarding ? -1 : defender.owner().get();
		const int32_t from_x = bombarding ? -1 : attacker.x().get(), from_y = bombarding ? -1 : attacker.y().get();
		const auto river = civ3::map::river_defence_bonus(from_x, from_y, x, y);
		defence_bonus = plus(river, map::building_defence_bonus_at(x, y, owner));
		int32_t fortified = 0;
		if (const Unit in = units::containing_army(defender)) {
			fortified = civ3::units::fortification_bonus(in);
		} else if (class_of(defender) == biq::UnitType::land && !is_water(map::tile_at(x, y)) &&
		           defender.state() == Unit::fortified &&
		           civ3::units::moves_left(defender) > 0) {
			fortified = civ3::the_scenario().rules().fortification_defence_bonus();
		}
		defence_bonus = plus(defence_bonus, fortified);
	}
	if (attacker.owner() == barbarians) defence_bonus = plus(defence_bonus, barbarian_bonus(defender.owner()));

	const uint32_t seen_by = static_cast<uint32_t>(attacker.owner().get());
	const Tile there = tile_there(x, y);
	int32_t attack_bonus = seen_by < 32 && (there.radar_cover() >> seen_by & 1) ? 25 : 0;
	if (defender.owner() == barbarians) attack_bonus = plus(attack_bonus, barbarian_bonus(attacker.owner()));
	if (has(attacker, UnitType::amphibious) && units::attack_strength(attacker) > 0 &&
	    (!(attacker.status() & attacked) || has(attacker, UnitType::blitz))) {
		const Tile to = tile_there(x, y), from = tile_there(attacker.x(), attacker.y());
		if (class_of(attacker) == biq::UnitType::land && !is_water(to) && is_water(from))
			attack_bonus = plus(attack_bonus, 25);
	}

	const int32_t attacker_total = plus(attack, units::army_bonus(attacker, false));
	const int32_t defender_total = plus(units::army_bonus(defender, true), defence);
	const int32_t defender_part = times(defender_total, plus(defence_bonus, 100));
	const int32_t total = plus(times(plus(attack_bonus, 100), attacker_total), defender_part);
	const int32_t scaled = static_cast<int32_t>(static_cast<uint32_t>(defender_part) << 10);
	if (total == 0 || (scaled == INT32_MIN && total == -1)) divide_error("fighter_odds");
	const int32_t chance = scaled / total;
	return chance < 1 ? 1 : chance > 0x3ff ? 0x3ff : chance;
}

bool can_defend(Fighter, Unit u, int32_t x, int32_t y) {
	if (units::containing_army(u)) return false;
	const int32_t unit_class = class_of(u);
	if (unit_class != biq::UnitType::sea && is_water(tile_there(x, y))) return false;
	if (unit_class == biq::UnitType::sea && !is_water(tile_there(x, y))) return false;
	if (unit_class == biq::UnitType::air) return false;
	// The rest of the fortification bonus of the odds, whose result the
	// original drops: the moves left of a fortified land unit, which ask the
	// civilization's traits through its vtable.
	if (unit_class == biq::UnitType::land && !is_water(tile_there(u.x(), u.y())) && u.state() == Unit::fortified)
		civ3::units::moves_left(u);
	if (units::defence_strength(u) != 0 && hit_points_left(u) <= 0) {
		net::despawn(the_mp_object(), u.id(), 0, 0, 0, 0, 0);
		return false;
	}
	return true;
}

// The walk's next slot is a local 4 below the entry esp (8 in the
// original's frame).
Unit defensive_bombarder(Fighter, Unit attacker, Unit defender) {
	const Unit none{0};
	if (units::defence_strength(attacker) <= 0) return none;
	const int32_t unit_class = class_of(attacker);
	if ((unit_class == biq::UnitType::land || unit_class == biq::UnitType::sea) && hit_points_left(attacker) <= 1)
		return none;
	const int32_t x = defender.x(), y = defender.y();
	civ3::storage_t<int32_t> s_storage{};
	const units::Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	int32_t slot = map::in_bounds(the_map(), x, y) ? s.first(map::tile_at(x, y)) : -1;
	const IdList units = the_unit_list();
	Unit best = none;
	int32_t strongest = 0;
	for (; slot != -1; slot = s.after()) {
		const Unit u = find_unit(units, slot);
		if (!u || u == defender) continue;
		if (units::containing_army(u) == defender) continue;
		const biq::UnitType t = type_of(u);
		if (t.unit_class() != unit_class || t.bombard_strength() <= 0) continue;
		if (units::has_ability(u, UnitType::cruise_missile) || (u.status() & status_40)) continue;
		if (t.bombard_strength() > strongest) {
			strongest = t.bombard_strength();
			best = u;
		}
	}
	return best;
}

bool shows_battle(Fighter, Unit attacker, Unit defender, bool always) {
	const int32_t screen = civ3::the_main_screen().screen_player();
	const auto seen = [&]() {
		if (attacker.owner() == screen || defender.owner() == screen || reveals_all()) return true;
		if (moves_shown(screen, attacker)) {
			if (reveals_all() || players::sees_tile(player(static_cast<uint32_t>(screen)), attacker.x(), attacker.y()) ||
			    in_contact(screen, attacker))
				return true;
		}
		if (!moves_shown(screen, defender)) return false;
		if (reveals_all()) return true;
		const Tile t = map::tile_at(defender.x(), defender.y());
		const uint32_t sight = t.visible()[0] | t.visible()[1] | t.visible()[2] | t.visible_by_recon();
		const uint32_t id = civ3::player(static_cast<uint32_t>(screen)).id();
		return (sight & 1u << (id & 31)) != 0 || in_contact(screen, defender);
	};
	if (!always && !seen()) return false;
	bool shown = true;
	if (attacker && !(preferences_for(class_of(attacker)) & show_battles)) shown = false;
	if (defender && !(preferences_for(class_of(defender)) & show_battles)) return false;
	return shown;
}

Unit choose_defender(Fighter f, int32_t x, int32_t y) {
	return walk_defenders(f, x, y, 0, false, [&](Unit u, int32_t strength, Unit best, int32_t best_strength) {
		return prefer_defender(f, u, strength, best, best_strength, true);
	});
}

Unit bombard_defender(Fighter f, Unit attacker, int32_t x, int32_t y, int32_t observer, bool lethal_land, bool lethal_sea) {
	const Unit none{0};
	const City city = map::city_at(x, y);
	const UnitType type = type_of(attacker);
	std::array<int32_t, 3> classes;
	if (type.ai_strategies() & (1u << 5) || type.unit_class() == UnitType::sea)
		classes = {1, 2, 0};
	else if (type.unit_class() == UnitType::land)
		classes = is_water(tile_there(x, y)) ? std::array<int32_t, 3>{1, -1, -1}
		                                           : std::array<int32_t, 3>{0, -1, -1};
	else if (type.unit_class() == UnitType::air)
		classes = {2, 1, 0};
	else
		return none;
	civ3::storage_t<int32_t> stack_storage{};
	const units::Stack stack{civ3::local_view<int32_t>(stack_storage).ptr()};
	for (const int32_t unit_class : classes) {
		if (unit_class == -1) return none;
		Unit best = none;
		int32_t best_strength = 0;
		int32_t slot = map::in_bounds(the_map(), x, y)
		                   ? stack.first(map::tile_at(x, y)) : -1;
		for (; slot != -1; slot = stack.after()) {
			const Unit u = find_unit(the_unit_list(), slot);
			if (!u || units::containing_army(u) ||
			    units::defence_strength(u) <= 0) continue;
			const int32_t kind = class_of(u);
			const int32_t hp = std::clamp(plus(units::max_hit_points(u), -u.damage()), 0, 9999);
			if ((kind == UnitType::land && !lethal_land && hp < 2) ||
			    (kind == UnitType::sea && !lethal_sea && hp < 2)) continue;
			if (!units::is_visible_to(u, observer, 1) || kind != unit_class) continue;
			const bool water = is_water(tile_there(x, y));
			if ((kind != UnitType::sea && water) || (kind == UnitType::sea && !water && !city) ||
			    (kind == UnitType::air && !city)) continue;
			int32_t fortified = 0;
			if (const Unit army_unit = units::containing_army(u)) {
				fortified = civ3::units::fortification_bonus(army_unit);
			} else if (kind == UnitType::land && !is_water(tile_there(u.x(), u.y())) &&
			           u.state() == Unit::fortified &&
			           civ3::units::moves_left(u) > 0) {
				fortified = civ3::the_scenario().rules().fortification_defence_bonus();
			}
			const int32_t strength = times(times(units::defence_strength(u), plus(fortified, 100)), hp) / 100;
			if (prefer_defender(f, u, strength, best, best_strength, true)) {
				best = u;
				best_strength = strength;
			}
		}
		if (best) return best;
	}
	return none;
}

// The classes as bombard_defender's (0x004a36ca to 0x004a3724). Its one
// caller, fighter_bombard_tile (0x004a3e70), passes only aircraft. The
// walk's next slot is the unit's argument's.
int32_t air_bombard_targets(Fighter, Unit attacker, int32_t x, int32_t y) {
	civ3::storage_t<int32_t> stack_storage{};
	const UnitType type = type_of(attacker);
	const City city = map::city_at(x, y);
	const int32_t owner = attacker.owner();
	std::array<int32_t, 3> classes;
	if (type.ai_strategies() & (1u << 5) || type.unit_class() == UnitType::sea)
		classes = {1, 2, 0};
	else if (type.unit_class() == UnitType::land)
		classes = is_water(tile_there(x, y)) ? std::array<int32_t, 3>{1, -1, -1}
		                                           : std::array<int32_t, 3>{0, -1, -1};
	else if (type.unit_class() == UnitType::air)
		classes = {2, 1, 0};
	else
		return 0;
	const units::Stack stack{civ3::local_view<int32_t>(stack_storage).ptr()};
	int32_t count = 0;
	for (const int32_t unit_class : classes) {
		if (unit_class == -1) break;
		deref(stack.next) = 0;
		int32_t slot = map::in_bounds(the_map(), x, y)
		                   ? stack.first(map::tile_at(x, y)) : -1;
		for (; slot != -1; slot = stack.after()) {
			const Unit u = find_unit(the_unit_list(), slot);
			if (!u || units::containing_army(u) ||
			    units::defence_strength(u) <= 0) continue;
			const int32_t kind = class_of(u);
			if ((kind == UnitType::land || kind == UnitType::sea) &&
			    std::clamp(plus(units::max_hit_points(u), -u.damage()), 0, 9999) < 2) continue;
			if (!units::is_visible_to(u, owner, 1) || kind != unit_class) continue;
			const bool water = is_water(tile_there(x, y));
			if ((kind != UnitType::sea && water) || (kind == UnitType::sea && !water && !city) ||
			    (kind == UnitType::air && !city)) continue;
			++count;
		}
	}
	return count;
}

Unit choose_weakest_defender(Fighter f, int32_t x, int32_t y) {
	return walk_defenders(f, x, y, weakest_start, true, [&](Unit u, int32_t strength, Unit best, int32_t best_strength) {
		                      return prefer_weaker_defender(f, u, strength, best, best_strength, true);
	                      });
}

// The neighbour's offset goes to the slots of the attacker's (dy) and the
// direction's (dx) arguments, where the original's frame has them.
void begin(Fighter f, Unit attacker, int32_t direction, Unit candidate) {
	civ3::storage_t<int32_t> dy_storage{};
	int32_t direction_slot_storage = direction;
	set_attacker(f, attacker, direction);
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(direction_slot_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	map::neighbor_offset(direction, dx, dy);
	f.defender_x() = map::wrap_x(the_map(), plus(civ3::deref(dx), attacker.x()));
	f.defender_y() = map::wrap_y(the_map(), plus(attacker.y(), civ3::deref(dy)));
	f.attacker() = attacker;
	const int32_t x = f.defender_x(), y = f.defender_y();
	if (candidate && can_defend(f, candidate, x, y))
		f.defender() = candidate;
	else if ((type_of(attacker).actions()[1] & stealth_attack) && multiplayer())
		f.defender() = choose_weakest_defender(f, x, y);
	else
		f.defender() = choose_defender(f, x, y);
	set_up(f, true);
}

// The neighbour's offset goes to the slots of the attacker's (dy) and the
// direction's (dx) arguments, as in begin; the original inlines the map's
// wrapping of the place.
void begin_against(Fighter f, Unit attacker, Unit defender, int32_t direction) {
	civ3::storage_t<int32_t> dy_storage{};
	int32_t direction_slot_storage = direction;
	set_attacker(f, attacker, direction);
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(direction_slot_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	map::neighbor_offset(direction, dx, dy);
	f.defender_x() = map::wrap_x(the_map(), plus(civ3::deref(dx), attacker.x()));
	f.defender_y() = map::wrap_y(the_map(), plus(attacker.y(), civ3::deref(dy)));
	f.attacker() = attacker;
	f.defender() = defender;
	set_up(f, false);
}

} // namespace civ3::fighter

