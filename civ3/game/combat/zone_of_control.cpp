// Zone of control (C3X's Fighter_apply_zone_of_control): free attack on moving units.

#include "civ3/globals.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/animation.h"
#include "civ3/game/audio.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/clamp.h"
#include "civ3/game/source_literals.h"
#include "platform/timer.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <cstdint>

namespace {

using civ3::Animation;
using civ3::City;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
// The fortified state, whose unit does not play its fortify animation.
constexpr int32_t fortified = Unit::fortified;
// The sound of a city's defences hitting a ship (play_sound_effect's index).
constexpr uint32_t coastal_fire_sound = 0x11;
// How long the screen waits after a battle it does not show (ms).
constexpr uint32_t unseen_wait = 500;
constexpr int32_t neighbours = 8;

int32_t class_of(civ3::GameState& rules_state, Unit* u) { return civ3::scenario::unit_type(rules_state, u->type)->unit_class; }

// The tile's index, as the original inlines tile_at's: unchecked.

bool has(civ3::GameState& rules_state, Unit* u, int32_t ability) { return u->has_ability(rules_state, ability); }
int32_t attack(civ3::GameState& rules_state, Unit* u) { return u->attack_strength(rules_state); }

// Its bombard strength, but none for a cruise missile.
int32_t bombard(civ3::GameState& rules_state, Unit* u) {
	const int32_t b = civ3::scenario::unit_type(rules_state, u->type)->bombard_strength;
	return b > 0 && !has(rules_state, u, UnitType::cruise_missile) ? b : 0;
}

// Whether a unit exerts a zone of control: one with an attack or a bombard
// in an army, in a fortress or, of a land unit, in a town with defences;
// else one whose type has the flag.
bool exerts(civ3::GameState& rules_state, Unit* u) {
	if (attack(rules_state, u) > 0 || bombard(rules_state, u) > 0) {
		if (u->containing_army(rules_state)) return true;
		Tile* t = civ3::map::tile_at(rules_state, u->x, u->y);
		if (static_cast<uint8_t>(t->has_fortress(0))) return true;
		City* city = civ3::map::city_at(rules_state, u->x, u->y);
		if (city && class_of(rules_state, u) == UnitType::land &&
		    static_cast<uint8_t>(city->is_walled_town(rules_state)))
			return true;
	}
	return civ3::scenario::unit_type(rules_state, u->type)->zone_of_control != 0;
}

// The strength of its free attack: the greater of its attack and its
// bombard.
int32_t strength(civ3::GameState& rules_state, Unit* u) {
	const int32_t b = bombard(rules_state, u), a = attack(rules_state, u);
	return a > b ? a : b;
}

bool is_enemy(civ3::GameState& rules_state, int32_t player, Unit* u) {
	return civ3::player(rules_state, static_cast<uint32_t>(player))->is_enemy_unit(rules_state, u);
}
bool sees(civ3::GameState& rules_state, Unit* u, int32_t player) { return u->is_visible_to(rules_state, player, 1); }

uint32_t ticks() { return platform::timer::milliseconds(); }

// The animation of the unit that attacks, facing the unit it attacks: its
// fortify animation first where it has one and is not fortified, then its
// attack, played here or sent to the other players of a network game.
void animate(civ3::GameState& rules_state, civ3::Fighter* f, Unit* by, Unit* u, int32_t to_x, int32_t to_y, int32_t facing) {
	if (!civ3::net::is_multiplayer())
		civ3::game::the_interface().show_tile(to_x, to_y);
	civ3::game::the_interface().run_animations();
	Animation* a = &by->animation;
	a->direction = facing;
	if (!f->shows_battle(rules_state, by, u, true)) {
		if (!civ3::net::is_multiplayer()) civ3::game::the_interface().wait(static_cast<int32_t>(unseen_wait), 0);
		return;
	}
	civ3::game::the_interface().set_animating(true);
	if (by->state != fortified &&
	    static_cast<uint8_t>(static_cast<civ3::UnitTypeArt*>(a->info)->has(Animation::fortify))) {
		if (civ3::net::is_multiplayer()) {
			const uint32_t tick = ticks();
			civ3::mp::queue_animation(by->id, Animation::fortify, -1, tick);
		} else {
			civ3::game::the_interface().play_unit(by, static_cast<int32_t>(Animation::fortify), 0);
		}
	}
	if (civ3::net::is_multiplayer()) {
		const uint32_t tick = ticks();
		civ3::the_mp_object().MpObject::queue_animation(by, Animation::attack, -1, uint8_t{1}, -1, -1, -1, uint8_t{0}, tick, -1);
	} else {
		civ3::game::the_interface().play_unit(by, static_cast<int32_t>(Animation::attack), 0);
		civ3::game::the_interface().set_animating(false);
		a->queued_kind = Animation::idle;
	}
}

} // namespace

