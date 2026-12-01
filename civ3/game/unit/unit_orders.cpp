// Unit turn loop, order dispatch, movement orders, and escort checks.

#include "civ3/game/ai.h"
#include "civ3/raw.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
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
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {

using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr int32_t no_orders = Unit::no_orders;
constexpr int32_t fortress_job = civ3::biq::WorkerJob::fortress,
                  road_job = civ3::biq::WorkerJob::road, railroad_job = civ3::biq::WorkerJob::railroad;
constexpr uint32_t go_to_flags = 0x101, by_hand_flag = 0x2000, road_flags = 0x143;
constexpr int32_t air = UnitType::air;
constexpr uint32_t terraform = 12;
constexpr int32_t most_steps = 0x100, most_terraform = 4;
constexpr int32_t most_points = 9999;
constexpr int32_t moved_id_mark = 0x7a120;

bool by_hand(civ3::GameState& rules_state, Unit* u) { return civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) && !u->automated; }

int32_t moves_left_now(civ3::GameState& rules_state, Unit* u) {
	const int32_t v = u->max_move_points(rules_state) - u->moves_used;
	return v < 0 ? 0 : v > most_points ? most_points : v;
}
bool alive_now(civ3::GameState& rules_state, Unit* u) {
	return u->max_hit_points(rules_state) - u->damage > 0;
}
void give_orders(civ3::GameState& rules_state, Unit* u, int32_t state) {
	u->set_state(rules_state, state);
}

int32_t tile_index(civ3::GameState& rules_state, Unit* u) {
	Map* map = &rules_state.scenario.map;
	return static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xFFFF) >> 1)) & 0xFFFF);
}

void forget_search(civ3::GameState& rules_state) {
	TradeNet* net = &rules_state.trade_net;
	net->key_unit = 0;
	net->key_flags = 0;
	net->key_x = -1;
	net->key_y = -1;
	net->key_player = -1;
}

void clear_visits(civ3::GameState& rules_state, int32_t at) {
	TradeNet* net = &rules_state.trade_net;
	const uint32_t bytes = static_cast<uint32_t>(int32_t{rules_state.scenario.map.tile_count}) * 4;
	std::memset(civ3::raw_bytes(net->per_tile), 0, bytes);
	net->per_tile[at] += 1;
}

int32_t go_to_step(civ3::GameState& rules_state, Unit* u, uint32_t flags) {
	const auto step = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (step) return step;
	return rules_state.trade_net.set_unit_path(rules_state, u->x, u->y, u->goto_x, u->goto_y, u, u->owner, flags, static_cast<int32_t*>(nullptr));
}
uint32_t go_to_search(civ3::GameState& rules_state, Unit* u) { return go_to_flags | (by_hand(rules_state, u) ? by_hand_flag : 0); }
bool can_do_job(civ3::GameState& rules_state, Unit* u, int32_t job, int32_t x, int32_t y) {
	return civ3::player(rules_state, u->owner)->can_do_worker_job(rules_state, job, x, y, false);
}

void step_on(civ3::GameState& rules_state, Unit* u, int32_t step) {
	if (step > 0) {
		if (static_cast<int32_t>(u->step(rules_state, step, false)) == 0) return;
		if (!alive_now(rules_state, u)) return;
	}
	give_orders(rules_state, u, no_orders);
}

} // namespace

void civ3::Unit::go_to_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	const int32_t step = go_to_step(rules_state, u, go_to_search(rules_state, u));
	if (step > 0) {
		if (static_cast<int32_t>(u->step(rules_state, step, false)) == 0) {
			if (u->x == u->goto_x && u->y == u->goto_y) give_orders(rules_state, u, no_orders);
			return;
		}
		if (!alive_now(rules_state, u)) return;
	}
	give_orders(rules_state, u, no_orders);
}

