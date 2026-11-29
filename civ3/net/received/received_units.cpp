// The handlers of the network game's received messages of units
// (civ3/include/civ3/net/received.h).

#include "civ3/net/screen_views.h"
#include "civ3/net/state.h"
#include "civ3/game/clamp.h"
#include "civ3/net/mp_setup.h"
#include "civ3/game/scenario.h"
#include "civ3/net/received.h"

#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/net/mp_screens.h"
#include "civ3/net/senders.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

// The unit moved to (x, y), where it is elsewhere: the move that each of the
// sender's commands made first.
void move_to(Unit u, int32_t x, int32_t y) {
	if (u.x() != x || u.y() != y) units::move(u, x, y);
}

// In a network game of the game type whose machines send their units' states
// (mp_game_type 2, as every sender of a unit tests it) [guess: what the type
// is].
bool sends_units() { return mp_setup::the_mp_setup().game_type() == 2; }

// The unit's state sent to the other players (mp_send_unit).
void send_unit(MpObject self, Unit u) { net::send_unit(self, u, 0); }

// The unit's move sent to the other players (mp_send_unit_moved).
void send_moved(MpObject self, Unit u) { net::send_unit_moved(self, u, 0); }

// Whether a battle of the network game holds the unit: its opponent one the
// unit list holds (unit_opponent).
bool in_battle(Unit u) {
	return civ3::units::opponent(u.battle()) != 0;
}

// The hit points the unit has left, its type's and experience's less its
// damage, from none up to 9999 (clamp_int's).
int32_t hit_points_left(Unit u) {
	const int32_t left = units::max_hit_points(u) - u.damage();
	return civ3::clamp_int(left, 0, 9999);
}

// What the handlers of a unit's command do last: where the unit is the one
// the main screen has selected (or, the list no longer holding the unit,
// where none is selected), the next unit selected where the preference
// 0x40000000 is set, else this machine's wait for one (mp_unit_wait).
void after_command(MpObject self, Unit u) {
	if (the_main_screen().current_unit() != u) return;
	if (the_game().preferences() & 0x40000000u) ui::main_screen_select_unit(the_main_screen(), Unit::none(), 0u);
	else unit_wait(self);
}

} // namespace

void receive_unit_set_state(MpObject self, UnitSetStateMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (u) {
		units::set_state(u, message.state().get());
		u.take_turn();
		if (sends_units()) send_unit(self, u);
	}
	after_command(self, u);
}

void receive_go_to(MpObject self, GoToMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (u) {
		move_to(u, message.x(), message.y());
		units::set_state(u, int32_t{Unit::go_to});
		u.goto_x() = message.goto_x().get();
		u.goto_y() = message.goto_y().get();
		u.take_turn();
		if (sends_units()) send_unit(self, u);
	}
	after_command(self, u);
}

void receive_unit_target(MpObject self, UnitTargetMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (u) {
		move_to(u, message.x(), message.y());
		ui::main_screen_unit_target(the_main_screen(), u, message.target_x().get(), message.target_y().get(), message.mode().get());
		u.take_turn();
		if (sends_units()) send_unit(self, u);
	}
	after_command(self, u);
}

void receive_join(MpObject self, JoinMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (u) {
		move_to(u, message.x(), message.y());
		// None while the unit is in a battle, or one is fought at either
		// tile.
		if (in_battle(u)) return;
		const auto fighting = [&](int32_t x, int32_t y) {
			return check_current_combat(self, x, y);
		};
		if (fighting(message.target_x(), message.target_y()) || fighting(u.x(), u.y())) return;
		if (message.air())
			ui::main_screen_join_air(the_main_screen(), u, message.target_x().get(), message.target_y().get(), message.like().get());
		else
			ui::main_screen_join(the_main_screen(), u, message.target_x().get(), message.target_y().get(), message.like().get());
	}
	after_command(self, u);
}

void receive_nuke(MpObject, NukeMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	const gaddr<uint8_t> victims(message.victims().ptr());
	if (message.sdi() != -1 && message.intercepted())
		units::nuke_intercepted(u, message.x().get(), message.y().get(), message.sdi().get(), victims);
	else
		units::nuke_blast(u, message.x().get(), message.y().get(), victims);
}

