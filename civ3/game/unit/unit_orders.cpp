// Unit turn loop, order dispatch, movement orders, and escort checks.

#include "civ3/game/ai.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/senders.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr int32_t no_orders = Unit::no_orders, fortified = Unit::fortified, sentry = Unit::sentry, road_to = Unit::road_to,
                  railroad_to = Unit::railroad_to, fleeing_1d = Unit::fleeing_1d;
constexpr int32_t fortress_job = civ3::biq::WorkerJob::fortress,
                  road_job = civ3::biq::WorkerJob::road, railroad_job = civ3::biq::WorkerJob::railroad;
constexpr uint32_t go_to_flags = 0x101, by_hand_flag = 0x2000, road_flags = 0x143;
constexpr int32_t air = UnitType::air;
constexpr uint32_t terraform = 12;
constexpr int32_t most_steps = 0x100, most_terraform = 4;
constexpr int32_t most_points = 9999;
constexpr int32_t moved_id_mark = 0x7a120;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

UnitType type_of(int32_t type) { return civ3::the_scenario().unit_types()[u32(type)]; }
Player player_of(int32_t p) { return civ3::player(u32(p)); }
bool human(int32_t p) {
	return (civ3::the_game().human_players() & bit(civ3::player(u32(p)).id())) != 0;
}
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
bool by_hand(const Unit& u) { return human(u.owner()) && !u.automated(); }

int32_t moves_left_now(const Unit& u) {
	const int32_t v = minus(civ3::units::max_move_points(u), u.moves_used());
	return v < 0 ? 0 : v > most_points ? most_points : v;
}
bool alive_now(const Unit& u) {
	return minus(civ3::units::max_hit_points(u), u.damage()) > 0;
}
void give_orders(const Unit& u, int32_t state) {
	civ3::units::set_state(u, state);
}

int32_t tile_index(const Unit& u) {
	const Map map = civ3::the_map();
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
}

void forget_search() {
	const TradeNet net = civ3::the_trade_net();
	net.key_unit() = 0;
	net.key_flags() = 0;
	net.key_x() = -1;
	net.key_y() = -1;
	net.key_player() = -1;
}

void clear_visits(int32_t at) {
	const TradeNet net = civ3::the_trade_net();
	const uint32_t bytes = u32(int32_t{civ3::the_map().tile_count()}) * 4;
	civ3::Bytes(net.per_tile().get()).fill(0, bytes);
	net.per_tile()[u32(at)] += 1;
}

int32_t go_to_step(const Unit& u, uint32_t flags) {
	const auto step = static_cast<int8_t>(civ3::units::pop_next_move(u));
	if (step) return step;
	return civ3::trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), u.goto_x(), u.goto_y(), u, u.owner(), flags, civ3::gaddr<int32_t>(nullptr));
}
uint32_t go_to_search(const Unit& u) { return go_to_flags | (by_hand(u) ? by_hand_flag : 0); }
bool can_do_job(const Unit& u, int32_t job, int32_t x, int32_t y) {
	return civ3::players::can_do_worker_job(player_of(u.owner()), job, x, y, false);
}

