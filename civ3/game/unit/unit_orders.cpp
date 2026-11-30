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
#include "civ3/guest/global.h"
#include "civ3/guest/override.h"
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

bool by_hand(Unit* u) { return civ3::game::player_is_human(civ3::player(u->owner)->id) && !u->automated; }

int32_t moves_left_now(Unit* u) {
	const int32_t v = u->max_move_points() - u->moves_used;
	return v < 0 ? 0 : v > most_points ? most_points : v;
}
bool alive_now(Unit* u) {
	return u->max_hit_points() - u->damage > 0;
}
void give_orders(Unit* u, int32_t state) {
	u->set_state(state);
}

int32_t tile_index(Unit* u) {
	Map* map = &civ3::the_map();
	return static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xFFFF) >> 1)) & 0xFFFF);
}

void forget_search() {
	TradeNet* net = &civ3::the_trade_net();
	net->key_unit = 0;
	net->key_flags = 0;
	net->key_x = -1;
	net->key_y = -1;
	net->key_player = -1;
}

void clear_visits(int32_t at) {
	TradeNet* net = &civ3::the_trade_net();
	const uint32_t bytes = static_cast<uint32_t>(int32_t{civ3::the_map().tile_count}) * 4;
	std::memset(civ3::raw_bytes(net->per_tile), 0, bytes);
	net->per_tile[at] += 1;
}

int32_t go_to_step(Unit* u, uint32_t flags) {
	const auto step = static_cast<int8_t>(u->pop_next_move());
	if (step) return step;
	return civ3::the_trade_net().set_unit_path(u->x, u->y, u->goto_x, u->goto_y, u, u->owner, flags, static_cast<int32_t*>(nullptr));
}
uint32_t go_to_search(Unit* u) { return go_to_flags | (by_hand(u) ? by_hand_flag : 0); }
bool can_do_job(Unit* u, int32_t job, int32_t x, int32_t y) {
	return civ3::player(u->owner)->can_do_worker_job(job, x, y, false);
}

