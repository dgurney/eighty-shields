// The handler of the network game's turn's step, the host's, and its
// helpers (civ3/include/civ3/net/received.h).

#include "civ3/engine/unit_art.h"
#include "civ3/net/layer_globals.h"
#include "civ3/game/id_list.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/frame.h"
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
#include "civ3/ui/history_book.h"
#include "civ3/ui/main_screen.h"
#include "platform/process.h"

namespace civ3::net {

namespace {

CIV3_GLOBAL(the_history_book, history_book, HistoryBook);


// Whether this machine is the session's host (is_multiplayer_host, through
// the network interface's jump to it at 0x0047b550 on mp_host).

// Whether (x, y) is on the map, as the step tests a unit's place.

// The bit of a player's id in the game's masks of players.
uint32_t bit_of(const Player& p) { return 1u << (static_cast<uint32_t>(p.id()) & 31); }

// The unit's turn (its vtable's take_turn) and, where it is still on the
// map, its turn's start.
void unit_turn(Unit u) {
	u.take_turn();
	if (civ3::map::in_bounds(civ3::the_map(), u.x(), u.y())) units::start_turn(u);
}

// The frame's two messages: the interval's 0x1064 and the players' contacts'
// 0x1030 below the entry esp (the original's _chkstk of 0x1064 and its
// three pushes); the calls go below them.

} // namespace

void receive_step(MpObject self, MessageHead) {
	civ3::storage_t<ContactsMessage> m_value{};
	const auto fight = [&] { return fight_attacks(self, true); };
	if (fight())
		for (int32_t k = 0; k < 500 && fight(); ++k) {}
	take_occupied_cities(self);
	the_mp_object().waiting() = 1;
	if (civ3::net::is_multiplayer_host()) {
		const int32_t interval = step_interval_of(self, false);
		civ3::storage_t<IntervalMessage> m_storage{};
		const IntervalMessage m = civ3::local_view<IntervalMessage>(m_storage);
		message_make(m.head(), MessageKind::interval, uint32_t{sizeof(IntervalMessageLayout)}, 0u, 0);
		m.interval() = interval;
		civ3::net::send_message_to_all(self, m.as<civ3::net::MessageHead>());
	}
	send_step(self, 0);
	// The turns done of the players' machines, nine bytes.
	Bytes(the_mp_object().turn_done().ptr()).fill(0, 9);
	const MpAbandons abandons = the_mp_abandons();
	const IdList cities = the_city_list();
	for (uint32_t k = 0; k < MpAbandons::count; ++k) {
		const int32_t id = abandons.city()[k];
		if (id == -1) continue;
		const City city = find_city(cities, id);
		if (!city) continue;
		const int32_t steps = abandons.steps()[k];
		if (steps > 0) {
			abandons.steps()[k] = steps - 1;
			continue;
		}
		const int32_t by = abandons.player()[k];
		const int32_t owner = city.owner();
		if (owner == by && player(owner).city_count() > 1)
			ui::main_screen_abandon_city(the_main_screen(), id, by);
		abandons.city()[k] = -1;
		abandons.player()[k] = -1;
		abandons.steps()[k] = -1;
	}
	for (uint32_t p = 0; p < 32; ++p) {
		Field<int32_t> wait = self.audience_wait()[p];
		const int32_t left = wait - 1;
		wait = left;
		wait = left <= 0 ? 0 : left;
	}
	const IdList units = the_unit_list();
	const Game game = the_game();
	if (game_type() != 2) {
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u || !civ3::map::in_bounds(civ3::the_map(), u.x(), u.y())) continue;
			if (!(game.human_players() & bit_of(player(u.owner())))) continue;
			unit_turn(u);
		}
		for (uint32_t p = 0; p < 32; ++p) {
			const Player pl = player(p);
			self.run_sent()[p] = 0;
			const uint32_t bit = bit_of(pl);
			if ((game.player_bits() & bit) && (game.human_players() & bit)) players::begin_turn(pl);
		}
		world::interturn();
	} else {
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u || player(u.owner()).id() != 0 || !civ3::map::in_bounds(civ3::the_map(), u.x(), u.y())) continue;
			unit_turn(u);
		}
		for (uint32_t p = 0; p < 32; ++p) {
			const Player pl = player(p);
			const uint32_t bit = bit_of(pl);
			if (!(game.player_bits() & bit)) continue;
			if (pl.id() != 0 && !(game.human_players() & bit)) continue;
			players::do_production_phase(pl);
			players::begin_turn(pl);
		}
		if (!net_globals::quit_game()) {
			game::ai_diplomacy(game);
			world_turn();
		}
		trade_net::recompute_resources(the_trade_net(), false);
	}
	if (mp_setup::the_mp_setup().game_kind() == mp_setup::saved_game) {
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u) continue;
			if (civ3::net::moves_held(self, u.id())) continue;
			const int32_t used = u.moves_used();
			if (units::max_move_points(u) - used > 0) continue;
			send_unit_moved(self, u, 0);
		}
	}
	if (civ3::net::is_multiplayer_host()) {
		const ContactsMessage m = civ3::local_view<ContactsMessage>(m_value);
		message_make(m.head(), MessageKind::contacts, uint32_t{sizeof(ContactsMessageLayout)}, 0u, 0);
		for (uint32_t p = 0; p < 32; ++p)
			for (uint32_t k = 0; k < 32; ++k) m.contact()[p][k] = player(p).contact()[k].get();
		if (self.started() || sent_before_start(m.head().kind()))
			message_send(int32_t{to_all}, m.head(), static_cast<uint32_t>(guaranteed));
	}
	save::autosave();
	civ3::game::deferred_deletions_flush();
	ui::main_screen_assemble_units(the_main_screen());
	const int32_t step = self.step();
	the_mp_object().waiting() = 0;
	self.progress_from() = step;
	const int32_t interval = mp_setup::the_mp_setup().turn_timer() != -1 ? self.interval().get() : -1;
	self.progress_to() = static_cast<int32_t>(static_cast<uint32_t>((game_type() != 2 ? 1 : 0) + 1) * static_cast<uint32_t>(interval) + static_cast<uint32_t>(step));
}

