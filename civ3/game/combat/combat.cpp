// Defender selection, battle odds, visibility checks, and battle setup.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/guest/global.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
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
#include "civ3/game/state.h"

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

int32_t class_of(Unit* u) { return civ3::scenario::unit_type(u->type)->unit_class; }

int32_t hit_points_left(Unit* u) {
	return u->max_hit_points() - u->damage;
}

// The tile's index, as the original inlines tile_at's: unchecked.

// The bonus of a player's difficulty against barbarians, and the Great
// Wall's.
int32_t barbarian_bonus(int32_t player) {
	const int32_t level = civ3::player(static_cast<uint32_t>(player))->difficulty;
	int32_t bonus = civ3::the_scenario().difficulties[static_cast<uint32_t>(level)]
	                    .barbarian_attack_bonus;
	civ3::Player* p = civ3::player(static_cast<uint32_t>(player));
	if (p->count_wonders_with_flag(against_barbarians, nullptr) > 0)
		bonus = bonus + 100;
	return bonus;
}

uint32_t contact(int32_t player, int32_t other) {
	return civ3::player(static_cast<uint32_t>(player))->contact[other];
}
uint32_t preferences_for(int32_t unit_class) {
	return civ3::the_game().preferences_for(unit_class);
}
// Whether the debug bits show everything, which a network game clears in
// the game first, each time the original asks.
bool reveals_all() {
	civ3::Game* game = &civ3::the_game();
	if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~network_cleared;
	return (game->debug_bits & reveal_all) != 0;
}
// Whether the screen player is shown the moves of a unit of the class.
bool moves_shown(int32_t screen, Unit* u) {
	const auto enemy = static_cast<uint8_t>(
		static_cast<uint32_t>(civ3::player(static_cast<uint32_t>(screen))->is_enemy_unit(u)));
	return (preferences_for(class_of(u)) & (enemy ? show_enemy_moves : show_friendly_moves)) != 0;
}
bool in_contact(int32_t screen, Unit* u) {
	return (contact(screen, u->owner) >> contact_sees_units & 1) != 0;
}

bool has(Unit* u, int32_t ability) { return u->has_ability(ability); }

// Walk defenders at (x, y) and pick the best according to `prefer`.
template <class Prefer>
Unit* walk_defenders(civ3::Fighter* f, int32_t x, int32_t y, int32_t start, bool skip_zero, Prefer prefer) {
	Map* map = &civ3::the_map();
	Unit* best = nullptr;
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return best;
	int32_t s_storage{};
	const civ3::units::Stack s{&s_storage};
	int32_t slot = s.first(map->tile_at(x, y));
	civ3::IdList* units = &civ3::the_unit_list();
	int32_t best_strength = start;
	for (; slot != -1; slot = s.after()) {
		Unit* u = civ3::find_unit(units, slot);
		if (!u ||!f->can_defend(u, x, y)) continue;
		const int32_t left = u->max_hit_points() - u->damage;
		const int32_t hit_points = left < 0 ? 0 : left > most_hit_points ? most_hit_points : left;
		const auto fortified = u->fortification_bonus();
		const int32_t strength =
			((fortified + 100) * u->defence_strength() * hit_points) /
			100;
		if (skip_zero && strength == 0) continue;
		if (prefer(u, strength, best, best_strength)) {
			best_strength = strength;
			best = u;
		}
	}
	return best;
}

// Set retreat flags and start battle display; `begin` adds MP self-attack guard and camera pan.
void set_up(civ3::Fighter* f, bool begin) {
	Unit* a = f->attacker, *d = f->defender;
	if (!d) return;
	if (begin && civ3::net::is_multiplayer() && a->owner == d->owner) return;
	if (begin && d->group_move) d->leave_group();
	const auto rate = [&] { return civ3::the_scenario().rules.road_movement_rate; };
	f->attacker_may_retreat = a->max_move_points() > rate();
	f->defender_may_retreat = d->max_move_points() > rate();
	if (f->attacker_may_retreat && f->defender_may_retreat) {
		f->attacker_may_retreat = 0;
		f->defender_may_retreat = 0;
	}
	if (f->defender_may_retreat && civ3::map::tile_at(f->defender_x, f->defender_y)->has_city())
		f->defender_may_retreat = 0;
	const bool shows = f->shows_battle(a, d, false);
	f->play_animations = shows;
	if (!shows) return;
	civ3::game::the_interface().show_battle(true);
	a->unknown_1dc = 1;
	d->unknown_1dc = 1;
	civ3::game::the_interface().collect_units();
	if (begin && !civ3::net::is_multiplayer())
		civ3::game::the_interface().show_tile(f->defender_x, f->defender_y);
	civ3::game::the_interface().run_animations();
}

