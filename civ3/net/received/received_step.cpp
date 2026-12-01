// The handler of the network game's turn's step, the host's, and its
// helpers (civ3/include/civ3/net/received.h).

#include "civ3/engine/unit_art.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/net/senders.h"
#include "civ3/net/layer_globals.h"
#include "civ3/game/id_list.h"
#include "civ3/raw.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_object.h"
#include "civ3/globals.h"
#include "civ3/source_literals.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/poll.h"
#include "civ3/net/received.h"

#include "civ3/game/biq/game_rules.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/battles.h"
#include "civ3/net/mp_setup.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/state.h"
#include "platform/process.h"
#include "civ3/game/state.h"

namespace civ3::net {

namespace {

// Whether this machine is the session's host (is_multiplayer_host, through
// the network interface's jump to it at 0x0047b550 on mp_host).

// Whether (x, y) is on the map, as the step tests a unit's place.

// The bit of a player's id in the game's masks of players.
uint32_t bit_of(Player* p) { return 1u << (static_cast<uint32_t>(p->id) & 31); }

// The unit's turn (its vtable's take_turn) and, where it is still on the
// map, its turn's start.
void unit_turn(Unit* u) {
	u->take_turn(civ3::game_state);
	if (civ3::the_map().in_bounds(u->x, u->y)) u->start_turn(civ3::game_state);
}

// The frame's two messages: the interval's 0x1064 and the players' contacts'
// 0x1030 below the entry esp (the original's _chkstk of 0x1064 and its
// three pushes); the calls go below them.

} // namespace

} // namespace civ3::net

void civ3::MpObject::receive_step(net::MessageHead*) {
	MpObject* self = this;
	net::ContactsMessage m_value{};
	const auto fight = [&] { return self->MpObject::fight_attacks(true); };
	if (fight())
		for (int32_t k = 0; k < 500 && fight(); ++k) {}
	self->MpObject::take_occupied_cities();
	the_mp_object().waiting = 1;
	if (civ3::net::is_multiplayer_host()) {
		const int32_t interval = self->MpObject::step_interval_of(false);
		net::IntervalMessage m_storage{};
		net::IntervalMessage* m = &m_storage;
		m->head.MessageHead::make(net::MessageKind::interval, uint32_t{sizeof(net::IntervalMessage)}, 0u, 0);
		m->interval = interval;
		self->MpObject::send_message_to_all(reinterpret_cast<civ3::net::MessageHead*>(m));
	}
	self->MpObject::send_step(0);
	// The turns done of the players' machines, nine bytes.
	std::memset(civ3::raw_bytes(&the_mp_object().turn_done), 0, 9);
	net::MpAbandons* abandons = &net::the_mp_abandons();
	IdList* cities = &the_city_list();
	for (uint32_t k = 0; k < net::MpAbandons::count; ++k) {
		const int32_t id = abandons->city[k];
		if (id == -1) continue;
		City* city = find_city(cities, id);
		if (!city) continue;
		const int32_t steps = abandons->steps[k];
		if (steps > 0) {
			abandons->steps[k] = steps - 1;
			continue;
		}
		const int32_t by = abandons->player[k];
		const int32_t owner = city->owner;
		if (owner == by && player(civ3::game_state, owner)->city_count > 1)
			the_main_screen().abandon_city(id, by);
		abandons->city[k] = -1;
		abandons->player[k] = -1;
		abandons->steps[k] = -1;
	}
	for (uint32_t p = 0; p < 32; ++p) {
		int32_t& wait = self->audience_wait[p];
		const int32_t left = wait - 1;
		wait = left;
		wait = left <= 0 ? 0 : left;
	}
	IdList* units = &the_unit_list();
	Game* game = &the_game();
	if (net::game_type() != 2) {
		for (int32_t k = 0; k <= units->last; ++k) {
			Unit* u = find_unit(units, k);
			if (!u || !civ3::the_map().in_bounds(u->x, u->y)) continue;
			if (!(game->human_players & net::bit_of(player(civ3::game_state, u->owner)))) continue;
			net::unit_turn(u);
		}
		for (uint32_t p = 0; p < 32; ++p) {
			Player* pl = player(civ3::game_state, p);
			self->run_sent[p] = 0;
			const uint32_t bit = net::bit_of(pl);
			if ((game->player_bits & bit) && (game->human_players & bit)) pl->begin_turn(civ3::game_state);
		}
		world::interturn(civ3::game_state);
	} else {
		for (int32_t k = 0; k <= units->last; ++k) {
			Unit* u = find_unit(units, k);
			if (!u || player(civ3::game_state, u->owner)->id != 0 || !civ3::the_map().in_bounds(u->x, u->y)) continue;
			net::unit_turn(u);
		}
		for (uint32_t p = 0; p < 32; ++p) {
			Player* pl = player(civ3::game_state, p);
			const uint32_t bit = net::bit_of(pl);
			if (!(game->player_bits & bit)) continue;
			if (pl->id != 0 && !(game->human_players & bit)) continue;
			pl->do_production_phase(civ3::game_state);
			pl->begin_turn(civ3::game_state);
		}
		if (!quit_game()) {
			game->ai_diplomacy(civ3::game_state);
			net::world_turn();
		}
		the_trade_net().recompute_resources(civ3::game_state, false);
	}
	if (mp_setup::the_mp_setup().game_kind == mp_setup::saved_game) {
		for (int32_t k = 0; k <= units->last; ++k) {
			Unit* u = find_unit(units, k);
			if (!u) continue;
			if (self->MpObject::moves_held(u->id)) continue;
			const int32_t used = u->moves_used;
			if (u->max_move_points(civ3::game_state) - used > 0) continue;
			self->MpObject::send_unit_moved(u, 0);
		}
	}
	if (civ3::net::is_multiplayer_host()) {
		net::ContactsMessage* m = &m_value;
		m->head.MessageHead::make(net::MessageKind::contacts, uint32_t{sizeof(net::ContactsMessage)}, 0u, 0);
		for (uint32_t p = 0; p < 32; ++p)
			for (uint32_t k = 0; k < 32; ++k) m->contact[p][k] = player(civ3::game_state, p)->contact[k];
		if (self->started() || sent_before_start(m->head.kind))
			message_send(int32_t{net::to_all}, &m->head, static_cast<uint32_t>(net::guaranteed));
	}
	save::autosave(civ3::game_state);
	civ3::game::deferred_deletions_flush(civ3::game_state);
	the_main_screen().assemble_units();
	const int32_t step = self->step;
	the_mp_object().waiting = 0;
	self->progress_from = step;
	const int32_t interval = mp_setup::the_mp_setup().turn_timer != -1 ? self->interval : -1;
	self->progress_to = static_cast<int32_t>(static_cast<uint32_t>((net::game_type() != 2 ? 1 : 0) + 1) * static_cast<uint32_t>(interval) + static_cast<uint32_t>(step));
}

