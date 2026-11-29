// The handlers of the network game's received messages of units' steps,
// battles, air missions and promotions (civ3/include/civ3/net/received.h).

#include "civ3/guest/bytes.h"
#include "civ3/net/senders.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/game/city.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/dates.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_setup.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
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
void move_to(Unit u, int32_t x, int32_t y) {
	if (u.x() != x || u.y() != y) units::move(u, x, y);
}

// Whether a battle of the network game holds the unit (unit_opponent).
bool in_battle(Unit u) {
	return civ3::units::opponent(u.battle()) != 0;
}

// Whether a battle is fought at (x, y) (mp_check_current_combat).
bool fighting(MpObject self, int32_t x, int32_t y) {
	return check_current_combat(self, x, y);
}

// The flag of mp_city_flags of the city of an id.
Field<uint8_t> city_flag(int32_t id) { return mp_city_flags()[id]; }

// Whether the unit has no moves left: its most less those it used, none
// or fewer (the original tests the difference's sign, then whether it is
// within 9999 and 0).
bool no_moves_left(Unit u) {
	const int32_t used = u.moves_used();
	return units::max_move_points(u) - used <= 0;
}

// The selected unit's wait, as the handlers of a unit's command end: the
// next unit selected where the preference 0x40000000 is set, else this
// machine's wait for one (mp_unit_wait).
void select_or_wait(MpObject self) {
	if (the_game().preferences() & 0x40000000u) ui::main_screen_select_unit(the_main_screen(), Unit::none(), 0u);
	else unit_wait(self);
}

// The war with the tile's holder that a step needs (can_move's 9), unless
// their treaty's bit 4 forbids it; whether the step may go on. The battle's
// declares none with no holder, the capture's with none too.
bool declare_war_for(Unit u, TileHolders toward, bool without_holder) {
	const int32_t holder = toward.holder();
	const Player owner = player(u.owner());
	if (holder != 0 && (owner.treaties()[holder] & 4u)) return false;
	if (holder != 0 || without_holder) players::declare_war(owner, holder, 0);
	return true;
}

} // namespace

void receive_battle(MpObject self, BattleMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	civ3::storage_t<TileHolders> toward_storage{};
	const TileHolders toward = civ3::local_view<TileHolders>(toward_storage);
	const int32_t direction = message.direction();
	units::holders_toward(u, direction, toward.ptr().as<TileHolders>());
	if (in_battle(u)) return;
	if (fighting(self, toward.x(), toward.y()) || fighting(self, u.x(), u.y())) return;
	const City city = map::city_at(toward.x().get(), toward.y().get());
	if (city && !city_flag(city.id())) return;
	bool war = false;
	if (units::can_move_to_adjacent_tile(u, direction, false) == 9) {
		if (!declare_war_for(u, toward, false)) return;
		war = true;
	}
	if (units::can_move_to_adjacent_tile(u, direction, false) != 0 && !war) return;
	units::step(u, direction, false, 0u, false);
	if (no_moves_left(u) && mp_setup::the_mp_setup().game_type() == 2)
		send_unit_moved(self, u, 0);
	if (no_moves_left(u) && u == the_main_screen().current_unit()) select_or_wait(self);
}

