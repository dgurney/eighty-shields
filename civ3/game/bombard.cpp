// Bombardment (civ3/include/civ3/game/fighter.h): the rounds of a unit's
// bombard of a tile, its city's population or buildings and its defender, the
// collateral damage of a battle and a unit's automatic bombardment. The
// original asks some queries again that read only (a unit type's fields, its
// abilities, the defender's hit points); those are asked once.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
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
#include "civ3/guest/frame.h"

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

using civ3::gaddr;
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

UnitType type_of(const Unit& u) {
	return civ3::the_scenario().unit_types()[static_cast<uint32_t>(u.type().get())];
}

int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)); }

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

// The defence percentage of a tile against a bombard: its river's, for no
// attacker's place, and its buildings', for no owner.
int32_t tile_bonus(int32_t x, int32_t y) {
	const auto river = civ3::map::river_defence_bonus(-1, -1, x, y);
	return plus(civ3::map::building_defence_bonus_at(x, y, -1), river);
}

// A defence of `base` behind the tile's bonuses, as a percentage of it.
int32_t defence_of(int32_t x, int32_t y, int32_t base) { return times(plus(tile_bonus(x, y), 100), base) / 100; }

// The defence's chance of winning a round, out of 1024 and from 1 to 1023,
// as fighter_odds gives it.
int32_t chance_of(int32_t bombard, int32_t defence, const char* fn) {
	const int32_t total = plus(bombard, defence);
	const int32_t scaled = static_cast<int32_t>(static_cast<uint32_t>(defence) << 10);
	if (total == 0 || (scaled == INT32_MIN && total == -1)) civ3::divide_error(fn);
	const int32_t chance = scaled / total;
	return chance < 1 ? 1 : chance > 0x3ff ? 0x3ff : chance;
}

int32_t draw(uint32_t limit) { return civ3::random::draw(civ3::the_game().random(), limit); }
// Whether the bombarder wins a round against a defence of that chance.
bool wins(int32_t chance) { return draw(0x400) >= chance; }
// Whether it wins one of `rounds`.
bool wins_one(int32_t chance, int32_t rounds) {
	for (int32_t i = 0; i < rounds; ++i)
		if (wins(chance)) return true;
	return false;
}

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
uint32_t screen_bit() {
	const uint32_t id = civ3::player(static_cast<uint32_t>(screen_player())).id();
	return 1u << (id & 31);
}

// The players' grudges at an attack on one of a player's units or cities.
void aggression(int32_t attacker, int32_t victim) {
	civ3::players::count_aggression(civ3::player(attacker), victim, 1);
}
void animate(const Unit& u, int32_t x, int32_t y, bool hit) {
	civ3::units::bombard_animation(u, x, y, hit);
}
void message(int32_t x, int32_t y, gaddr<const char> key) {
	civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, key, 0);
}
void text_param(uint32_t index, gaddr<char> text) { civ3::engine::text_param_string(index, text, -1, -1); }
bool on_screen(int32_t x, int32_t y) {
	return civ3::ui::main_screen_tile_on_screen(civ3::the_main_screen(), x, y, 0, 0) != 0;
}
// The screen redraws a tile the screen player has explored [guess: what the
// flag does].
void mark_seen(const civ3::Tile& t) {
	if (t.explored() & screen_bit()) civ3::the_animator().map_redraw() = 1;
}

// The tile's index, as the original inlines tile_at's: unchecked.
civ3::Tile tile_there(int32_t x, int32_t y) {
	const civ3::Map map = civ3::the_map();
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
	                                         ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::map::tile(map, index);
}

// The failure of a bombard, told to its owner, or to the victim for one
// that is not its own.
gaddr<const char> failed_key(const Unit& u, bool own) {
	const bool air = type_of(u).unit_class() == UnitType::air;
	return own ? (air ? ::civ3::source_literals::str_bomb_failed.ptr() : ::civ3::source_literals::str_bombard_failed.ptr())
	           : (air ? ::civ3::source_literals::str_their_bomb_failed.ptr() : ::civ3::source_literals::str_their_bombard_failed.ptr());
}

} // namespace

