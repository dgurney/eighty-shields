// The handlers of the network game's received messages of units' steps,
// battles, air missions and promotions (civ3/include/civ3/net/received.h).

#include "civ3/net/senders.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/text.h"
#include "civ3/game/city.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/dates.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_setup.h"
#include "civ3/engine/files.h"
#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/net/received.h"

#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/player.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_screens.h"
#include "civ3/ui/main_screen.h"
#include "platform/timer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cstring>

namespace civ3::net {

namespace {

// The frame's TileHolders of the steps' handlers, 0x14 below the entry esp
// (their `sub esp, 0x18` and four pushes put it at esp+0x14), which
// unit_holders_toward fills; their calls go below it.

// The unit moved to (x, y), where it is elsewhere.
void move_to(Unit* u, int32_t x, int32_t y) {
	if (u->x != x || u->y != y) u->move(civ3::game_state, x, y);
}

// Whether a battle of the network game holds the unit (unit_opponent).
bool in_battle(Unit* u) {
	return u->get_opponent(civ3::game_state) != nullptr;
}

// Whether a battle is fought at (x, y) (mp_check_current_combat).
bool fighting(MpObject* self, int32_t x, int32_t y) {
	return self->MpObject::check_current_combat(x, y);
}

// The flag of mp_city_flags of the city of an id.
uint8_t& city_flag(int32_t id) { return mp_city_flags()[id]; }

// Whether the unit has no moves left: its most less those it used, none
// or fewer (the original tests the difference's sign, then whether it is
// within 9999 and 0).
bool no_moves_left(Unit* u) {
	const int32_t used = u->moves_used;
	return u->max_move_points(civ3::game_state) - used <= 0;
}

// The selected unit's wait, as the handlers of a unit's command end: the
// next unit selected where the preference 0x40000000 is set, else this
// machine's wait for one (mp_unit_wait).
void select_or_wait(MpObject* self) {
	if (the_game().preferences & 0x40000000u) the_main_screen().select_unit(nullptr, 0u);
	else self->MpObject::unit_wait();
}

// The war with the tile's holder that a step needs (can_move's 9), unless
// their treaty's bit 4 forbids it; whether the step may go on. The battle's
// declares none with no holder, the capture's with none too.
bool declare_war_for(Unit* u, TileHolders* toward, bool without_holder) {
	const int32_t holder = toward->holder;
	Player* owner = player(civ3::game_state, u->owner);
	if (holder != 0 && (owner->treaties[holder] & 4u)) return false;
	if (holder != 0 || without_holder) owner->declare_war(civ3::game_state, holder, 0);
	return true;
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::receive_battle(net::BattleMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	TileHolders toward_storage{};
	TileHolders* toward = &toward_storage;
	const int32_t direction = message->direction;
	u->holders_toward(civ3::game_state, direction, static_cast<TileHolders*>(toward));
	if (net::in_battle(u)) return;
	if (net::fighting(self, toward->x, toward->y) || net::fighting(self, u->x, u->y)) return;
	City* city = map::city_at(civ3::game_state, toward->x, toward->y);
	if (city && !net::city_flag(city->id)) return;
	bool war = false;
	if (u->can_move_to_adjacent_tile(civ3::game_state, direction, false) == 9) {
		if (!net::declare_war_for(u, toward, false)) return;
		war = true;
	}
	if (u->can_move_to_adjacent_tile(civ3::game_state, direction, false) != 0 && !war) return;
	u->step_toward(civ3::game_state, direction, false, 0u, false);
	if (net::no_moves_left(u) && mp_setup::the_mp_setup().game_type == 2)
		self->MpObject::send_unit_moved(u, 0);
	if (net::no_moves_left(u) && u == the_main_screen().current_unit_holder.current_unit) net::select_or_wait(self);
}

void civ3::MpObject::receive_capture(net::CaptureMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	TileHolders toward_storage{};
	TileHolders* toward = &toward_storage;
	const int32_t direction = message->direction;
	u->holders_toward(civ3::game_state, direction, static_cast<TileHolders*>(toward));
	if (net::in_battle(u)) return;
	if (net::fighting(self, toward->x, toward->y) || net::fighting(self, u->x, u->y)) return;
	const int32_t there = map::count_units_at(civ3::game_state, toward->x, toward->y, 6u, -1, 0, -1);
	if (there > 0) {
		City* city = map::city_at(civ3::game_state, toward->x, toward->y);
		if (city) net::city_flag(city->id) = 1;
	}
	bool war = false;
	if (u->can_move_to_adjacent_tile(civ3::game_state, direction, true) == 9) {
		if (!net::declare_war_for(u, toward, true)) return;
		war = true;
	}
	if (u->can_move_to_adjacent_tile(civ3::game_state, direction, true) != 0 && !war) {
		// Only a blitz's limit (8) lets it on, onto an empty tile without a
		// battle.
		if (u->can_move_to_adjacent_tile(civ3::game_state, direction, true) != 8) return;
		if (net::fighting(self, toward->x, toward->y)) return;
		if (there != 0) return;
	}
	City* city = map::city_at(civ3::game_state, toward->x, toward->y);
	bool captured = false;
	if (city) {
		net::city_flag(city->id) = 1;
		if (city->owner != u->owner)
			captured = player(civ3::game_state, u->owner)->capture_city(civ3::game_state, city, u, true, false);
	}
	if (!captured) {
		u->step_toward(civ3::game_state, direction, false, 0u, false);
		// The moves left cut to whole moves (thirds), each read of them
		// asking the unit's most anew.
		const auto left = [&] {
			const int32_t used = u->moves_used;
			const int32_t l = u->max_move_points(civ3::game_state) - used;
			return l < 0 ? 0 : l > 9999 ? 9999 : l;
		};
		if (left() % 3 != 0) {
			const int32_t l = left();
			u->moves_used = u->max_move_points(civ3::game_state) - l / 3 * 3;
		}
		if (net::no_moves_left(u) && mp_setup::the_mp_setup().game_type == 2)
			self->MpObject::send_unit_moved(u, 0);
		if (!net::no_moves_left(u) || u != the_main_screen().current_unit_holder.current_unit) return;
	}
	net::select_or_wait(self);
}

void civ3::MpObject::receive_found_city(net::FoundCityMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	// The unit's flag that its founding was sent, which the sender set.
	constexpr uint32_t founding_sent = 0x200;
	if (the_map().city_site_blocked(civ3::game_state, message->x, message->y, u->owner, true) != 0) {
		u->status &= ~founding_sent;
		return;
	}
	if (u == the_main_screen().current_unit_holder.current_unit) net::select_or_wait(self);
	u->move(civ3::game_state, message->x, message->y);
	City* city = u->found_city(civ3::game_state, static_cast<const char*>(message->name.ptr()), -1);
	if (!city) {
		// The unit's status written whether or not the founding took it
		// out of the game, as the original's 0x0047629f does.
		u->status &= ~founding_sent;
		return;
	}
	city->set_governor(message->governor);
	city->set_build_never(message->build_never);
	city->set_build_often(message->build_often);
	city->ai_set_production(civ3::game_state, 1);
	the_trade_net().road_changed(civ3::game_state, int32_t{city->x}, int32_t{city->y});
	if (city->owner == civ3::the_main_screen().screen_player)
		the_main_screen().city_founded(city, false);
	if (mp_setup::the_mp_setup().game_type == 2) self->MpObject::send_city(city->id, 0);
}

namespace civ3::net {

namespace {
// An air action's missions, as the handler's jump table (0x004786ec) takes them.
enum AirAction : int32_t {
	airdrop,
	bombard,
	airlift,
	recon,
	rebase,
	precision_strike,
	unit_action_20,  // MainScreen::unit_action's mode 0x20 [guess: which mission]
	unit_action_21,  // its mode 0x21
};
} // namespace

} // namespace civ3::net

void civ3::MpObject::receive_air_action(net::AirActionMessage* message) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (u) {
		net::move_to(u, message->from_x, message->from_y);
		const int32_t x = message->x, y = message->y;
		switch (message->action) {
		case net::airdrop: u->airdrop(civ3::game_state, x, y); break;
		case net::bombard: u->bombard(civ3::game_state, x, y); break;
		case net::airlift: u->airlift(civ3::game_state, x, y); break;
		case net::recon: u->air_recon(civ3::game_state, x, y); break;
		case net::rebase: u->rebase(civ3::game_state, x, y); break;
		case net::precision_strike: u->precision_strike(civ3::game_state, x, y); break;
		case net::unit_action_20:
			the_main_screen().unit_action(u, x, y, 0x20);
			break;
		case net::unit_action_21:
			the_main_screen().unit_action(u, x, y, 0x21);
			break;
		default: break;
		}
	}
	if (u == the_main_screen().current_unit_holder.current_unit) net::select_or_wait(self);
}

void civ3::MpObject::receive_airdrop(net::AirdropMessage* message) {
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	if (message->passengers) u->airdrop_passengers(civ3::game_state, message->x, message->y);
	else u->land_airdrop(civ3::game_state, message->x, message->y);
}

void civ3::MpObject::receive_defensive_bombard(net::DefensiveBombardMessage* message) {
	Unit* bombarder = civ3::find_unit(civ3::game_state, message->bombarder);
	Unit* attacker = civ3::find_unit(civ3::game_state, message->attacker);
	if (!bombarder || !attacker) return;
	the_fighter().defensive_bombard_damage(civ3::game_state, bombarder, attacker);
	attacker->unknown_244 = 0;
}

void civ3::MpObject::receive_missile_tile(net::MissileTileMessage* message) {
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	// Both calls are below the saved unit register at 0x0047897f.
	u->attack_tile(civ3::game_state, message->x, message->y, true);
	u->despawn(civ3::game_state, 0, false, false, false, false, false, false);
}

void civ3::MpObject::receive_interception(net::InterceptionMessage* message) {
	Unit* interceptor = civ3::find_unit(civ3::game_state, message->interceptor);
	Unit* bomber = civ3::find_unit(civ3::game_state, message->unit);
	if (!interceptor || !bomber) return;
	the_fighter().air_combat(civ3::game_state, interceptor, bomber, message->x, message->y);
}

void civ3::MpObject::receive_intercepted(net::InterceptedMessage* message) {
	Unit* interceptor = civ3::find_unit(civ3::game_state, message->interceptor);
	Unit* bomber = civ3::find_unit(civ3::game_state, message->bomber);
	if (!interceptor || !bomber) return;
	the_fighter().finish_air_combat(civ3::game_state, interceptor, bomber, message->x, message->y, message->interceptor_won != 0);
}

void civ3::MpObject::receive_unit_experience(net::UnitExperienceMessage* message) {
	Unit* u = civ3::find_unit(civ3::game_state, message->unit);
	if (!u) return;
	net::move_to(u, message->x, message->y);
	u->experience = message->experience;
	if (civ3::the_main_screen().screen_player != u->owner) return;
	// The promotion's key in temp_str, emptied and the key appended: none
	// for a level other than the three.
	const char* const key = u->experience == 1   ? ::civ3::source_literals::str_unit_promotion_regular.ptr()
	                     : u->experience == 2 ? ::civ3::source_literals::str_unit_promotion_veteran.ptr()
	                     : u->experience == 3 ? ::civ3::source_literals::str_unit_promotion_elite.ptr()
	                                           : 0;
	civ3::temp_str()[0] = 0;
	if (key) {
		const char* const from = key;
		uint32_t k = 0;
		for (char c; (c = from[k]) != 0; ++k) civ3::temp_str()[k] = c;
		civ3::temp_str()[k] = 0;
	}
	biq::UnitType* type = &civ3::the_scenario().unit_types[u->type];
	char* const name = u->name.empty() ? type->name.ptr() : u->name.ptr();
	civ3::engine::text_param_string(0, name, -1, -1);
	the_main_screen().map_message(u->x, u->y, static_cast<const char*>(civ3::temp_str().ptr()), 0);
	if (!u->animation.holds_art) return;
	if (!(the_game().preferences_for(type->unit_class) & 0x400u)) return;
	if (type->unit_class == biq::UnitType::air) return;
	// The promotion's animation, of no player.
	constexpr int32_t promotion = 9;
	mp::queue_animation(u->id, promotion, -1, platform::timer::milliseconds());
}

void civ3::MainScreen::city_founded(City* city, bool zoom) {
	civ3::temp_str()[0] = 0;
	civ3::game::date_append_text(civ3::game_state);
	civ3::engine::text_param_string(0, city->name.ptr(), -1, -1);
	civ3::engine::text_param_string(1, civ3::temp_str().ptr(), -1, -1);
	the_main_screen().map_message(int32_t{city->x}, int32_t{city->y}, ::civ3::source_literals::str_settlement_founded.ptr(), 1);
	if (zoom) city->zoom_to(0);
}

