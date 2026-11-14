// The main screen's unit commands (civ3/include/civ3/ui/main_screen.h): what
// a command that a key, a button or a menu issues does, and the upgrade of
// all of a type's units.

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_RECOMPILED(mp_check_current_combat);
CIV3_HAND_WRITTEN(unit_skip_turn);
CIV3_HAND_WRITTEN(unit_attack_tile);
CIV3_HAND_WRITTEN(unit_rescue_captive);
CIV3_HAND_WRITTEN(unit_sacrifice);
CIV3_HAND_WRITTEN(unit_build_colony);
CIV3_HAND_WRITTEN(map_colony_blocked);
CIV3_HAND_WRITTEN(advisor_close);
CIV3_HAND_WRITTEN(main_screen_unit_on_screen);
CIV3_HAND_WRITTEN(main_screen_set_mode);
CIV3_HAND_WRITTEN(main_screen_set_mode_range);
CIV3_HAND_WRITTEN(main_screen_fortify);
CIV3_HAND_WRITTEN(main_screen_confirm_disband);
CIV3_HAND_WRITTEN(main_screen_confirm_upgrade);
CIV3_HAND_WRITTEN(main_screen_confirm_sacrifice);
CIV3_HAND_WRITTEN(main_screen_load);
CIV3_HAND_WRITTEN(main_screen_found_city);
CIV3_HAND_WRITTEN(main_screen_irrigate);
CIV3_HAND_WRITTEN(main_screen_automate);
CIV3_HAND_WRITTEN(main_screen_join_city);
CIV3_HAND_WRITTEN(main_screen_build_airfield);
CIV3_HAND_WRITTEN(main_screen_build_radar_tower);
CIV3_HAND_WRITTEN(main_screen_build_outpost);
CIV3_HAND_WRITTEN(main_screen_build_barricade);
CIV3_HAND_WRITTEN(main_screen_bombing);
CIV3_HAND_WRITTEN(main_screen_recon);
CIV3_HAND_WRITTEN(main_screen_intercept);
CIV3_HAND_WRITTEN(main_screen_rebase);
CIV3_HAND_WRITTEN(main_screen_precision_strike);
CIV3_HAND_WRITTEN(main_screen_sentry_wait);
CIV3_HAND_WRITTEN(main_screen_auto_bombard);
CIV3_HAND_WRITTEN(main_screen_job_to_tile);
CIV3_HAND_WRITTEN(main_screen_road_to_tile);
CIV3_HAND_WRITTEN(main_screen_railroad_to_tile);
CIV3_HAND_WRITTEN(main_screen_auto_trade_routes);
CIV3_HAND_WRITTEN(main_screen_auto_irrigate);
CIV3_HAND_WRITTEN(main_screen_auto_clear_forest);
CIV3_HAND_WRITTEN(main_screen_auto_clear_swamp);
CIV3_HAND_WRITTEN(main_screen_auto_clear_pollution);
CIV3_HAND_WRITTEN(main_screen_auto_city_actions);
CIV3_HAND_WRITTEN(main_screen_auto_save_tiles);
CIV3_HAND_WRITTEN(main_screen_auto_air_bombard);
CIV3_HAND_WRITTEN(main_screen_auto_precision_strike);
CIV3_HAND_WRITTEN(main_screen_auto_save_city_tiles);
CIV3_HAND_WRITTEN(main_screen_go_to_city);
CIV3_HAND_WRITTEN(main_screen_rename_unit);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; }

int32_t screen_player(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::screen_player); }

biq::UnitType type_of(rc::Cpu& c, Unit u) {
	return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];
}

// The modes of the commands that take a tile (MainScreen::mode).
enum Mode : int32_t {
	goto_mode = 1, airdrop_mode = 4, bombard_mode = 6, airlift_mode = 8, group_goto_mode = 0x12,
	teleport_mode = 0x16,
};