int32_t step_interval_of(MpObject self, bool set) {
	const biq::GameSetup rules = the_scenario().game_setup();
	const int32_t base = rules.mp_base_time();
	civ3::net::weigh_players(self);
	// The original's arithmetic, which wraps.
	const uint32_t units = static_cast<uint32_t>(self.most_idle_units()) * static_cast<uint32_t>(rules.mp_unit_time());
	const uint32_t cities = static_cast<uint32_t>(self.most_cities()) * static_cast<uint32_t>(rules.mp_city_time());
	int32_t v = static_cast<int32_t>(units + (cities + static_cast<uint32_t>(base)));
	const int32_t timer = mp_setup::the_mp_setup().turn_timer();
	if (timer == 0) v = static_cast<int32_t>(static_cast<uint32_t>(v) * 2);
	else if (timer == 2) v = static_cast<int32_t>(static_cast<uint32_t>(v / 4) * 3);
	v = static_cast<int32_t>(static_cast<uint32_t>(v) * 2);
	if (game_type() == 2) v /= 2;
	if (set) self.interval() = v;
	return v;
}

void take_occupied_cities(MpObject) {
	// The tile's next unit's slot of its chain, the frame's local at 0x10
	// below the entry esp, which tile_units_get writes; the calls go below.
	civ3::storage_t<int32_t> next_storage{};
	const Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const IdList cities = the_city_list();
	const IdList units = the_unit_list();
	const TileUnits list = the_tile_units();
	const Map map = the_map();
	for (int32_t k = 0; k <= cities.last(); ++k) {
		const City city = find_city(cities, k);
		if (!city) continue;
		const int32_t x = city.x(), y = city.y();
		if (!map::in_bounds(map, x, y)) continue;
		const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map.width().get() >> 1) * static_cast<uint32_t>(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff);
		const Tile t = map::tile(map, index);
		const int32_t first = static_cast<int32_t>(t.get_unit());
		int32_t id = tile_units::get(list, first, next.ptr());
		if (id == -1) continue;
		// Of the units there, whether one is the city owner's, and the last
		// of another player's but the barbarians'.
		bool owners = false;
		int32_t taker = 0;
		Unit by(0);
		const int32_t owner = city.owner();
		do {
			if (const Unit u = find_unit(units, id)) {
				const int32_t o = u.owner();
				if (o == owner) owners = true;
				else if (o > 0) {
					taker = o;
					by = u;
				}
			}
			// The chain walked inline, as the original's: a slot outside the
			// slots ends it with no_unit.
			const int32_t slot = next.get();
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				const TileUnitSlot s = list.slots()[slot];
				next.set(s.next().get());
				id = s.unit();
			} else {
				next.set(-1);
				id = list.no_unit();
			}
		} while (id != -1);
		if (!owners && taker > 0) players::capture_city(player(taker), city, by, true, false);
	}
}

void world_turn() {
	world::plague();
	world::climate();
	world::resource_upkeep();
	world::mark_culture_leaders();
	if (!civ3::net::is_multiplayer()) {
		const auto era = [&] { return player(civ3::the_main_screen().screen_player()).era().get(); };
		const HistoryBook book = the_history_book();
		if (era() < 2 && history::years_since(book.ptr()) >= 1000) ui::history_book_show(book);
		if (era() >= 2 && history::years_since(book.ptr()) >= 500) ui::history_book_show(book);
	}
	platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_city_net_update.ptr()));
	trade_net::recompute_city_connections(the_trade_net(), 1);
	world::power_ranking(the_game());
	score::update_averages(the_game());
	++the_game().turn();
	history::record_turn(the_history());
	ui::window_refresh(civ3::the_main_gui().as<Form>());
	net_globals::map_redraw() = 1;
	civ3::engine::unit_art_refresh(civ3::the_unit_art());
	civ3::game::deferred_deletions_flush();
}

} // namespace civ3::net

