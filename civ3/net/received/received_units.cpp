// The handlers of the network game's received messages of units
// (civ3/include/civ3/net/received.h).

#include "civ3/net/screens.h"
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
void move_to(Unit* u, int32_t x, int32_t y) {
	if (u->x != x || u->y != y) u->move(civ3::game_state, x, y);
}

// In a network game of the game type whose machines send their units' states
// (mp_game_type 2, as every sender of a unit tests it) [guess: what the type
// is].
bool sends_units() { return mp_setup::the_mp_setup().game_type == 2; }

// The unit's state sent to the other players (mp_send_unit).
void send_unit(MpObject* self, Unit* u) { self->MpObject::send_unit(u, 0); }

// The unit's move sent to the other players (mp_send_unit_moved).
void send_moved(MpObject* self, Unit* u) { self->MpObject::send_unit_moved(u, 0); }

// Whether a battle of the network game holds the unit: its opponent one the
// unit list holds (unit_opponent).
bool in_battle(Unit* u) {
	return u->get_opponent(civ3::game_state) != nullptr;
}

// The hit points the unit has left, its type's and experience's less its
// damage, from none up to 9999 (clamp_int's).
int32_t hit_points_left(Unit* u) {
	const int32_t left = u->max_hit_points(civ3::game_state) - u->damage;
	return civ3::clamp_int(left, 0, 9999);
}