// The attacker, its place and the directions of a battle.
void set_attacker(civ3::Fighter* f, Unit* a, int32_t direction) {
	f->attack_direction = direction;
	f->defence_direction = ::civ3::source_literals::path_opposite.get()[static_cast<uint32_t>(direction)];
	f->attacker_x = a->x;
	f->attacker_y = a->y;
}

// An army carries nothing of its own here: its units are in it, not aboard.
int32_t carried(Unit* u) {
	return has(u, UnitType::army) ? 0 : u->carried_count();
}

int32_t bombard_strength(Unit* u) { return civ3::scenario::unit_type(u->type)->bombard_strength; }

} // namespace

bool civ3::Fighter::prefer_defender(Unit* u, int32_t strength, Unit* best, int32_t best_strength, bool positive) {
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
	const int32_t u_attack = u->attack_strength(), best_attack = best->attack_strength();
	if (u_attack != best_attack) return u_attack < best_attack;
	const int32_t u_bombard = bombard_strength(u), best_bombard = bombard_strength(best);
	if (u_bombard != best_bombard) return u_bombard < best_bombard;
	return u->max_hit_points() < best->max_hit_points();
}

// The original asks the strengths of a tie again before it tests them.
bool civ3::Fighter::prefer_attacker(Unit* u, int32_t strength, Unit* best, int32_t best_strength, bool positive) {
	if (strength > best_strength) return true;
	if (!(positive ? best_strength > 0 : best_strength >= 0) || strength != best_strength) return false;
	if (!best) return true;
	if (u->defence_strength() < best->defence_strength()) return true;
	if (u->defence_strength() != best->defence_strength()) return false;
	const int32_t u_bombard = bombard_strength(u), best_bombard = bombard_strength(best);
	if (u_bombard != best_bombard) return u_bombard < best_bombard;
	return u->max_hit_points() < best->max_hit_points();
}

// The original asks whether the unit is a king again before its second
// test, and the attacks of a tie again.
bool civ3::Fighter::prefer_weaker_defender(Unit* u, int32_t strength, Unit* best, int32_t best_strength, bool positive) {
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
	if (u->attack_strength() > best->attack_strength()) return true;
	if (u->attack_strength() != best->attack_strength()) return false;
	const int32_t u_bombard = bombard_strength(u), best_bombard = bombard_strength(best);
	if (u_bombard != best_bombard) return u_bombard > best_bombard;
	return u->max_hit_points() > best->max_hit_points();
}

