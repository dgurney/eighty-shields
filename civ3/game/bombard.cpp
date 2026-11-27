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
using rc::Cpu;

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

UnitType type_of(const Cpu& c, const Unit& u) {
	return civ3::the_scenario(c).unit_types()[static_cast<uint32_t>(u.type().get())];
}

int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)); }

bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

// The defence percentage of a tile against a bombard: its river's, for no
// attacker's place, and its buildings', for no owner.
int32_t tile_bonus(Cpu& c, int32_t x, int32_t y) {
	const auto river = civ3::direct<civ3::map::river_defence_bonus>(c, -1, -1, x, y);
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

int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
uint32_t screen_bit(const Cpu& c) {
	const uint32_t id = civ3::player(c, static_cast<uint32_t>(screen_player(c))).id();
	return 1u << (id & 31);
}

// The players' grudges at an attack on one of a player's units or cities.
void aggression(Cpu& c, int32_t attacker, int32_t victim) {
	civ3::direct<civ3::players::count_aggression>(c, civ3::player(c, attacker), victim, 1);
}
void animate(Cpu& c, const Unit& u, int32_t x, int32_t y, bool hit) {
	civ3::direct<civ3::units::bombard_animation>(c, u, x, y, hit);
}
void message(Cpu& c, int32_t x, int32_t y, gaddr<const char> key) {
	civ3::direct<civ3::ui::main_screen_map_message>(c, civ3::the_main_screen(c), x, y, key,
		0);
}
void text_param(Cpu& c, uint32_t index, gaddr<char> text) { civ3::direct<civ3::engine::text_param_string>(c, index,
	text, -1, -1); }
bool on_screen(Cpu& c, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::main_screen_tile_on_screen>(c,
		civ3::the_main_screen(c), x, y, 0, 0) != 0;
}
// The screen redraws a tile the screen player has explored [guess: what the
// flag does].
void mark_seen(Cpu& c, const civ3::Tile& t) {
	if (t.explored() & screen_bit(c)) civ3::the_animator(c).map_redraw() = 1;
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
gaddr<const char> failed_key(const Cpu& c, const Unit& u, bool own) {
	const bool air = type_of(c, u).unit_class() == UnitType::air;
	return own ? (air ? ::civ3::source_literals::str_bomb_failed.ptr() : ::civ3::source_literals::str_bombard_failed.ptr())
	           : (air ? ::civ3::source_literals::str_their_bomb_failed.ptr() : ::civ3::source_literals::str_their_bombard_failed.ptr());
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
		return direct<bombard_city>(c, f, attacker, city, target_buildings, 1);
	const int32_t x = defender.x(), y = defender.y();
	if (!civ3::direct<civ3::units::can_pillage>(c, attacker, x, y))
		return false;
	const int32_t chance =
		chance_of(c, type_of(c, attacker).bombard_strength(), defence_of(c, x, y, 16), "fighter_collateral_damage");
	if (!wins(c, chance)) return false;
	civ3::direct<civ3::units::destroy_tile_improvements>(c, attacker, false, x, y,
		attacker.owner().get());
	return true;
}

bool bombard_city(rc::Cpu& c, Fighter, Unit u, City city, int32_t kind, int32_t min_rate) {
	const UnitType t = type_of(c, u);
	const int32_t rounds = t.rate_of_fire() > min_rate ? t.rate_of_fire() : min_rate;
	if (kind == population) {
		if (city.population().size() > 1) {
			const int32_t base = civ3::the_scenario(c).rules().citizen_defence_bonus();
			const int32_t chance =
				chance_of(c, t.bombard_strength(), defence_of(c, city.x(), city.y(), base), "fighter_bombard_city");
			if (wins_one(c, chance, rounds)) {
				aggression(c, u.owner(), city.owner());
				civ3::direct<civ3::cities::remove_population>(c, city, 1, -1, false);
				if (!multiplayer(c)) animate(c, u, city.x(), city.y(), true);
				const int32_t screen = screen_player(c);
				if (u.owner() == screen || city.owner() == screen) {
					text_param(c, 0, city.name().ptr());
					message(c, city.x(), city.y(), ::source_literals::str_pop_destroyed.ptr());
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
	if (kind != target_buildings) return false;
	const int32_t base = civ3::the_scenario(c).rules().building_defence_bonus();
	const int32_t chance = chance_of(c, t.bombard_strength(), defence_of(c, city.x(), city.y(), base), "fighter_bombard_city");
	if (wins_one(c, chance, rounds)) {
		bool destroyed = false;
		if (civ3::direct<civ3::cities::destroy_building>(c, city,
			u.owner().get())) {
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
	civ3::storage_t<uint8_t> nothing_destroyed_storage = static_cast<uint8_t>(direction);
	constexpr uint32_t depth = 8;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	direct_at<map::neighbor_offset>(c, depth, direction, dx, dy);
	const int32_t step_x = civ3::deref(c, dx), step_y = civ3::deref(c, dy);
	if (multiplayer(c) && direct<net::check_current_combat>(c, the_mp_object(c), x, y)) {
		civ3::temp_str(c).bytes()[0] = 0;

		const gaddr<const char> notice = direct<engine::text_buffer_check_ptr>(
		    c, the_text_buffer(c), text_labels(c)[labels::bombard_in_combat / 4].get());
		civ3::bytes_of(temp_str(c)).strcpy(Bytes(c, notice));
		civ3::direct<civ3::ui::message_log_add>(c, civ3::the_main_gui(c), civ3::temp_str(c).ptr(), x, y);
		return;
	}
	if (x == neighbour && y == neighbour) {
		x = direct<map::wrap_x>(c, the_map(c), plus(u.x(), step_x));
		y = direct<map::wrap_y>(c, the_map(c), plus(u.y(), step_y));
	}
	const City city = direct<map::city_at>(c, x, y);
	civ3::Local<uint8_t> nothing_destroyed = civ3::local_view<uint8_t>(nothing_destroyed_storage);
	if (city) {
		nothing_destroyed = 0;
		const int32_t cls = type_of(c, u).unit_class();
		if (cls == UnitType::land || cls == UnitType::sea) {
			const int32_t bonus = tile_bonus(c, city.x(), city.y());
			const int32_t strength = cls == UnitType::land ? direct<cities::bombard_defence>(c, city)
			                                               : direct<cities::naval_bombard_defence>(c, city);
			const int32_t defence = times(strength, plus(bonus, 100)) / 100;
			if (defence > 0) {
				const int32_t chance = chance_of(c, type_of(c, u).bombard_strength(), defence, "fighter_bombard_tile");
				if (!wins_one(c, chance, type_of(c, u).rate_of_fire())) {
					animate(c, u, x, y, false);
					return;
				}
				aggression(c, u.owner(), city.owner());
				const int32_t building = cls == UnitType::land
					? direct<cities::bombard_building>(c, city, nothing_destroyed.ptr())
					: direct<cities::naval_bombard_building>(c, city, nothing_destroyed.ptr());
				animate(c, u, x, y, true);
				if (!nothing_destroyed.get()) {
					const int32_t screen = screen_player(c);
					if (u.owner() == screen || city.owner() == screen) {
						text_param(c, 0, city.name().ptr());
						const biq::Building record = civ3::the_scenario(c).buildings()[static_cast<uint32_t>(building)];
						text_param(c, 1, record.name().ptr());
						message(c, city.x(), city.y(), ::civ3::source_literals::str_facility_destroyed.ptr());
					}
					return;
				}
			}
		} else if (cls == UnitType::air) {
			const int32_t targets = direct<air_bombard_targets>(c, f, u, x, y);
			const uint32_t kinds = 4 + (targets > 8) + (targets > 4);
			if (direct<bombard_city>(c, f, u, city, draw(c, kinds), 0)) return;
		}
	}

	const bool sea_lethal = direct<units::has_ability>(c, u, UnitType::lethal_sea);
	const bool land_lethal = direct<units::has_ability>(c, u, UnitType::lethal_land);
	const Unit d = direct<bombard_defender>(c, f, u, x, y, u.owner(), land_lethal, sea_lethal);
	if (!d) {
		if (city)
			direct<bombard_city>(c, f, u, city, draw(c, 2), 0);
		else
			animate(c, u, x, y, false);
		return;
	}
	const bool shows = direct<shows_battle>(c, f, u, d, false);
	if (d.state() != Unit::fortified && d.state() != kept_state) civ3::direct<civ3::units::set_state>(c,
		d, 0);
	int32_t chance = direct<odds>(c, f, u, d, true, false);
	if (shows) {
		d.unknown_1dc() = 1;
		civ3::the_animator(c).animating() = 0;
		if (!multiplayer(c))
			civ3::direct<civ3::ui::main_screen_show_tile>(c, civ3::the_main_screen(c), x, y);
		civ3::direct<civ3::ui::animator_collect_units>(c, civ3::the_animator(c));
		if (!multiplayer(c)) {
			civ3::direct<civ3::ui::animator_run>(c, civ3::the_animator(c));
			civ3::direct<civ3::ui::animator_wait>(c, civ3::the_animator(c),
				static_cast<int32_t>(start_pause), 0);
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
		if (shows && !multiplayer(c)) civ3::direct<civ3::ui::animator_wait>(c, civ3::the_animator(c),
			static_cast<int32_t>(hit_pause), 0);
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
				mp::queue_animation(c, d.id(), death_animation, u.owner(), platform::timer::milliseconds(c));
			else
				civ3::direct<civ3::ui::animator_play_unit>(c, civ3::the_animator(c),
					d, static_cast<int32_t>(death_animation), 0);
		}
		direct<units::score_kill>(c, u, d, false);
		if (multiplayer(c))
			direct<net::despawn>(c, the_mp_object(c), d.id(), u.owner(), 0, 0, 0, 0);
		else
			civ3::direct<civ3::units::despawn>(c, d, u.owner().get(), false, false, false,
				false, false, false);
	}
	// The despawned defender's memory is read and written all the same.
	if (hit) {
		const int32_t screen = screen_player(c);
		if (u.owner() == screen || d.owner() == screen) {
			const bool air = type_of(c, u).unit_class() == UnitType::air, own = u.owner() == screen;
			message(c, x, y,
			        own ? (air ? ::source_literals::str_unit_bomb_succeeded.ptr() : ::source_literals::str_unit_bombard_succeeded.ptr())
			            : (air ? ::source_literals::str_their_unit_bomb_succeeded.ptr() : ::source_literals::str_their_unit_bombard_succeeded.ptr()));
		}
	} else {
		animate(c, u, x, y, false);
		const int32_t screen = screen_player(c);
		if (u.owner() == screen || d.owner() == screen) message(c, x, y, failed_key(c, u, u.owner() == screen));
	}
	if (shows) {
		d.unknown_1dc() = 0;
		civ3::the_animator(c).animating() = 0;
	}
}

void missile_bombard(rc::Cpu& c, Fighter f, Unit u, int32_t direction) {
	constexpr uint32_t depth = 8;

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	direct_at<map::neighbor_offset>(c, depth, direction, dx.ptr(), dy.ptr());
	const int32_t x = direct_at<map::wrap_x>(c, depth, the_map(c), plus(u.x(), dx));
	const int32_t y = direct_at<map::wrap_y>(c, depth, the_map(c), plus(u.y(), dy));
	const Unit d = direct<bombard_defender>(c, f, u, x, y, u.owner(), true, true);
	if (!d) {
		if (const City city = direct<map::city_at>(c, x, y)) {
			const int32_t kind = draw(c, 2);
			direct<bombard_city>(c, f, u, city, kind, 0);
		}
	} else {
		const bool shows = direct<shows_battle>(c, f, u, d, false);
		if (d.state() != Unit::fortified && d.state() != kept_state)
			civ3::direct<civ3::units::set_state>(c, d, 0);
		const int32_t chance = direct<odds>(c, f, u, d, true, false);
		if (shows) {
			d.unknown_1dc() = 1;
			civ3::the_animator(c).animating() = 1;
			if (!multiplayer(c))
				civ3::direct<civ3::ui::main_screen_show_tile>(c, civ3::the_main_screen(c), x, y);
			civ3::direct<civ3::ui::animator_collect_units>(c, civ3::the_animator(c));
			civ3::direct<civ3::ui::animator_run>(c, civ3::the_animator(c));
		}
		// odds always returns 1..1023: the original's separate zero-odds
		// removal path cannot run.
		bool hit = false, killed = false;
		for (int32_t round = 0; round < type_of(c, u).rate_of_fire(); ++round) {
			if (!wins(c, chance)) continue;
			if (shows) {
				civ3::direct<civ3::ui::animator_run>(c, civ3::the_animator(c));
				if (!multiplayer(c)) civ3::direct<civ3::ui::animator_wait>(c, civ3::the_animator(c),
					static_cast<int32_t>(start_pause), 0);
			}
			const int32_t damage = plus(d.damage(), 1);
			d.damage() = damage < 0 ? 0 : damage;
			hit = true;
			if (!multiplayer(c)) animate(c, u, x, y, true);
			if (shows && !multiplayer(c)) civ3::direct<civ3::ui::animator_wait>(c,
				civ3::the_animator(c), 200, 0);
			if (plus(direct<units::max_hit_points>(c, d), -d.damage()) <= 0) {
				aggression(c, u.owner(), d.owner());
				killed = true;
				break;
			}
		}
		if (killed) {
			if (shows && direct<shows_battle>(c, f, u, d, true)) {
				if (multiplayer(c))
					mp::queue_animation(c, d.id(), death_animation, u.owner(), platform::timer::milliseconds(c));
				else
					civ3::direct<civ3::ui::animator_play_unit>(c, civ3::the_animator(c),
						d, static_cast<int32_t>(death_animation), 0);
			}
			if (multiplayer(c))
				direct<net::despawn>(c, the_mp_object(c), d.id(), u.owner(), 0, 0, 0, 0);
			else
				civ3::direct<civ3::units::despawn>(c, d, u.owner().get(), false, false, false,
					false, false, false);
		} else if (!hit && !multiplayer(c)) {
			animate(c, u, x, y, false);
		}
		if (shows) {
			d.unknown_1dc() = 0;
			civ3::the_animator(c).animating() = 1;
		}
	}
	if (multiplayer(c))
		direct<net::despawn>(c, the_mp_object(c), u.id(), 0, 0, 0, 0, 0);
	else
		civ3::direct<civ3::units::despawn>(c, u, 0, false, false, false, false, false, false);
}

void special_bombard(rc::Cpu& c, Fighter f, Unit u, int32_t direction) {
	int32_t direction_slot_storage = direction;
	constexpr uint32_t depth = 0x18;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	direct_at<map::neighbor_offset>(c, depth, direction, dx, dy);
	const int32_t x = direct_at<map::wrap_x>(c, depth, the_map(c), plus(u.x(), civ3::deref(c, dx)));
	const int32_t y = direct_at<map::wrap_y>(c, depth, the_map(c), plus(u.y(), civ3::deref(c, dy)));
	if (const City city = direct<map::city_at>(c, x, y)) {
		if (!direct<cities::takes_special_bombard>(c, city)) {
			animate(c, u, x, y, false);
			return;
		}
		const int32_t kind = draw(c, 3);
		if (direct<bombard_city>(c, f, u, city, kind, 0)) return;
	}
	const units::Stack stack{c, civ3::local_view<int32_t>(direction_slot_storage).ptr()};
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
		civ3::direct<civ3::units::fortification_bonus>(c, d);
		if (!defender) defender = d;
	}
	if (!defender) return;
	direct<shows_battle>(c, f, u, defender, false);
	for (int32_t slot = first(); slot != -1; slot = stack.after()) {
		const Unit d = find_unit(the_unit_list(c), slot);
		if (!target(d)) continue;
		civ3::direct<civ3::units::fortification_bonus>(c, d);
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
		holder = static_cast<uint8_t>(tile_there(c, u.bombard_x(), u.bombard_y()).get_territory(c));
	const int32_t x = u.bombard_x(), y = u.bombard_y();
	if (direct<units::check_bombard_target>(c, u, x, y) &&
	    civ3::player(c, static_cast<uint32_t>(u.owner().get())).at_war()[static_cast<uint32_t>(holder)]) {
		direct<units::bombard>(c, u, x, y);
		return;
	}
	civ3::direct<civ3::units::set_state>(c, u, 0);
}

} // namespace civ3::units

CIV3_ADAPTER(fighter_bombard_roll, civ3::fighter::bombard_roll);
CIV3_ADAPTER(fighter_collateral_damage, civ3::fighter::collateral_damage);
CIV3_ADAPTER(fighter_bombard_city, civ3::fighter::bombard_city);
CIV3_ADAPTER(fighter_bombard_tile, civ3::fighter::bombard_tile);
CIV3_ADAPTER(fighter_missile_bombard, civ3::fighter::missile_bombard);
CIV3_ADAPTER(fighter_special_bombard, civ3::fighter::special_bombard);
CIV3_ADAPTER(unit_auto_bombard, civ3::units::auto_bombard);
