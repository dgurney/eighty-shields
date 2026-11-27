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

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }

biq::UnitType type_of(Unit u) {
	return civ3::the_scenario().unit_types()[u32(u.type())];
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

uint8_t main_screen_issue_command(MainScreen self, uint32_t command, Unit u) {
	if (!u) {
		u = Unit(self.current_unit());
		if (!u) return 1;
	}
	if (multiplayer() &&
	    (find_unit(the_unit_list(), u.opponent()) ||
	     net::check_current_combat(the_mp_object(), u.x(), u.y())))
		return 0;
	if (!units::can_perform_command(u, command)) return 0;
	const auto can = [&](uint32_t cmd) { return units::can_perform_command(u, cmd); };
	const auto mine_screen = [&] { return u.owner() == self.screen_player(); };
	const auto set_mode = [&](int32_t mode) { civ3::ui::main_screen_set_mode(self, mode, static_cast<int32_t>(0xffffffff)); };
	const auto job = [&](const Job& j) {
		return players::can_do_worker_job(player(u32(u.owner())), j.job, u.x(), u.y(), true);
	};
	// A job begun: the screen shown at the unit, and where the unit's
	// animation is drawn [guess: holds_art], the job's animation facing
	// as it did.
	const auto begin = [&](const Job& j) {
		const bool shown = civ3::ui::main_screen_unit_on_screen(self, u, 0, 0);
		if (j.animation && shown && u.animation().holds_art()) {
			u.animation().queued_kind() = j.animation;
			u.animation().direction() = u.animation().unknown_20();
		}
		units::set_state(u, j.state);
	};
	switch (command >> 28) {
	case biq::UnitType::orders:
		switch (command) {
		case 1: (civ3::units::skip_turn(u), 0u); return 1;
		case 2:
			if (!multiplayer()) main_screen_select_unit(self, Unit(0), 0u);
			return 1;
		case 4: main_screen_fortify(self, u); return 1;
		case 8:
			if (multiplayer() || civ3::ui::main_screen_confirm_disband(self, u))
				units::disband(u);
			return 1;
		case 0x10: {
			// The path search's key forgotten, so that the go-to's search
			// starts afresh.
			const TradeNet net = civ3::the_trade_net();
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
		case 0x20: units::set_state(u, Unit::explore); return 1;
		case 0x40:
			// A sentry: the unit's status bit 7, then fortified.
			u.status() |= 0x80;
			main_screen_issue_command(self, 4u, u);
			return 1;
		default: return 0;
		}
	case biq::UnitType::special_actions:
		switch (command) {
		case 0x10000001: main_screen_load(self, u); return 1;
		case 0x10000002:
			if (!can(command)) return 1;
			units::disembark_passengers(u, u.x(), u.y());
			if (mine_screen()) civ3::cast<::civ3::Window>(self.main_gui()).refresh();
			return 1;
		case 0x10000004:
			if (can(command)) set_mode(airlift_mode);
			return 1;
		case 0x10000008: {
			if (!can(command)) return 1;
			const int32_t x = u.x(), y = u.y();
			map::tile_at(x, y).is_water();
			if (tile::has_city(map::tile_at(x, y))) return 1;
			if (map::tile_at(x, y).get_overlays(0) & 0x1000001fu)
				civ3::units::attack_tile(u, u.x(), u.y(), false);
			return 1;
		}
		case 0x10000010:
			if (!can(command)) return 1;
			if (units::has_ability(u, 0x14))
				set_mode(bombard_mode);
			else
				civ3::ui::main_screen_set_mode_range(self, bombard_mode, type_of(u).bombard_range(), u.x(), u.y());
			return 1;
		case 0x10000020:
			if (can(command))
				civ3::ui::main_screen_set_mode_range(self, airdrop_mode, type_of(u).operational_range(), u.x(), u.y());
			return 1;
		case 0x10000040: {
			if (!can(command)) return 1;
			const Unit army = units::form_army(u);
			if (army && u.owner() == screen_player()) main_screen_select_unit(self, army, 0u);
			return 1;
		}
		case 0x10000080:
			if (can(command) && map::city_at(u.x(), u.y())) units::hurry_production(u);
			return 1;
		case 0x10000100: {
			if (!can(command)) return 1;
			if (mine_screen() && !multiplayer() &&
			    !civ3::ui::main_screen_confirm_upgrade(self, u))
				return 1;
			const Unit upgraded = units::upgrade(u, false);
			if (screen_player() == upgraded.owner() && !multiplayer())
				main_screen_select_unit(self, upgraded, 0u);
			return 1;
		}
		case 0x10000200:
			if (can(command)) civ3::units::rescue_captive(u);
			return 1;
		case 0x10008000:
			if (can(command)) set_mode(teleport_mode);
			return 1;
		case 0x10100000:
			if (!can(command)) return 1;
			if (multiplayer() || civ3::ui::main_screen_confirm_sacrifice(self, u))
				civ3::units::sacrifice(u);
			return 1;
		case 0x10200000:
			if (can(command)) units::start_science_age(u);
			return 1;
		default: return 0;
		}
	case biq::UnitType::worker_actions:
		switch (command) {
		case 0x20000001:
			if (can(command) && !static_cast<uint32_t>(civ3::map::colony_blocked(the_map(), u.x(), u.y(), u.owner())))
				civ3::units::build_colony(u);
			return 1;
		case 0x20000002:
			if (can(command) && !map::city_site_blocked(the_map(), u.x(), u.y(), u.owner(), true) &&
			    (multiplayer() ||
			     units::confirm_war(u, static_cast<uint8_t>(map::tile_at(u.x(), u.y()).get_territory()), true))) {
				if (mine_screen()) game::advisor_close();
				civ3::ui::main_screen_found_city(self);
			}
			// Every try at founding a city counts, for the achievements.
			if (mine_screen() && !multiplayer() && the_tutorial().on())
				achievement_city_tries() += 1;
			return 1;
		case 0x20000004:
			if (can(command) && job(road)) {
				begin(road);
				if (mine_screen()) game::advisor_close();
			}
			return 1;
		case 0x20000008:
			if (can(command) && job(railroad)) begin(railroad);
			return 1;
		case 0x20000010:
			if (can(command)) {
				if (job(fortress)) units::set_state(u, fortress.state);
			} else if (can(0x20010000) && job(barricade)) {
				units::set_state(u, barricade.state);
			}
			return 1;
		case 0x20000020:
			if (can(command) && job(mine)) begin(mine);
			return 1;
		case 0x20000040: main_screen_irrigate(self, u); return 1;
		case 0x20000080:
			if (can(command) && job(clear_forest)) begin(clear_forest);
			return 1;
		case 0x20000100:
			if (can(command) && job(clear_jungle)) begin(clear_jungle);
			return 1;
		case 0x20000200:
			if (can(command) && job(plant_forest)) units::set_state(u, plant_forest.state);
			return 1;
		case 0x20000400:
			if (can(command) && job(clear_pollution)) units::set_state(u, clear_pollution.state);
			return 1;
		case 0x20000800: main_screen_automate(self, u); return 1;
		case 0x20001000: main_screen_join_city(self, u); return 1;
		case 0x20002000: main_screen_build_airfield(self, u); return 1;
		case 0x20004000: main_screen_build_radar_tower(self, u); return 1;
		case 0x20008000: main_screen_build_outpost(self, u); return 1;
		case 0x20010000: main_screen_build_barricade(self, u); return 1;
		default: return 0;
		}
	case biq::UnitType::air_missions:
		switch (command) {
		case 0x30000001: main_screen_bombing(self, u); return 1;
		case 0x30000002: main_screen_recon(self, u); return 1;
		case 0x30000004: main_screen_intercept(self, u); return 1;
		case 0x30000008: main_screen_rebase(self, u); return 1;
		case 0x30000010: main_screen_precision_strike(self, u); return 1;
		default: return 0;
		}
	case biq::UnitType::actions_mix:
		switch (command) {
		case 0x40000001: main_screen_sentry_wait(self, u); return 1;
		case 0x40000002: main_screen_auto_bombard(self, u); return 1;
		case 0x40000004:
			// A colony elsewhere: the tile is taken in mode 0x13.
			if (can(command)) civ3::ui::main_screen_job_to_tile(self, u, 0x13);
			return 1;
		case 0x40000008: main_screen_road_to_tile(self, u); return 1;
		case 0x40000010: main_screen_railroad_to_tile(self, u); return 1;
		case 0x40000020: main_screen_auto_trade_routes(self, u); return 1;
		case 0x40000040: main_screen_auto_irrigate(self, u); return 1;
		case 0x40000080: main_screen_auto_clear_forest(self, u); return 1;
		case 0x40000100: main_screen_auto_clear_swamp(self, u); return 1;
		case 0x40000200: main_screen_auto_clear_pollution(self, u); return 1;
		case 0x40000400: main_screen_auto_city_actions(self, u); return 1;
		case 0x40000800: main_screen_auto_save_tiles(self, u); return 1;
		case 0x40001000: main_screen_auto_air_bombard(self, u); return 1;
		case 0x40002000: main_screen_auto_precision_strike(self, u); return 1;
		case 0x40004000: main_screen_auto_save_city_tiles(self, u); return 1;
		case 0x40008000: main_screen_go_to_city(self, u); return 1;
		case 0x40010000: main_screen_rename_unit(self, u); return 1;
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
constexpr uint32_t none = 0xffffffffu;

} // namespace

void main_screen_upgrade_all_units(MainScreen self, int32_t type) {
	const Popup form = Popup(civ3::ui::get_popup_form());
	// The screen player's units of the type that can upgrade, by the unit
	// list's ids, and what they cost together.
	const auto each = [&](const auto& fn) {
		const IdList units = the_unit_list();
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = find_unit(units, id);
			if (u && u.owner() == self.screen_player() && u.type() == type && units::can_perform_command(u, 0x10000100u))
				fn(u);
		}
	};
	int32_t count = 0;
	uint32_t cost = 0;
	each([&](Unit u) {
		++count;
		cost += u32(units::upgrade_cost(u));
	});
	const auto tell = [&](gaddr<const char> key) {
		const uint32_t flags = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? Popup::not_now : 0u;
		civ3::ui::popup_form_set_text(form, civ3::script_path().ptr(), key, static_cast<int32_t>(none), nullptr, flags, nullptr);
		civ3::ui::popup_show(form, 0, 0);
	};
	const gaddr<const char> name(civ3::the_scenario().unit_types()[u32(type)].name().ptr());
	if (!count) {
		engine::text_param_string(0, name, -1, -1);
		tell(::civ3::source_literals::str_no_units_to_upgrade_all.ptr());
		return;
	}
	const Player owner = player(u32(self.screen_player()));
	if (static_cast<int32_t>(cost) > static_cast<int32_t>(u32(owner.gold_rest()) + u32(owner.gold_key()))) {
		engine::text_param_int(0, static_cast<int32_t>(cost));
		tell(::civ3::source_literals::str_no_gold_to_upgrade_all.ptr());
		return;
	}
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	construct_game_popup(popup);
	engine::text_param_string(0, name, -1, -1);
	engine::text_param_int(0, count);
	engine::text_param_int(1, static_cast<int32_t>(cost));
	popup.popup().set_script_text(script_path().ptr().as<const char>(), source_literals::str_upgrade_all.ptr(), -1, 0, 0, 0);
	if (!static_cast<uint32_t>(civ3::ui::popup_show(popup.popup(), 0, 0))) {
		each([&](Unit u) {
			if (u == self.current_unit() && !static_cast<uint8_t>(civ3::net::is_multiplayer()))
				main_screen_select_unit(self, units::upgrade(u, false), 0u);
			else
				units::upgrade(u, false);
		});
	}
	destruct_game_popup<upgrade_all_inlines>(popup);
}

} // namespace civ3::ui

