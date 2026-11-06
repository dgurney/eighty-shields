// Bombardment (civ3/include/civ3/game/fighter.h, docs/re/combat.md,
// "Bombardment"): the rounds of a unit's bombard of a tile, its city's
// population or buildings and its defender, the collateral damage of a
// battle and a unit's automatic bombardment. The original asks some queries again
// that read only (a unit type's fields, its abilities, the defender's hit
// points); those are asked once.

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
#include "civ3/override.h"

#include <cstdint>

CIV3_RECOMPILED(map_river_defence_bonus);
CIV3_RECOMPILED(player_count_aggression);
CIV3_RECOMPILED(unit_bombard_animation);
CIV3_RECOMPILED(unit_fortification_bonus);
CIV3_RECOMPILED(unit_can_pillage);
CIV3_RECOMPILED(unit_destroy_tile_improvements);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(unit_despawn);
CIV3_RECOMPILED(city_destroy_building);
CIV3_RECOMPILED(city_bombard_defence);
CIV3_RECOMPILED(city_naval_bombard_defence);
CIV3_RECOMPILED(city_bombard_building);
CIV3_RECOMPILED(city_naval_bombard_building);
CIV3_RECOMPILED(fighter_air_bombard_targets);
CIV3_RECOMPILED(city_has_special_bombard_defence);
CIV3_RECOMPILED(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_RECOMPILED(main_screen_show_tile);
CIV3_RECOMPILED(animator_start_battle);
CIV3_RECOMPILED(animator_run);
CIV3_RECOMPILED(animator_wait);
CIV3_RECOMPILED(animator_play_unit);
CIV3_RECOMPILED(text_param_string);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_RECOMPILED(mp_check_current_combat);
CIV3_RECOMPILED(mp_despawn);
CIV3_RECOMPILED(message_log_add);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::City;
using civ3::Fighter;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

// The abilities of lethal land and sea bombardment.
constexpr int32_t lethal_land = 0x1b, lethal_sea = 0x1c;
// The special action of collateral damage (UnitType::actions[1]), whose
// bombarders' failures the screen does not report.
constexpr uint32_t collateral_damage_action = 0x10080000;
// What the original's caller passes for a place of "the neighbour".
constexpr int32_t neighbour = -500;
// The kinds of a city's bombard.
constexpr int32_t population = 0, buildings = 1;
// The states a defender keeps when bombarded: fortified and 0xf.
constexpr int32_t kept_state = 0x0f;
// The animation of a unit's death, and the pauses of a battle's start and
// of a round's hit, in milliseconds.
constexpr uint32_t death_animation = 6, start_pause = 0x96, hit_pause = 0x12c;
constexpr uint32_t player_size = sizeof(civ3::PlayerLayout);

UnitType type_of(const Cpu& c, const Unit& u) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[static_cast<uint32_t>(u.type().get())];
}

int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)); }

bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }

// The defence percentage of a tile against a bombard: its river's, for no
// attacker's place, and its buildings', for no owner.
int32_t tile_bonus(Cpu& c, int32_t x, int32_t y) {
	const auto river = static_cast<int32_t>(civ3::call(
		c, civ3_map_river_defence_bonus, {~0u, ~0u, static_cast<uint32_t>(x), static_cast<uint32_t>(y)}));
	return plus(civ3::direct<civ3::map::building_defence_bonus_at>(c, x, y, -1), river);
}

// A defence of `base` behind the tile's bonuses, as a percentage of it.
int32_t defence_of(Cpu& c, int32_t x, int32_t y, int32_t base) { return times(plus(tile_bonus(c, x, y), 100), base) / 100; }

// The defence's chance of winning a round, out of 1024 and from 1 to 1023,
// as fighter_odds gives it.
int32_t chance_of(Cpu& c, int32_t bombard, int32_t defence, const char* fn) {
	const int32_t total = plus(bombard, defence);
	const int32_t scaled = static_cast<int32_t>(static_cast<uint32_t>(defence) << 10);
	if (total == 0 || (scaled == INT32_MIN && total == -1)) civ3::divide_error(c, fn);
	const int32_t chance = scaled / total;
	return chance < 1 ? 1 : chance > 0x3ff ? 0x3ff : chance;
}

