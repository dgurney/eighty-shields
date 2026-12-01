// Bombardment, collateral damage, and automatic bombardment.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/text.h"
#include "civ3/game/source_literals.h"
#include "civ3/exe_names.h"
#include "platform/timer.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_screens.h"
#include "civ3/net/senders.h"
#include "civ3/globals.h"
#include "civ3/game/state.h"

#include <cstdint>

namespace {
namespace source_literals {

CIV3_STRING(str_pop_destroyed, "POPDESTROYED");
CIV3_STRING(str_their_unit_bomb_succeeded, "THEIRUNITBOMBSUCEEDED");
CIV3_STRING(str_their_unit_bombard_succeeded, "THEIRUNITBOMBARDSUCEEDED");
CIV3_STRING(str_unit_bomb_succeeded, "UNITBOMBSUCEEDED");
CIV3_STRING(str_unit_bombard_succeeded, "UNITBOMBARDSUCEEDED");

} // namespace source_literals
} // namespace

namespace {
using civ3::City;
using civ3::Fighter;
using civ3::Unit;
using civ3::biq::UnitType;
// The special action of collateral damage (UnitType::actions[1]), whose
// bombarders' failures the screen does not report.
constexpr uint32_t collateral_damage_action = 0x10080000;
// What the original's caller passes for a place of "the neighbour".
constexpr int32_t neighbour = -500;
// The kinds of a city's bombard.
constexpr int32_t population = 0, target_buildings = 1;
// The states a defender keeps when bombarded: fortified and 0xf.
constexpr int32_t kept_state = 0x0f;
// The animation of a unit's death, and the pauses of a battle's start and
// of a round's hit, in milliseconds.
constexpr uint32_t death_animation = 6, start_pause = 0x96, hit_pause = 0x12c;

// The defence percentage of a tile against a bombard: its river's, for no
// attacker's place, and its buildings', for no owner.
int32_t tile_bonus(civ3::GameState& rules_state, int32_t x, int32_t y) {
	const auto river = civ3::map::river_defence_bonus(rules_state, -1, -1, x, y);
	return civ3::map::building_defence_bonus_at(rules_state, x, y, -1) + river;
}

// A defence of `base` behind the tile's bonuses, as a percentage of it.
int32_t defence_of(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t base) { return ((tile_bonus(rules_state, x, y) + 100) * base) / 100; }

// The defence's chance of winning a round, out of 1024 and from 1 to 1023,
// as fighter_odds gives it.
int32_t chance_of(int32_t bombard, int32_t defence, const char* fn) {
	const int32_t total = bombard + defence;
	const int32_t scaled = static_cast<int32_t>(static_cast<uint32_t>(defence) << 10);
	if (total == 0 || (scaled == INT32_MIN && total == -1)) civ3::divide_error(fn);
	const int32_t chance = scaled / total;
	return chance < 1 ? 1 : chance > 0x3ff ? 0x3ff : chance;
}

int32_t draw(civ3::GameState& rules_state, uint32_t limit) { return rules_state.game.random.draw(limit); }
// Whether the bombarder wins a round against a defence of that chance.
bool wins(civ3::GameState& rules_state, int32_t chance) { return draw(rules_state, 0x400) >= chance; }
// Whether it wins one of `rounds`.
bool wins_one(civ3::GameState& rules_state, int32_t chance, int32_t rounds) {
	for (int32_t i = 0; i < rounds; ++i)
		if (wins(rules_state, chance)) return true;
	return false;
}

uint32_t screen_bit(civ3::GameState& rules_state) {
	const uint32_t id = civ3::player(rules_state, static_cast<uint32_t>(civ3::game::the_interface().screen_player()))->id;
	return 1u << (id & 31);
}

// The players' grudges at an attack on one of a player's units or cities.
void aggression(civ3::GameState& rules_state, int32_t attacker, int32_t victim) {
	civ3::player(rules_state, attacker)->count_aggression(rules_state, victim, 1);
}
void animate(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y, bool hit) {
	u->bombard_animation(rules_state, x, y, hit);
}
void message(int32_t x, int32_t y, const char* key) {
	civ3::game::the_interface().map_message(x, y, key, 0);
}
void text_param(uint32_t index, char* text) { civ3::engine::text_param_string(index, text, -1, -1); }
bool on_screen(int32_t x, int32_t y) {
	return civ3::game::the_interface().tile_on_screen(x, y, 0, 0) != 0;
}
// The screen redraws a tile the screen player has explored [guess: what the
// flag does].
void mark_seen(civ3::GameState& rules_state, civ3::Tile* t) {
	if (t->explored & screen_bit(rules_state)) civ3::game::the_interface().redraw_map();
}

// The tile's index, as the original inlines tile_at's: unchecked.

// The failure of a bombard, told to its owner, or to the victim for one
// that is not its own.
const char* failed_key(civ3::GameState& rules_state, Unit* u, bool own) {
	const bool air = civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::air;
	return own ? (air ? ::civ3::source_literals::str_bomb_failed.ptr() : ::civ3::source_literals::str_bombard_failed.ptr())
	           : (air ? ::civ3::source_literals::str_their_bomb_failed.ptr() : ::civ3::source_literals::str_their_bombard_failed.ptr());
}

} // namespace

