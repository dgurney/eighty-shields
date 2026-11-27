// The zone of control (C3X's Fighter_apply_zone_of_control): the free attack
// on a unit that moves past enemy units. The original asks some read-only
// queries twice over (a candidate's attack strength, the unit's defence, the
// neighbour's tile); they are asked once.

#include "civ3/guest/frame.h"
#include "civ3/engine/animation.h"
#include "civ3/game/audio.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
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
#include "civ3/guest/override.h"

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

// The walk of a tile's units keeps its next slot in the frame, 0x2c below
// the entry esp (0x30 in the original's), and neighbor_offset's dx and dy at 0x14
// and 0x10; the calls go below them all.

UnitType type_of(const Unit& u) {
	return civ3::the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
}
int32_t class_of(const Unit& u) { return type_of(u).unit_class(); }

int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}

bool has(const Unit& u, int32_t ability) { return civ3::units::has_ability(u, ability); }
int32_t attack(const Unit& u) { return civ3::units::attack_strength(u); }

// Its bombard strength, but none for a cruise missile.
int32_t bombard(const Unit& u) {
	const int32_t b = type_of(u).bombard_strength();
	return b > 0 && !has(u, UnitType::cruise_missile) ? b : 0;
}

// Whether a unit exerts a zone of control: one with an attack or a bombard
// in an army, in a fortress or, of a land unit, in a town with defences;
// else one whose type has the flag.
bool exerts(const Unit& u) {
	if (attack(u) > 0 || bombard(u) > 0) {
		if (civ3::units::containing_army(u)) return true;
		const Tile t = tile_there(u.x(), u.y());
		if (static_cast<uint8_t>(t.has_fortress(0))) return true;
		const City city = civ3::map::city_at(u.x(), u.y());
		if (city && class_of(u) == UnitType::land &&
		    static_cast<uint8_t>(civ3::cities::is_walled_town(city)))
			return true;
	}
	return type_of(u).zone_of_control() != 0;
}

// The strength of its free attack: the greater of its attack and its
// bombard.
int32_t strength(const Unit& u) {
	const int32_t b = bombard(u), a = attack(u);
	return a > b ? a : b;
}

bool is_enemy(int32_t player, const Unit& u) {
	return civ3::players::is_enemy_unit(civ3::player(static_cast<uint32_t>(player)), u);
}
bool sees(const Unit& u, int32_t player) { return civ3::units::is_visible_to(u, player, 1); }

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()); }
uint32_t ticks() { return platform::timer::milliseconds(); }

// The animation of the unit that attacks, facing the unit it attacks: its
// fortify animation first where it has one and is not fortified, then its
// attack, played here or sent to the other players of a network game.
void animate(civ3::Fighter f, const Unit& by, const Unit& u, int32_t to_x, int32_t to_y, int32_t facing) {
	const civ3::Animator effects = civ3::the_animator();
	if (!multiplayer())
		civ3::ui::main_screen_show_tile(civ3::the_main_screen(), to_x, to_y);
	civ3::ui::animator_run(effects);
	const Animation a = by.animation();
	a.direction() = facing;
	if (!civ3::fighter::shows_battle(f, by, u, true)) {
		if (!multiplayer()) civ3::ui::animator_wait(effects, static_cast<int32_t>(unseen_wait), 0);
		return;
	}
	civ3::Field<uint8_t> playing = civ3::the_animator().animating();
	playing = 1;
	if (by.state() != fortified &&
	    static_cast<uint8_t>(civ3::engine::unit_type_art_has(civ3::UnitTypeArt(a.info().get().as<civ3::UnitTypeArt>()), Animation::fortify))) {
		if (multiplayer()) {
			const uint32_t tick = ticks();
			civ3::mp::queue_animation(by.id(), Animation::fortify, -1, tick);
		} else {
			civ3::ui::animator_play_unit(effects, by, static_cast<int32_t>(Animation::fortify), 0);
		}
	}
	if (multiplayer()) {
		const uint32_t tick = ticks();
		civ3::net::queue_animation(civ3::the_mp_object(), by, Animation::attack, -1, uint8_t{1}, -1, -1, -1, uint8_t{0}, tick, -1);
	} else {
		civ3::ui::animator_play_unit(effects, by, static_cast<int32_t>(Animation::attack), 0);
		playing = 0;
		// The original sets it through the tile's set_resource, whose code
		// the linker shares with this setter.
		a.queued_kind() = Animation::idle;
	}
}

} // namespace

