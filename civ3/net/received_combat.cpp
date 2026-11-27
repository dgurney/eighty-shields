// The handlers of the network game's received messages of units' steps,
// battles, air missions and promotions (civ3/include/civ3/net/received.h).

#include "civ3/guest/bytes.h"
#include "civ3/game/native/city_governor_settings.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/native/dates.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_setup.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/net/received.h"

#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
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

#include <cstring>


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

Unit unit_of(rc::Cpu& c, int32_t id) { return find_unit(the_unit_list(c), id); }

// The frame's TileHolders of the steps' handlers, 0x14 below the entry esp
// (their `sub esp, 0x18` and four pushes put it at esp+0x14), which
// unit_holders_toward fills; their calls go below it.
constexpr uint32_t holders_depth = 0x14;

// The unit moved to (x, y), where it is elsewhere.
void move_to(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	if (u.x() != x || u.y() != y) direct<units::move>(c, u, x, y);
}

// Whether a battle of the network game holds the unit (unit_opponent).
bool in_battle(rc::Cpu& c, uint32_t depth, Unit u) {
	return civ3::direct_at<civ3::units::opponent>(c, depth, u.battle()) != 0;
}

// Whether a battle is fought at (x, y) (mp_check_current_combat).
bool fighting(rc::Cpu& c, uint32_t depth, MpObject self, int32_t x, int32_t y) {
	return direct_at<check_current_combat>(c, depth, self, x, y);
}

// The flag of mp_city_flags of the city of an id.
Field<uint8_t> city_flag(const rc::Cpu& c, int32_t id) { return net_globals::city_flags(c)[u32(id)]; }

// Whether the unit has no moves left: its most less those it used, none
// or fewer (the original tests the difference's sign, then whether it is
// within 9999 and 0).
bool no_moves_left(rc::Cpu& c, uint32_t depth, Unit u) {
	const int32_t used = u.moves_used();
	return direct_at<units::max_move_points>(c, depth, u) - used <= 0;
}

// The selected unit's wait, as the handlers of a unit's command end: the
// next unit selected where the preference 0x40000000 is set, else this
// machine's wait for one (mp_unit_wait).
void select_or_wait(rc::Cpu& c, uint32_t depth, MpObject self) {
	if (the_game(c).preferences() & 0x40000000u) direct_at<ui::main_screen_select_unit>(c, depth, the_main_screen(c), Unit::none(c), 0u);
	else direct_at<unit_wait>(c, depth, self);
}

// The war with the tile's holder that a step needs (can_move's 9), unless
// their treaty's bit 4 forbids it; whether the step may go on. The battle's
// declares none with no holder, the capture's with none too.
bool declare_war_for(rc::Cpu& c, uint32_t depth, Unit u, TileHolders toward, bool without_holder) {
	const int32_t holder = toward.holder();
	const Player owner = player(c, u32(u.owner()));
	if (holder != 0 && (owner.treaties()[u32(holder)] & 4u)) return false;
	if (holder != 0 || without_holder) direct_at<players::declare_war>(c, depth, owner, holder, 0);
	return true;
}

} // namespace

void receive_battle(rc::Cpu& c, MpObject self, BattleMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	const uint32_t d = holders_depth;
	civ3::storage_t<TileHolders> toward_storage{};
	const TileHolders toward = civ3::local_view<TileHolders>(toward_storage);
	const int32_t direction = message.direction();
	direct_at<units::holders_toward>(c, d, u, direction, toward.ptr().as<TileHolders>());
	if (in_battle(c, d, u)) return;
	if (fighting(c, d, self, toward.x(), toward.y()) || fighting(c, d, self, u.x(), u.y())) return;
	const City city = direct_at<map::city_at>(c, d, toward.x().get(), toward.y().get());
	if (city && !city_flag(c, city.id())) return;
	bool war = false;
	if (direct_at<units::can_move_to_adjacent_tile>(c, d, u, direction, false) == 9) {
		if (!declare_war_for(c, d, u, toward, false)) return;
		war = true;
	}
	if (direct_at<units::can_move_to_adjacent_tile>(c, d, u, direction, false) != 0 && !war) return;
	direct_at<units::step>(c, d, u, direction, false, 0u, false);
	if (no_moves_left(c, d, u) && mp_setup::the_mp_setup(c).game_type() == 2)
		direct_at<send_unit_moved>(c, d, self, u, 0);
	if (no_moves_left(c, d, u) && u == the_main_screen(c).current_unit()) select_or_wait(c, d, self);
}