bool civ3::Fighter::bombard_roll(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	if (!u) return false;
	UnitType* t = civ3::scenario::unit_type(rules_state, u->type);
	if (t->bombard_strength == 0) return false;
	const int32_t chance = chance_of(t->bombard_strength, defence_of(rules_state, x, y, 16), "fighter_bombard_roll");
	return wins_one(rules_state, chance, t->rate_of_fire);
}

bool civ3::Fighter::collateral_damage(civ3::GameState& rules_state, Unit* attacker, Unit* defender) {
	Fighter* f = this;
	if (City* city = map::city_at(rules_state, defender->x, defender->y))
		return f->bombard_city(rules_state, attacker, city, target_buildings, 1);
	const int32_t x = defender->x, y = defender->y;
	if (!attacker->can_pillage(rules_state, x, y))
		return false;
	const int32_t chance =
		chance_of(civ3::scenario::unit_type(rules_state, attacker->type)->bombard_strength, defence_of(rules_state, x, y, 16), "fighter_collateral_damage");
	if (!wins(rules_state, chance)) return false;
	attacker->destroy_tile_improvements(rules_state, false, x, y, attacker->owner);
	return true;
}

bool civ3::Fighter::bombard_city(civ3::GameState& rules_state, Unit* u, City* city, int32_t kind, int32_t min_rate) {
	UnitType* t = civ3::scenario::unit_type(rules_state, u->type);
	const int32_t rounds = t->rate_of_fire > min_rate ? t->rate_of_fire : min_rate;
	if (kind == population) {
		if (city->population.size > 1) {
			const int32_t base = rules_state.scenario.rules.citizen_defence_bonus;
			const int32_t chance =
				chance_of(t->bombard_strength, defence_of(rules_state, city->x, city->y, base), "fighter_bombard_city");
			if (wins_one(rules_state, chance, rounds)) {
				aggression(rules_state, u->owner, city->owner);
				city->remove_population(rules_state, 1, -1, false);
				if (!civ3::net::is_multiplayer()) animate(rules_state, u, city->x, city->y, true);
				const int32_t screen = civ3::game::the_interface().screen_player();
				if (u->owner == screen || city->owner == screen) {
					text_param(0, city->name.ptr());
					message(city->x, city->y, ::source_literals::str_pop_destroyed.ptr());
				}
				if (on_screen(city->x, city->y)) mark_seen(rules_state, map::tile_at(rules_state, city->x, city->y));
				return true;
			}
		}
		if (!civ3::net::is_multiplayer()) animate(rules_state, u, city->x, city->y, false);
		const int32_t screen = civ3::game::the_interface().screen_player();
		if (u->owner != screen && city->owner != screen) return true;
		message(city->x, city->y, failed_key(rules_state, u, u->owner == screen));
		return true;
	}
	if (kind != target_buildings) return false;
	const int32_t base = rules_state.scenario.rules.building_defence_bonus;
	const int32_t chance = chance_of(t->bombard_strength, defence_of(rules_state, city->x, city->y, base), "fighter_bombard_city");
	if (wins_one(rules_state, chance, rounds)) {
		bool destroyed = false;
		if (city->destroy_building(rules_state, u->owner)) {
			aggression(rules_state, u->owner, city->owner);
			destroyed = true;
			animate(rules_state, u, city->x, city->y, true);
		}
		if (on_screen(city->x, city->y)) mark_seen(rules_state, civ3::map::tile_at(rules_state, city->x, city->y));
		if (destroyed) return true;
	}
	animate(rules_state, u, city->x, city->y, false);
	if (u->owner != civ3::game::the_interface().screen_player()) return true;
	if (civ3::scenario::unit_type(rules_state, u->type)->actions[1] & collateral_damage_action) return true;
	message(city->x, city->y, failed_key(rules_state, u, true));
	return true;
}