int32_t draw(Cpu& c, uint32_t limit) { return civ3::direct<civ3::random::draw>(c, civ3::the_game(c).random(), limit); }
// Whether the bombarder wins a round against a defence of that chance.
bool wins(Cpu& c, int32_t chance) { return draw(c, 0x400) >= chance; }
// Whether it wins one of `rounds`.
bool wins_one(Cpu& c, int32_t chance, int32_t rounds) {
	for (int32_t i = 0; i < rounds; ++i)
		if (wins(c, chance)) return true;
	return false;
}

uint32_t player_of(int32_t p) { return civ3::globals::players + static_cast<uint32_t>(p) * player_size; }
int32_t screen_player(const Cpu& c) { return civ3::Field<int32_t>(c.mem, civ3::globals::screen_player); }
uint32_t screen_bit(const Cpu& c) {
	const uint32_t id = civ3::Field<uint32_t>(c.mem, civ3::globals::players_id +
	                                                  static_cast<uint32_t>(screen_player(c)) * player_size);
	return 1u << (id & 31);
}

// The players' grudges at an attack on one of a player's units or cities.
void aggression(Cpu& c, int32_t attacker, int32_t victim) {
	civ3::call_method(c, civ3_player_count_aggression, player_of(attacker), {static_cast<uint32_t>(victim), 1});
}
void animate(Cpu& c, const Unit& u, int32_t x, int32_t y, bool hit) {
	civ3::call_method(c, civ3_unit_bombard_animation, u.addr,
	                  {static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(hit)});
}
void message(Cpu& c, int32_t x, int32_t y, uint32_t key) {
	civ3::call_method(c, civ3_main_screen_map_message, civ3::globals::main_screen,
	                  {static_cast<uint32_t>(x), static_cast<uint32_t>(y), key, 0});
}
void text_param(Cpu& c, uint32_t index, uint32_t text) { civ3::call(c, civ3_text_param_string, {index, text, ~0u, ~0u}); }
bool on_screen(Cpu& c, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::call_method(c, civ3_main_screen_tile_on_screen, civ3::globals::main_screen,
	                                              {static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0, 0})) != 0;
}
// The screen redraws a tile the screen player has explored [guess: what the
// flag does].
void mark_seen(Cpu& c, const civ3::Tile& t) {
	if (t.explored() & screen_bit(c)) rc::wr8(c.mem, civ3::globals::map_redraw, 1);
}

// The tile's index, as the original inlines tile_at's: unchecked.
civ3::Tile tile_there(Cpu& c, int32_t x, int32_t y) {
	const civ3::Map map = civ3::the_map(c);
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                                         ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct<civ3::map::tile>(c, map, index);
}

// The failure of a bombard, told to its owner, or to the victim for one
// that is not its own.
uint32_t failed_key(const Cpu& c, const Unit& u, bool own) {
	const bool air = type_of(c, u).unit_class() == UnitType::air;
	return own ? (air ? civ3::globals::str_bomb_failed : civ3::globals::str_bombard_failed)
	           : (air ? civ3::globals::str_their_bomb_failed : civ3::globals::str_their_bombard_failed);
}


} // namespace

