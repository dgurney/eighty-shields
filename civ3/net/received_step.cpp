// The handler of the network game's turn's step, the host's, and its
// helpers (civ3/include/civ3/net/received.h).

#include "civ3/net/received.h"

#include "civ3/game/biq/game_rules.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_setup.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/main_screen.h"
#include "platform/process.h"

CIV3_RECOMPILED(mp_fight);
CIV3_HAND_WRITTEN(mp_send_to_all);
CIV3_RECOMPILED(mp_send_step);
CIV3_RECOMPILED(mp_send_unit_moved);
CIV3_RECOMPILED(mp_message_send);
CIV3_HAND_WRITTEN(mp_weigh_players);
CIV3_HAND_WRITTEN(mp_moves_held);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(deferred_deletions_flush);
CIV3_HAND_WRITTEN(unit_art_refresh);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }


// Whether this machine is the session's host (is_multiplayer_host, through
// the network interface's jump to it at 0x0047b550 on mp_host).
bool host(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(method_at(c, depth, civ3_is_multiplayer_host, globals::mp_host)) != 0; }

// Whether (x, y) is on the map, as the step tests a unit's place.
bool on_map(const rc::Cpu& c, int32_t x, int32_t y) {
	const Map map = the_map(c);
	return x >= 0 && x < map.width() && y >= 0 && y < map.height();
}

// The bit of a player's id in the game's masks of players.
uint32_t bit_of(const Player& p) { return 1u << (u32(p.id()) & 31); }

// The unit's turn (its vtable's take_turn) and, where it is still on the
// map, its turn's start.
void unit_turn(rc::Cpu& c, uint32_t depth, Unit u) {
	virtual_at(c, depth, u.addr, Unit::take_turn);
	if (on_map(c, u.x(), u.y())) direct_at<units::start_turn>(c, depth, u);
}

// The frame's two messages: the interval's 0x1064 and the players' contacts'
// 0x1030 below the entry esp (the original's _chkstk of 0x1064 and its
// three pushes); the calls go below them.
constexpr uint32_t frame_depth = 0x1064, interval_at = 0x1064, contacts_at = 0x1030;

} // namespace

void receive_step(rc::Cpu& c, MpObject self, MessageHead) {
	const uint32_t d = frame_depth;
	const auto fight = [&] { return static_cast<uint8_t>(method_at(c, d, civ3_mp_fight, self.addr, {1})) != 0; };
	if (fight())
		for (int32_t k = 0; k < 500 && fight(); ++k) {}
	direct_at<take_occupied_cities>(c, d, self);
	Field<uint8_t>(c.mem, globals::mp_waiting) = 1;
	if (host(c, d)) {
		const int32_t interval = direct_at<step_interval_of>(c, d, self, false);
		const IntervalMessage m(c, c.esp - interval_at);
		direct_at<message_make>(c, d, m.head(), MessageKind::interval, uint32_t{sizeof(IntervalMessageLayout)}, 0u, 0);
		m.interval() = interval;
		method_at(c, d, civ3_mp_send_to_all, self.addr, {m.addr});
	}
	method_at(c, d, civ3_mp_send_step, self.addr, {0});
	// The turns done of the players' machines, nine bytes.
	guest_fill(c, globals::mp_turn_done, 0, 9);
	const MpAbandons abandons = the_mp_abandons(c);
	const IdList cities = the_city_list(c);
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
		if (owner == by && player(c, u32(owner)).city_count() > 1)
			direct_at<ui::main_screen_abandon_city>(c, d, the_main_screen(c), id, by);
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
	const IdList units = the_unit_list(c);
	const Game game = the_game(c);
	if (game_type(c) != 2) {
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u || !on_map(c, u.x(), u.y())) continue;
			if (!(game.human_players() & bit_of(player(c, u32(u.owner()))))) continue;
			unit_turn(c, d, u);
		}
		for (uint32_t p = 0; p < 32; ++p) {
			const Player pl = player(c, p);
			self.run_sent()[p] = 0;
			const uint32_t bit = bit_of(pl);
			if ((game.player_bits() & bit) && (game.human_players() & bit)) direct_at<players::begin_turn>(c, d, pl);
		}
		direct_at<world::interturn>(c, d);
	} else {
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u || player(c, u32(u.owner())).id() != 0 || !on_map(c, u.x(), u.y())) continue;
			unit_turn(c, d, u);
		}
		for (uint32_t p = 0; p < 32; ++p) {
			const Player pl = player(c, p);
			const uint32_t bit = bit_of(pl);
			if (!(game.player_bits() & bit)) continue;
			if (pl.id() != 0 && !(game.human_players() & bit)) continue;
			direct_at<players::do_production_phase>(c, d, pl);
			direct_at<players::begin_turn>(c, d, pl);
		}
		if (!Field<int32_t>(c.mem, globals::quit_game)) {
			direct_at<game::ai_diplomacy>(c, d, game);
			direct_at<world_turn>(c, d);
		}
		direct_at<trade_net::recompute_resources>(c, d, TradeNet(c, globals::trade_net), false);
	}
	if (Field<int32_t>(c.mem, globals::mp_game_kind) == mp_setup::saved_game) {
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u) continue;
			if (static_cast<uint8_t>(method_at(c, d, civ3_mp_moves_held, self.addr, {u32(u.id())}))) continue;
			const int32_t used = u.moves_used();
			if (direct_at<units::max_move_points>(c, d, u) - used > 0) continue;
			method_at(c, d, civ3_mp_send_unit_moved, self.addr, {u.addr, 0});
		}
	}
	if (host(c, d)) {
		const ContactsMessage m(c, c.esp - contacts_at);
		direct_at<message_make>(c, d, m.head(), MessageKind::contacts, uint32_t{sizeof(ContactsMessageLayout)}, 0u, 0);
		for (uint32_t p = 0; p < 32; ++p)
			for (uint32_t k = 0; k < 32; ++k) m.contact()[p][k] = player(c, p).contact()[k].get();
		if (self.started() || sent_before_start(m.head().kind()))
			call_at(c, d, civ3_mp_message_send, {u32(to_all), m.addr, guaranteed});
	}
	direct_at<save::autosave>(c, d);
	call_at(c, d, civ3_deferred_deletions_flush);
	direct_at<ui::main_screen_assemble_units>(c, d, the_main_screen(c));
	const int32_t step = self.step();
	Field<uint8_t>(c.mem, globals::mp_waiting) = 0;
	self.progress_from() = step;
	const int32_t interval = Field<int32_t>(c.mem, globals::mp_turn_timer) != -1 ? self.interval().get() : -1;
	self.progress_to() = static_cast<int32_t>(u32((game_type(c) != 2 ? 1 : 0) + 1) * u32(interval) + u32(step));
}