void receive_capture(rc::Cpu& c, MpObject self, CaptureMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	const uint32_t d = holders_depth;
	civ3::storage_t<TileHolders> toward_storage{};
	const TileHolders toward = civ3::local_view<TileHolders>(toward_storage);
	const int32_t direction = message.direction();
	direct_at<units::holders_toward>(c, d, u, direction, toward.ptr().as<TileHolders>());
	if (in_battle(c, d, u)) return;
	if (fighting(c, d, self, toward.x(), toward.y()) || fighting(c, d, self, u.x(), u.y())) return;
	const int32_t there = direct_at<map::count_units_at>(c, d, toward.x().get(), toward.y().get(), 6u, -1, 0, -1);
	if (there > 0) {
		const City city = direct_at<map::city_at>(c, d, toward.x().get(), toward.y().get());
		if (city) city_flag(c, city.id()) = 1;
	}
	bool war = false;
	if (direct_at<units::can_move_to_adjacent_tile>(c, d, u, direction, true) == 9) {
		if (!declare_war_for(c, d, u, toward, true)) return;
		war = true;
	}
	if (direct_at<units::can_move_to_adjacent_tile>(c, d, u, direction, true) != 0 && !war) {
		// Only a blitz's limit (8) lets it on, onto an empty tile without a
		// battle.
		if (direct_at<units::can_move_to_adjacent_tile>(c, d, u, direction, true) != 8) return;
		if (fighting(c, d, self, toward.x(), toward.y())) return;
		if (there != 0) return;
	}
	const City city = direct_at<map::city_at>(c, d, toward.x().get(), toward.y().get());
	bool captured = false;
	if (city) {
		city_flag(c, city.id()) = 1;
		if (city.owner() != u.owner())
			captured = direct_at<players::capture_city>(c, d, player(c, u32(u.owner())), city, u, true, false);
	}
	if (!captured) {
		direct_at<units::step>(c, d, u, direction, false, 0u, false);
		// The moves left cut to whole moves (thirds), each read of them
		// asking the unit's most anew.
		const auto left = [&] {
			const int32_t used = u.moves_used();
			const int32_t l = direct_at<units::max_move_points>(c, d, u) - used;
			return l < 0 ? 0 : l > 9999 ? 9999 : l;
		};
		if (left() % 3 != 0) {
			const int32_t l = left();
			u.moves_used() = direct_at<units::max_move_points>(c, d, u) - l / 3 * 3;
		}
		if (no_moves_left(c, d, u) && mp_setup::the_mp_setup(c).game_type() == 2)
			direct_at<send_unit_moved>(c, d, self, u, 0);
		if (!no_moves_left(c, d, u) || u != the_main_screen(c).current_unit()) return;
	}
	select_or_wait(c, d, self);
}

