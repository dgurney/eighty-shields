// The handlers of the network game's received messages of units
// (civ3/include/civ3/net/received.h).

#include "civ3/net/received.h"

#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

CIV3_RECOMPILED(mp_unit_wait);
CIV3_RECOMPILED(mp_send_unit);
CIV3_RECOMPILED(mp_check_current_combat);
CIV3_RECOMPILED(mp_send_unit_moved);
CIV3_RECOMPILED(unit_id_list_append);
CIV3_HAND_WRITTEN(unit_opponent);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(clamp_int);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Unit unit_of(rc::Cpu& c, int32_t id) { return find_unit(the_unit_list(c), id); }

// The unit moved to (x, y), where it is elsewhere: the move that each of the
// sender's commands made first.
void move_to(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	if (u.x() != x || u.y() != y) direct<units::move>(c, u, x, y);
}

// In a network game of the game type whose machines send their units' states
// (mp_game_type 2, as every sender of a unit tests it) [guess: what the type
// is].
bool sends_units(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::mp_game_type) == 2; }

// The unit's state sent to the other players (mp_send_unit).
void send_unit(rc::Cpu& c, MpObject self, Unit u) { call_method(c, civ3_mp_send_unit, self.addr, {u.addr, 0}); }

// The unit's move sent to the other players (mp_send_unit_moved).
void send_moved(rc::Cpu& c, MpObject self, Unit u) { call_method(c, civ3_mp_send_unit_moved, self.addr, {u.addr, 0}); }

// Whether a battle of the network game holds the unit: its opponent one the
// unit list holds (unit_opponent).
bool in_battle(rc::Cpu& c, Unit u) { return call_method(c, civ3_unit_opponent, u.addr + offsetof(UnitLayout, unknown_22c)) != 0; }

// The hit points the unit has left, its type's and experience's less its
// damage, from none up to 9999 (clamp_int's).
int32_t hit_points_left(rc::Cpu& c, Unit u) {
	const int32_t left = direct<units::max_hit_points>(c, u) - u.damage();
	return static_cast<int32_t>(call(c, civ3_clamp_int, {u32(left), 0, 9999}));
}

// What the handlers of a unit's command do last: where the unit is the one
// the main screen has selected (or, the list no longer holding the unit,
// where none is selected), the next unit selected where the preference
// 0x40000000 is set, else this machine's wait for one (mp_unit_wait).
void after_command(rc::Cpu& c, MpObject self, Unit u) {
	if (the_main_screen(c).current_unit() != u.addr) return;
	if (the_game(c).preferences() & 0x40000000u) direct<ui::main_screen_select_unit>(c, the_main_screen(c), 0u, 0u);
	else call_method(c, civ3_mp_unit_wait, self.addr);
}

} // namespace

void receive_unit_set_state(rc::Cpu& c, MpObject self, UnitSetStateMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (u) {
		direct<units::set_state>(c, u, message.state().get());
		u.take_turn_now(c);
		if (sends_units(c)) send_unit(c, self, u);
	}
	after_command(c, self, u);
}

void receive_go_to(rc::Cpu& c, MpObject self, GoToMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (u) {
		move_to(c, u, message.x(), message.y());
		direct<units::set_state>(c, u, int32_t{Unit::go_to});
		u.goto_x() = message.goto_x().get();
		u.goto_y() = message.goto_y().get();
		u.take_turn_now(c);
		if (sends_units(c)) send_unit(c, self, u);
	}
	after_command(c, self, u);
}

void receive_unit_target(rc::Cpu& c, MpObject self, UnitTargetMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (u) {
		move_to(c, u, message.x(), message.y());
		direct<ui::main_screen_unit_target>(c, the_main_screen(c), u, message.target_x().get(), message.target_y().get(),
		                                    message.mode().get());
		u.take_turn_now(c);
		if (sends_units(c)) send_unit(c, self, u);
	}
	after_command(c, self, u);
}

void receive_join(rc::Cpu& c, MpObject self, JoinMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (u) {
		move_to(c, u, message.x(), message.y());
		// None while the unit is in a battle, or one is fought at either
		// tile.
		if (in_battle(c, u)) return;
		const auto fighting = [&](int32_t x, int32_t y) {
			return static_cast<uint8_t>(call_method(c, civ3_mp_check_current_combat, self.addr, {u32(x), u32(y)})) != 0;
		};
		if (fighting(message.target_x(), message.target_y()) || fighting(u.x(), u.y())) return;
		if (message.air())
			direct<ui::main_screen_join_air>(c, the_main_screen(c), u, message.target_x().get(), message.target_y().get(),
			                                 message.like().get());
		else
			direct<ui::main_screen_join>(c, the_main_screen(c), u, message.target_x().get(), message.target_y().get(),
			                             message.like().get());
	}
	after_command(c, self, u);
}

void receive_nuke(rc::Cpu& c, MpObject, NukeMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	const gaddr<uint8_t> victims(message.victims().addr);
	if (message.sdi() != -1 && message.intercepted())
		direct<units::nuke_intercepted>(c, u, message.x().get(), message.y().get(), message.sdi().get(), victims);
	else
		direct<units::nuke_blast>(c, u, message.x().get(), message.y().get(), victims);
}

void receive_air_bombard(rc::Cpu& c, MpObject, AirBombardMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	direct<fighter::bombard_tile>(c, the_fighter(c), u, message.direction().get(), message.x().get(), message.y().get());
	u.status() |= 4u;
	u.moves_used() += Field<int32_t>(c.mem, globals::scenario_road_movement_rate).get();
	direct<units::set_network_ready>(c, u, true);
}


