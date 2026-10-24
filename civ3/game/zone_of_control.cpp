// The zone of control (C3X's Fighter_apply_zone_of_control,
// docs/re/combat.md, "Zones of control"): the free attack on a unit that
// moves past enemy units. The code is the same in both releases but for the
// frame of its walk of a tile's units. The original asks some read-only
// queries twice over (a candidate's attack strength, the unit's defence,
// the neighbour's tile); they are asked once.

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
#include "civ3/override.h"

#include <cstdint>

CIV3_RECOMPILED(player_is_enemy_unit);
CIV3_RECOMPILED(city_naval_defence);
CIV3_RECOMPILED(city_is_walled_town);
CIV3_RECOMPILED(animation_info_has);
CIV3_RECOMPILED(main_screen_show_tile);
CIV3_RECOMPILED(animator_run);
CIV3_RECOMPILED(animator_wait);
CIV3_RECOMPILED(animator_play_unit);
CIV3_RECOMPILED(play_sound_effect);
CIV3_RECOMPILED(mp_send_unit_animation);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::Animation;
using civ3::City;
using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr int32_t cruise_missile = 3;
// The fortified state, whose unit does not play its fortify animation.
constexpr int32_t fortified = Unit::fortified;
// The sound of a city's defences hitting a ship (play_sound_effect's index).
constexpr uint32_t coastal_fire_sound = 0x11;
// How long the screen waits after a battle it does not show (ms).
constexpr uint32_t unseen_wait = 500;
constexpr int32_t neighbours = 8;

// The walk of a tile's units keeps its next slot in the frame, 0x2c (Steam)
// or 0x30 (GOG) below the entry esp, and neighbor_offset's dx and dy at 0x14
// and 0x10; the calls go below them all.
constexpr uint32_t next_at = civ3::off(0x2c, 0x30), dx_at = 0x14, dy_at = 0x10, depth = next_at;

UnitType type_of(const Cpu& c, const Unit& u) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[static_cast<uint32_t>(u.type().get())];
}
int32_t class_of(const Cpu& c, const Unit& u) { return type_of(c, u).unit_class(); }

int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                             ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}

bool has(Cpu& c, const Unit& u, int32_t ability) { return civ3::direct_at<civ3::units::has_ability>(c, depth, u, ability); }
int32_t attack(Cpu& c, const Unit& u) { return civ3::direct_at<civ3::units::attack_strength>(c, depth, u); }

// Its bombard strength, but none for a cruise missile.
int32_t bombard(Cpu& c, const Unit& u) {
	const int32_t b = type_of(c, u).bombard_strength();
	return b > 0 && !has(c, u, cruise_missile) ? b : 0;
}

// Whether a unit exerts a zone of control: one with an attack or a bombard
// in an army, in a fortress or, of a land unit, in a town with defences;
// else one whose type has the flag.
bool exerts(Cpu& c, const Unit& u) {
	if (attack(c, u) > 0 || bombard(c, u) > 0) {
		if (civ3::direct_at<civ3::units::containing_army>(c, depth, u)) return true;
		const Tile t = tile_there(c, u.x(), u.y());
		if (static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::has_fortress, {0}))) return true;
		const City city = civ3::direct_at<civ3::map::city_at>(c, depth, u.x(), u.y());
		if (city && class_of(c, u) == UnitType::land &&
		    static_cast<uint8_t>(civ3::method_at(c, depth, civ3_city_is_walled_town, city.addr)))
			return true;
	}
	return type_of(c, u).zone_of_control() != 0;
}

// The strength of its free attack: the greater of its attack and its
// bombard.
int32_t strength(Cpu& c, const Unit& u) {
	const int32_t b = bombard(c, u), a = attack(c, u);
	return a > b ? a : b;
}

bool is_enemy(Cpu& c, int32_t player, const Unit& u) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_player_is_enemy_unit,
	                                            civ3::player(c, static_cast<uint32_t>(player)).addr, {u.addr}));
}
bool sees(Cpu& c, const Unit& u, int32_t player) { return civ3::direct_at<civ3::units::is_visible_to>(c, depth, u, player, 1); }

bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)); }
uint32_t ticks(Cpu& c) { return civ3::call_import(c, civ3::imports::timeGetTime); }

// The animation of the unit that attacks, facing the unit it attacks: its
// fortify animation first where it has one and is not fortified, then its
// attack, played here or sent to the other players of a network game.
void animate(Cpu& c, civ3::Fighter f, const Unit& by, const Unit& u, int32_t to_x, int32_t to_y, int32_t facing) {
	const uint32_t effects = civ3::globals::tile_effects;
	if (!multiplayer(c))
		civ3::method_at(c, depth, civ3_main_screen_show_tile, civ3::globals::main_screen,
		                {static_cast<uint32_t>(to_x), static_cast<uint32_t>(to_y)});
	civ3::method_at(c, depth, civ3_animator_run, effects);
	const Animation a = by.animation();
	a.direction() = facing;
	if (!civ3::direct_at<civ3::fighter::shows_battle>(c, depth, f, by, u, true)) {
		if (!multiplayer(c)) civ3::method_at(c, depth, civ3_animator_wait, effects, {unseen_wait, 0});
		return;
	}
	const uint32_t playing = civ3::globals::battle_animating;
	rc::wr8(c.mem, playing, 1);
	if (by.state() != fortified &&
	    static_cast<uint8_t>(civ3::method_at(c, depth, civ3_animation_info_has, a.info().get(), {Animation::fortify}))) {
		if (multiplayer(c)) {
			const uint32_t tick = ticks(c);
			civ3::mp::queue_animation(c, by.id(), Animation::fortify, -1, tick);
		} else {
			civ3::method_at(c, depth, civ3_animator_play_unit, effects, {by.addr, Animation::fortify, 0});
		}
	}
	if (multiplayer(c)) {
		const uint32_t tick = ticks(c);
		civ3::method_at(c, depth, civ3_mp_send_unit_animation, civ3::globals::mp_object,
		                {by.addr, Animation::attack, 0xFFFFFFFFu, 1, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0, tick,
		                 0xFFFFFFFFu});
	} else {
		civ3::method_at(c, depth, civ3_animator_play_unit, effects, {by.addr, Animation::attack, 0});
		rc::wr8(c.mem, playing, 0);
		// The original sets it through the tile's set_resource, whose code
		// the linker shares with this setter.
		a.queued_kind() = Animation::idle;
	}
}

} // namespace