namespace civ3::fighter {

bool bombard_roll(Fighter, Unit u, int32_t x, int32_t y) {
	if (!u) return false;
	const UnitType t = type_of(u);
	if (t.bombard_strength() == 0) return false;
	const int32_t chance = chance_of(t.bombard_strength(), defence_of(x, y, 16), "fighter_bombard_roll");
	return wins_one(chance, t.rate_of_fire());
}

bool collateral_damage(Fighter f, Unit attacker, Unit defender) {
	if (const City city = map::city_at(defender.x(), defender.y()))
		return bombard_city(f, attacker, city, target_buildings, 1);
	const int32_t x = defender.x(), y = defender.y();
	if (!civ3::units::can_pillage(attacker, x, y))
		return false;
	const int32_t chance =
		chance_of(type_of(attacker).bombard_strength(), defence_of(x, y, 16), "fighter_collateral_damage");
	if (!wins(chance)) return false;
	civ3::units::destroy_tile_improvements(attacker, false, x, y, attacker.owner().get());
	return true;
}

bool bombard_city(Fighter, Unit u, City city, int32_t kind, int32_t min_rate) {
	const UnitType t = type_of(u);
	const int32_t rounds = t.rate_of_fire() > min_rate ? t.rate_of_fire() : min_rate;
	if (kind == population) {
		if (city.population().size() > 1) {
			const int32_t base = civ3::the_scenario().rules().citizen_defence_bonus();
			const int32_t chance =
				chance_of(t.bombard_strength(), defence_of(city.x(), city.y(), base), "fighter_bombard_city");
			if (wins_one(chance, rounds)) {
				aggression(u.owner(), city.owner());
				civ3::cities::remove_population(city, 1, -1, false);
				if (!multiplayer()) animate(u, city.x(), city.y(), true);
				const int32_t screen = screen_player();
				if (u.owner() == screen || city.owner() == screen) {
					text_param(0, city.name().ptr());
					message(city.x(), city.y(), ::source_literals::str_pop_destroyed.ptr());
				}
				if (on_screen(city.x(), city.y())) mark_seen(map::tile_at(city.x(), city.y()));
				return true;
			}
		}
		if (!multiplayer()) animate(u, city.x(), city.y(), false);
		const int32_t screen = screen_player();
		if (u.owner() != screen && city.owner() != screen) return true;
		message(city.x(), city.y(), failed_key(u, u.owner() == screen));
		return true;
	}
	if (kind != target_buildings) return false;
	const int32_t base = civ3::the_scenario().rules().building_defence_bonus();
	const int32_t chance = chance_of(t.bombard_strength(), defence_of(city.x(), city.y(), base), "fighter_bombard_city");
	if (wins_one(chance, rounds)) {
		bool destroyed = false;
		if (civ3::cities::destroy_building(city, u.owner().get())) {
			aggression(u.owner(), city.owner());
			destroyed = true;
			animate(u, city.x(), city.y(), true);
		}
		if (on_screen(city.x(), city.y())) mark_seen(tile_there(city.x(), city.y()));
		if (destroyed) return true;
	}
	animate(u, city.x(), city.y(), false);
	if (u.owner() != screen_player()) return true;
	if (type_of(u).actions()[1] & collateral_damage_action) return true;
	message(city.x(), city.y(), failed_key(u, true));
	return true;
}

// The neighbour's offset is in locals 8 and 4 below the entry esp, and the
// flag that a city's bombard destroyed nothing in the direction's argument
// slot, where the original's frame has them.
void bombard_tile(Fighter f, Unit u, int32_t direction, int32_t x, int32_t y) {
	civ3::storage_t<uint8_t> nothing_destroyed_storage = static_cast<uint8_t>(direction);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	map::neighbor_offset(direction, dx, dy);
	const int32_t step_x = civ3::deref(dx), step_y = civ3::deref(dy);
	if (multiplayer() && net::check_current_combat(the_mp_object(), x, y)) {
		civ3::temp_str().bytes()[0] = 0;

		const gaddr<const char> notice = engine::text_buffer_check_ptr(the_text_buffer(), text_labels()[labels::bombard_in_combat / 4].get());
		civ3::bytes_of(temp_str()).strcpy(Bytes(notice));
		civ3::ui::message_log_add(civ3::the_main_gui(), civ3::temp_str().ptr(), x, y);
		return;
	}
	if (x == neighbour && y == neighbour) {
		x = map::wrap_x(the_map(), plus(u.x(), step_x));
		y = map::wrap_y(the_map(), plus(u.y(), step_y));
	}
	const City city = map::city_at(x, y);
	civ3::Local<uint8_t> nothing_destroyed = civ3::local_view<uint8_t>(nothing_destroyed_storage);
	if (city) {
		nothing_destroyed = 0;
		const int32_t cls = type_of(u).unit_class();
		if (cls == UnitType::land || cls == UnitType::sea) {
			const int32_t bonus = tile_bonus(city.x(), city.y());
			const int32_t strength = cls == UnitType::land ? cities::bombard_defence(city)
			                                               : cities::naval_bombard_defence(city);
			const int32_t defence = times(strength, plus(bonus, 100)) / 100;
			if (defence > 0) {
				const int32_t chance = chance_of(type_of(u).bombard_strength(), defence, "fighter_bombard_tile");
				if (!wins_one(chance, type_of(u).rate_of_fire())) {
					animate(u, x, y, false);
					return;
				}
				aggression(u.owner(), city.owner());
				const int32_t building = cls == UnitType::land
					? cities::bombard_building(city, nothing_destroyed.ptr())
					: cities::naval_bombard_building(city, nothing_destroyed.ptr());
				animate(u, x, y, true);
				if (!nothing_destroyed.get()) {
					const int32_t screen = screen_player();
					if (u.owner() == screen || city.owner() == screen) {
						text_param(0, city.name().ptr());
						const biq::Building record = civ3::the_scenario().buildings()[static_cast<uint32_t>(building)];
						text_param(1, record.name().ptr());
						message(city.x(), city.y(), ::civ3::source_literals::str_facility_destroyed.ptr());
					}
					return;
				}
			}
		} else if (cls == UnitType::air) {
			const int32_t targets = air_bombard_targets(f, u, x, y);
			const uint32_t kinds = 4 + (targets > 8) + (targets > 4);
			if (bombard_city(f, u, city, draw(kinds), 0)) return;
		}
	}

	const bool sea_lethal = units::has_ability(u, UnitType::lethal_sea);
	const bool land_lethal = units::has_ability(u, UnitType::lethal_land);
	const Unit d = bombard_defender(f, u, x, y, u.owner(), land_lethal, sea_lethal);
	if (!d) {
		if (city)
			bombard_city(f, u, city, draw(2), 0);
		else
			animate(u, x, y, false);
		return;
	}
	const bool shows = shows_battle(f, u, d, false);
	if (d.state() != Unit::fortified && d.state() != kept_state) civ3::units::set_state(d, 0);
	int32_t chance = odds(f, u, d, true, false);
	if (shows) {
		d.unknown_1dc() = 1;
		civ3::the_animator().animating() = 0;
		if (!multiplayer())
			civ3::ui::main_screen_show_tile(civ3::the_main_screen(), x, y);
		civ3::ui::animator_collect_units(civ3::the_animator());
		if (!multiplayer()) {
			civ3::ui::animator_run(civ3::the_animator());
			civ3::ui::animator_wait(civ3::the_animator(), static_cast<int32_t>(start_pause), 0);
		}
	}
	// A ship in a city defends at half the odds, (chance + 1) * 0.5 as the
	// original's x87 code truncates it.
	if (city && type_of(d).unit_class() == UnitType::sea) chance = (chance + 1) / 2;

	bool hit = false, killed = false;
	for (int32_t round = 0; round < type_of(u).rate_of_fire(); ++round) {
		if (!wins(chance)) continue;
		const int32_t damage = plus(d.damage(), 1);
		d.damage() = damage < 0 ? 0 : damage;
		hit = true;
		animate(u, x, y, true);
		if (shows && !multiplayer()) civ3::ui::animator_wait(civ3::the_animator(), static_cast<int32_t>(hit_pause), 0);
		const int32_t left = plus(units::max_hit_points(d), -d.damage());
		if (left == 1) {
			aggression(u.owner(), d.owner());
			// A defender without a defence, or one the bombarder is not lethal
			// against, keeps its last hit point.
			const int32_t cls = type_of(d).unit_class();
			if (units::defence_strength(d) <= 0 || (cls == UnitType::land && !land_lethal) ||
			    (cls == UnitType::sea && !sea_lethal))
				break;
		} else if (left <= 0) {
			killed = true;
			break;
		}
	}
	if (killed) {
		if (shows && shows_battle(f, u, d, true)) {
			if (multiplayer())
				mp::queue_animation(d.id(), death_animation, u.owner(), platform::timer::milliseconds());
			else
				civ3::ui::animator_play_unit(civ3::the_animator(), d, static_cast<int32_t>(death_animation), 0);
		}
		units::score_kill(u, d, false);
		if (multiplayer())
			net::despawn(the_mp_object(), d.id(), u.owner(), 0, 0, 0, 0);
		else
			civ3::units::despawn(d, u.owner().get(), false, false, false, false, false, false);
	}
	// The despawned defender's memory is read and written all the same.
	if (hit) {
		const int32_t screen = screen_player();
		if (u.owner() == screen || d.owner() == screen) {
			const bool air = type_of(u).unit_class() == UnitType::air, own = u.owner() == screen;
			message(x, y, own ? (air ? ::source_literals::str_unit_bomb_succeeded.ptr() : ::source_literals::str_unit_bombard_succeeded.ptr())
			            : (air ? ::source_literals::str_their_unit_bomb_succeeded.ptr() : ::source_literals::str_their_unit_bombard_succeeded.ptr()));
		}
	} else {
		animate(u, x, y, false);
		const int32_t screen = screen_player();
		if (u.owner() == screen || d.owner() == screen) message(x, y, failed_key(u, u.owner() == screen));
	}
	if (shows) {
		d.unknown_1dc() = 0;
		civ3::the_animator().animating() = 0;
	}
}

void missile_bombard(Fighter f, Unit u, int32_t direction) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	map::neighbor_offset(direction, dx.ptr(), dy.ptr());
	const int32_t x = map::wrap_x(the_map(), plus(u.x(), dx));
	const int32_t y = map::wrap_y(the_map(), plus(u.y(), dy));
	const Unit d = bombard_defender(f, u, x, y, u.owner(), true, true);
	if (!d) {
		if (const City city = map::city_at(x, y)) {
			const int32_t kind = draw(2);
			bombard_city(f, u, city, kind, 0);
		}
	} else {
		const bool shows = shows_battle(f, u, d, false);
		if (d.state() != Unit::fortified && d.state() != kept_state)
			civ3::units::set_state(d, 0);
		const int32_t chance = odds(f, u, d, true, false);
		if (shows) {
			d.unknown_1dc() = 1;
			civ3::the_animator().animating() = 1;
			if (!multiplayer())
				civ3::ui::main_screen_show_tile(civ3::the_main_screen(), x, y);
			civ3::ui::animator_collect_units(civ3::the_animator());
			civ3::ui::animator_run(civ3::the_animator());
		}
		// odds always returns 1..1023: the original's separate zero-odds
		// removal path cannot run.
		bool hit = false, killed = false;
		for (int32_t round = 0; round < type_of(u).rate_of_fire(); ++round) {
			if (!wins(chance)) continue;
			if (shows) {
				civ3::ui::animator_run(civ3::the_animator());
				if (!multiplayer()) civ3::ui::animator_wait(civ3::the_animator(), static_cast<int32_t>(start_pause), 0);
			}
			const int32_t damage = plus(d.damage(), 1);
			d.damage() = damage < 0 ? 0 : damage;
			hit = true;
			if (!multiplayer()) animate(u, x, y, true);
			if (shows && !multiplayer()) civ3::ui::animator_wait(civ3::the_animator(), 200, 0);
			if (plus(units::max_hit_points(d), -d.damage()) <= 0) {
				aggression(u.owner(), d.owner());
				killed = true;
				break;
			}
		}
		if (killed) {
			if (shows && shows_battle(f, u, d, true)) {
				if (multiplayer())
					mp::queue_animation(d.id(), death_animation, u.owner(), platform::timer::milliseconds());
				else
					civ3::ui::animator_play_unit(civ3::the_animator(), d, static_cast<int32_t>(death_animation), 0);
			}
			if (multiplayer())
				net::despawn(the_mp_object(), d.id(), u.owner(), 0, 0, 0, 0);
			else
				civ3::units::despawn(d, u.owner().get(), false, false, false, false, false, false);
		} else if (!hit && !multiplayer()) {
			animate(u, x, y, false);
		}
		if (shows) {
			d.unknown_1dc() = 0;
			civ3::the_animator().animating() = 1;
		}
	}
	if (multiplayer())
		net::despawn(the_mp_object(), u.id(), 0, 0, 0, 0, 0);
	else
		civ3::units::despawn(u, 0, false, false, false, false, false, false);
}