int32_t step_interval_of(rc::Cpu& c, MpObject self, bool set) {
	const biq::GameSetup rules = the_scenario(c).game_setup();
	const int32_t base = rules.mp_base_time();
	call_method(c, civ3_mp_weigh_players, self.addr);
	// The original's arithmetic, which wraps.
	const uint32_t units = u32(self.most_idle_units()) * u32(rules.mp_unit_time());
	const uint32_t cities = u32(self.most_cities()) * u32(rules.mp_city_time());
	int32_t v = static_cast<int32_t>(units + (cities + u32(base)));
	const int32_t timer = Field<int32_t>(c.mem, globals::mp_turn_timer);
	if (timer == 0) v = static_cast<int32_t>(u32(v) * 2);
	else if (timer == 2) v = static_cast<int32_t>(u32(v / 4) * 3);
	v = static_cast<int32_t>(u32(v) * 2);
	if (game_type(c) == 2) v /= 2;
	if (set) self.interval() = v;
	return v;
}

void take_occupied_cities(rc::Cpu& c, MpObject) {
	// The tile's next unit's slot of its chain, the frame's local at 0x10
	// below the entry esp, which tile_units_get writes; the calls go below.
	constexpr uint32_t depth = 0x10;
	const uint32_t next_at = c.esp - depth;
	const IdList cities = the_city_list(c);
	const IdList units = the_unit_list(c);
	const TileUnits list = the_tile_units(c);
	const Map map = the_map(c);
	for (int32_t k = 0; k <= cities.last(); ++k) {
		const City city = find_city(cities, k);
		if (!city) continue;
		const int32_t x = city.x(), y = city.y();
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
		const int32_t index = static_cast<int32_t>((u32(map.width().get() >> 1) * u32(y) + (static_cast<uint16_t>(x) >> 1)) & 0xffff);
		const Tile t = direct_at<map::tile>(c, depth, map, index);
		const int32_t first = static_cast<int32_t>(t.call_virtual(c, Tile::get_unit));
		int32_t id = direct_at<tile_units::get>(c, depth, list, first, gaddr<int32_t>(next_at));
		if (id == -1) continue;
		// Of the units there, whether one is the city owner's, and the last
		// of another player's but the barbarians'.
		bool owners = false;
		int32_t taker = 0;
		Unit by(c, 0);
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
			const int32_t slot = Field<int32_t>(c.mem, next_at);
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				const TileUnitSlot s = list.slots()[u32(slot)];
				Field<int32_t>(c.mem, next_at) = s.next().get();
				id = s.unit();
			} else {
				Field<int32_t>(c.mem, next_at) = -1;
				id = list.no_unit();
			}
		} while (id != -1);
		if (!owners && taker > 0) direct_at<players::capture_city>(c, depth, player(c, u32(taker)), city, by, true, false);
	}
}

void world_turn(rc::Cpu& c) {
	direct<world::plague>(c);
	direct<world::climate>(c);
	direct<world::resource_upkeep>(c);
	direct<world::mark_culture_leaders>(c);
	if (!static_cast<uint8_t>(call(c, civ3_is_multiplayer))) {
		const auto era = [&] { return player(c, u32(Field<int32_t>(c.mem, globals::screen_player))).era().get(); };
		const HistoryBook book(c, globals::history_book);
		if (era() < 2 && direct<history::years_since>(c, gaddr<void>(book.addr)) >= 1000) direct<ui::history_book_show>(c, book);
		if (era() >= 2 && direct<history::years_since>(c, gaddr<void>(book.addr)) >= 500) direct<ui::history_book_show>(c, book);
	}
	platform::process::debug_output(c, globals::str_city_net_update);
	direct<trade_net::recompute_city_connections>(c, TradeNet(c, globals::trade_net), 1);
	direct<world::power_ranking>(c, the_game(c));
	direct<score::update_averages>(c, the_game(c));
	++the_game(c).turn();
	direct<history::record_turn>(c, History(c, globals::history));
	direct<ui::window_refresh>(c, Form(c, globals::main_gui));
	Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	call_method(c, civ3_unit_art_refresh, globals::unit_art);
	call(c, civ3_deferred_deletions_flush);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_receive_step, civ3::net::receive_step);
CIV3_ADAPTER(mp_step_interval_of, civ3::net::step_interval_of);
CIV3_ADAPTER(mp_take_occupied_cities, civ3::net::take_occupied_cities);
CIV3_ADAPTER(mp_world_turn, civ3::net::world_turn);