// What the handlers of a unit's command do last: where the unit is the one
// the main screen has selected (or, the list no longer holding the unit,
// where none is selected), the next unit selected where the preference
// 0x40000000 is set, else this machine's wait for one (mp_unit_wait).
void after_command(MpObject* self, Unit* u) {
	if (the_main_screen().current_unit_holder.current_unit != u) return;
	if (the_game().preferences & 0x40000000u) the_main_screen().select_unit(nullptr, 0u);
	else self->MpObject::unit_wait();
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::receive_unit_set_state(net::UnitSetStateMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (u) {
		u->set_state(civ3::game_state, message->state);
		u->take_turn(civ3::game_state);
		if (net::sends_units()) net::send_unit(self, u);
	}
	net::after_command(self, u);
}

void civ3::MpObject::receive_go_to(net::GoToMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (u) {
		net::move_to(u, message->x, message->y);
		u->set_state(civ3::game_state, int32_t{Unit::go_to});
		u->goto_x = message->goto_x;
		u->goto_y = message->goto_y;
		u->take_turn(civ3::game_state);
		if (net::sends_units()) net::send_unit(self, u);
	}
	net::after_command(self, u);
}

void civ3::MpObject::receive_unit_target(net::UnitTargetMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (u) {
		net::move_to(u, message->x, message->y);
		the_main_screen().unit_target(u, message->target_x, message->target_y, message->mode);
		u->take_turn(civ3::game_state);
		if (net::sends_units()) net::send_unit(self, u);
	}
	net::after_command(self, u);
}

void civ3::MpObject::receive_join(net::JoinMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (u) {
		net::move_to(u, message->x, message->y);
		// None while the unit is in a battle, or one is fought at either
		// tile.
		if (net::in_battle(u)) return;
		const auto fighting = [&](int32_t x, int32_t y) {
			return self->MpObject::check_current_combat(x, y);
		};
		if (fighting(message->target_x, message->target_y) || fighting(u->x, u->y)) return;
		if (message->air)
			the_main_screen().join_air(u, message->target_x, message->target_y, message->like);
		else
			the_main_screen().join(u, message->target_x, message->target_y, message->like);
	}
	net::after_command(self, u);
}

void civ3::MpObject::receive_nuke(net::NukeMessage* message) {
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	uint8_t* const victims = message->victims;
	if (message->sdi != -1 && message->intercepted)
		u->nuke_intercepted(civ3::game_state, message->x, message->y, message->sdi, victims);
	else
		u->nuke_blast(civ3::game_state, message->x, message->y, victims);
}

void civ3::MpObject::receive_air_bombard(net::AirBombardMessage* message) {
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	the_fighter().bombard_tile(civ3::game_state, u, message->direction, message->x, message->y);
	u->status |= 4u;
	u->moves_used += civ3::the_scenario().rules.road_movement_rate;
	u->set_network_ready(true);
}

void civ3::MpObject::receive_unit(net::UnitMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (u && !net::in_battle(u)) {
		u->start_turn(civ3::game_state);
		u->take_turn(civ3::game_state);
		const bool person = (the_game().human_players >> (static_cast<uint32_t>(player(civ3::game_state, u->owner)->id) & 31) & 1) != 0;
		if (u->state == Unit::no_orders && person && !u->automated) net::send_moved(self, u);
		else if (!u->group_move) net::send_unit(self, u);
	}
	net::after_command(self, u);
}

void civ3::MpObject::receive_unit_command(net::UnitCommandMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	net::move_to(u, message->x, message->y);
	const bool issued = the_main_screen().issue_command(message->command, u) != 0;
	// The commands that take the unit off the map or out of the game
	// (disband, the city's founding and joining, the upgrade, the
	// pillage's 0x10000040 and 0x10000080) [guess: which each is], and the
	// teleport's 0x10000100, which sends its move.
	const uint32_t command = message->command;
	const bool stays = command != 8 && command != 0x20000001u && command != 0x20001000u && command != 0x10000040u &&
	                   command != 0x10000080u && command != 0x10000100u;
	Map* map = &the_map();
	if (stays && issued && u->x >= 0 && u->x < map->width && u->y >= 0 && u->y < map->height) {
		u->take_turn(civ3::game_state);
		if (net::sends_units()) {
			if (message->command == 0x10000100u) net::send_moved(self, u);
			else net::send_unit(self, u);
		}
	}
	CityForm* form = &the_city_form();
	if (static_cast<civ3::Window*>(form)->Window::shown()) form->units_scroll(0, 0);
	net::after_command(self, u);
}

void civ3::MpObject::receive_unit_wake(net::UnitWakeMessage* message) {
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	// Its hit points left, unclamped: none or fewer leaves it.
	if (u->max_hit_points(civ3::game_state) - u->damage <= 0) return;
	if (the_main_screen().player_sits_out(u->owner)) {
		the_main_screen().select_unit(nullptr, 0u);
		return;
	}
	net::move_to(u, message->x, message->y);
	u->activate(civ3::game_state);
	if (civ3::the_main_screen().main_gui_open()) ui::window_refresh(static_cast<Form*>(&civ3::the_main_gui()));
}

void civ3::MpObject::receive_unit_order(net::BombardTileMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (u && net::hit_points_left(u) != 0) {
		net::move_to(u, message->x, message->y);
		if (!(u->status & 4u)) {
			u->bombard(civ3::game_state, message->target_x, message->target_y);
			if (message->by_command) {
				the_main_screen().unit_action(u, message->target_x, message->target_y, 0x1f);
				net::send_unit(self, u);
			} else {
				net::send_moved(self, u);
			}
		}
	}
	net::after_command(self, u);
}

void civ3::MpObject::receive_rebase(net::RebaseMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	Unit* carrier = civ3::find_unit(civ3::game_state, message->carrier);
	if (u && carrier) u->load(civ3::game_state, carrier);
	// The unit's owner, read whether the list holds it or not, as the
	// original's 0x0047a6d1 does: at address 0x34 for none, where the
	// original faults (a bug kept; a unit lost before the message's step
	// would reach it).
	if (u->owner != civ3::the_main_screen().screen_player) return;
	net::after_command(self, u);
}

void civ3::MpObject::receive_attack(net::AttackMessage* message) {
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	net::move_to(u, message->x, message->y);
	u->attack_direction = message->attack_direction;
	u->set_network_ready(false);
	mp_attacks().append(u->id);
}

void civ3::MpObject::receive_pillage(net::PillageMessage* message) {
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	u->destroy_tile_improvements(civ3::game_state, message->bombard != 0, message->x, message->y, message->player);
}