void step_on(Unit* u, int32_t step) {
	if (step > 0) {
		if (static_cast<int32_t>(u->step(step, false)) == 0) return;
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

} // namespace

void civ3::Unit::go_to_turn() {
	Unit* u = this;
	const int32_t step = go_to_step(u, go_to_search(u));
	if (step > 0) {
		if (static_cast<int32_t>(u->step(step, false)) == 0) {
			if (u->x == u->goto_x && u->y == u->goto_y) give_orders(u, no_orders);
			return;
		}
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

void civ3::Unit::group_turn() {
	Unit* u = this;
	int32_t cursor{};
	IdList* units = &the_unit_list();
	int32_t last = tile_index(u);
	clear_visits(last);
	u->path_length = 0;
	bool any, again;
	for (;;) {
		forget_search();
		bool moving = moves_left_now(u) > 0;
		any = moving;
		if (moving) {
			for (Unit* e = u; e->has_escorters();) {
				e = find_unit(units, e->next_escorter(&cursor, true));
				moving = moves_left_now(e) > 0;
				if (!moving) break;
			}
			any = moving;
		}
		again = moving;
		int32_t step = go_to_step(u, go_to_search(u));
		if (step == 0) break;
		any = true;
		for (Unit* e = u; e;) {
			Unit* leaving = nullptr;
			if (moving) {
				if (static_cast<int32_t>(e->step(step, false)) != 0) leaving = e;
			} else {
				e->moves_used = e->max_move_points();
			}
			if (civ3::net::is_multiplayer() && !moving)
				the_mp_object().MpObject::send_unit_moved(e, e == u ? e->id + moved_id_mark : 0);
			e = e->has_escorters() ? find_unit(units, e->next_escorter(&cursor, true)) : nullptr;
			if (leaving) leaving->leave_group();
		}
		const int32_t at = tile_index(u);
		if (at != last) {
			TradeNet* net = &civ3::the_trade_net();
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
	if (alive_now(u)) give_orders(u, no_orders);
}

void civ3::Unit::road_to_tile() {
	Unit* u = this;
	const auto can = [&](int32_t job) {
		return civ3::player(u->owner)->can_do_worker_job(job, u->x, u->y, false) ||
		       u->job == job;
	};
	const int32_t state = u->state;
	if (state == road_to || state == railroad_to) {
		if (can(road_job)) return u->work_simple_job(road_job);
		if (state == railroad_to && can(railroad_job)) return u->work_simple_job(railroad_job);
	}
	const int32_t step = go_to_step(u, road_flags);
	if (step > 0) {
		if (static_cast<int32_t>(u->step(step, false)) == 0) return;
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

// 0x005b36e0
void civ3::Unit::build_colony() {
	Unit* u = this;
	player(u->owner)->add_colony(u->x, u->y, -1, true);
	if (civ3::game::the_interface().unit_on_screen(u, 0, 0)) {
		Map* map = &the_map();
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xffff) >> 1)) & 0xffff;
		Tile* tile = map->tile(static_cast<int32_t>(index));
		Player* viewer = player(civ3::game::the_interface().screen_player());
		if (tile->explored & (1u << (static_cast<uint32_t>(viewer->id) & 0x1f))) civ3::game::the_interface().redraw_map();
	}
	u->despawn(0, true, false, false, false, false, false);
}

// Original barricade check at 0x00462180 is unreachable (requires y == goto_y when y != goto_y).
void civ3::Unit::colony_turn() {
	Unit* u = this;
	if (civ3::the_map().colony_blocked(u->goto_x, u->goto_y, u->owner) != 0)
		return give_orders(u, no_orders);
	if (u->x == u->goto_x && u->y == u->goto_y) {
		if (!civ3::game::player_is_human(civ3::player(u->owner)->id) && (can_do_job(u, fortress_job, u->x, u->y) || u->job == fortress_job))
			return u->work_simple_job(fortress_job);
		u->build_colony();
		return;
	}
	if (can_do_job(u, road_job, u->x, u->y) || u->job == road_job)
		return u->work_simple_job(road_job);
	if (can_do_job(u, railroad_job, u->x, u->y) || u->job == railroad_job)
		return u->work_simple_job(railroad_job);
	step_on(u, go_to_step(u, road_flags));
}

uint8_t civ3::Unit::has_strong_escorts(Unit* other) {
	Unit* u = this;
	int32_t cursor{};
	Map* map = &the_map();
	IdList* units = &the_unit_list();
	const auto wanted = static_cast<int32_t>(u->escorts_needed());
	const auto spread = [](int32_t dx, int32_t dy) {
		const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
		return longer - ((dx + dy) / 2 - shorter + 1) / 2;
	};
	const int32_t across = civ3::wrapping_abs(map->distance_x(u->x, other->x));
	const int32_t reach = spread(across, civ3::wrapping_abs(map->distance_y(u->y, other->y)));
	const auto hit_points = [&](Unit* e) {
		const int32_t v = e->max_hit_points() - e->damage;
		return v < 0 ? 0 : v > most_points ? most_points : v;
	};
	const auto bonus_of = [&](Unit* e) -> int32_t {
		if (Unit* army = e->containing_army()) return army->fortification_bonus();
		if (civ3::scenario::unit_type(e->type)->unit_class != UnitType::land) return 0;
		if (static_cast<uint8_t>(map::tile_at(e->x, e->y)->is_water())) return 0;
		if (e->state != fortified || e->moves_left() <= 0) return 0;
		return civ3::the_scenario().rules.fortification_defence_bonus;
	};
	const auto strength = [&](Unit* e, int32_t hp, int32_t bonus) {
		return static_cast<int32_t>(static_cast<uint32_t>(e->defence_strength()) * static_cast<uint32_t>(bonus + 100) * static_cast<uint32_t>(hp)) / 100;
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
		if (the_fighter().prefer_defender(u, own, e, strength(e, their_hp, their_bonus), true)) continue;
		if (++strong > wanted) return true;
	}
	return false;
}

uint8_t civ3::Unit::carry_out_orders() {
	Unit* u = this;
	const auto person_online = [&] { return civ3::net::is_multiplayer() && civ3::game::player_is_human(civ3::player(u->owner)->id); };
	const int32_t state = u->state;
	if (state >= Unit::first_job && state <= Unit::last_job) {
		u->work_simple_job(state - Unit::first_job);
	} else if (state == Unit::go_to) {
		if (person_online()) {
			if (moves_left_now(u) != 0) {
				int32_t steps = 0;
				while (u->state == Unit::go_to && steps < most_steps) {
					u->go_to_turn();
					++steps;
					if (moves_left_now(u) == 0) break;
				}
				if (steps >= most_steps) u->moves_used = u->max_move_points();
			}
		} else {
			u->go_to_turn();
		}
	} else if (state == road_to || state == railroad_to) {
		u->road_to_tile();
	} else if (state == Unit::colony) {
		u->colony_turn();
	} else if (state == Unit::irrigate) {
		u->auto_irrigate();
	} else if (state == Unit::trade_routes) {
		u->auto_trade_routes();
	} else if (state == Unit::clear_forest) {
		u->auto_clear_forest();
	} else if (state == Unit::clear_swamp) {
		u->auto_clear_swamp();
	} else if (state == Unit::clear_pollution) {
		u->auto_clear_pollution();
	} else if (state == Unit::city_tiles) {
		u->auto_city_tiles();
	} else if (state == Unit::explore) {
		if (person_online()) {
			while (moves_left_now(u) != 0 && u->state == Unit::explore) u->explore_turn();
		} else {
			u->explore_turn();
		}
	} else if (state == Unit::heal) {
		u->go_heal();
	} else if (state == Unit::fleeing) {
		bool flees = false;
		if (!static_cast<uint8_t>(u->escorter_here())) {
			const bool bold = u->has_ability(0x11) || (civ3::scenario::unit_type(u->type)->ai_strategies & (1u << 13));
			flees = static_cast<uint8_t>(civ3::player(u->owner)->find_enemy_near(static_cast<uint32_t>(u->x), static_cast<uint32_t>(u->y), true, (static_cast<uint8_t>(bold ? 0u : 1u) != 0), false, true, false, 0x51, nullptr)) != 0;
		}
		if (flees) u->flee();
		else give_orders(u, fortified);
	} else if (state == fleeing_1d) {
		u->flee();
	} else if (state == Unit::raiding) {
		u->raid();
	} else if (state == Unit::auto_bombard) {
		u->auto_bombard_turn();
	} else if (state == Unit::auto_air_bombard || state == Unit::auto_precision_strike) {
		const int32_t holder = map::holder_at(u->bombard_x, u->bombard_y, -1, true);
		const bool aimed = state == Unit::auto_air_bombard ? u->check_bombard_target(u->bombard_x, u->bombard_y)
		                                           : u->check_precision_strike_target(u->bombard_x, u->bombard_y);
		if (!aimed || (holder != -1 && !civ3::player(u->owner)->at_war[holder])) give_orders(u, no_orders);
		else if (state == Unit::auto_air_bombard) u->bombard(u->bombard_x, u->bombard_y);
		else u->precision_strike(u->bombard_x, u->bombard_y);
	} else if (state == Unit::exhausted) {
		give_orders(u, no_orders);
	}
	return !alive_now(u);
}

void civ3::Unit::standing_orders(int32_t pass) {
	Unit* u = this;
	static constexpr uint8_t strategy[12] = {16, 17, 15, 5, 11, 7, 6, 2, 8, 0, 1, 4};
	constexpr uint32_t naval = 1u << 9 | 1u << 10 | 1u << 17;
	if (static_cast<uint32_t>(pass) > 14) return;
	const uint32_t s = civ3::scenario::unit_type(u->type)->ai_strategies;
	const bool take = pass < 12 ? (s >> strategy[pass] & 1) != 0 : pass == 12 ? !(s & naval) : pass == 13 ? (s & naval) != 0 : true;
	if (take) u->take_turn();
}

// 0x00467571
void civ3::Unit::take_turn() {
	Unit* u = this;
	int32_t first_cursor{};
	int32_t cursor{};
	IdList* units = &the_unit_list();
	if (u->group_move) {
		if (civ3::net::is_multiplayer() && moves_left_now(u) == 0) return;
		if (civ3::net::is_multiplayer()) {
			u->path_length = 0;
			forget_search();
		}
		if (u->escorted_unit() == -1) return u->group_turn();
		Unit* head = find_unit(units, u->escorted_unit());
		while (head->escorted_unit() != -1) head = find_unit(units, head->escorted_unit());
		head->take_turn();
		return;
	}
	if (!by_hand(u)) {
		const int32_t state = u->state;
		if (state == fleeing_1d ||
		    ((state == fortified || state == sentry) &&
		     (u->container == -1 || civ3::scenario::unit_type(u->type)->unit_class == air)))
			give_orders(u, no_orders);
	}
	if (u->state != fortified && u->state != sentry) {
		for (int32_t id = u->next_escorter(&first_cursor, true); id != -1;
		     id = u->next_escorter(&first_cursor, false))
			if (Unit* e = find_unit(units, id)) e->take_turn();
	}
	int32_t last = -1;
	if (civ3::game::player_is_human(civ3::player(u->owner)->id) && u->escorted_unit() == -1) {
		last = tile_index(u);
		clear_visits(last);
	}
	u->path_length = 0;
	int32_t terraformers = 0;
	for (int32_t steps = 0;;) {
		const int32_t state = u->state;
		if (state == fortified || state == sentry) return;
		const int32_t left = u->max_move_points() - u->moves_used;
		if (left <= 0) return;
		if (!alive_now(u)) return;
		if (civ3::net::is_multiplayer() && !u->network_ready) return;
		if (civ3::net::is_multiplayer()) u->path_length = 0;
		forget_search();
		if (u->state == no_orders) {
			if (by_hand(u)) return;
			if (u->ai_dispatch()) return;
			if (civ3::scenario::unit_type(u->type)->ai_strategies & (1u << terraform)) ++terraformers;
		} else if (static_cast<uint8_t>(u->carry_out_orders())) {
			return;
		}
		for (int32_t id = u->next_escorter(&cursor, true); id != -1; id = u->next_escorter(&cursor, false))
			if (Unit* e = find_unit(units, id)) e->take_turn();
		if (last != -1) {
			const int32_t at = tile_index(u);
			if (at != last) {
				const int32_t visits = by_hand(u) && u->state == no_orders ? 1 : 2;
				TradeNet* net = &civ3::the_trade_net();
				if (net->per_tile[at] == visits) u->wake();
				net->per_tile[at] += 1;
				last = at;
			}
		}
		if (++steps > most_steps || terraformers > most_terraform) return;
	}
}

