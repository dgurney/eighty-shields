// The main screen's unit commands (civ3/include/civ3/ui/main_screen.h): what
// a command that a key, a button or a menu issues does, and the upgrade of
// all of a type's units.

#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/popup.h"
#include "civ3/source_literals.h"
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
#include "civ3/net/mp_screens.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"

#include "civ3/engine/native/snippets.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/tutorial.h"
#include "civ3/guest/frame.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(achievement_city_tries, achievement_city_tries, int32_t);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

int32_t screen_player(const rc::Cpu& c) { return civ3::the_main_screen(c).screen_player(); }

biq::UnitType type_of(rc::Cpu& c, Unit u) {
	return civ3::the_scenario(c).unit_types()[u32(u.type())];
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
	     direct<net::check_current_combat>(c, the_mp_object(c), u.x(), u.y())))
		return 0;
	if (!direct<units::can_perform_command>(c, u, command)) return 0;
	const auto can = [&](uint32_t cmd) { return direct<units::can_perform_command>(c, u, cmd); };
	const auto mine_screen = [&] { return u.owner() == self.screen_player(); };
	const auto set_mode = [&](int32_t mode) { civ3::direct<civ3::ui::main_screen_set_mode>(c,
		civ3::MainScreen(c, self.addr), mode, static_cast<int32_t>(0xffffffff)); };
	const auto job = [&](const Job& j) {
		return direct<players::can_do_worker_job>(c, player(c, u32(u.owner())), j.job, u.x(), u.y(), true);
	};
	// A job begun: the screen shown at the unit, and where the unit's
	// animation is drawn [guess: holds_art], the job's animation facing
	// as it did.
	const auto begin = [&](const Job& j) {
		const bool shown = civ3::direct<civ3::ui::main_screen_unit_on_screen>(c,
			civ3::MainScreen(c, self.addr), civ3::Unit(c, u.addr), 0, 0);
		if (j.animation && shown && u.animation().holds_art()) {
			u.animation().queued_kind() = j.animation;
			u.animation().direction() = u.animation().unknown_20();
		}
		direct<units::set_state>(c, u, j.state);
	};
	switch (command >> 28) {
	case biq::UnitType::orders:
		switch (command) {
		case 1: (civ3::direct<civ3::units::skip_turn>(c, civ3::Unit(c, u.addr)), civ3::previous_result(c)); return 1;
		case 2:
			if (!multiplayer(c)) direct<main_screen_select_unit>(c, self, 0u, 0u);
			return 1;
		case 4: direct<main_screen_fortify>(c, self, u); return 1;
		case 8:
			if (multiplayer(c) || civ3::direct<civ3::ui::main_screen_confirm_disband>(c,
				civ3::MainScreen(c, self.addr), civ3::Unit(c, u.addr)))
				direct<units::disband>(c, u);
			return 1;
		case 0x10: {
			// The path search's key forgotten, so that the go-to's search
			// starts afresh.
			const TradeNet net = civ3::the_trade_net(c);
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
		case 0x10000001: direct<main_screen_load>(c, self, u); return 1;
		case 0x10000002:
			if (!can(command)) return 1;
			direct<units::disembark_passengers>(c, u, u.x(), u.y());
			if (mine_screen()) ::civ3::Window(c, self.main_gui().addr).refresh_at(c, 0);
			return 1;
		case 0x10000004:
			if (can(command)) set_mode(airlift_mode);
			return 1;
		case 0x10000008: {
			if (!can(command)) return 1;
			const int32_t x = u.x(), y = u.y();
			::civ3::Tile(c, direct<map::tile_at>(c, x, y).addr).is_water(c);
			if (direct<tile::has_city>(c, direct<map::tile_at>(c, x, y))) return 1;
			if (::civ3::Tile(c, direct<map::tile_at>(c, x, y).addr).get_overlays(c, 0) & 0x1000001fu)
				(civ3::direct<civ3::units::attack_tile>(c, civ3::Unit(c, u.addr), u.x(), u.y(), false), civ3::previous_result(c));
			return 1;
		}
		case 0x10000010:
			if (!can(command)) return 1;
			if (direct<units::has_ability>(c, u, 0x14))
				set_mode(bombard_mode);
			else
				civ3::direct<civ3::ui::main_screen_set_mode_range>(c, civ3::MainScreen(c, self.addr), bombard_mode,
					type_of(c, u).bombard_range(), u.x(), u.y());
			return 1;
		case 0x10000020:
			if (can(command))
				(civ3::direct<civ3::ui::main_screen_set_mode_range>(c, civ3::MainScreen(c, self.addr), airdrop_mode,
					type_of(c, u).operational_range(), u.x(), u.y()), civ3::previous_result(c));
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
			    !civ3::direct<civ3::ui::main_screen_confirm_upgrade>(c,
			    civ3::MainScreen(c, self.addr), civ3::Unit(c, u.addr)))
				return 1;
			const Unit upgraded = direct<units::upgrade>(c, u, false);
			if (screen_player(c) == upgraded.owner() && !multiplayer(c))
				direct<main_screen_select_unit>(c, self, upgraded.addr, 0u);
			return 1;
		}
		case 0x10000200:
			if (can(command)) civ3::direct<civ3::units::rescue_captive>(c, civ3::Unit(c, u.addr));
			return 1;
		case 0x10008000:
			if (can(command)) set_mode(teleport_mode);
			return 1;
		case 0x10100000:
			if (!can(command)) return 1;
			if (multiplayer(c) || civ3::direct<civ3::ui::main_screen_confirm_sacrifice>(c,
				civ3::MainScreen(c, self.addr), civ3::Unit(c, u.addr)))
				civ3::direct<civ3::units::sacrifice>(c, u);
			return 1;
		case 0x10200000:
			if (can(command)) direct<units::start_science_age>(c, u);
			return 1;
		default: return 0;
		}
	case biq::UnitType::worker_actions:
		switch (command) {
		case 0x20000001:
			if (can(command) && !static_cast<uint32_t>(civ3::direct<civ3::map::colony_blocked>(c, the_map(c), u.x(),
				u.y(), u.owner())))
				(civ3::direct<civ3::units::build_colony>(c, civ3::Unit(c, u.addr)), civ3::previous_result(c));
			return 1;
		case 0x20000002:
			if (can(command) && !direct<map::city_site_blocked>(c, the_map(c), u.x(), u.y(), u.owner(), true) &&
			    (multiplayer(c) ||
			     direct<units::confirm_war>(
			         c, u, static_cast<uint8_t>(::civ3::Tile(c, direct<map::tile_at>(c, u.x(), u.y()).addr).get_territory(c)),
			         true))) {
				if (mine_screen()) direct<game::advisor_close>(c);
				civ3::direct<civ3::ui::main_screen_found_city>(c, civ3::MainScreen(c, self.addr));
			}
			// Every try at founding a city counts, for the achievements.
			if (mine_screen() && !multiplayer(c) && the_tutorial(c).on())
				achievement_city_tries(c) += 1;
			return 1;
		case 0x20000004:
			if (can(command) && job(road)) {
				begin(road);
				if (mine_screen()) direct<game::advisor_close>(c);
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
		case 0x20000040: direct<main_screen_irrigate>(c, self, u); return 1;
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
		case 0x20000800: direct<main_screen_automate>(c, self, u); return 1;
		case 0x20001000: direct<main_screen_join_city>(c, self, u); return 1;
		case 0x20002000: direct<main_screen_build_airfield>(c, self, u); return 1;
		case 0x20004000: direct<main_screen_build_radar_tower>(c, self, u); return 1;
		case 0x20008000: direct<main_screen_build_outpost>(c, self, u); return 1;
		case 0x20010000: direct<main_screen_build_barricade>(c, self, u); return 1;
		default: return 0;
		}
	case biq::UnitType::air_missions:
		switch (command) {
		case 0x30000001: direct<main_screen_bombing>(c, self, u); return 1;
		case 0x30000002: direct<main_screen_recon>(c, self, u); return 1;
		case 0x30000004: direct<main_screen_intercept>(c, self, u); return 1;
		case 0x30000008: direct<main_screen_rebase>(c, self, u); return 1;
		case 0x30000010: direct<main_screen_precision_strike>(c, self, u); return 1;
		default: return 0;
		}
	case biq::UnitType::actions_mix:
		switch (command) {
		case 0x40000001: direct<main_screen_sentry_wait>(c, self, u); return 1;
		case 0x40000002: direct<main_screen_auto_bombard>(c, self, u); return 1;
		case 0x40000004:
			// A colony elsewhere: the tile is taken in mode 0x13.
			if (can(command)) civ3::direct<civ3::ui::main_screen_job_to_tile>(c, civ3::MainScreen(c, self.addr),
				civ3::Unit(c, u.addr), 0x13);
			return 1;
		case 0x40000008: direct<main_screen_road_to_tile>(c, self, u); return 1;
		case 0x40000010: direct<main_screen_railroad_to_tile>(c, self, u); return 1;
		case 0x40000020: direct<main_screen_auto_trade_routes>(c, self, u); return 1;
		case 0x40000040: direct<main_screen_auto_irrigate>(c, self, u); return 1;
		case 0x40000080: direct<main_screen_auto_clear_forest>(c, self, u); return 1;
		case 0x40000100: direct<main_screen_auto_clear_swamp>(c, self, u); return 1;
		case 0x40000200: direct<main_screen_auto_clear_pollution>(c, self, u); return 1;
		case 0x40000400: direct<main_screen_auto_city_actions>(c, self, u); return 1;
		case 0x40000800: direct<main_screen_auto_save_tiles>(c, self, u); return 1;
		case 0x40001000: direct<main_screen_auto_air_bombard>(c, self, u); return 1;
		case 0x40002000: direct<main_screen_auto_precision_strike>(c, self, u); return 1;
		case 0x40004000: direct<main_screen_auto_save_city_tiles>(c, self, u); return 1;
		case 0x40008000: direct<main_screen_go_to_city>(c, self, u); return 1;
		case 0x40010000: direct<main_screen_rename_unit>(c, self, u); return 1;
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
	const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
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
		const uint32_t flags = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? Popup::not_now : 0u;
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, form), civ3::script_path(c).addr, key,
			static_cast<int32_t>(none), 0, flags, 0);
		civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, form), 0, 0);
	};
	const gaddr<const char> name(civ3::the_scenario(c).unit_types()[u32(type)].name().addr);
	if (!count) {
		direct_at<engine::text_param_string>(c, depth, 0, name, -1, -1);
		tell(::civ3::source_literals::str_no_units_to_upgrade_all.ptr().addr);
		return;
	}
	const Player owner = player(c, u32(self.screen_player()));
	if (static_cast<int32_t>(cost) > static_cast<int32_t>(u32(owner.gold_rest()) + u32(owner.gold_key()))) {
		direct_at<engine::text_param_int>(c, depth, 0, static_cast<int32_t>(cost));
		tell(::civ3::source_literals::str_no_gold_to_upgrade_all.ptr().addr);
		return;
	}
	const GamePopup popup = Frame(c).local<GamePopup>(popup_at);
	construct_game_popup(c, depth, popup);
	direct_at<engine::text_param_string>(c, depth, 0, name, -1, -1);
	direct_at<engine::text_param_int>(c, depth, 0, count);
	direct_at<engine::text_param_int>(c, depth, 1, static_cast<int32_t>(cost));
	popup.popup().set_script_text_at(c, depth, gaddr<const char>(script_path(c).addr),
	                                 source_literals::str_upgrade_all.ptr(), -1, 0, 0, 0);
	if (!static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup.popup(), 0, 0))) {
		each([&](Unit u) {
			if (u.addr == self.current_unit() && !static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
				depth)))
				direct_at<main_screen_select_unit>(c, depth, self, direct_at<units::upgrade>(c, depth, u, false).addr, 0u);
			else
				direct_at<units::upgrade>(c, depth, u, false);
		});
	}
	destruct_game_popup<upgrade_all_inlines>(c, depth, popup);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_issue_command, civ3::ui::main_screen_issue_command);
CIV3_ADAPTER(main_screen_upgrade_all_units, civ3::ui::main_screen_upgrade_all_units);