namespace civ3::fighter {

bool bombard_roll(rc::Cpu& c, Fighter, Unit u, int32_t x, int32_t y) {
	if (!u) return false;
	const UnitType t = type_of(c, u);
	if (t.bombard_strength() == 0) return false;
	const int32_t chance = chance_of(c, t.bombard_strength(), defence_of(c, x, y, 16), "fighter_bombard_roll");
	return wins_one(c, chance, t.rate_of_fire());
}

bool collateral_damage(rc::Cpu& c, Fighter f, Unit attacker, Unit defender) {
	if (const City city = direct<map::city_at>(c, defender.x(), defender.y()))
		return direct<bombard_city>(c, f, attacker, city, buildings, 1);
	const int32_t x = defender.x(), y = defender.y();
	if (!static_cast<uint8_t>(call_method(c, civ3_unit_can_pillage, attacker.addr,
	                                      {static_cast<uint32_t>(x), static_cast<uint32_t>(y)})))
		return false;
	const int32_t chance =
		chance_of(c, type_of(c, attacker).bombard_strength(), defence_of(c, x, y, 16), "fighter_collateral_damage");
	if (!wins(c, chance)) return false;
	call_method(c, civ3_unit_destroy_tile_improvements, attacker.addr,
	            {0, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(attacker.owner().get())});
	return true;
}

bool bombard_city(rc::Cpu& c, Fighter, Unit u, City city, int32_t kind, int32_t min_rate) {
	const UnitType t = type_of(c, u);
	const int32_t rounds = t.rate_of_fire() > min_rate ? t.rate_of_fire() : min_rate;
	if (kind == population) {
		if (city.population().size() > 1) {
			const int32_t base = Field<int32_t>(c.mem, globals::scenario_citizen_defence_bonus);
			const int32_t chance =
				chance_of(c, t.bombard_strength(), defence_of(c, city.x(), city.y(), base), "fighter_bombard_city");
			if (wins_one(c, chance, rounds)) {
				aggression(c, u.owner(), city.owner());
				civ3::direct<civ3::cities::remove_population>(c, city, 1, -1, false);
				if (!multiplayer(c)) animate(c, u, city.x(), city.y(), true);
				const int32_t screen = screen_player(c);
				if (u.owner() == screen || city.owner() == screen) {
					text_param(c, 0, city.addr + static_cast<uint32_t>(offsetof(City::Layout, name)));
					message(c, city.x(), city.y(), globals::str_pop_destroyed);
				}
				if (on_screen(c, city.x(), city.y())) mark_seen(c, direct<map::tile_at>(c, city.x(), city.y()));
				return true;
			}
		}
		if (!multiplayer(c)) animate(c, u, city.x(), city.y(), false);
		const int32_t screen = screen_player(c);
		if (u.owner() != screen && city.owner() != screen) return true;
		message(c, city.x(), city.y(), failed_key(c, u, u.owner() == screen));
		return true;
	}
	if (kind != buildings) return false;
	const int32_t base = Field<int32_t>(c.mem, globals::scenario_building_defence_bonus);
	const int32_t chance = chance_of(c, t.bombard_strength(), defence_of(c, city.x(), city.y(), base), "fighter_bombard_city");
	if (wins_one(c, chance, rounds)) {
		bool destroyed = false;
		if (static_cast<uint8_t>(call_method(c, civ3_city_destroy_building, city.addr,
		                                     {static_cast<uint32_t>(u.owner().get())}))) {
			aggression(c, u.owner(), city.owner());
			destroyed = true;
			animate(c, u, city.x(), city.y(), true);
		}
		if (on_screen(c, city.x(), city.y())) mark_seen(c, tile_there(c, city.x(), city.y()));
		if (destroyed) return true;
	}
	animate(c, u, city.x(), city.y(), false);
	if (u.owner() != screen_player(c)) return true;
	if (type_of(c, u).actions()[1] & collateral_damage_action) return true;
	message(c, city.x(), city.y(), failed_key(c, u, true));
	return true;
}

// The neighbour's offset is in locals 8 and 4 below the entry esp, and the
// flag that a city's bombard destroyed nothing in the direction's argument
// slot, where the original's frame has them.
void bombard_tile(rc::Cpu& c, Fighter f, Unit u, int32_t direction, int32_t x, int32_t y) {
	const uint32_t entry = c.esp;
	constexpr uint32_t depth = 8;
	const gaddr<int32_t> dx{entry - 8}, dy{entry - 4};
	direct_at<map::neighbor_offset>(c, depth, direction, dx, dy);
	const int32_t step_x = Field<int32_t>(c.mem, dx.addr), step_y = Field<int32_t>(c.mem, dy.addr);
	if (multiplayer(c) && static_cast<uint8_t>(call_method(c, civ3_mp_check_current_combat, globals::mp_object,
	                                                       {static_cast<uint32_t>(x), static_cast<uint32_t>(y)}))) {
		rc::wr8(c.mem, globals::temp_str, 0);
		const uint32_t labels = rc::rd32(c.mem, globals::text_labels);
		copy_str(c, globals::temp_str,
		         call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
		                     {rc::rd32(c.mem, labels + civ3::labels::bombard_in_combat)}));
		call_method(c, civ3_message_log_add, globals::message_log,
		            {globals::temp_str, static_cast<uint32_t>(x), static_cast<uint32_t>(y)});
		return;
	}
	if (x == neighbour && y == neighbour) {
		x = direct<map::wrap_x>(c, the_map(c), plus(u.x(), step_x));
		y = direct<map::wrap_y>(c, the_map(c), plus(u.y(), step_y));
	}
	const City city = direct<map::city_at>(c, x, y);
	const uint32_t nothing_destroyed = entry + 8;
	if (city) {
		rc::wr8(c.mem, nothing_destroyed, 0);
		const int32_t cls = type_of(c, u).unit_class();
		if (cls == UnitType::land || cls == UnitType::sea) {
			const int32_t bonus = tile_bonus(c, city.x(), city.y());
			const auto strength = static_cast<int32_t>(
				call_method(c, cls == UnitType::land ? civ3_city_bombard_defence : civ3_city_naval_bombard_defence, city.addr));
			const int32_t defence = times(strength, plus(bonus, 100)) / 100;
			if (defence > 0) {
				const int32_t chance = chance_of(c, type_of(c, u).bombard_strength(), defence, "fighter_bombard_tile");
				if (!wins_one(c, chance, type_of(c, u).rate_of_fire())) {
					animate(c, u, x, y, false);
					return;
				}
				aggression(c, u.owner(), city.owner());
				const auto building = static_cast<int32_t>(call_method(
					c, cls == UnitType::land ? civ3_city_bombard_building : civ3_city_naval_bombard_building, city.addr,
					{nothing_destroyed}));
				animate(c, u, x, y, true);
				if (!rc::rd8(c.mem, nothing_destroyed)) {
					const int32_t screen = screen_player(c);
					if (u.owner() == screen || city.owner() == screen) {
						text_param(c, 0, city.addr + static_cast<uint32_t>(offsetof(City::Layout, name)));
						const uint32_t record = rc::rd32(c.mem, globals::scenario_buildings) +
						                        static_cast<uint32_t>(building) * sizeof(biq::BuildingLayout);
						text_param(c, 1, record + static_cast<uint32_t>(offsetof(biq::BuildingLayout, name)));
						message(c, city.x(), city.y(), globals::str_facility_destroyed);
					}
					return;
				}
			}
		} else if (cls == UnitType::air) {
			const auto targets = static_cast<int32_t>(call_method(
				c, civ3_fighter_air_bombard_targets, f.addr,
				{u.addr, static_cast<uint32_t>(x), static_cast<uint32_t>(y)}));
			const uint32_t kinds = 4 + (targets > 8) + (targets > 4);
			if (direct<bombard_city>(c, f, u, city, draw(c, kinds), 0)) return;
		}
	}