int32_t civ3::Fighter::odds(Unit* attacker, Unit* defender, bool bombarding, bool ignore_bonuses) {
	const int32_t attack = bombarding ? bombard_strength(attacker) : attacker->attack_strength();
	const int32_t defence = defender->defence_strength();
	const int32_t x = defender->x, y = defender->y;
	int32_t defence_bonus = 0;
	if (!ignore_bonuses) {
		const int32_t owner = bombarding ? -1 : defender->owner;
		const int32_t from_x = bombarding ? -1 : attacker->x, from_y = bombarding ? -1 : attacker->y;
		const auto river = civ3::map::river_defence_bonus(from_x, from_y, x, y);
		defence_bonus = river + map::building_defence_bonus_at(x, y, owner);
		int32_t fortified = 0;
		if (Unit* in = defender->containing_army()) {
			fortified = in->fortification_bonus();
		} else if (class_of(defender) == biq::UnitType::land && !(map::tile_at(x, y)->is_water() != 0) &&
		           defender->state == Unit::fortified &&
		           defender->moves_left() > 0) {
			fortified = civ3::the_scenario().rules.fortification_defence_bonus;
		}
		defence_bonus = defence_bonus + fortified;
	}
	if (attacker->owner == barbarians) defence_bonus = defence_bonus + barbarian_bonus(defender->owner);

	const uint32_t seen_by = static_cast<uint32_t>(attacker->owner);
	Tile* there = civ3::map::tile_at(x, y);
	int32_t attack_bonus = seen_by < 32 && (there->radar_cover >> seen_by & 1) ? 25 : 0;
	if (defender->owner == barbarians) attack_bonus = attack_bonus + barbarian_bonus(attacker->owner);
	if (has(attacker, UnitType::amphibious) && attacker->attack_strength() > 0 &&
	    (!(attacker->status & attacked) || has(attacker, UnitType::blitz))) {
		Tile* to = civ3::map::tile_at(x, y), *from = civ3::map::tile_at(attacker->x, attacker->y);
		if (class_of(attacker) == biq::UnitType::land && !(to->is_water() != 0) && (from->is_water() != 0))
			attack_bonus = attack_bonus + 25;
	}

	const int32_t attacker_total = attack + attacker->army_bonus(false);
	const int32_t defender_total = defender->army_bonus(true) + defence;
	const int32_t defender_part = defender_total * (defence_bonus + 100);
	const int32_t total = (attack_bonus + 100) * attacker_total + defender_part;
	const int32_t scaled = static_cast<int32_t>(static_cast<uint32_t>(defender_part) << 10);
	if (total == 0 || (scaled == INT32_MIN && total == -1)) divide_error("Fighter::odds");
	const int32_t chance = scaled / total;
	return chance < 1 ? 1 : chance > 0x3ff ? 0x3ff : chance;
}

bool civ3::Fighter::can_defend(Unit* u, int32_t x, int32_t y) {
	if (u->containing_army()) return false;
	const int32_t unit_class = class_of(u);
	if (unit_class != biq::UnitType::sea && (civ3::map::tile_at(x, y)->is_water() != 0)) return false;
	if (unit_class == biq::UnitType::sea && !(civ3::map::tile_at(x, y)->is_water() != 0)) return false;
	if (unit_class == biq::UnitType::air) return false;
	// The rest of the fortification bonus of the odds, whose result the
	// original drops: the moves left of a fortified land unit, which ask the
	// civilization's traits through its vtable.
	if (unit_class == biq::UnitType::land && !(civ3::map::tile_at(u->x, u->y)->is_water() != 0) && u->state == Unit::fortified)
		u->moves_left();
	if (u->defence_strength() != 0 && hit_points_left(u) <= 0) {
		the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
		return false;
	}
	return true;
}

Unit* civ3::Fighter::defensive_bombarder(Unit* attacker, Unit* defender) {
	Unit* none{0};
	if (attacker->defence_strength() <= 0) return none;
	const int32_t unit_class = class_of(attacker);
	if ((unit_class == biq::UnitType::land || unit_class == biq::UnitType::sea) && hit_points_left(attacker) <= 1)
		return none;
	const int32_t x = defender->x, y = defender->y;
	int32_t s_storage{};
	const units::Stack s{&s_storage};
	int32_t slot = the_map().in_bounds(x, y) ? s.first(map::tile_at(x, y)) : -1;
	IdList* units = &the_unit_list();
	Unit* best = none;
	int32_t strongest = 0;
	for (; slot != -1; slot = s.after()) {
		Unit* u = find_unit(units, slot);
		if (!u || u == defender) continue;
		if (u->containing_army() == defender) continue;
		biq::UnitType* t = civ3::scenario::unit_type(u->type);
		if (t->unit_class != unit_class || t->bombard_strength <= 0) continue;
		if (u->has_ability(UnitType::cruise_missile) || (u->status & status_40)) continue;
		if (t->bombard_strength > strongest) {
			strongest = t->bombard_strength;
			best = u;
		}
	}
	return best;
}