void receive_unit(rc::Cpu& c, MpObject self, UnitMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (u && !in_battle(c, u)) {
		direct<units::start_turn>(c, u);
		u.take_turn_now(c);
		const bool person = (the_game(c).human_players() >> (u32(player(c, u32(u.owner())).id()) & 31) & 1) != 0;
		if (u.state() == Unit::no_orders && person && !u.automated()) send_moved(c, self, u);
		else if (!u.group_move()) send_unit(c, self, u);
	}
	after_command(c, self, u);
}

void receive_unit_command(rc::Cpu& c, MpObject self, UnitCommandMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	move_to(c, u, message.x(), message.y());
	const bool issued = direct<ui::main_screen_issue_command>(c, the_main_screen(c), message.command().get(), u) != 0;
	// The commands that take the unit off the map or out of the game
	// (disband, the city's founding and joining, the upgrade, the
	// pillage's 0x10000040 and 0x10000080) [guess: which each is], and the
	// teleport's 0x10000100, which sends its move.
	const uint32_t command = message.command();
	const bool stays = command != 8 && command != 0x20000001u && command != 0x20001000u && command != 0x10000040u &&
	                   command != 0x10000080u && command != 0x10000100u;
	const Map map = the_map(c);
	if (stays && issued && u.x() >= 0 && u.x() < map.width() && u.y() >= 0 && u.y() < map.height()) {
		u.take_turn_now(c);
		if (sends_units(c)) {
			if (message.command() == 0x10000100u) send_moved(c, self, u);
			else send_unit(c, self, u);
		}
	}
	const CityForm form(c, globals::city_form);
	if (call_method(c, civ3_window_shown, form.addr)) direct<ui::city_form_units_scroll>(c, form, 0, 0);
	after_command(c, self, u);
}

void receive_unit_wake(rc::Cpu& c, MpObject, UnitWakeMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	// Its hit points left, unclamped: none or fewer leaves it.
	if (direct<units::max_hit_points>(c, u) - u.damage() <= 0) return;
	if (direct<ui::main_screen_player_sits_out>(c, the_main_screen(c), u.owner().get())) {
		direct<ui::main_screen_select_unit>(c, the_main_screen(c), 0u, 0u);
		return;
	}
	move_to(c, u, message.x(), message.y());
	direct<units::activate>(c, u);
	if (Field<uint8_t>(c.mem, globals::main_gui_open)) direct<ui::window_refresh>(c, Form(c, globals::main_gui));
}

void receive_unit_order(rc::Cpu& c, MpObject self, UnitOrderMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (u && hit_points_left(c, u) != 0) {
		move_to(c, u, message.x(), message.y());
		if (!(u.status() & 4u)) {
			direct<units::bombard>(c, u, message.target_x().get(), message.target_y().get());
			if (message.by_command()) {
				direct<ui::main_screen_unit_action>(c, the_main_screen(c), u, message.target_x().get(),
				                                    message.target_y().get(), 0x1f);
				send_unit(c, self, u);
			} else {
				send_moved(c, self, u);
			}
		}
	}
	after_command(c, self, u);
}

void receive_rebase(rc::Cpu& c, MpObject self, RebaseMessage message) {
	const Unit u = unit_of(c, message.unit());
	const Unit carrier = unit_of(c, message.carrier());
	if (u && carrier) direct<units::load>(c, u, carrier);
	// The unit's owner, read whether the list holds it or not, as the
	// original's 0x0047a6d1 does: at address 0x34 for none, where the
	// original faults (a bug kept; a unit lost before the message's step
	// would reach it).
	if (u.owner() != Field<int32_t>(c.mem, globals::screen_player)) return;
	after_command(c, self, u);
}

void receive_attack(rc::Cpu& c, MpObject, AttackMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	move_to(c, u, message.x(), message.y());
	u.unknown_230() = message.unknown_230().get();
	direct<units::set_network_ready>(c, u, false);
	call_method(c, civ3_unit_id_list_append, globals::mp_attacks, {u32(u.id())});
}

void receive_pillage(rc::Cpu& c, MpObject, PillageMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	direct<units::destroy_tile_improvements>(c, u, message.bombard() != 0, message.x().get(), message.y().get(),
	                                          message.player().get());
}

} // namespace civ3::net

CIV3_ADAPTER(mp_receive_unit_set_state, civ3::net::receive_unit_set_state);
CIV3_ADAPTER(mp_receive_go_to, civ3::net::receive_go_to);
CIV3_ADAPTER(mp_receive_unit_target, civ3::net::receive_unit_target);
CIV3_ADAPTER(mp_receive_join, civ3::net::receive_join);
CIV3_ADAPTER(mp_receive_nuke, civ3::net::receive_nuke);
CIV3_ADAPTER(mp_receive_air_bombard, civ3::net::receive_air_bombard);
CIV3_ADAPTER(mp_receive_unit, civ3::net::receive_unit);
CIV3_ADAPTER(mp_receive_unit_command, civ3::net::receive_unit_command);
CIV3_ADAPTER(mp_receive_unit_wake, civ3::net::receive_unit_wake);
CIV3_ADAPTER(mp_receive_unit_order, civ3::net::receive_unit_order);
CIV3_ADAPTER(mp_receive_rebase, civ3::net::receive_rebase);
CIV3_ADAPTER(mp_receive_attack, civ3::net::receive_attack);
CIV3_ADAPTER(mp_receive_pillage, civ3::net::receive_pillage);