void civ3::Fighter::bombard_tile(civ3::GameState& rules_state, Unit* u, int32_t direction, int32_t x, int32_t y) {
	Fighter* f = this;
	uint8_t nothing_destroyed{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	map::neighbor_offset(direction, dx, dy);
	const int32_t step_x = (*dx), step_y = (*dy);
	if (civ3::net::is_multiplayer() && the_mp_object().MpObject::check_current_combat(x, y)) {
		civ3::temp_str()[0] = 0;

		const char* const notice = the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(labels::bombard_in_combat / 4)]);
		temp_str().assign(notice);
		civ3::game::the_interface().log(civ3::temp_str().ptr(), x, y);
		return;
	}
	if (x == neighbour && y == neighbour) {
		x = rules_state.scenario.map.wrap_x(u->x + step_x);
		y = rules_state.scenario.map.wrap_y(u->y + step_y);
	}
	City* city = map::city_at(rules_state, x, y);
	if (city) {
		nothing_destroyed = 0;
		const int32_t cls = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
		if (cls == UnitType::land || cls == UnitType::sea) {
			const int32_t bonus = tile_bonus(rules_state, city->x, city->y);
			const int32_t strength = cls == UnitType::land ? city->bombard_defence(rules_state)
			                                               : city->naval_bombard_defence(rules_state);
			const int32_t defence = (strength * (bonus + 100)) / 100;
			if (defence > 0) {
				const int32_t chance = chance_of(civ3::scenario::unit_type(rules_state, u->type)->bombard_strength, defence, "fighter_bombard_tile");
				if (!wins_one(rules_state, chance, civ3::scenario::unit_type(rules_state, u->type)->rate_of_fire)) {
					animate(rules_state, u, x, y, false);
					return;
				}
				aggression(rules_state, u->owner, city->owner);
				const int32_t building = cls == UnitType::land
					? city->bombard_building(rules_state, &nothing_destroyed)
					: city->naval_bombard_building(rules_state, &nothing_destroyed);
				animate(rules_state, u, x, y, true);
				if (!nothing_destroyed) {
					const int32_t screen = civ3::game::the_interface().screen_player();
					if (u->owner == screen || city->owner == screen) {
						text_param(0, city->name.ptr());
						biq::Building* record = &rules_state.scenario.buildings[static_cast<uint32_t>(building)];
						text_param(1, record->name.ptr());
						message(city->x, city->y, ::civ3::source_literals::str_facility_destroyed.ptr());
					}
					return;
				}
			}
		} else if (cls == UnitType::air) {
			const int32_t targets = f->air_bombard_targets(rules_state, u, x, y);
			const uint32_t kinds = 4 + (targets > 8) + (targets > 4);
			if (f->bombard_city(rules_state, u, city, draw(rules_state, kinds), 0)) return;
		}
	}

	const bool sea_lethal = u->has_ability(rules_state, UnitType::lethal_sea);
	const bool land_lethal = u->has_ability(rules_state, UnitType::lethal_land);
	Unit* d = f->bombard_defender(rules_state, u, x, y, u->owner, land_lethal, sea_lethal);
	if (!d) {
		if (city)
			f->bombard_city(rules_state, u, city, draw(rules_state, 2), 0);
		else
			animate(rules_state, u, x, y, false);
		return;
	}
	const bool shows = f->shows_battle(rules_state, u, d, false);
	if (d->state != Unit::fortified && d->state != kept_state) d->set_state(rules_state, 0);
	int32_t chance = f->odds(rules_state, u, d, true, false);
	if (shows) {
		d->unknown_1dc = 1;
		civ3::game::the_interface().set_animating(false);
		if (!civ3::net::is_multiplayer())
			civ3::game::the_interface().show_tile(x, y);
		civ3::game::the_interface().collect_units();
		if (!civ3::net::is_multiplayer()) {
			civ3::game::the_interface().run_animations();
			civ3::game::the_interface().wait(static_cast<int32_t>(start_pause), 0);
		}
	}
	// A ship in a city defends at half the odds, (chance + 1) * 0.5 as the
	// original's x87 code truncates it.
	if (city && civ3::scenario::unit_type(rules_state, d->type)->unit_class == UnitType::sea) chance = (chance + 1) / 2;

	bool hit = false, killed = false;
	for (int32_t round = 0; round < civ3::scenario::unit_type(rules_state, u->type)->rate_of_fire; ++round) {
		if (!wins(rules_state, chance)) continue;
		const int32_t damage = d->damage + 1;
		d->damage = damage < 0 ? 0 : damage;
		hit = true;
		animate(rules_state, u, x, y, true);
		if (shows && !civ3::net::is_multiplayer()) civ3::game::the_interface().wait(static_cast<int32_t>(hit_pause), 0);
		const int32_t left = d->max_hit_points(rules_state) - d->damage;
		if (left == 1) {
			aggression(rules_state, u->owner, d->owner);
			// A defender without a defence, or one the bombarder is not lethal
			// against, keeps its last hit point.
			const int32_t cls = civ3::scenario::unit_type(rules_state, d->type)->unit_class;
			if (d->defence_strength(rules_state) <= 0 || (cls == UnitType::land && !land_lethal) ||
			    (cls == UnitType::sea && !sea_lethal))
				break;
		} else if (left <= 0) {
			killed = true;
			break;
		}
	}
	if (killed) {
		if (shows && f->shows_battle(rules_state, u, d, true)) {
			if (civ3::net::is_multiplayer())
				mp::queue_animation(d->id, death_animation, u->owner, platform::timer::milliseconds());
			else
				civ3::game::the_interface().play_unit(d, static_cast<int32_t>(death_animation), 0);
		}
		u->score_kill(rules_state, d, false);
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::despawn(d->id, u->owner, 0, 0, 0, 0);
		else
			d->despawn(rules_state, u->owner, false, false, false, false, false, false);
	}
	// The despawned defender's memory is read and written all the same.
	if (hit) {
		const int32_t screen = civ3::game::the_interface().screen_player();
		if (u->owner == screen || d->owner == screen) {
			const bool air = civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::air, own = u->owner == screen;
			message(x, y, own ? (air ? ::source_literals::str_unit_bomb_succeeded.ptr() : ::source_literals::str_unit_bombard_succeeded.ptr())
			            : (air ? ::source_literals::str_their_unit_bomb_succeeded.ptr() : ::source_literals::str_their_unit_bombard_succeeded.ptr()));
		}
	} else {
		animate(rules_state, u, x, y, false);
		const int32_t screen = civ3::game::the_interface().screen_player();
		if (u->owner == screen || d->owner == screen) message(x, y, failed_key(rules_state, u, u->owner == screen));
	}
	if (shows) {
		d->unknown_1dc = 0;
		civ3::game::the_interface().set_animating(false);
	}
}