void receive_capture(MpObject self, CaptureMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	civ3::storage_t<TileHolders> toward_storage{};
	const TileHolders toward = civ3::local_view<TileHolders>(toward_storage);
	const int32_t direction = message.direction();
	units::holders_toward(u, direction, toward.ptr().as<TileHolders>());
	if (in_battle(u)) return;
	if (fighting(self, toward.x(), toward.y()) || fighting(self, u.x(), u.y())) return;
	const int32_t there = map::count_units_at(toward.x().get(), toward.y().get(), 6u, -1, 0, -1);
	if (there > 0) {
		const City city = map::city_at(toward.x().get(), toward.y().get());
		if (city) city_flag(city.id()) = 1;
	}
	bool war = false;
	if (units::can_move_to_adjacent_tile(u, direction, true) == 9) {
		if (!declare_war_for(u, toward, true)) return;
		war = true;
	}
	if (units::can_move_to_adjacent_tile(u, direction, true) != 0 && !war) {
		// Only a blitz's limit (8) lets it on, onto an empty tile without a
		// battle.
		if (units::can_move_to_adjacent_tile(u, direction, true) != 8) return;
		if (fighting(self, toward.x(), toward.y())) return;
		if (there != 0) return;
	}
	const City city = map::city_at(toward.x().get(), toward.y().get());
	bool captured = false;
	if (city) {
		city_flag(city.id()) = 1;
		if (city.owner() != u.owner())
			captured = players::capture_city(player(u.owner()), city, u, true, false);
	}
	if (!captured) {
		units::step(u, direction, false, 0u, false);
		// The moves left cut to whole moves (thirds), each read of them
		// asking the unit's most anew.
		const auto left = [&] {
			const int32_t used = u.moves_used();
			const int32_t l = units::max_move_points(u) - used;
			return l < 0 ? 0 : l > 9999 ? 9999 : l;
		};
		if (left() % 3 != 0) {
			const int32_t l = left();
			u.moves_used() = units::max_move_points(u) - l / 3 * 3;
		}
		if (no_moves_left(u) && mp_setup::the_mp_setup().game_type() == 2)
			send_unit_moved(self, u, 0);
		if (!no_moves_left(u) || u != the_main_screen().current_unit()) return;
	}
	select_or_wait(self);
}

void receive_found_city(MpObject self, FoundCityMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	// The unit's flag that its founding was sent, which the sender set.
	constexpr uint32_t founding_sent = 0x200;
	if (map::city_site_blocked(the_map(), message.x().get(), message.y().get(), u.owner().get(), true) != 0) {
		u.status() &= ~founding_sent;
		return;
	}
	if (u == the_main_screen().current_unit()) select_or_wait(self);
	units::move(u, message.x().get(), message.y().get());
	const City city = units::found_city(u, message.name().ptr().as<const char>(), -1);
	if (!city) {
		// The unit's status written whether or not the founding took it
		// out of the game, as the original's 0x0047629f does.
		u.status() &= ~founding_sent;
		return;
	}
	game::city_set_governor(city, message.governor());
	game::city_set_build_never(city, message.build_never());
	game::city_set_build_often(city, message.build_often());
	city.ai_set_production(1);
	trade_net::road_changed(the_trade_net(), int32_t{city.x()}, int32_t{city.y()});
	if (city.owner() == civ3::the_main_screen().screen_player())
		ui::main_screen_city_founded(the_main_screen(), city, false);
	if (mp_setup::the_mp_setup().game_type() == 2) send_city(self, city.id().get(), 0);
}

namespace {
// An air action's missions, as the handler's jump table (0x004786ec) takes them.
enum AirAction : int32_t {
	airdrop,
	bombard,
	airlift,
	recon,
	rebase,
	precision_strike,
	unit_action_20,  // main_screen_unit_action's mode 0x20 [guess: which mission]
	unit_action_21,  // its mode 0x21
};
} // namespace

void receive_air_action(MpObject self, AirActionMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (u) {
		move_to(u, message.from_x(), message.from_y());
		const int32_t x = message.x(), y = message.y();
		switch (message.action().get()) {
		case airdrop: units::airdrop(u, x, y); break;
		case bombard: units::bombard(u, x, y); break;
		case airlift: units::airlift(u, x, y); break;
		case recon: units::air_recon(u, x, y); break;
		case rebase: units::rebase(u, x, y); break;
		case precision_strike: units::precision_strike(u, x, y); break;
		case unit_action_20:
			ui::main_screen_unit_action(the_main_screen(), u, x, y, 0x20);
			break;
		case unit_action_21:
			ui::main_screen_unit_action(the_main_screen(), u, x, y, 0x21);
			break;
		default: break;
		}
	}
	if (u == the_main_screen().current_unit()) select_or_wait(self);
}