	const bool sea_lethal = direct<units::has_ability>(c, u, lethal_sea);
	const bool land_lethal = direct<units::has_ability>(c, u, lethal_land);
	const Unit d = direct<bombard_defender>(c, f, u, x, y, u.owner(), land_lethal, sea_lethal);
	if (!d) {
		if (city)
			direct<bombard_city>(c, f, u, city, draw(c, 2), 0);
		else
			animate(c, u, x, y, false);
		return;
	}
	const bool shows = direct<shows_battle>(c, f, u, d, false);
	if (d.state() != Unit::fortified && d.state() != kept_state) call_method(c, civ3_unit_set_state, d.addr, {0});
	int32_t chance = direct<odds>(c, f, u, d, true, false);
	if (shows) {
		d.unknown_1dc() = 1;
		rc::wr8(c.mem, globals::battle_animating, 0);
		if (!multiplayer(c))
			call_method(c, civ3_main_screen_show_tile, globals::main_screen,
			            {static_cast<uint32_t>(x), static_cast<uint32_t>(y)});
		call_method(c, civ3_animator_start_battle, globals::tile_effects);
		if (!multiplayer(c)) {
			call_method(c, civ3_animator_run, globals::tile_effects);
			call_method(c, civ3_animator_wait, globals::tile_effects, {start_pause, 0});
		}
	}
	// A ship in a city defends at half the odds, (chance + 1) * 0.5 as the
	// original's x87 code truncates it.
	if (city && type_of(c, d).unit_class() == UnitType::sea) chance = (chance + 1) / 2;