void receive_found_city(rc::Cpu& c, MpObject self, FoundCityMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	// The unit's flag that its founding was sent, which the sender set.
	constexpr uint32_t founding_sent = 0x200;
	if (direct<map::city_site_blocked>(c, the_map(c), message.x().get(), message.y().get(), u.owner().get(), true) != 0) {
		u.status() &= ~founding_sent;
		return;
	}
	if (u == the_main_screen(c).current_unit()) select_or_wait(c, 0, self);
	direct<units::move>(c, u, message.x().get(), message.y().get());
	const City city = direct<units::found_city>(c, u, message.name().ptr().as<const char>(), -1);
	if (!city) {
		// The unit's status written whether or not the founding took it
		// out of the game, as the original's 0x0047629f does.
		u.status() &= ~founding_sent;
		return;
	}
	direct<game::city_set_governor>(c, city, message.governor());
	direct<game::city_set_build_never>(c, city, message.build_never());
	direct<game::city_set_build_often>(c, city, message.build_often());
	city.ai_set_production(c, 1);
	direct<trade_net::road_changed>(c, the_trade_net(c), int32_t{city.x()}, int32_t{city.y()});
	if (city.owner() == civ3::the_main_screen(c).screen_player())
		direct<ui::main_screen_city_founded>(c, the_main_screen(c), city, false);
	if (mp_setup::the_mp_setup(c).game_type() == 2) direct<send_city>(c, self, city.id().get(), 0);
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

void receive_air_action(rc::Cpu& c, MpObject self, AirActionMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (u) {
		move_to(c, u, message.from_x(), message.from_y());
		const int32_t x = message.x(), y = message.y();
		switch (message.action().get()) {
		case airdrop: direct<units::airdrop>(c, u, x, y); break;
		case bombard: direct<units::bombard>(c, u, x, y); break;
		case airlift: direct<units::airlift>(c, u, x, y); break;
		case recon: direct<units::air_recon>(c, u, x, y); break;
		case rebase: direct<units::rebase>(c, u, x, y); break;
		case precision_strike: direct<units::precision_strike>(c, u, x, y); break;
		case unit_action_20:
			direct<ui::main_screen_unit_action>(c, the_main_screen(c), u, x, y, 0x20);
			break;
		case unit_action_21:
			direct<ui::main_screen_unit_action>(c, the_main_screen(c), u, x, y, 0x21);
			break;
		default: break;
		}
	}
	if (u == the_main_screen(c).current_unit()) select_or_wait(c, 0, self);
}

void receive_airdrop(rc::Cpu& c, MpObject, AirdropMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	if (message.passengers()) direct<units::airdrop_passengers>(c, u, message.x().get(), message.y().get());
	else direct<units::land_airdrop>(c, u, message.x().get(), message.y().get());
}

void receive_defensive_bombard(rc::Cpu& c, MpObject, DefensiveBombardMessage message) {
	const Unit bombarder = unit_of(c, message.bombarder());
	const Unit attacker = unit_of(c, message.attacker());
	if (!bombarder || !attacker) return;
	direct<fighter::defensive_bombard_damage>(c, the_fighter(c), bombarder, attacker);
	attacker.unknown_244() = 0;
}

void receive_missile_tile(rc::Cpu& c, MpObject, MissileTileMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	// Both calls are below the saved unit register at 0x0047897f.
	constexpr uint32_t depth = 4;
	direct_at<units::attack_tile>(c, depth, u, message.x().get(), message.y().get(), true);
	direct_at<units::despawn>(c, depth, u, 0, false, false, false, false, false, false);
}

void receive_interception(rc::Cpu& c, MpObject, InterceptionMessage message) {
	const Unit interceptor = unit_of(c, message.interceptor());
	const Unit bomber = unit_of(c, message.unit());
	if (!interceptor || !bomber) return;
	direct<fighter::air_combat>(c, the_fighter(c), interceptor, bomber, message.x().get(), message.y().get());
}

void receive_intercepted(rc::Cpu& c, MpObject, InterceptedMessage message) {
	const Unit interceptor = unit_of(c, message.interceptor());
	const Unit bomber = unit_of(c, message.bomber());
	if (!interceptor || !bomber) return;
	direct<fighter::finish_air_combat>(c, the_fighter(c), interceptor, bomber, message.x().get(), message.y().get(),
	                                   message.interceptor_won() != 0);
}

void receive_unit_experience(rc::Cpu& c, MpObject, UnitExperienceMessage message) {
	const Unit u = unit_of(c, message.unit());
	if (!u) return;
	move_to(c, u, message.x(), message.y());
	u.experience() = message.experience().get();
	if (civ3::the_main_screen(c).screen_player() != u.owner()) return;
	// The promotion's key in temp_str, emptied and the key appended: none
	// for a level other than the three.
	const gaddr<const char> key = u.experience() == 1   ? ::civ3::source_literals::str_unit_promotion_regular.ptr()
	                     : u.experience() == 2 ? ::civ3::source_literals::str_unit_promotion_veteran.ptr()
	                     : u.experience() == 3 ? ::civ3::source_literals::str_unit_promotion_elite.ptr()
	                                           : 0;
	civ3::temp_str(c).bytes()[0] = 0;
	if (key) {
		uint32_t k = 0;
		for (uint8_t byte; (byte = Bytes(c, key).at<uint8_t>(k)) != 0; ++k) civ3::temp_str(c).bytes()[k] = byte;
		civ3::temp_str(c).bytes()[k] = 0;
	}
	const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(u.type())];
	const gaddr<char> name = u.name().get().empty() ? type.name().ptr() : u.name().ptr();
	civ3::direct<civ3::engine::text_param_string>(c, 0, name, -1, -1);
	direct<ui::main_screen_map_message>(c, the_main_screen(c), u.x().get(), u.y().get(),
	                                    civ3::temp_str(c).ptr().as<const char>(), 0);
	if (!u.animation().holds_art()) return;
	if (!(direct<game::preferences_for>(c, the_game(c), type.unit_class().get()) & 0x400u)) return;
	if (type.unit_class() == biq::UnitType::air) return;
	// The promotion's animation, of no player.
	constexpr int32_t promotion = 9;
	mp::queue_animation(c, u.id(), promotion, -1, platform::timer::milliseconds(c));
}

} // namespace civ3::net

namespace civ3::ui {

void main_screen_city_founded(rc::Cpu& c, MainScreen, City city, bool zoom) {
	civ3::temp_str(c).bytes()[0] = 0;
	civ3::direct<civ3::game::date_append_text>(c);
	civ3::direct<civ3::engine::text_param_string>(c, 0, city.name().ptr(), -1, -1);
	civ3::direct<civ3::engine::text_param_string>(c, 1, civ3::temp_str(c).ptr(), -1, -1);
	direct<main_screen_map_message>(c, the_main_screen(c), int32_t{city.x()}, int32_t{city.y()},
	                                ::civ3::source_literals::str_settlement_founded.ptr().as<const char>(), 1);
	if (zoom) direct<cities::zoom_to>(c, city, 0);
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_receive_battle, civ3::net::receive_battle);
CIV3_ADAPTER(mp_receive_capture, civ3::net::receive_capture);
CIV3_ADAPTER(mp_receive_found_city, civ3::net::receive_found_city);
CIV3_ADAPTER(mp_receive_air_action, civ3::net::receive_air_action);
CIV3_ADAPTER(mp_receive_airdrop, civ3::net::receive_airdrop);
CIV3_ADAPTER(mp_receive_defensive_bombard, civ3::net::receive_defensive_bombard);
CIV3_ADAPTER(mp_receive_missile_tile, civ3::net::receive_missile_tile);
CIV3_ADAPTER(mp_receive_interception, civ3::net::receive_interception);
CIV3_ADAPTER(mp_receive_intercepted, civ3::net::receive_intercepted);
CIV3_ADAPTER(mp_receive_unit_experience, civ3::net::receive_unit_experience);
CIV3_ADAPTER(main_screen_city_founded, civ3::ui::main_screen_city_founded);