void civ3::Fighter::apply_zone_of_control(civ3::GameState& rules_state, Unit* u, int32_t from_x, int32_t from_y, int32_t to_x, int32_t to_y) {
	Fighter* f = this;
	if (u->defence_strength(rules_state) <= 0) return;
	const int32_t unit_class = class_of(rules_state, u);
	const auto hit_points = [&]() {
		const int32_t left = u->max_hit_points(rules_state) - u->damage;
		return civ3::clamp_int(left, 0, 9999);
	};
	if (unit_class == biq::UnitType::land && hit_points() <= 1) return;
	if (unit_class == biq::UnitType::sea && hit_points() <= 1) return;

	Map* map = &rules_state.scenario.map;
	int32_t dx{};
	int32_t dy{};
	int32_t s_storage{};
	const units::Stack s{&s_storage};
	IdList* units = &rules_state.unit_list;
	int32_t best = 0;
	City* best_city = nullptr;
	Unit* best_unit = nullptr;
	int32_t facing = 0;
	for (int32_t n = 1; n <= neighbours; ++n) {
		map::neighbor_offset(n, &dx, &dy);
		const int32_t x = map->wrap_x(from_x + dx);
		const int32_t y = map->wrap_y(from_y + dy);
		if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
		const int32_t apart = map->distance_x(x, to_x) + map->distance_y(y, to_y);
		if (apart / 2 != 1) continue;
		// A sea unit meets the ships of the water and the coastal cities
		// around it, a land unit the land units of the land.
		const int32_t mover = class_of(rules_state, u);
		if (mover == biq::UnitType::sea) {
			Tile* t = civ3::map::tile_at(rules_state, x, y);
			if (!static_cast<uint8_t>(t->is_water()) &&
			    !t->has_city())
				continue;
			if (City* city = map::city_at(rules_state, x, y)) {
				const int32_t owner = city->owner;
				if (sees(rules_state, u, owner) && is_enemy(rules_state, owner, u)) {
					const auto naval = city->naval_power(rules_state);
					if (naval > best) {
						best = naval;
						best_city = city;
						best_unit = nullptr;
						facing = 0;
					}
				}
			}
		} else if (mover != biq::UnitType::land ||
		           static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->is_water())) {
			continue;
		}
		if (!map->in_bounds(x, y)) continue;
		for (int32_t id = s.first(rules_state, civ3::map::tile_at(rules_state, x, y)); id != -1; id = s.after(rules_state)) {
			Unit* v = find_unit(units, id);
			if (!v || class_of(rules_state, v) != mover || !exerts(rules_state, v)) continue;
			if (!sees(rules_state, u, v->owner) || !is_enemy(rules_state, v->owner, u)) continue;
			const int32_t hit = strength(rules_state, v);
			if (hit > best) {
				best = hit;
				best_city = nullptr;
				best_unit = v;
				facing = ::civ3::source_literals::path_opposite.get()[static_cast<uint32_t>(n)];
			}
		}
	}
	if (best == 0) return;

	// The unit's chance of holding out, out of 1024, as the battle's odds of
	// a defence of 16 times its strength against the attack.
	const int32_t defence = u->defence_strength(rules_state);
	const int32_t total = (static_cast<int32_t>(static_cast<uint32_t>(defence) << 4)) + best;
	const auto scaled = static_cast<int32_t>(static_cast<uint32_t>(defence) << 14);
	if (total == 0 || (scaled == INT32_MIN && total == -1)) divide_error("Fighter::apply_zone_of_control");
	int32_t chance = scaled / total;
	chance = chance < 1 ? 1 : chance > 0x3ff ? 0x3ff : chance;
	if ((rules_state.game.random.draw(0x400) & 0xFFFF) < chance) return;

	const int32_t screen = civ3::game::the_interface().screen_player();
	if (best_city) {
		if (best_city->owner == screen || u->owner == screen) civ3::game::play_sound_effect(rules_state, coastal_fire_sound);
	} else if (best_unit && best_unit->animation.holds_art &&
	           f->shows_battle(rules_state, best_unit, u, false)) {
		animate(rules_state, f, best_unit, u, to_x, to_y, facing);
	}
	// A hit point, as the original adds it: a damage that would wrap past
	// the largest is 0.
	const int32_t damage = u->damage + 1;
	u->damage = damage < 0 ? 0 : damage;
}