void civ3::Fighter::missile_bombard(civ3::GameState& rules_state, Unit* u, int32_t direction) {
	Fighter* f = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	map::neighbor_offset(direction, &dx, &dy);
	const int32_t x = rules_state.scenario.map.wrap_x(u->x + dx);
	const int32_t y = rules_state.scenario.map.wrap_y(u->y + dy);
	Unit* d = f->bombard_defender(rules_state, u, x, y, u->owner, true, true);
	if (!d) {
		if (City* city = map::city_at(rules_state, x, y)) {
			const int32_t kind = draw(rules_state, 2);
			f->bombard_city(rules_state, u, city, kind, 0);
		}
	} else {
		const bool shows = f->shows_battle(rules_state, u, d, false);
		if (d->state != Unit::fortified && d->state != kept_state)
			d->set_state(rules_state, 0);
		const int32_t chance = f->odds(rules_state, u, d, true, false);
		if (shows) {
			d->unknown_1dc = 1;
			civ3::game::the_interface().set_animating(true);
			if (!civ3::net::is_multiplayer())
				civ3::game::the_interface().show_tile(x, y);
			civ3::game::the_interface().collect_units();
			civ3::game::the_interface().run_animations();
		}
		// odds always returns 1..1023: the original's separate zero-odds
		// removal path cannot run.
		bool hit = false, killed = false;
		for (int32_t round = 0; round < civ3::scenario::unit_type(rules_state, u->type)->rate_of_fire; ++round) {
			if (!wins(rules_state, chance)) continue;
			if (shows) {
				civ3::game::the_interface().run_animations();
				if (!civ3::net::is_multiplayer()) civ3::game::the_interface().wait(static_cast<int32_t>(start_pause), 0);
			}
			const int32_t damage = d->damage + 1;
			d->damage = damage < 0 ? 0 : damage;
			hit = true;
			if (!civ3::net::is_multiplayer()) animate(rules_state, u, x, y, true);
			if (shows && !civ3::net::is_multiplayer()) civ3::game::the_interface().wait(200, 0);
			if (d->max_hit_points(rules_state) - d->damage <= 0) {
				aggression(rules_state, u->owner, d->owner);
				killed = true;
				break;
			}
		}
		if (killed) {
			if (shows && f->shows_battle(rules_state, u, d, true)) {
				if (civ3::net::is_multiplayer())
					mp::queue_animation(d->id, death_animation, u->owner, platform::timer::milliseconds());
				else
					civ3::game::the_interface().play_unit(d, static_cast<int32_t>(death_animation), 0);
			}
			if (civ3::net::is_multiplayer())
				the_mp_object().MpObject::despawn(d->id, u->owner, 0, 0, 0, 0);
			else
				d->despawn(rules_state, u->owner, false, false, false, false, false, false);
		} else if (!hit && !civ3::net::is_multiplayer()) {
			animate(rules_state, u, x, y, false);
		}
		if (shows) {
			d->unknown_1dc = 0;
			civ3::game::the_interface().set_animating(true);
		}
	}
	if (civ3::net::is_multiplayer())
		the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
	else
		u->despawn(rules_state, 0, false, false, false, false, false, false);
}