void step_on(const Unit& u, int32_t step) {
	if (step > 0) {
		if (static_cast<int32_t>(u.step(step, false)) == 0) return;
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

} // namespace

namespace civ3::units {

void go_to(Unit u) {
	const int32_t step = go_to_step(u, go_to_search(u));
	if (step > 0) {
		if (static_cast<int32_t>(u.step(step, false)) == 0) {
			if (u.x() == u.goto_x() && u.y() == u.goto_y()) give_orders(u, no_orders);
			return;
		}
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

void group_turn(Unit u) {
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	const IdList units = the_unit_list();
	int32_t last = tile_index(u);
	clear_visits(last);
	u.path_length() = 0;
	bool any, again;
	for (;;) {
		forget_search();
		bool moving = moves_left_now(u) > 0;
		any = moving;
		if (moving) {
			for (Unit e = u; has_escorters(e);) {
				e = find_unit(units, next_escorter(e, cursor.ptr(), true));
				moving = moves_left_now(e) > 0;
				if (!moving) break;
			}
			any = moving;
		}
		again = moving;
		int32_t step = go_to_step(u, go_to_search(u));
		if (step == 0) break;
		any = true;
		for (Unit e = u; e;) {
			Unit leaving{0};
			if (moving) {
				if (static_cast<int32_t>(e.step(step, false)) != 0) leaving = e;
			} else {
				e.moves_used() = max_move_points(e);
			}
			if (multiplayer() && !moving)
				net::send_unit_moved(the_mp_object(), e, e == u ? e.id() + moved_id_mark : 0);
			e = has_escorters(e) ? find_unit(units, next_escorter(e, cursor.ptr(), true)) : Unit{0};
			if (leaving) leave_group(leaving);
		}
		const int32_t at = tile_index(u);
		if (at != last) {
			const TradeNet net = civ3::the_trade_net();
			if (net.per_tile()[u32(at)] == 1) {
				any = false;
				again = false;
			}
			net.per_tile()[u32(at)] += 1;
			last = at;
		}
		if (!again) {
			if (any && (u.goto_x() != u.x() || u.goto_y() != u.y())) return;
			break;
		}
	}
	if (alive_now(u)) give_orders(u, no_orders);
}

void road_to_tile(Unit u) {
	const auto can = [&](int32_t job) {
		return players::can_do_worker_job(player_of(u.owner()), job, u.x(), u.y(), false) ||
		       u.job() == job;
	};
	const int32_t state = u.state();
	if (state == road_to || state == railroad_to) {
		if (can(road_job)) return work_simple_job(u, road_job);
		if (state == railroad_to && can(railroad_job)) return work_simple_job(u, railroad_job);
	}
	const int32_t step = go_to_step(u, road_flags);
	if (step > 0) {
		if (static_cast<int32_t>(u.step(step, false)) == 0) return;
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

// 0x005b36e0
void build_colony(Unit u) {
	civ3::buildings::add_colony(player(u32(u.owner())), u.x(), u.y(), -1, true);
	if (civ3::ui::main_screen_unit_on_screen(civ3::the_main_screen(), u, 0, 0)) {
		const Map map = the_map();
		const uint32_t index = (u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
		const Tile tile = map::tile(map, static_cast<int32_t>(index));
		const Player viewer = player(u32(civ3::the_main_screen().screen_player()));
		if (tile.explored() & (1u << (u32(viewer.id()) & 0x1f))) civ3::the_animator().map_redraw() = 1;
	}
	civ3::units::despawn(u, 0, true, false, false, false, false, false);
}

// Original barricade check at 0x00462180 is unreachable (requires y == goto_y when y != goto_y).
void colony_turn(Unit u) {
	if (civ3::map::colony_blocked(civ3::the_map(), u.goto_x(), u.goto_y(), u.owner()) != 0)
		return give_orders(u, no_orders);
	if (u.x() == u.goto_x() && u.y() == u.goto_y()) {
		if (!human(u.owner()) && (can_do_job(u, fortress_job, u.x(), u.y()) || u.job() == fortress_job))
			return work_simple_job(u, fortress_job);
		build_colony(u);
		return;
	}
	if (can_do_job(u, road_job, u.x(), u.y()) || u.job() == road_job)
		return work_simple_job(u, road_job);
	if (can_do_job(u, railroad_job, u.x(), u.y()) || u.job() == railroad_job)
		return work_simple_job(u, railroad_job);
	step_on(u, go_to_step(u, road_flags));
}

bool has_strong_escorts(Unit u, Unit other) {
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	const Map map = the_map();
	const IdList units = the_unit_list();
	const auto wanted = static_cast<int32_t>(u.escorts_needed());
	const auto spread = [](int32_t dx, int32_t dy) {
		const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
		return longer - ((dx + dy) / 2 - shorter + 1) / 2;
	};
	const auto magnitude = [](int32_t v) { return v < 0 ? -v : v; };
	const int32_t across = magnitude(map::distance_x(map, u.x(), other.x()));
	const int32_t reach = spread(across, magnitude(map::distance_y(map, u.y(), other.y())));
	const auto hit_points = [&](const Unit& e) {
		const int32_t v = minus(max_hit_points(e), e.damage());
		return v < 0 ? 0 : v > most_points ? most_points : v;
	};
	const auto bonus_of = [&](const Unit& e) -> int32_t {
		if (const Unit army = containing_army(e)) return fortification_bonus(army);
		if (type_of(e.type()).unit_class() != UnitType::land) return 0;
		if (static_cast<uint8_t>(map::tile_at(e.x(), e.y()).is_water())) return 0;
		if (e.state() != fortified || moves_left(e) <= 0) return 0;
		return civ3::the_scenario().rules().fortification_defence_bonus();
	};
	const auto strength = [&](const Unit& e, int32_t hp, int32_t bonus) {
		return static_cast<int32_t>(u32(defence_strength(e)) * u32(bonus + 100) * u32(hp)) / 100;
	};
	int32_t strong = 0;
	for (int32_t id = next_escorter(u, cursor.ptr(), true); id != -1;
	     id = next_escorter(u, cursor.ptr(), false)) {
		const Unit e = find_unit(units, id);
		if (!e || e == other) continue;
		int32_t dx = magnitude(u.x() - e.x());
		if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = map.width() - dx;
		if (spread(magnitude(dx), magnitude(map::distance_y(map, u.y(), e.y()))) > reach) continue;
		const int32_t their_hp = hit_points(e);
		const int32_t their_bonus = bonus_of(e);
		const int32_t own_hp = hit_points(u);
		const int32_t own = strength(u, own_hp, bonus_of(u));
		if (fighter::prefer_defender(the_fighter(), u, own, e, strength(e, their_hp, their_bonus), true)) continue;
		if (++strong > wanted) return true;
	}
	return false;
}

bool carry_out_orders(Unit u) {
	const auto person_online = [&] { return multiplayer() && human(u.owner()); };
	const int32_t state = u.state();
	if (state >= Unit::first_job && state <= Unit::last_job) {
		work_simple_job(u, state - Unit::first_job);
	} else if (state == Unit::go_to) {
		if (person_online()) {
			if (moves_left_now(u) != 0) {
				int32_t steps = 0;
				while (u.state() == Unit::go_to && steps < most_steps) {
					units::go_to(u);
					++steps;
					if (moves_left_now(u) == 0) break;
				}
				if (steps >= most_steps) u.moves_used() = max_move_points(u);
			}
		} else {
			units::go_to(u);
		}
	} else if (state == road_to || state == railroad_to) {
		road_to_tile(u);
	} else if (state == Unit::colony) {
		colony_turn(u);
	} else if (state == Unit::irrigate) {
		auto_irrigate(u);
	} else if (state == Unit::trade_routes) {
		auto_trade_routes(u);
	} else if (state == Unit::clear_forest) {
		auto_clear_forest(u);
	} else if (state == Unit::clear_swamp) {
		auto_clear_swamp(u);
	} else if (state == Unit::clear_pollution) {
		auto_clear_pollution(u);
	} else if (state == Unit::city_tiles) {
		auto_city_tiles(u);
	} else if (state == Unit::explore) {
		if (person_online()) {
			while (moves_left_now(u) != 0 && u.state() == Unit::explore) units::explore(u);
		} else {
			units::explore(u);
		}
	} else if (state == Unit::heal) {
		go_heal(u);
	} else if (state == Unit::fleeing) {
		bool flees = false;
		if (!static_cast<uint8_t>(u.escorter_here())) {
			const bool bold = has_ability(u, 0x11) || (type_of(u.type()).ai_strategies() & (1u << 13));
			flees = static_cast<uint8_t>(civ3::players::find_enemy_near(player_of(u.owner()), u32(u.x()), u32(u.y()), true, (static_cast<uint8_t>(bold ? 0u : 1u) != 0), false, true, false, 0x51, nullptr)) != 0;
		}
		if (flees) flee(u);
		else give_orders(u, fortified);
	} else if (state == fleeing_1d) {
		flee(u);
	} else if (state == Unit::raiding) {
		raid(u);
	} else if (state == Unit::auto_bombard) {
		auto_bombard(u);
	} else if (state == Unit::auto_air_bombard || state == Unit::auto_precision_strike) {
		const int32_t holder = map::holder_at(u.bombard_x(), u.bombard_y(), -1, true);
		const bool aimed = state == Unit::auto_air_bombard ? check_bombard_target(u, u.bombard_x(), u.bombard_y())
		                                           : check_precision_strike_target(u, u.bombard_x(), u.bombard_y());
		if (!aimed || (holder != -1 && !player_of(u.owner()).at_war()[u32(holder)])) give_orders(u, no_orders);
		else if (state == Unit::auto_air_bombard) bombard(u, u.bombard_x(), u.bombard_y());
		else precision_strike(u, u.bombard_x(), u.bombard_y());
	} else if (state == Unit::exhausted) {
		give_orders(u, no_orders);
	}
	return !alive_now(u);
}

void standing_orders(Unit u, int32_t pass) {
	static constexpr uint8_t strategy[12] = {16, 17, 15, 5, 11, 7, 6, 2, 8, 0, 1, 4};
	constexpr uint32_t naval = 1u << 9 | 1u << 10 | 1u << 17;
	if (u32(pass) > 14) return;
	const uint32_t s = type_of(u.type()).ai_strategies();
	const bool take = pass < 12 ? (s >> strategy[pass] & 1) != 0 : pass == 12 ? !(s & naval) : pass == 13 ? (s & naval) != 0 : true;
	if (take) u.take_turn();
}

// 0x00467571
void take_turn(Unit u) {
	civ3::storage_t<int32_t> first_cursor_storage{};
	const civ3::Local<int32_t> first_cursor = civ3::local_view<int32_t>(first_cursor_storage);
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	const IdList units = the_unit_list();
	if (u.group_move()) {
		if (multiplayer() && moves_left_now(u) == 0) return;
		if (multiplayer()) {
			u.path_length() = 0;
			forget_search();
		}
		if (escortee(u) == -1) return group_turn(u);
		Unit head = find_unit(units, escortee(u));
		while (escortee(head) != -1) head = find_unit(units, escortee(head));
		head.take_turn();
		return;
	}
	if (!by_hand(u)) {
		const int32_t state = u.state();
		if (state == fleeing_1d ||
		    ((state == fortified || state == sentry) &&
		     (u.container() == -1 || type_of(u.type()).unit_class() == air)))
			give_orders(u, no_orders);
	}
	if (u.state() != fortified && u.state() != sentry) {
		for (int32_t id = next_escorter(u, first_cursor.ptr(), true); id != -1;
		     id = next_escorter(u, first_cursor.ptr(), false))
			if (const Unit e = find_unit(units, id)) e.take_turn();
	}
	int32_t last = -1;
	if (human(u.owner()) && escortee(u) == -1) {
		last = tile_index(u);
		clear_visits(last);
	}
	u.path_length() = 0;
	int32_t terraformers = 0;
	for (int32_t steps = 0;;) {
		const int32_t state = u.state();
		if (state == fortified || state == sentry) return;
		const int32_t left = minus(max_move_points(u), u.moves_used());
		if (left <= 0) return;
		if (!alive_now(u)) return;
		if (multiplayer() && !u.network_ready()) return;
		if (multiplayer()) u.path_length() = 0;
		forget_search();
		if (u.state() == no_orders) {
			if (by_hand(u)) return;
			if (ai_dispatch(u)) return;
			if (type_of(u.type()).ai_strategies() & (1u << terraform)) ++terraformers;
		} else if (static_cast<uint8_t>(u.carry_out_orders())) {
			return;
		}
		for (int32_t id = next_escorter(u, cursor.ptr(), true); id != -1; id = next_escorter(u, cursor.ptr(), false))
			if (const Unit e = find_unit(units, id)) e.take_turn();
		if (last != -1) {
			const int32_t at = tile_index(u);
			if (at != last) {
				const int32_t visits = by_hand(u) && u.state() == no_orders ? 1 : 2;
				const TradeNet net = civ3::the_trade_net();
				if (net.per_tile()[u32(at)] == visits) wake(u);
				net.per_tile()[u32(at)] += 1;
				last = at;
			}
		}
		if (++steps > most_steps || terraformers > most_terraform) return;
	}
}

} // namespace civ3::units