	bool hit = false, killed = false;
	for (int32_t round = 0; round < type_of(c, u).rate_of_fire(); ++round) {
		if (!wins(c, chance)) continue;
		const int32_t damage = plus(d.damage(), 1);
		d.damage() = damage < 0 ? 0 : damage;
		hit = true;
		animate(c, u, x, y, true);
		if (shows && !multiplayer(c)) call_method(c, civ3_animator_wait, globals::tile_effects, {hit_pause, 0});
		const int32_t left = plus(direct<units::max_hit_points>(c, d), -d.damage());
		if (left == 1) {
			aggression(c, u.owner(), d.owner());
			// A defender without a defence, or one the bombarder is not lethal
			// against, keeps its last hit point.
			const int32_t cls = type_of(c, d).unit_class();
			if (direct<units::defence_strength>(c, d) <= 0 || (cls == UnitType::land && !land_lethal) ||
			    (cls == UnitType::sea && !sea_lethal))
				break;
		} else if (left <= 0) {
			killed = true;
			break;
		}
	}
	if (killed) {
		if (shows && direct<shows_battle>(c, f, u, d, true)) {
			if (multiplayer(c))
				mp::queue_animation(c, d.id(), death_animation, u.owner(), call_import(c, imports::timeGetTime));
			else
				call_method(c, civ3_animator_play_unit, globals::tile_effects, {d.addr, death_animation, 0});
		}
		direct<units::score_kill>(c, u, d, false);
		if (multiplayer(c))
			call_method(c, civ3_mp_despawn, globals::mp_object,
			            {static_cast<uint32_t>(d.id().get()), static_cast<uint32_t>(u.owner().get()), 0, 0, 0, 0});
		else
			call_method(c, civ3_unit_despawn, d.addr, {static_cast<uint32_t>(u.owner().get()), 0, 0, 0, 0, 0, 0});
	}
	// The despawned defender's memory is read and written all the same.
	if (hit) {
		const int32_t screen = screen_player(c);
		if (u.owner() == screen || d.owner() == screen) {
			const bool air = type_of(c, u).unit_class() == UnitType::air, own = u.owner() == screen;
			message(c, x, y,
			        own ? (air ? globals::str_unit_bomb_succeeded : globals::str_unit_bombard_succeeded)
			            : (air ? globals::str_their_unit_bomb_succeeded : globals::str_their_unit_bombard_succeeded));
		}
	} else {
		animate(c, u, x, y, false);
		const int32_t screen = screen_player(c);
		if (u.owner() == screen || d.owner() == screen) message(c, x, y, failed_key(c, u, u.owner() == screen));
	}
	if (shows) {
		d.unknown_1dc() = 0;
		rc::wr8(c.mem, globals::battle_animating, 0);
	}
}