// A worker's job that the screen player's owner confirms where it asks
// (players::can_do_worker_job with `ask`): the job's order (Unit::State),
// and the animation it starts (Animation::Kind), or 0 for none.
struct Job {
	int32_t job, state, animation;
};

// The worker actions' jobs, by their bit (UnitType::worker_actions).
constexpr Job road{3, 5, 0}, railroad{4, 6, 0xd}, fortress{2, 4, 0}, barricade{0xc, 0xe, 0}, mine{0, 2, 0xe},
              clear_forest{6, 8, 0x11}, clear_jungle{7, 9, 0x10}, plant_forest{5, 7, 0}, clear_pollution{8, 0xa, 0};

} // namespace

uint8_t main_screen_issue_command(rc::Cpu& c, MainScreen self, uint32_t command, Unit u) {
	if (!u) {
		u = Unit(c, self.current_unit());
		if (!u) return 1;
	}
	if (multiplayer(c) &&
	    (find_unit(the_unit_list(c), u.opponent()) ||
	     static_cast<uint8_t>(call_method(c, civ3_mp_check_current_combat, globals::mp_object, {u32(u.x()), u32(u.y())}))))
		return 0;
	if (!direct<units::can_perform_command>(c, u, command)) return 0;
	const auto can = [&](uint32_t cmd) { return direct<units::can_perform_command>(c, u, cmd); };
	const auto mine_screen = [&] { return u.owner() == self.screen_player(); };
	const auto set_mode = [&](int32_t mode) { call_method(c, civ3_main_screen_set_mode, self.addr, {u32(mode), 0xffffffff}); };
	const auto helper = [&](rc::HostFn fn) { call_method(c, fn, self.addr, {u.addr}); };
	const auto job = [&](const Job& j) {
		return direct<players::can_do_worker_job>(c, player(c, u32(u.owner())), j.job, u.x(), u.y(), true);
	};
	// A job begun: the screen shown at the unit, and where the unit's
	// animation is drawn [guess: unknown_111], the job's animation facing
	// as it did.
	const auto begin = [&](const Job& j) {
		const bool shown = static_cast<uint8_t>(call_method(c, civ3_main_screen_unit_on_screen, self.addr, {u.addr, 0, 0}));
		if (j.animation && shown && u.animation().unknown_111()) {
			u.animation().queued_kind() = j.animation;
			u.animation().direction() = u.animation().unknown_20();
		}
		direct<units::set_state>(c, u, j.state);
	};
	switch (command >> 28) {
	case biq::UnitType::orders:
		switch (command) {
		case 1: call_method(c, civ3_unit_skip_turn, u.addr); return 1;
		case 2:
			if (!multiplayer(c)) direct<main_screen_select_unit>(c, self, 0u, 0u);
			return 1;
		case 4: helper(civ3_main_screen_fortify); return 1;
		case 8:
			if (multiplayer(c) || static_cast<uint8_t>(call_method(c, civ3_main_screen_confirm_disband, self.addr, {u.addr})))
				direct<units::disband>(c, u);
			return 1;
		case 0x10: {
			// The path search's key forgotten, so that the go-to's search
			// starts afresh.
			const TradeNet net(c, globals::trade_net);
			net.key_x() = -1;
			net.key_y() = -1;
			net.key_unit() = 0;
			net.key_player() = -1;
			net.key_flags() = 0;
			self.drag()[0] = u.x();
			self.drag()[1] = u.y();
			self.drag()[2] = u.x();
			self.drag()[3] = u.y();
			const int32_t mode = self.joining() ? group_goto_mode : goto_mode;
			self.dragging() = 1;
			set_mode(mode);
			self.goto_shown() = self.current_unit() && self.mode() == mode;
			return 1;
		}
		case 0x20: direct<units::set_state>(c, u, Unit::explore); return 1;
		case 0x40:
			// A sentry: the unit's status bit 7, then fortified.
			u.status() |= 0x80;
			direct<main_screen_issue_command>(c, self, 4u, u);
			return 1;
		default: return 0;
		}
	case biq::UnitType::special_actions:
		switch (command) {
		case 0x10000001: helper(civ3_main_screen_load); return 1;
		case 0x10000002:
			if (!can(command)) return 1;
			direct<units::disembark_passengers>(c, u, u.x(), u.y());
			if (mine_screen()) virtual_at(c, 0, self.addr + MainScreen::main_gui_at, Window::refresh);
			return 1;
		case 0x10000004:
			if (can(command)) set_mode(airlift_mode);
			return 1;
		case 0x10000008: {
			if (!can(command)) return 1;
			const int32_t x = u.x(), y = u.y();
			call_virtual(c, direct<map::tile_at>(c, x, y).addr, Tile::is_water);
			if (direct<tile::has_city>(c, direct<map::tile_at>(c, x, y))) return 1;
			if (call_virtual(c, direct<map::tile_at>(c, x, y).addr, Tile::get_overlays, {0}) & 0x1000001fu)
				call_method(c, civ3_unit_attack_tile, u.addr, {u32(u.x()), u32(u.y()), 0});
			return 1;
		}
		case 0x10000010:
			if (!can(command)) return 1;
			if (direct<units::has_ability>(c, u, 0x14))
				set_mode(bombard_mode);
			else
				call_method(c, civ3_main_screen_set_mode_range, self.addr,
				            {u32(bombard_mode), u32(type_of(c, u).bombard_range()), u32(u.x()), u32(u.y())});
			return 1;
		case 0x10000020:
			if (can(command))
				call_method(c, civ3_main_screen_set_mode_range, self.addr,
				            {u32(airdrop_mode), u32(type_of(c, u).operational_range()), u32(u.x()), u32(u.y())});
			return 1;
		case 0x10000040: {
			if (!can(command)) return 1;
			const Unit army = direct<units::form_army>(c, u);
			if (army && u.owner() == screen_player(c)) direct<main_screen_select_unit>(c, self, army.addr, 0u);
			return 1;
		}
		case 0x10000080:
			if (can(command) && direct<map::city_at>(c, u.x(), u.y())) direct<units::hurry_production>(c, u);
			return 1;
		case 0x10000100: {
			if (!can(command)) return 1;
			if (mine_screen() && !multiplayer(c) &&
			    !static_cast<uint8_t>(call_method(c, civ3_main_screen_confirm_upgrade, self.addr, {u.addr})))
				return 1;
			const Unit upgraded = direct<units::upgrade>(c, u, false);
			if (screen_player(c) == upgraded.owner() && !multiplayer(c))
				direct<main_screen_select_unit>(c, self, upgraded.addr, 0u);
			return 1;
		}
		case 0x10000200:
			if (can(command)) call_method(c, civ3_unit_rescue_captive, u.addr);
			return 1;
		case 0x10008000:
			if (can(command)) set_mode(teleport_mode);
			return 1;
		case 0x10100000:
			if (!can(command)) return 1;
			if (multiplayer(c) || static_cast<uint8_t>(call_method(c, civ3_main_screen_confirm_sacrifice, self.addr, {u.addr})))
				call_method(c, civ3_unit_sacrifice, u.addr);
			return 1;
		case 0x10200000:
			if (can(command)) direct<units::start_science_age>(c, u);
			return 1;
		default: return 0;
		}
	case biq::UnitType::worker_actions:
		switch (command) {
		case 0x20000001:
			if (can(command) && !call_method(c, civ3_map_colony_blocked, globals::map,
			                                 {u32(u.x()), u32(u.y()), u32(u.owner())}))
				call_method(c, civ3_unit_build_colony, u.addr);
			return 1;
		case 0x20000002:
			if (can(command) && !direct<map::city_site_blocked>(c, the_map(c), u.x(), u.y(), u.owner(), true) &&
			    (multiplayer(c) ||
			     direct<units::confirm_war>(
			         c, u, static_cast<uint8_t>(call_virtual(c, direct<map::tile_at>(c, u.x(), u.y()).addr, Tile::get_territory)),
			         true))) {
				if (mine_screen()) call(c, civ3_advisor_close);
				call_method(c, civ3_main_screen_found_city, self.addr);
			}
			// Every try at founding a city counts, for the achievements.
			if (mine_screen() && !multiplayer(c) && Field<uint8_t>(c.mem, globals::tutorial_on))
				Field<int32_t>(c.mem, globals::achievement_city_tries) += 1;
			return 1;
		case 0x20000004:
			if (can(command) && job(road)) {
				begin(road);
				if (mine_screen()) call(c, civ3_advisor_close);
			}
			return 1;
		case 0x20000008:
			if (can(command) && job(railroad)) begin(railroad);
			return 1;
		case 0x20000010:
			if (can(command)) {
				if (job(fortress)) direct<units::set_state>(c, u, fortress.state);
			} else if (can(0x20010000) && job(barricade)) {
				direct<units::set_state>(c, u, barricade.state);
			}
			return 1;
		case 0x20000020:
			if (can(command) && job(mine)) begin(mine);
			return 1;
		case 0x20000040: helper(civ3_main_screen_irrigate); return 1;
		case 0x20000080:
			if (can(command) && job(clear_forest)) begin(clear_forest);
			return 1;
		case 0x20000100:
			if (can(command) && job(clear_jungle)) begin(clear_jungle);
			return 1;
		case 0x20000200:
			if (can(command) && job(plant_forest)) direct<units::set_state>(c, u, plant_forest.state);
			return 1;
		case 0x20000400:
			if (can(command) && job(clear_pollution)) direct<units::set_state>(c, u, clear_pollution.state);
			return 1;
		case 0x20000800: helper(civ3_main_screen_automate); return 1;
		case 0x20001000: helper(civ3_main_screen_join_city); return 1;
		case 0x20002000: helper(civ3_main_screen_build_airfield); return 1;
		case 0x20004000: helper(civ3_main_screen_build_radar_tower); return 1;
		case 0x20008000: helper(civ3_main_screen_build_outpost); return 1;
		case 0x20010000: helper(civ3_main_screen_build_barricade); return 1;
		default: return 0;
		}
	case biq::UnitType::air_missions:
		switch (command) {
		case 0x30000001: helper(civ3_main_screen_bombing); return 1;
		case 0x30000002: helper(civ3_main_screen_recon); return 1;
		case 0x30000004: helper(civ3_main_screen_intercept); return 1;
		case 0x30000008: helper(civ3_main_screen_rebase); return 1;
		case 0x30000010: helper(civ3_main_screen_precision_strike); return 1;
		default: return 0;
		}
	case biq::UnitType::actions_mix:
		switch (command) {
		case 0x40000001: helper(civ3_main_screen_sentry_wait); return 1;
		case 0x40000002: helper(civ3_main_screen_auto_bombard); return 1;
		case 0x40000004:
			// A colony elsewhere: the tile is taken in mode 0x13.
			if (can(command)) call_method(c, civ3_main_screen_job_to_tile, self.addr, {u.addr, 0x13});
			return 1;
		case 0x40000008: helper(civ3_main_screen_road_to_tile); return 1;
		case 0x40000010: helper(civ3_main_screen_railroad_to_tile); return 1;
		case 0x40000020: helper(civ3_main_screen_auto_trade_routes); return 1;
		case 0x40000040: helper(civ3_main_screen_auto_irrigate); return 1;
		case 0x40000080: helper(civ3_main_screen_auto_clear_forest); return 1;
		case 0x40000100: helper(civ3_main_screen_auto_clear_swamp); return 1;
		case 0x40000200: helper(civ3_main_screen_auto_clear_pollution); return 1;
		case 0x40000400: helper(civ3_main_screen_auto_city_actions); return 1;
		case 0x40000800: helper(civ3_main_screen_auto_save_tiles); return 1;
		case 0x40001000: helper(civ3_main_screen_auto_air_bombard); return 1;
		case 0x40002000: helper(civ3_main_screen_auto_precision_strike); return 1;
		case 0x40004000: helper(civ3_main_screen_auto_save_city_tiles); return 1;
		case 0x40008000: helper(civ3_main_screen_go_to_city); return 1;
		case 0x40010000: helper(civ3_main_screen_rename_unit); return 1;
		default: return 0;
		}
	default:
		return 1;
	}
}