void special_bombard(Fighter f, Unit u, int32_t direction) {
	int32_t direction_slot_storage = direction;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	map::neighbor_offset(direction, dx, dy);
	const int32_t x = map::wrap_x(the_map(), plus(u.x(), civ3::deref(dx)));
	const int32_t y = map::wrap_y(the_map(), plus(u.y(), civ3::deref(dy)));
	if (const City city = map::city_at(x, y)) {
		if (!cities::takes_special_bombard(city)) {
			animate(u, x, y, false);
			return;
		}
		const int32_t kind = draw(3);
		if (bombard_city(f, u, city, kind, 0)) return;
	}
	const units::Stack stack{civ3::local_view<int32_t>(direction_slot_storage).ptr()};
	const auto first = [&] {
		return map::in_bounds(the_map(), x, y)
		           ? stack.first(map::tile_at(x, y)) : -1;
	};
	const auto target = [&](Unit d) {
		return d && !units::containing_army(d) &&
		       type_of(d).unit_class() == UnitType::land &&
		       units::is_visible_to(d, u.owner(), 1);
	};
	Unit defender{0};
	for (int32_t slot = first(); slot != -1; slot = stack.after()) {
		const Unit d = find_unit(the_unit_list(), slot);
		if (!target(d)) continue;
		// These discarded queries include moves_left's civilization callback.
		civ3::units::fortification_bonus(d);
		if (!defender) defender = d;
	}
	if (!defender) return;
	shows_battle(f, u, defender, false);
	for (int32_t slot = first(); slot != -1; slot = stack.after()) {
		const Unit d = find_unit(the_unit_list(), slot);
		if (!target(d)) continue;
		civ3::units::fortification_bonus(d);
		const int32_t chance = odds(f, u, d, true, false);
		for (int32_t round = 0; round < type_of(u).rate_of_fire(); ++round)
			if (wins(chance)) d.unknown_1ed() = 1;
	}
}

} // namespace civ3::fighter

namespace civ3::units {

void auto_bombard(Unit u) {
	// Held by no one, the tile's territory counts, a byte: the original's
	// test of -1 after it never passes.
	int32_t holder = map::holder_at(u.bombard_x(), u.bombard_y(), -1, true);
	if (holder == -1)
		holder = static_cast<uint8_t>(tile_there(u.bombard_x(), u.bombard_y()).get_territory());
	const int32_t x = u.bombard_x(), y = u.bombard_y();
	if (units::check_bombard_target(u, x, y) &&
	    civ3::player(static_cast<uint32_t>(u.owner().get())).at_war()[static_cast<uint32_t>(holder)]) {
		units::bombard(u, x, y);
		return;
	}
	civ3::units::set_state(u, 0);
}

} // namespace civ3::units

