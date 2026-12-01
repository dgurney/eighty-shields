// Defensive bombardment, army fighter selection, and unit retreat.

#include "civ3/game/interface.h"
#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/path_finder.h"
#include "civ3/game/source_literals.h"
#include "platform/timer.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/game/clamp.h"
#include "civ3/game/state.h"

#include <cstdint>

namespace {

using civ3::Unit;
using civ3::biq::UnitType;
// The status bit of a unit that has bombarded defensively this turn, which
// keeps it from another.
constexpr uint32_t bombarded = 0x40;
constexpr int32_t most_hit_points = 9999;
// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
// The path finder's flags of the retreat's check, and the neighbour index's
// ring (map_neighbor_index's last argument) [guess: what they mean].
constexpr uint32_t retreat_search = 0x101, neighbours = 9;

// A unit's hit points left, from 0 to 9999, and without the clamp.
int32_t hit_points_left(civ3::GameState& rules_state, Unit* u) {
	return u->max_hit_points(rules_state) - u->damage;
}

// The tile's index, as the original inlines tile_at's: unchecked.

// A unit's strength in the choice of an army's fighter: its attack times its
// hit points (none for a unit below 0), or its defence with the
// fortification bonus of the odds, times its hit points, over 100.
int32_t strength(civ3::GameState& rules_state, Unit* u, bool attacking) {
	const int32_t hp = hit_points_left(rules_state, u);
	if (attacking) return u->attack_strength(rules_state) * civ3::clamp_int(hp, 0, most_hit_points);
	int32_t fortified = 0;
	Unit* in(static_cast<Unit*>(civ3::id_list::object(&rules_state.unit_list, u->container)));
	if (in && in->has_ability(rules_state, UnitType::army)) {
		fortified = in->fortification_bonus(rules_state);
	} else if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::land && !(civ3::map::tile_at(rules_state, u->x, u->y)->is_water() != 0) &&
	           u->state == Unit::fortified &&
	           u->moves_left(rules_state) > 0) {
		fortified = rules_state.scenario.rules.fortification_defence_bonus;
	}
	const int32_t defence = u->defence_strength(rules_state);
	return (defence * (fortified + 100) * civ3::clamp_int(hp, 0, most_hit_points)) / 100;
}

// Whether a unit takes the place of the best so far, by the choice of a
// defender's rules (fighter_prefer_defender) or the attacker's.
bool prefers(civ3::GameState& rules_state, bool attacking, Unit* u, int32_t s, Unit* best, int32_t best_s) {
	if (attacking)
		return rules_state.scenario.fighter.prefer_attacker(rules_state, u, s, best, best_s, true);
	return rules_state.scenario.fighter.prefer_defender(rules_state, u, s, best, best_s, true);
}

// Whether the screen player sees a place, or the debug bits show
// everything, which a network game clears in the game first.
bool screen_sees(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	const int32_t screen = civ3::game::the_interface().screen_player();
	civ3::Game* game = &rules_state.game;
	if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~network_cleared;
	if (game->debug_bits & reveal_all) return true;
	if (civ3::player(rules_state, static_cast<uint32_t>(screen))->sees_tile(rules_state, u->x, u->y)) return true;
	if (u->owner_on_military_map_of(rules_state, screen))
		return true;
	// The first of the tile's bits by its index, unchecked, the others by
	// tile_at, which gives the dummy tile off the map.
	const int32_t now = civ3::game::the_interface().screen_player();
	const uint32_t first = civ3::map::tile_at(rules_state, x, y)->visible[0];
	civ3::Tile* t = civ3::map::tile_at(rules_state, x, y);
	const uint32_t id = civ3::player(rules_state, static_cast<uint32_t>(now))->id;
	return ((first | t->visible[1] | t->visible[2] | t->visible_by_recon) & 1u << (id & 31)) != 0;
}

} // namespace

void civ3::Fighter::defensive_bombard_damage(civ3::GameState& rules_state, Unit* bombarder, Unit* attacker) {
	Fighter* f = this;
	const int32_t chance = f->odds(rules_state, bombarder, attacker, true, true);
	if (rules_state.game.random.draw(0x400) >= chance) {
		const int32_t damage = attacker->damage + 1;
		attacker->damage = damage < 0 ? 0 : damage;
		if (hit_points_left(rules_state, attacker) == 1)
			civ3::player(rules_state, static_cast<uint32_t>(bombarder->owner))->count_aggression(rules_state, attacker->owner, 1);
	}
	bombarder->status = bombarder->status | bombarded;
}