bool civ3::Fighter::shows_battle(Unit* attacker, Unit* defender, bool always) {
	const int32_t screen = civ3::game::the_interface().screen_player();
	const auto seen = [&]() {
		if (attacker->owner == screen || defender->owner == screen || reveals_all()) return true;
		if (moves_shown(screen, attacker)) {
			if (reveals_all() || player(static_cast<uint32_t>(screen))->sees_tile(attacker->x, attacker->y) ||
			    in_contact(screen, attacker))
				return true;
		}
		if (!moves_shown(screen, defender)) return false;
		if (reveals_all()) return true;
		Tile* t = map::tile_at(defender->x, defender->y);
		const uint32_t sight = t->visible[0] | t->visible[1] | t->visible[2] | t->visible_by_recon;
		const uint32_t id = civ3::player(static_cast<uint32_t>(screen))->id;
		return (sight & 1u << (id & 31)) != 0 || in_contact(screen, defender);
	};
	if (!always && !seen()) return false;
	bool shown = true;
	if (attacker && !(preferences_for(class_of(attacker)) & show_battles)) shown = false;
	if (defender && !(preferences_for(class_of(defender)) & show_battles)) return false;
	return shown;
}

Unit* civ3::Fighter::choose_defender(int32_t x, int32_t y) {
	Fighter* f = this;
	return walk_defenders(f, x, y, 0, false, [&](Unit* u, int32_t strength, Unit* best, int32_t best_strength) {
		return f->prefer_defender(u, strength, best, best_strength, true);
	});
}

Unit* civ3::Fighter::bombard_defender(Unit* attacker, int32_t x, int32_t y, int32_t observer, bool lethal_land, bool lethal_sea) {
	Fighter* f = this;
	Unit* none{0};
	City* city = map::city_at(x, y);
	UnitType* type = civ3::scenario::unit_type(attacker->type);
	std::array<int32_t, 3> classes;
	if (type->ai_strategies & (1u << 5) || type->unit_class == UnitType::sea)
		classes = {1, 2, 0};
	else if (type->unit_class == UnitType::land)
		classes = (civ3::map::tile_at(x, y)->is_water() != 0) ? std::array<int32_t, 3>{1, -1, -1}
		                                           : std::array<int32_t, 3>{0, -1, -1};
	else if (type->unit_class == UnitType::air)
		classes = {2, 1, 0};
	else
		return none;
	int32_t stack_storage{};
	const units::Stack stack{&stack_storage};
	for (const int32_t unit_class : classes) {
		if (unit_class == -1) return none;
		Unit* best = none;
		int32_t best_strength = 0;
		int32_t slot = the_map().in_bounds(x, y)
		                   ? stack.first(map::tile_at(x, y)) : -1;
		for (; slot != -1; slot = stack.after()) {
			Unit* u = find_unit(&the_unit_list(), slot);
			if (!u || u->containing_army() ||
			    u->defence_strength() <= 0) continue;
			const int32_t kind = class_of(u);
			const int32_t hp = std::clamp(u->max_hit_points() - u->damage, 0, 9999);
			if ((kind == UnitType::land && !lethal_land && hp < 2) ||
			    (kind == UnitType::sea && !lethal_sea && hp < 2)) continue;
			if (!u->is_visible_to(observer, 1) || kind != unit_class) continue;
			const bool water = (civ3::map::tile_at(x, y)->is_water() != 0);
			if ((kind != UnitType::sea && water) || (kind == UnitType::sea && !water && !city) ||
			    (kind == UnitType::air && !city)) continue;
			int32_t fortified = 0;
			if (Unit* army_unit = u->containing_army()) {
				fortified = army_unit->fortification_bonus();
			} else if (kind == UnitType::land && !(civ3::map::tile_at(u->x, u->y)->is_water() != 0) &&
			           u->state == Unit::fortified &&
			           u->moves_left() > 0) {
				fortified = civ3::the_scenario().rules.fortification_defence_bonus;
			}
			const int32_t strength = (u->defence_strength() * (fortified + 100) * hp) / 100;
			if (f->prefer_defender(u, strength, best, best_strength, true)) {
				best = u;
				best_strength = strength;
			}
		}
		if (best) return best;
	}
	return none;
}