namespace civ3::fighter {

void apply_zone_of_control(rc::Cpu& c, Fighter f, Unit u, int32_t from_x, int32_t from_y, int32_t to_x,
                           int32_t to_y) {
	if (direct<units::defence_strength>(c, u) <= 0) return;
	const int32_t unit_class = class_of(c, u);
	const auto hit_points = [&]() {
		const int32_t left = plus(direct<units::max_hit_points>(c, u), -u.damage());
		return static_cast<int32_t>(call(c, civ3_clamp_int, {static_cast<uint32_t>(left), 0, 9999}));
	};
	if (unit_class == biq::UnitType::land && hit_points() <= 1) return;
	if (unit_class == biq::UnitType::sea && hit_points() <= 1) return;

	const Map map = the_map(c);
	const uint32_t dx = c.esp - dx_at, dy = c.esp - dy_at;
	const units::Stack s{c, c.esp - next_at};
	const IdList units = the_unit_list(c);
	int32_t best = 0;
	City best_city{c, 0};
	Unit best_unit{c, 0};
	int32_t facing = 0;
	for (int32_t n = 1; n <= neighbours; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(from_x, static_cast<int32_t>(rc::rd32(c.mem, dx))));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(from_y, static_cast<int32_t>(rc::rd32(c.mem, dy))));
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const int32_t apart = plus(direct_at<map::distance_x>(c, depth, map, x, to_x),
		                           direct_at<map::distance_y>(c, depth, map, y, to_y));
		if (apart / 2 != 1) continue;
		// A sea unit meets the ships of the water and the coastal cities
		// around it, a land unit the land units of the land.
		const int32_t mover = class_of(c, u);
		if (mover == biq::UnitType::sea) {
			const Tile t = tile_there(c, x, y);
			if (!static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::is_water)) &&
			    !direct_at<tile::has_city>(c, depth, t))
				continue;
			if (const City city = direct_at<map::city_at>(c, depth, x, y)) {
				const int32_t owner = city.owner();
				if (sees(c, u, owner) && is_enemy(c, owner, u)) {
					const auto naval = static_cast<int32_t>(method_at(c, depth, civ3_city_naval_defence, city.addr));
					if (naval > best) {
						best = naval;
						best_city = city;
						best_unit = Unit{c, 0};
						facing = 0;
					}
				}
			}
		} else if (mover != biq::UnitType::land ||
		           static_cast<uint8_t>(virtual_at(c, depth, tile_there(c, x, y).addr, Tile::is_water))) {
			continue;
		}
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
		for (int32_t id = s.first(tile_there(c, x, y), depth); id != -1; id = s.after()) {
			const Unit v = find_unit(units, id);
			if (!v || class_of(c, v) != mover || !exerts(c, v)) continue;
			if (!sees(c, u, v.owner()) || !is_enemy(c, v.owner(), u)) continue;
			const int32_t hit = strength(c, v);
			if (hit > best) {
				best = hit;
				best_city = City{c, 0};
				best_unit = v;
				facing = Field<int32_t>(c.mem, globals::path_opposite + 4 * static_cast<uint32_t>(n));
			}
		}
	}
	if (best == 0) return;

	// The unit's chance of holding out, out of 1024, as the battle's odds of
	// a defence of 16 times its strength against the attack.
	const int32_t defence = direct<units::defence_strength>(c, u);
	const int32_t total = plus(static_cast<int32_t>(static_cast<uint32_t>(defence) << 4), best);
	const auto scaled = static_cast<int32_t>(static_cast<uint32_t>(defence) << 14);
	if (total == 0 || (scaled == INT32_MIN && total == -1)) divide_error(c, "fighter_apply_zone_of_control");
	int32_t chance = scaled / total;
	chance = chance < 1 ? 1 : chance > 0x3ff ? 0x3ff : chance;
	if ((direct<random::draw>(c, the_game(c).random(), 0x400) & 0xFFFF) < chance) return;

	const int32_t screen = Field<int32_t>(c.mem, globals::screen_player);
	if (best_city) {
		if (best_city.owner() == screen || u.owner() == screen) call(c, civ3_play_sound_effect, {coastal_fire_sound});
	} else if (best_unit && best_unit.animation().unknown_111() &&
	           direct<shows_battle>(c, f, best_unit, u, false)) {
		animate(c, f, best_unit, u, to_x, to_y, facing);
	}
	// A hit point, as the original adds it: a damage that would wrap past
	// the largest is 0.
	const int32_t damage = plus(u.damage(), 1);
	u.damage() = damage < 0 ? 0 : damage;
}

} // namespace civ3::fighter

CIV3_ADAPTER(fighter_apply_zone_of_control, civ3::fighter::apply_zone_of_control);