Unit* civ3::Unit::army_fighter(civ3::GameState& rules_state, int32_t damage, uint32_t attacking) {
	Unit* u = this;
	if (!u->has_ability(rules_state, UnitType::army)) return u;
	int32_t count_slot{};
	int32_t walk_slot{};
	IdList* units = &rules_state.unit_list;

	// Its units, and those they carry.
	int32_t members = 0;
	for (auto slot = civ3::map::first_unit_at(rules_state, u->x, u->y, &count_slot);
	     slot != -1; slot = rules_state.tile_units.get(count_slot, &count_slot)) {
		Unit* v(static_cast<Unit*>(id_list::object(units, slot)));
		if (v && v->container == u->id)
			members = members + v->carried_count(rules_state) + 1;
	}

	// Each fighter in turn takes a share of the damage, the first `larger`
	// one more than the others where it does not divide.
	if (members == 0 || (damage == INT32_MIN && members == -1)) divide_error("Unit::army_fighter");
	int32_t share = damage / members, larger = members;
	if (members * share < damage) {
		larger = damage - members * share;
		share = share + 1;
	}
	int32_t left = damage - civ3::clamp_int(civ3::units::hit_points_left(rules_state, u), 0, most_hit_points);
	// The original's result here is the flag it was given, left in eax.
	if (members <= 0) return civ3::Word(attacking).pointer<Unit>();

	const bool attack = static_cast<uint8_t>(attacking) != 0;
	Unit* last = nullptr, *best = nullptr;
	int32_t last_strength = 0;
	const units::Stack s{&walk_slot};
	for (int32_t i = 0;;) {
		best = nullptr;
		int32_t best_strength = 0;
		int32_t slot = rules_state.scenario.map.in_bounds(u->x, u->y)
		                   ? s.first(rules_state, map::tile_at(rules_state, u->x, u->y))
		                   : -1;
		for (; slot != -1; slot = s.after(rules_state)) {
			Unit* v = find_unit(units, slot);
			if (!v || v->container != u->id || v == last) continue;
			const int32_t v_strength = strength(rules_state, v, attack);
			if (last && prefers(rules_state, attack, v, v_strength, last, last_strength)) continue;
			if (prefers(rules_state, attack, v, v_strength, best, best_strength)) {
				best_strength = v_strength;
				best = v;
			}
		}
		const int32_t taken = i < larger ? share : share - 1;
		if (left < taken) return best;
		last = best;
		left = left - taken;
		last_strength = best_strength;
		if (++i >= members) return best;
	}
}

bool civ3::Unit::retreat(civ3::GameState& rules_state, int32_t direction) {
	Unit* u = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	auto d = civ3::map::neighbor_direction(direction);
	int32_t to_x = -1, to_y = -1, x = 0, y = 0;
	bool found = false;
	// The direction, the next one round and the one before it, by the
	// image's tables, which the original indexes as they are.
	for (int32_t k = 0; k < 3 && !found; ++k) {
		map::neighbor_offset(d, dx, dy);
		const int32_t step_x = (*dx), step_y = (*dy);
		x = rules_state.scenario.map.wrap_x(u->x + step_x);
		y = rules_state.scenario.map.wrap_y(u->y + step_y);
		if (!(civ3::map::tile_at(rules_state, x, y)->is_water() != 0) &&
		    !static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_goody_hut(0)) &&
		    u->can_pass_between(rules_state, u->x, u->y, x, y, false) == 0) {
			const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
			if (holder == -1 || holder == u->owner) {
				const auto path = rules_state.path_finder.find(rules_state, retreat_search, x, y, u->owner, u->id, 1, 2, 0, false);
				if (path < 0) {
					found = true;
					break;
				}
				if (to_x == -1) {
					to_x = x;
					to_y = y;
				}
			}
		}
		const uint32_t i = static_cast<uint32_t>(d) * 4;
		d = k == 0 ? ::civ3::source_literals::direction_next.get()[i / 4]
		    : k == 1 ? ::civ3::source_literals::direction_previous.get()[static_cast<uint32_t>(::civ3::source_literals::direction_previous.get()[i / 4])]
		             : d;
	}
	if (!found) {
		if (to_x < 0) return false;
		x = to_x;
		y = to_y;
	}

	if (screen_sees(rules_state, u, x, y)) {
		u->animation.queued_kind = Animation::idle;
		if (u->has_ability(rules_state, UnitType::army))
			if (Unit* top = find_unit(&rules_state.unit_list, u->army_top_defender))
				top->animation.queued_kind = Animation::idle;
		const int32_t from_x = u->x, from_y = u->y;
		const auto step = [&]() {
			return rules_state.scenario.map.neighbor_index(from_x, from_y, x, y, static_cast<int32_t>(neighbours));
		};
		const uint8_t facing = u->animation.holds_art;
		if (civ3::net::is_multiplayer()) {
			const uint32_t now = platform::timer::milliseconds();
			mp::queue_move(u->id, from_x, from_y, step(), facing, now);
		} else {
			u->animate_move(rules_state, from_x, from_y, step(), facing != 0, false);
		}
	}
	u->set_state(rules_state, 0);
	u->move(rules_state, x, y);
	return true;
}