void civ3::Unit::group_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t cursor{};
	IdList* units = &rules_state.unit_list;
	int32_t last = tile_index(rules_state, u);
	clear_visits(rules_state, last);
	u->path_length = 0;
	bool any, again;
	for (;;) {
		forget_search(rules_state);
		bool moving = moves_left_now(rules_state, u) > 0;
		any = moving;
		if (moving) {
			for (Unit* e = u; e->has_escorters();) {
				e = find_unit(units, e->next_escorter(&cursor, true));
				moving = moves_left_now(rules_state, e) > 0;
				if (!moving) break;
			}
			any = moving;
		}
		again = moving;
		int32_t step = go_to_step(rules_state, u, go_to_search(rules_state, u));
		if (step == 0) break;
		any = true;
		for (Unit* e = u; e;) {
			Unit* leaving = nullptr;
			if (moving) {
				if (static_cast<int32_t>(e->step(rules_state, step, false)) != 0) leaving = e;
			} else {
				e->moves_used = e->max_move_points(rules_state);
			}
			if (civ3::net::is_multiplayer() && !moving)
				the_mp_object().MpObject::send_unit_moved(e, e == u ? e->id + moved_id_mark : 0);
			e = e->has_escorters() ? find_unit(units, e->next_escorter(&cursor, true)) : nullptr;
			if (leaving) leaving->leave_group(rules_state);
		}
		const int32_t at = tile_index(rules_state, u);
		if (at != last) {
			TradeNet* net = &rules_state.trade_net;
			if (net->per_tile[at] == 1) {
				any = false;
				again = false;
			}
			net->per_tile[at] += 1;
			last = at;
		}
		if (!again) {
			if (any && (u->goto_x != u->x || u->goto_y != u->y)) return;
			break;
		}
	}
	if (alive_now(rules_state, u)) give_orders(rules_state, u, no_orders);
}

void civ3::Unit::road_to_tile(civ3::GameState& rules_state) {
	Unit* u = this;
	const auto can = [&](int32_t job) {
		return civ3::player(rules_state, u->owner)->can_do_worker_job(rules_state, job, u->x, u->y, false) ||
		       u->job == job;
	};
	const int32_t state = u->state;
	if (state == road_to || state == railroad_to) {
		if (can(road_job)) return u->work_simple_job(rules_state, road_job);
		if (state == railroad_to && can(railroad_job)) return u->work_simple_job(rules_state, railroad_job);
	}
	const int32_t step = go_to_step(rules_state, u, road_flags);
	if (step > 0) {
		if (static_cast<int32_t>(u->step(rules_state, step, false)) == 0) return;
		if (!alive_now(rules_state, u)) return;
	}
	give_orders(rules_state, u, no_orders);
}

// 0x005b36e0
void civ3::Unit::build_colony(civ3::GameState& rules_state) {
	Unit* u = this;
	player(rules_state, u->owner)->add_colony(rules_state, u->x, u->y, -1, true);
	if (civ3::game::the_interface().unit_on_screen(u, 0, 0)) {
		Map* map = &rules_state.scenario.map;
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xffff) >> 1)) & 0xffff;
		Tile* tile = map->tile(rules_state, static_cast<int32_t>(index));
		Player* viewer = player(rules_state, civ3::game::the_interface().screen_player());
		if (tile->explored & (1u << (static_cast<uint32_t>(viewer->id) & 0x1f))) civ3::game::the_interface().redraw_map();
	}
	u->despawn(rules_state, 0, true, false, false, false, false, false);
}

// Original barricade check at 0x00462180 is unreachable (requires y == goto_y when y != goto_y).
void civ3::Unit::colony_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	if (rules_state.scenario.map.colony_blocked(rules_state, u->goto_x, u->goto_y, u->owner) != 0)
		return give_orders(rules_state, u, no_orders);
	if (u->x == u->goto_x && u->y == u->goto_y) {
		if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) && (can_do_job(rules_state, u, fortress_job, u->x, u->y) || u->job == fortress_job))
			return u->work_simple_job(rules_state, fortress_job);
		u->build_colony(rules_state);
		return;
	}
	if (can_do_job(rules_state, u, road_job, u->x, u->y) || u->job == road_job)
		return u->work_simple_job(rules_state, road_job);
	if (can_do_job(rules_state, u, railroad_job, u->x, u->y) || u->job == railroad_job)
		return u->work_simple_job(rules_state, railroad_job);
	step_on(rules_state, u, go_to_step(rules_state, u, road_flags));
}