int32_t civ3::MpObject::step_interval_of(bool set) {
	MpObject* self = this;
	biq::GameSetup* rules = &the_scenario().game_setup;
	const int32_t base = rules->mp_base_time;
	self->MpObject::weigh_players();
	// The original's arithmetic, which wraps.
	const uint32_t units = static_cast<uint32_t>(self->most_idle_units) * static_cast<uint32_t>(rules->mp_unit_time);
	const uint32_t cities = static_cast<uint32_t>(self->most_cities) * static_cast<uint32_t>(rules->mp_city_time);
	int32_t v = static_cast<int32_t>(units + (cities + static_cast<uint32_t>(base)));
	const int32_t timer = mp_setup::the_mp_setup().turn_timer;
	if (timer == 0) v = static_cast<int32_t>(static_cast<uint32_t>(v) * 2);
	else if (timer == 2) v = static_cast<int32_t>(static_cast<uint32_t>(v / 4) * 3);
	v = static_cast<int32_t>(static_cast<uint32_t>(v) * 2);
	if (net::game_type() == 2) v /= 2;
	if (set) self->interval = v;
	return v;
}

void civ3::MpObject::take_occupied_cities() {
	// The tile's next unit's slot of its chain, the frame's local at 0x10
	// below the entry esp, which tile_units_get writes; the calls go below.
	int32_t next{};
	IdList* cities = &the_city_list();
	IdList* units = &the_unit_list();
	TileUnits* list = &the_tile_units();
	Map* map = &the_map();
	for (int32_t k = 0; k <= cities->last; ++k) {
		City* city = find_city(cities, k);
		if (!city) continue;
		const int32_t x = city->x, y = city->y;
		if (!map->in_bounds(x, y)) continue;
		const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff);
		Tile* t = map->tile(civ3::game_state, index);
		const int32_t first = static_cast<int32_t>(t->get_unit());
		int32_t id = list->get(first, &next);
		if (id == -1) continue;
		// Of the units there, whether one is the city owner's, and the last
		// of another player's but the barbarians'.
		bool owners = false;
		int32_t taker = 0;
		Unit* by(0);
		const int32_t owner = city->owner;
		do {
			if (Unit* u = find_unit(units, id)) {
				const int32_t o = u->owner;
				if (o == owner) owners = true;
				else if (o > 0) {
					taker = o;
					by = u;
				}
			}
			// The chain walked inline, as the original's: a slot outside the
			// slots ends it with no_unit.
			const int32_t slot = next;
			if (list->slots && slot >= 0 && slot <= list->last) {
				TileUnitSlot* s = &list->slots[slot];
				next = s->next;
				id = s->unit;
			} else {
				next = -1;
				id = list->no_unit;
			}
		} while (id != -1);
		if (!owners && taker > 0) player(civ3::game_state, taker)->capture_city(civ3::game_state, city, by, true, false);
	}
}

namespace civ3::net {

void world_turn() {
	world::plague(civ3::game_state);
	world::climate(civ3::game_state);
	world::resource_upkeep(civ3::game_state);
	world::mark_culture_leaders(civ3::game_state);
	if (!civ3::net::is_multiplayer()) {
		const auto era = [&] { return player(civ3::game_state, civ3::the_main_screen().screen_player)->era; };
		the_history_book().turn(era());
	}
	platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_city_net_update.ptr()));
	the_trade_net().recompute_city_connections(civ3::game_state, 1);
	the_game().power_ranking(civ3::game_state);
	the_game().update_averages(civ3::game_state);
	++the_game().turn;
	the_history().record_turn(civ3::game_state);
	ui::window_refresh(static_cast<Form*>(&civ3::the_main_gui()));
	map_redraw() = 1;
	civ3::the_unit_art().refresh();
	civ3::game::deferred_deletions_flush(civ3::game_state);
}

} // namespace civ3::net