namespace {

// The popup's destructor, as the original inlines it: the choices' members,
// the text's list whole and the other's arena part, and the buttons'
// members.
constexpr GamePopupInlines upgrade_all_inlines{Inline::once, Inline::whole, Inline::once, Inline::once, Inline::once};
constexpr uint32_t popup_at = 0x26c0, depth = 0x26d8, none = 0xffffffffu;

} // namespace

void main_screen_upgrade_all_units(rc::Cpu& c, MainScreen self, int32_t type) {
	const uint32_t form = call_at(c, depth, civ3_get_popup_form);
	// The screen player's units of the type that can upgrade, by the unit
	// list's ids, and what they cost together.
	const auto each = [&](const auto& fn) {
		const IdList units = the_unit_list(c);
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = find_unit(units, id);
			if (u && u.owner() == self.screen_player() && u.type() == type && direct_at<units::can_perform_command>(c, depth, u, 0x10000100u))
				fn(u);
		}
	};
	int32_t count = 0;
	uint32_t cost = 0;
	each([&](Unit u) {
		++count;
		cost += u32(direct_at<units::upgrade_cost>(c, depth, u));
	});
	const auto tell = [&](uint32_t key) {
		const uint32_t flags = static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) ? Popup::not_now : 0u;
		method_at(c, depth, civ3_popup_form_set_text, form, {globals::script_path, key, none, 0, flags, 0});
		method_at(c, depth, civ3_popup_show, form, {0, 0});
	};
	const uint32_t name = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(type)].addr + 8;
	if (!count) {
		call_at(c, depth, civ3_text_param_string, {0, name, none, none});
		tell(globals::str_no_units_to_upgrade_all);
		return;
	}
	const Player owner = player(c, u32(self.screen_player()));
	if (static_cast<int32_t>(cost) > static_cast<int32_t>(u32(owner.gold_rest()) + u32(owner.gold_key()))) {
		call_at(c, depth, civ3_text_param_int, {0, cost});
		tell(globals::str_no_gold_to_upgrade_all);
		return;
	}
	const uint32_t popup = c.esp - popup_at;
	construct_game_popup(c, depth, GamePopup(c, popup));
	call_at(c, depth, civ3_text_param_string, {0, name, none, none});
	call_at(c, depth, civ3_text_param_int, {0, u32(count)});
	call_at(c, depth, civ3_text_param_int, {1, cost});
	virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_upgrade_all, none, 0, 0, 0});
	if (!method_at(c, depth, civ3_popup_show, popup, {0, 0})) {
		each([&](Unit u) {
			if (u.addr == self.current_unit() && !static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)))
				direct_at<main_screen_select_unit>(c, depth, self, direct_at<units::upgrade>(c, depth, u, false).addr, 0u);
			else
				direct_at<units::upgrade>(c, depth, u, false);
		});
	}
	destruct_game_popup<upgrade_all_inlines>(c, depth, GamePopup(c, popup));
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_issue_command, civ3::ui::main_screen_issue_command);
CIV3_ADAPTER(main_screen_upgrade_all_units, civ3::ui::main_screen_upgrade_all_units);