void receive_air_bombard(MpObject, AirBombardMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	fighter::bombard_tile(the_fighter(), u, message.direction().get(), message.x().get(), message.y().get());
	u.status() |= 4u;
	u.moves_used() += civ3::the_scenario().rules().road_movement_rate().get();
	units::set_network_ready(u, true);
}

void receive_unit(MpObject self, UnitMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (u && !in_battle(u)) {
		units::start_turn(u);
		u.take_turn();
		const bool person = (the_game().human_players() >> (static_cast<uint32_t>(player(u.owner()).id()) & 31) & 1) != 0;
		if (u.state() == Unit::no_orders && person && !u.automated()) send_moved(self, u);
		else if (!u.group_move()) send_unit(self, u);
	}
	after_command(self, u);
}

void receive_unit_command(MpObject self, UnitCommandMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	move_to(u, message.x(), message.y());
	const bool issued = ui::main_screen_issue_command(the_main_screen(), message.command().get(), u) != 0;
	// The commands that take the unit off the map or out of the game
	// (disband, the city's founding and joining, the upgrade, the
	// pillage's 0x10000040 and 0x10000080) [guess: which each is], and the
	// teleport's 0x10000100, which sends its move.
	const uint32_t command = message.command();
	const bool stays = command != 8 && command != 0x20000001u && command != 0x20001000u && command != 0x10000040u &&
	                   command != 0x10000080u && command != 0x10000100u;
	const Map map = the_map();
	if (stays && issued && u.x() >= 0 && u.x() < map.width() && u.y() >= 0 && u.y() < map.height()) {
		u.take_turn();
		if (sends_units()) {
			if (message.command() == 0x10000100u) send_moved(self, u);
			else send_unit(self, u);
		}
	}
	const CityForm form = the_city_form();
	if (civ3::engine::window_shown(form.as<civ3::Window>())) ui::city_form_units_scroll(form, 0, 0);
	after_command(self, u);
}

void receive_unit_wake(MpObject, UnitWakeMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	// Its hit points left, unclamped: none or fewer leaves it.
	if (units::max_hit_points(u) - u.damage() <= 0) return;
	if (ui::main_screen_player_sits_out(the_main_screen(), u.owner().get())) {
		ui::main_screen_select_unit(the_main_screen(), Unit::none(), 0u);
		return;
	}
	move_to(u, message.x(), message.y());
	units::activate(u);
	if (civ3::the_main_screen().main_gui_open()) ui::window_refresh(civ3::the_main_gui().as<Form>());
}

void receive_unit_order(MpObject self, BombardTileMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (u && hit_points_left(u) != 0) {
		move_to(u, message.x(), message.y());
		if (!(u.status() & 4u)) {
			units::bombard(u, message.target_x().get(), message.target_y().get());
			if (message.by_command()) {
				ui::main_screen_unit_action(the_main_screen(), u, message.target_x().get(), message.target_y().get(), 0x1f);
				send_unit(self, u);
			} else {
				send_moved(self, u);
			}
		}
	}
	after_command(self, u);
}

void receive_rebase(MpObject self, RebaseMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	const Unit carrier = civ3::find_unit(message.carrier());
	if (u && carrier) units::load(u, carrier);
	// The unit's owner, read whether the list holds it or not, as the
	// original's 0x0047a6d1 does: at address 0x34 for none, where the
	// original faults (a bug kept; a unit lost before the message's step
	// would reach it).
	if (u.owner() != civ3::the_main_screen().screen_player()) return;
	after_command(self, u);
}

void receive_attack(MpObject, AttackMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	move_to(u, message.x(), message.y());
	u.attack_direction() = message.attack_direction().get();
	units::set_network_ready(u, false);
	game::unit_id_list_append(mp_attacks(), u.id());
}

void receive_pillage(MpObject, PillageMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	units::destroy_tile_improvements(u, message.bombard() != 0, message.x().get(), message.y().get(), message.player().get());
}

} // namespace civ3::net