void missile_bombard(rc::Cpu& c, Fighter f, Unit u, int32_t direction) {
	constexpr uint32_t depth = 8;
	const gaddr<int32_t> dx{c.esp - depth}, dy{c.esp - 4};
	direct_at<map::neighbor_offset>(c, depth, direction, dx, dy);
	const int32_t x = direct_at<map::wrap_x>(c, depth, the_map(c), plus(u.x(), Field<int32_t>(c.mem, dx.addr)));
	const int32_t y = direct_at<map::wrap_y>(c, depth, the_map(c), plus(u.y(), Field<int32_t>(c.mem, dy.addr)));
	const Unit d = direct<bombard_defender>(c, f, u, x, y, u.owner(), true, true);
	if (!d) {
		if (const City city = direct<map::city_at>(c, x, y)) {
			const int32_t kind = draw(c, 2);
			direct<bombard_city>(c, f, u, city, kind, 0);
		}
	} else {
		const bool shows = direct<shows_battle>(c, f, u, d, false);
		if (d.state() != Unit::fortified && d.state() != kept_state)
			call_method(c, civ3_unit_set_state, d.addr, {0});
		const int32_t chance = direct<odds>(c, f, u, d, true, false);
		if (shows) {
			d.unknown_1dc() = 1;
			rc::wr8(c.mem, globals::battle_animating, 1);
			if (!multiplayer(c))
				call_method(c, civ3_main_screen_show_tile, globals::main_screen, {static_cast<uint32_t>(x), static_cast<uint32_t>(y)});
			call_method(c, civ3_animator_start_battle, globals::tile_effects);
			call_method(c, civ3_animator_run, globals::tile_effects);
		}
		// odds always returns 1..1023: the original's separate zero-odds
		// removal path cannot run.
		bool hit = false, killed = false;
		for (int32_t round = 0; round < type_of(c, u).rate_of_fire(); ++round) {
			if (!wins(c, chance)) continue;
			if (shows) {
				call_method(c, civ3_animator_run, globals::tile_effects);
				if (!multiplayer(c)) call_method(c, civ3_animator_wait, globals::tile_effects, {start_pause, 0});
			}
			const int32_t damage = plus(d.damage(), 1);
			d.damage() = damage < 0 ? 0 : damage;
			hit = true;
			if (!multiplayer(c)) animate(c, u, x, y, true);
			if (shows && !multiplayer(c)) call_method(c, civ3_animator_wait, globals::tile_effects, {200, 0});
			if (plus(direct<units::max_hit_points>(c, d), -d.damage()) <= 0) {
				aggression(c, u.owner(), d.owner());
				killed = true;
				break;
			}
		}
		if (killed) {
			if (shows && direct<shows_battle>(c, f, u, d, true)) {
				if (multiplayer(c))
					mp::queue_animation(c, d.id(), death_animation, u.owner(), call_import(c, imports::timeGetTime));
				else
					call_method(c, civ3_animator_play_unit, globals::tile_effects, {d.addr, death_animation, 0});
			}
			if (multiplayer(c))
				call_method(c, civ3_mp_despawn, globals::mp_object,
				            {static_cast<uint32_t>(d.id().get()), static_cast<uint32_t>(u.owner().get()), 0, 0, 0, 0});
			else
				call_method(c, civ3_unit_despawn, d.addr, {static_cast<uint32_t>(u.owner().get()), 0, 0, 0, 0, 0, 0});
		} else if (!hit && !multiplayer(c)) {
			animate(c, u, x, y, false);
		}
		if (shows) {
			d.unknown_1dc() = 0;
			rc::wr8(c.mem, globals::battle_animating, 1);
		}
	}
	if (multiplayer(c))
		call_method(c, civ3_mp_despawn, globals::mp_object, {static_cast<uint32_t>(u.id().get()), 0, 0, 0, 0, 0});
	else
		call_method(c, civ3_unit_despawn, u.addr, {0, 0, 0, 0, 0, 0, 0});
}