uint8_t civ3::Unit::has_strong_escorts(civ3::GameState& rules_state, Unit* other) {
	Unit* u = this;
	int32_t cursor{};
	Map* map = &rules_state.scenario.map;
	IdList* units = &rules_state.unit_list;
	const auto wanted = static_cast<int32_t>(u->escorts_needed(rules_state));
	const auto spread = [](int32_t dx, int32_t dy) {
		const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
		return longer - ((dx + dy) / 2 - shorter + 1) / 2;
	};
	const int32_t across = civ3::wrapping_abs(map->distance_x(u->x, other->x));
	const int32_t reach = spread(across, civ3::wrapping_abs(map->distance_y(u->y, other->y)));
	const auto hit_points = [&](Unit* e) {
		const int32_t v = e->max_hit_points(rules_state) - e->damage;
		return v < 0 ? 0 : v > most_points ? most_points : v;
	};
	const auto bonus_of = [&](Unit* e) -> int32_t {
		if (Unit* army = e->containing_army(rules_state)) return army->fortification_bonus(rules_state);
		if (civ3::scenario::unit_type(rules_state, e->type)->unit_class != UnitType::land) return 0;
		if (static_cast<uint8_t>(map::tile_at(rules_state, e->x, e->y)->is_water())) return 0;
		if (e->state != fortified || e->moves_left(rules_state) <= 0) return 0;
		return rules_state.scenario.rules.fortification_defence_bonus;
	};
	const auto strength = [&](Unit* e, int32_t hp, int32_t bonus) {
		return static_cast<int32_t>(static_cast<uint32_t>(e->defence_strength(rules_state)) * static_cast<uint32_t>(bonus + 100) * static_cast<uint32_t>(hp)) / 100;
	};
	int32_t strong = 0;
	for (int32_t id = u->next_escorter(&cursor, true); id != -1;
	     id = u->next_escorter(&cursor, false)) {
		Unit* e = find_unit(units, id);
		if (!e || e == other) continue;
		int32_t dx = civ3::wrapping_abs(u->x - e->x);
		if ((map->wrap_flags & Map::wraps_x) && dx > map->width / 2) dx = map->width - dx;
		if (spread(civ3::wrapping_abs(dx), civ3::wrapping_abs(map->distance_y(u->y, e->y))) > reach) continue;
		const int32_t their_hp = hit_points(e);
		const int32_t their_bonus = bonus_of(e);
		const int32_t own_hp = hit_points(u);
		const int32_t own = strength(u, own_hp, bonus_of(u));
		if (rules_state.scenario.fighter.prefer_defender(rules_state, u, own, e, strength(e, their_hp, their_bonus), true)) continue;
		if (++strong > wanted) return true;
	}
	return false;
}

uint8_t civ3::Unit::carry_out_orders(civ3::GameState& rules_state) {
	Unit* u = this;
	const auto person_online = [&] { return civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id); };
	const int32_t state = u->state;
	if (state >= Unit::first_job && state <= Unit::last_job) {
		u->work_simple_job(rules_state, state - Unit::first_job);
	} else if (state == Unit::go_to) {
		if (person_online()) {
			if (moves_left_now(rules_state, u) != 0) {
				int32_t steps = 0;
				while (u->state == Unit::go_to && steps < most_steps) {
					u->go_to_turn(rules_state);
					++steps;
					if (moves_left_now(rules_state, u) == 0) break;
				}
				if (steps >= most_steps) u->moves_used = u->max_move_points(rules_state);
			}
		} else {
			u->go_to_turn(rules_state);
		}
	} else if (state == road_to || state == railroad_to) {
		u->road_to_tile(rules_state);
	} else if (state == Unit::colony) {
		u->colony_turn(rules_state);
	} else if (state == Unit::irrigate) {
		u->auto_irrigate(rules_state);
	} else if (state == Unit::trade_routes) {
		u->auto_trade_routes(rules_state);
	} else if (state == Unit::clear_forest) {
		u->auto_clear_forest(rules_state);
	} else if (state == Unit::clear_swamp) {
		u->auto_clear_swamp(rules_state);
	} else if (state == Unit::clear_pollution) {
		u->auto_clear_pollution(rules_state);
	} else if (state == Unit::city_tiles) {
		u->auto_city_tiles(rules_state);
	} else if (state == Unit::explore) {
		if (person_online()) {
			while (moves_left_now(rules_state, u) != 0 && u->state == Unit::explore) u->explore_turn(rules_state);
		} else {
			u->explore_turn(rules_state);
		}
	} else if (state == Unit::heal) {
		u->go_heal(rules_state);
	} else if (state == Unit::fleeing) {
		bool flees = false;
		if (!static_cast<uint8_t>(u->escorter_here(rules_state))) {
			const bool bold = u->has_ability(rules_state, 0x11) || (civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & (1u << 13));
			flees = static_cast<uint8_t>(civ3::player(rules_state, u->owner)->find_enemy_near(rules_state, static_cast<uint32_t>(u->x), static_cast<uint32_t>(u->y), true, (static_cast<uint8_t>(bold ? 0u : 1u) != 0), false, true, false, 0x51, nullptr)) != 0;
		}
		if (flees) u->flee(rules_state);
		else give_orders(rules_state, u, fortified);
	} else if (state == fleeing_1d) {
		u->flee(rules_state);
	} else if (state == Unit::raiding) {
		u->raid(rules_state);
	} else if (state == Unit::auto_bombard) {
		u->auto_bombard_turn(rules_state);
	} else if (state == Unit::auto_air_bombard || state == Unit::auto_precision_strike) {
		const int32_t holder = map::holder_at(rules_state, u->bombard_x, u->bombard_y, -1, true);
		const bool aimed = state == Unit::auto_air_bombard ? u->check_bombard_target(rules_state, u->bombard_x, u->bombard_y)
		                                           : u->check_precision_strike_target(rules_state, u->bombard_x, u->bombard_y);
		if (!aimed || (holder != -1 && !civ3::player(rules_state, u->owner)->at_war[holder])) give_orders(rules_state, u, no_orders);
		else if (state == Unit::auto_air_bombard) u->bombard(rules_state, u->bombard_x, u->bombard_y);
		else u->precision_strike(rules_state, u->bombard_x, u->bombard_y);
	} else if (state == Unit::exhausted) {
		give_orders(rules_state, u, no_orders);
	}
	return !alive_now(rules_state, u);
}