// 0x004a36ca
int32_t civ3::Fighter::air_bombard_targets(Unit* attacker, int32_t x, int32_t y) {
	int32_t stack_storage{};
	UnitType* type = civ3::scenario::unit_type(attacker->type);
	City* city = map::city_at(x, y);
	const int32_t owner = attacker->owner;
	std::array<int32_t, 3> classes;
	if (type->ai_strategies & (1u << 5) || type->unit_class == UnitType::sea)
		classes = {1, 2, 0};
	else if (type->unit_class == UnitType::land)
		classes = (civ3::map::tile_at(x, y)->is_water() != 0) ? std::array<int32_t, 3>{1, -1, -1}
		                                           : std::array<int32_t, 3>{0, -1, -1};
	else if (type->unit_class == UnitType::air)
		classes = {2, 1, 0};
	else
		return 0;
	const units::Stack stack{&stack_storage};
	int32_t count = 0;
	for (const int32_t unit_class : classes) {
		if (unit_class == -1) break;
		(*stack.next) = 0;
		int32_t slot = the_map().in_bounds(x, y)
		                   ? stack.first(map::tile_at(x, y)) : -1;
		for (; slot != -1; slot = stack.after()) {
			Unit* u = find_unit(&the_unit_list(), slot);
			if (!u || u->containing_army() ||
			    u->defence_strength() <= 0) continue;
			const int32_t kind = class_of(u);
			if ((kind == UnitType::land || kind == UnitType::sea) &&
			    std::clamp(u->max_hit_points() - u->damage, 0, 9999) < 2) continue;
			if (!u->is_visible_to(owner, 1) || kind != unit_class) continue;
			const bool water = (civ3::map::tile_at(x, y)->is_water() != 0);
			if ((kind != UnitType::sea && water) || (kind == UnitType::sea && !water && !city) ||
			    (kind == UnitType::air && !city)) continue;
			++count;
		}
	}
	return count;
}

Unit* civ3::Fighter::choose_weakest_defender(int32_t x, int32_t y) {
	Fighter* f = this;
	return walk_defenders(f, x, y, weakest_start, true, [&](Unit* u, int32_t strength, Unit* best, int32_t best_strength) {
		                      return f->prefer_weaker_defender(u, strength, best, best_strength, true);
	                      });
}

void civ3::Fighter::begin(Unit* attacker, int32_t direction, Unit* candidate) {
	Fighter* f = this;
	int32_t dy_storage{};
	int32_t direction_slot_storage = direction;
	set_attacker(f, attacker, direction);
	int32_t* const dx = &direction_slot_storage, *dy = &dy_storage;
	map::neighbor_offset(direction, dx, dy);
	f->defender_x = the_map().wrap_x((*dx) + attacker->x);
	f->defender_y = the_map().wrap_y(attacker->y + (*dy));
	f->attacker = attacker;
	const int32_t x = f->defender_x, y = f->defender_y;
	if (candidate && f->can_defend(candidate, x, y))
		f->defender = candidate;
	else if ((civ3::scenario::unit_type(attacker->type)->actions[1] & stealth_attack) && civ3::net::is_multiplayer())
		f->defender = f->choose_weakest_defender(x, y);
	else
		f->defender = f->choose_defender(x, y);
	set_up(f, true);
}

void civ3::Fighter::begin_against(Unit* attacker, Unit* defender, int32_t direction) {
	Fighter* f = this;
	int32_t dy_storage{};
	int32_t direction_slot_storage = direction;
	set_attacker(f, attacker, direction);
	int32_t* const dx = &direction_slot_storage, *dy = &dy_storage;
	map::neighbor_offset(direction, dx, dy);
	f->defender_x = the_map().wrap_x((*dx) + attacker->x);
	f->defender_y = the_map().wrap_y(attacker->y + (*dy));
	f->attacker = attacker;
	f->defender = defender;
	set_up(f, false);
}