void special_bombard(rc::Cpu& c, Fighter f, Unit u, int32_t direction) {
	constexpr uint32_t depth = 0x18;
	const gaddr<int32_t> dx{c.esp - 0xc}, dy{c.esp - 8};
	direct_at<map::neighbor_offset>(c, depth, direction, dx, dy);
	const int32_t x = direct_at<map::wrap_x>(c, depth, the_map(c), plus(u.x(), Field<int32_t>(c.mem, dx.addr)));
	const int32_t y = direct_at<map::wrap_y>(c, depth, the_map(c), plus(u.y(), Field<int32_t>(c.mem, dy.addr)));
	if (const City city = direct<map::city_at>(c, x, y)) {
		if (!static_cast<uint8_t>(call_method(c, civ3_city_has_special_bombard_defence, city.addr))) {
			animate(c, u, x, y, false);
			return;
		}
		const int32_t kind = draw(c, 3);
		if (direct<bombard_city>(c, f, u, city, kind, 0)) return;
	}
	const units::Stack stack{c, c.esp + 8};
	const auto first = [&] {
		return direct_at<map::in_bounds>(c, depth, the_map(c), x, y)
		           ? stack.first(direct_at<map::tile_at>(c, depth, x, y), depth) : -1;
	};
	const auto target = [&](Unit d) {
		return d && !direct_at<units::containing_army>(c, depth, d) &&
		       type_of(c, d).unit_class() == UnitType::land &&
		       direct_at<units::is_visible_to>(c, depth, d, u.owner(), 1);
	};
	Unit defender{c, 0};
	for (int32_t slot = first(); slot != -1; slot = stack.after()) {
		const Unit d = find_unit(the_unit_list(c), slot);
		if (!target(d)) continue;
		// These discarded queries include moves_left's civilization callback.
		call_method(c, civ3_unit_fortification_bonus, d.addr);
		if (!defender) defender = d;
	}
	if (!defender) return;
	direct<shows_battle>(c, f, u, defender, false);
	for (int32_t slot = first(); slot != -1; slot = stack.after()) {
		const Unit d = find_unit(the_unit_list(c), slot);
		if (!target(d)) continue;
		call_method(c, civ3_unit_fortification_bonus, d.addr);
		const int32_t chance = direct<odds>(c, f, u, d, true, false);
		for (int32_t round = 0; round < type_of(c, u).rate_of_fire(); ++round)
			if (wins(c, chance)) d.unknown_1ed() = 1;
	}
}

} // namespace civ3::fighter

namespace civ3::units {

void auto_bombard(rc::Cpu& c, Unit u) {
	// Held by no one, the tile's territory counts, a byte: the original's
	// test of -1 after it never passes.
	int32_t holder = direct<map::holder_at>(c, u.bombard_x(), u.bombard_y(), -1, true);
	if (holder == -1)
		holder = static_cast<uint8_t>(tile_there(c, u.bombard_x(), u.bombard_y()).call_virtual(c, Tile::get_territory));
	const int32_t x = u.bombard_x(), y = u.bombard_y();
	if (direct<units::check_bombard_target>(c, u, x, y) &&
	    rc::rd8(c.mem, globals::players_at_war + static_cast<uint32_t>(u.owner().get()) * player_size +
	                       static_cast<uint32_t>(holder))) {
		direct<units::bombard>(c, u, x, y);
		return;
	}
	call_method(c, civ3_unit_set_state, u.addr, {0});
}

} // namespace civ3::units

CIV3_ADAPTER(fighter_bombard_roll, civ3::fighter::bombard_roll);
CIV3_ADAPTER(fighter_collateral_damage, civ3::fighter::collateral_damage);
CIV3_ADAPTER(fighter_bombard_city, civ3::fighter::bombard_city);
CIV3_ADAPTER(fighter_bombard_tile, civ3::fighter::bombard_tile);
CIV3_ADAPTER(fighter_missile_bombard, civ3::fighter::missile_bombard);
CIV3_ADAPTER(fighter_special_bombard, civ3::fighter::special_bombard);
CIV3_ADAPTER(unit_auto_bombard, civ3::units::auto_bombard);