void civ3::Unit::standing_orders(civ3::GameState& rules_state, int32_t pass) {
	Unit* u = this;
	static constexpr uint8_t strategy[12] = {16, 17, 15, 5, 11, 7, 6, 2, 8, 0, 1, 4};
	constexpr uint32_t naval = 1u << 9 | 1u << 10 | 1u << 17;
	if (static_cast<uint32_t>(pass) > 14) return;
	const uint32_t s = civ3::scenario::unit_type(rules_state, u->type)->ai_strategies;
	const bool take = pass < 12 ? (s >> strategy[pass] & 1) != 0 : pass == 12 ? !(s & naval) : pass == 13 ? (s & naval) != 0 : true;
	if (take) u->take_turn(rules_state);
}

// 0x00467571
void civ3::Unit::take_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t first_cursor{};
	int32_t cursor{};
	IdList* units = &rules_state.unit_list;
	if (u->group_move) {
		if (civ3::net::is_multiplayer() && moves_left_now(rules_state, u) == 0) return;
		if (civ3::net::is_multiplayer()) {
			u->path_length = 0;
			forget_search(rules_state);
		}
		if (u->escorted_unit() == -1) return u->group_turn(rules_state);
		Unit* head = find_unit(units, u->escorted_unit());
		while (head->escorted_unit() != -1) head = find_unit(units, head->escorted_unit());
		head->take_turn(rules_state);
		return;
	}
	if (!by_hand(rules_state, u)) {
		const int32_t state = u->state;
		if (state == fleeing_1d ||
		    ((state == fortified || state == sentry) &&
		     (u->container == -1 || civ3::scenario::unit_type(rules_state, u->type)->unit_class == air)))
			give_orders(rules_state, u, no_orders);
	}
	if (u->state != fortified && u->state != sentry) {
		for (int32_t id = u->next_escorter(&first_cursor, true); id != -1;
		     id = u->next_escorter(&first_cursor, false))
			if (Unit* e = find_unit(units, id)) e->take_turn(rules_state);
	}
	int32_t last = -1;
	if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) && u->escorted_unit() == -1) {
		last = tile_index(rules_state, u);
		clear_visits(rules_state, last);
	}
	u->path_length = 0;
	int32_t terraformers = 0;
	for (int32_t steps = 0;;) {
		const int32_t state = u->state;
		if (state == fortified || state == sentry) return;
		const int32_t left = u->max_move_points(rules_state) - u->moves_used;
		if (left <= 0) return;
		if (!alive_now(rules_state, u)) return;
		if (civ3::net::is_multiplayer() && !u->network_ready) return;
		if (civ3::net::is_multiplayer()) u->path_length = 0;
		forget_search(rules_state);
		if (u->state == no_orders) {
			if (by_hand(rules_state, u)) return;
			if (u->ai_dispatch(rules_state)) return;
			if (civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & (1u << terraform)) ++terraformers;
		} else if (static_cast<uint8_t>(u->carry_out_orders(rules_state))) {
			return;
		}
		for (int32_t id = u->next_escorter(&cursor, true); id != -1; id = u->next_escorter(&cursor, false))
			if (Unit* e = find_unit(units, id)) e->take_turn(rules_state);
		if (last != -1) {
			const int32_t at = tile_index(rules_state, u);
			if (at != last) {
				const int32_t visits = by_hand(rules_state, u) && u->state == no_orders ? 1 : 2;
				TradeNet* net = &rules_state.trade_net;
				if (net->per_tile[at] == visits) u->wake(rules_state);
				net->per_tile[at] += 1;
				last = at;
			}
		}
		if (++steps > most_steps || terraformers > most_terraform) return;
	}
}