void civ3::Fighter::special_bombard(civ3::GameState& rules_state, Unit* u, int32_t direction) {
	Fighter* f = this;
	int32_t direction_slot_storage = direction;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	map::neighbor_offset(direction, dx, dy);
	const int32_t x = rules_state.scenario.map.wrap_x(u->x + (*dx));
	const int32_t y = rules_state.scenario.map.wrap_y(u->y + (*dy));
	if (City* city = map::city_at(rules_state, x, y)) {
		if (!city->takes_special_bombard(rules_state)) {
			animate(rules_state, u, x, y, false);
			return;
		}
		const int32_t kind = draw(rules_state, 3);
		if (f->bombard_city(rules_state, u, city, kind, 0)) return;
	}
	const units::Stack stack{&direction_slot_storage};
	const auto first = [&] {
		return rules_state.scenario.map.in_bounds(x, y)
		           ? stack.first(rules_state, map::tile_at(rules_state, x, y)) : -1;
	};
	const auto target = [&](Unit* d) {
		return d && !d->containing_army(rules_state) &&
		       civ3::scenario::unit_type(rules_state, d->type)->unit_class == UnitType::land &&
		       d->is_visible_to(rules_state, u->owner, 1);
	};
	Unit* defender = nullptr;
	for (int32_t slot = first(); slot != -1; slot = stack.after(rules_state)) {
		Unit* d = find_unit(&rules_state.unit_list, slot);
		if (!target(d)) continue;
		// These discarded queries include moves_left's civilization callback.
		d->fortification_bonus(rules_state);
		if (!defender) defender = d;
	}
	if (!defender) return;
	f->shows_battle(rules_state, u, defender, false);
	for (int32_t slot = first(); slot != -1; slot = stack.after(rules_state)) {
		Unit* d = find_unit(&rules_state.unit_list, slot);
		if (!target(d)) continue;
		d->fortification_bonus(rules_state);
		const int32_t chance = f->odds(rules_state, u, d, true, false);
		for (int32_t round = 0; round < civ3::scenario::unit_type(rules_state, u->type)->rate_of_fire; ++round)
			if (wins(rules_state, chance)) d->unknown_1ed = 1;
	}
}

void civ3::Unit::auto_bombard_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	// Held by no one, the tile's territory counts, a byte: the original's
	// test of -1 after it never passes.
	int32_t holder = map::holder_at(rules_state, u->bombard_x, u->bombard_y, -1, true);
	if (holder == -1)
		holder = static_cast<uint8_t>(civ3::map::tile_at(rules_state, u->bombard_x, u->bombard_y)->get_territory());
	const int32_t x = u->bombard_x, y = u->bombard_y;
	if (u->check_bombard_target(rules_state, x, y) &&
	    civ3::player(rules_state, static_cast<uint32_t>(u->owner))->at_war[holder]) {
		u->bombard(rules_state, x, y);
		return;
	}
	u->set_state(rules_state, 0);
}