void receive_airdrop(MpObject, AirdropMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	if (message.passengers()) units::airdrop_passengers(u, message.x().get(), message.y().get());
	else units::land_airdrop(u, message.x().get(), message.y().get());
}

void receive_defensive_bombard(MpObject, DefensiveBombardMessage message) {
	const Unit bombarder = civ3::find_unit(message.bombarder());
	const Unit attacker = civ3::find_unit(message.attacker());
	if (!bombarder || !attacker) return;
	fighter::defensive_bombard_damage(the_fighter(), bombarder, attacker);
	attacker.unknown_244() = 0;
}

void receive_missile_tile(MpObject, MissileTileMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	// Both calls are below the saved unit register at 0x0047897f.
	units::attack_tile(u, message.x().get(), message.y().get(), true);
	units::despawn(u, 0, false, false, false, false, false, false);
}

void receive_interception(MpObject, InterceptionMessage message) {
	const Unit interceptor = civ3::find_unit(message.interceptor());
	const Unit bomber = civ3::find_unit(message.unit());
	if (!interceptor || !bomber) return;
	fighter::air_combat(the_fighter(), interceptor, bomber, message.x().get(), message.y().get());
}

void receive_intercepted(MpObject, InterceptedMessage message) {
	const Unit interceptor = civ3::find_unit(message.interceptor());
	const Unit bomber = civ3::find_unit(message.bomber());
	if (!interceptor || !bomber) return;
	fighter::finish_air_combat(the_fighter(), interceptor, bomber, message.x().get(), message.y().get(), message.interceptor_won() != 0);
}

void receive_unit_experience(MpObject, UnitExperienceMessage message) {
	const Unit u = civ3::find_unit(message.unit());
	if (!u) return;
	move_to(u, message.x(), message.y());
	u.experience() = message.experience().get();
	if (civ3::the_main_screen().screen_player() != u.owner()) return;
	// The promotion's key in temp_str, emptied and the key appended: none
	// for a level other than the three.
	const gaddr<const char> key = u.experience() == 1   ? ::civ3::source_literals::str_unit_promotion_regular.ptr()
	                     : u.experience() == 2 ? ::civ3::source_literals::str_unit_promotion_veteran.ptr()
	                     : u.experience() == 3 ? ::civ3::source_literals::str_unit_promotion_elite.ptr()
	                                           : 0;
	civ3::temp_str().bytes()[0] = 0;
	if (key) {
		uint32_t k = 0;
		for (uint8_t byte; (byte = Bytes(key).at<uint8_t>(k)) != 0; ++k) civ3::temp_str().bytes()[k] = byte;
		civ3::temp_str().bytes()[k] = 0;
	}
	const biq::UnitType type = civ3::the_scenario().unit_types()[u.type()];
	const gaddr<char> name = u.name().get().empty() ? type.name().ptr() : u.name().ptr();
	civ3::engine::text_param_string(0, name, -1, -1);
	ui::main_screen_map_message(the_main_screen(), u.x().get(), u.y().get(), civ3::temp_str().ptr().as<const char>(), 0);
	if (!u.animation().holds_art()) return;
	if (!(game::preferences_for(the_game(), type.unit_class().get()) & 0x400u)) return;
	if (type.unit_class() == biq::UnitType::air) return;
	// The promotion's animation, of no player.
	constexpr int32_t promotion = 9;
	mp::queue_animation(u.id(), promotion, -1, platform::timer::milliseconds());
}

} // namespace civ3::net

namespace civ3::ui {

void main_screen_city_founded(MainScreen, City city, bool zoom) {
	civ3::temp_str().bytes()[0] = 0;
	civ3::game::date_append_text();
	civ3::engine::text_param_string(0, city.name().ptr(), -1, -1);
	civ3::engine::text_param_string(1, civ3::temp_str().ptr(), -1, -1);
	main_screen_map_message(the_main_screen(), int32_t{city.x()}, int32_t{city.y()}, ::civ3::source_literals::str_settlement_founded.ptr().as<const char>(), 1);
	if (zoom) cities::zoom_to(city, 0);
}

} // namespace civ3::ui