namespace civ3::fighter {

void apply_zone_of_control(Fighter f, Unit u, int32_t from_x, int32_t from_y, int32_t to_x, int32_t to_y) {
	if (units::defence_strength(u) <= 0) return;
	const int32_t unit_class = class_of(u);
	const auto hit_points = [&]() {
		const int32_t left = plus(units::max_hit_points(u), -u.damage());
		return civ3::clamp_int(left, 0, 9999);
	};
	if (unit_class == biq::UnitType::land && hit_points() <= 1) return;
	if (unit_class == biq::UnitType::sea && hit_points() <= 1) return;

	const Map map = the_map();
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	civ3::storage_t<int32_t> s_storage{};
	const units::Stack s{civ3::local_view<int32_t>(s_storage).ptr()};
	const IdList units = the_unit_list();
	int32_t best = 0;
	City best_city{0};
	Unit best_unit{0};
	int32_t facing = 0;
	for (int32_t n = 1; n <= neighbours; ++n) {
		map::neighbor_offset(n, dx.ptr(), dy.ptr());
		const int32_t x = map::wrap_x(map, plus(from_x, dx.get()));
		const int32_t y = map::wrap_y(map, plus(from_y, dy.get()));
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const int32_t apart = plus(map::distance_x(map, x, to_x),
		                           map::distance_y(map, y, to_y));
		if (apart / 2 != 1) continue;
		// A sea unit meets the ships of the water and the coastal cities
		// around it, a land unit the land units of the land.
		const int32_t mover = class_of(u);
		if (mover == biq::UnitType::sea) {
			const Tile t = tile_there(x, y);
			if (!static_cast<uint8_t>(t.is_water()) &&
			    !tile::has_city(t))
				continue;
			if (const City city = map::city_at(x, y)) {
				const int32_t owner = city.owner();
				if (sees(u, owner) && is_enemy(owner, u)) {
					const auto naval = cities::naval_power(city);
					if (naval > best) {
						best = naval;
						best_city = city;
						best_unit = Unit{0};
						facing = 0;
					}
				}
			}
		} else if (mover != biq::UnitType::land ||
		           static_cast<uint8_t>(tile_there(x, y).is_water())) {
			continue;
		}
		if (!map::in_bounds(map, x, y)) continue;
		for (int32_t id = s.first(tile_there(x, y)); id != -1; id = s.after()) {
			const Unit v = find_unit(units, id);
			if (!v || class_of(v) != mover || !exerts(v)) continue;
			if (!sees(u, v.owner()) || !is_enemy(v.owner(), u)) continue;
			const int32_t hit = strength(v);
			if (hit > best) {
				best = hit;
				best_city = City{0};
				best_unit = v;
				facing = ::civ3::source_literals::path_opposite.get()[static_cast<uint32_t>(n)];
			}
		}
	}
	if (best == 0) return;

	// The unit's chance of holding out, out of 1024, as the battle's odds of
	// a defence of 16 times its strength against the attack.
	const int32_t defence = units::defence_strength(u);
	const int32_t total = plus(static_cast<int32_t>(static_cast<uint32_t>(defence) << 4), best);
	const auto scaled = static_cast<int32_t>(static_cast<uint32_t>(defence) << 14);
	if (total == 0 || (scaled == INT32_MIN && total == -1)) divide_error("fighter_apply_zone_of_control");
	int32_t chance = scaled / total;
	chance = chance < 1 ? 1 : chance > 0x3ff ? 0x3ff : chance;
	if ((random::draw(the_game().random(), 0x400) & 0xFFFF) < chance) return;

	const int32_t screen = civ3::the_main_screen().screen_player();
	if (best_city) {
		if (best_city.owner() == screen || u.owner() == screen) civ3::game::play_sound_effect(coastal_fire_sound);
	} else if (best_unit && best_unit.animation().holds_art() &&
	           shows_battle(f, best_unit, u, false)) {
		animate(f, best_unit, u, to_x, to_y, facing);
	}
	// A hit point, as the original adds it: a damage that would wrap past
	// the largest is 0.
	const int32_t damage = plus(u.damage(), 1);
	u.damage() = damage < 0 ? 0 : damage;
}

} // namespace civ3::fighter

