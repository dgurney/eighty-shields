#include "civ3/game/scenario.h"
#include "civ3/net/state.h"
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
#include "civ3/exe_names.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"

#include "civ3/engine/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/game/tutorial.h"
#include "civ3/globals.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// MainScreen::mode values for tile-targeting commands.
enum Mode : int32_t {
	goto_mode = 1, airdrop_mode = 4, bombard_mode = 6, airlift_mode = 8, group_goto_mode = 0x12,
	teleport_mode = 0x16,
};

// Worker job parameters: job index, Unit::State, and Animation::Kind (0 = none).
struct Job {
	int32_t job, state, animation;
};

// Worker jobs by UnitType::worker_actions bit.
constexpr Job road{3, 5, 0}, railroad{4, 6, 0xd}, fortress{2, 4, 0}, barricade{0xc, 0xe, 0}, mine{0, 2, 0xe},
              clear_forest{6, 8, 0x11}, clear_jungle{7, 9, 0x10}, plant_forest{5, 7, 0}, clear_pollution{8, 0xa, 0};

} // namespace

} // namespace civ3::ui

uint8_t civ3::MainScreen::issue_command(uint32_t command, Unit* u) {
	MainScreen* self = this;
	if (!u) {
		u = static_cast<Unit*>(self->current_unit_holder.current_unit);
		if (!u) return 1;
	}
	if (civ3::net::is_multiplayer() &&
	    (find_unit(&the_unit_list(), u->opponent) ||
	     the_mp_object().MpObject::check_current_combat(u->x, u->y)))
		return 0;
	if (!u->can_perform_command(civ3::game_state, command)) return 0;
	const auto can = [&](uint32_t cmd) { return u->can_perform_command(civ3::game_state, cmd); };
	const auto mine_screen = [&] { return u->owner == self->screen_player; };
	const auto set_mode = [&](int32_t mode) { self->set_mode(mode, static_cast<int32_t>(0xffffffff)); };
	const auto job = [&](const ui::Job& j) {
		return player(civ3::game_state, u->owner)->can_do_worker_job(civ3::game_state, j.job, u->x, u->y, true);
	};
	const auto begin = [&](const ui::Job& j) {
		const bool shown = self->unit_on_screen(u, 0, 0);
		if (j.animation && shown && u->animation.holds_art) {
			u->animation.queued_kind = j.animation;
			u->animation.direction = u->animation.playing_direction;
		}
		u->set_state(civ3::game_state, j.state);
	};
	switch (command >> 28) {
	case biq::UnitType::orders:
		switch (command) {
		case 1: (u->skip_turn(civ3::game_state), 0u); return 1;
		case 2:
			if (!civ3::net::is_multiplayer()) self->select_unit(nullptr, 0u);
			return 1;
		case 4: self->fortify(u); return 1;
		case 8:
			if (civ3::net::is_multiplayer() || self->confirm_disband(u))
				u->disband(civ3::game_state);
			return 1;
		case 0x10: {
			// Reset pathfinder cache so goto searches fresh.
			TradeNet* net = &civ3::the_trade_net();
			net->key_x = -1;
			net->key_y = -1;
			net->key_unit = 0;
			net->key_player = -1;
			net->key_flags = 0;
			self->drag[0] = u->x;
			self->drag[1] = u->y;
			self->drag[2] = u->x;
			self->drag[3] = u->y;
			const int32_t mode = self->joining ? ui::group_goto_mode : ui::goto_mode;
			self->dragging = 1;
			set_mode(mode);
			self->goto_shown = self->current_unit_holder.current_unit && self->mode == mode;
			return 1;
		}
		case 0x20: u->set_state(civ3::game_state, Unit::explore); return 1;
		case 0x40:
			// Sentry: set status bit 7, then fortify.
			u->status |= 0x80;
			self->issue_command(4u, u);
			return 1;
		default: return 0;
		}
	case biq::UnitType::special_actions:
		switch (command) {
		case 0x10000001: self->load(u); return 1;
		case 0x10000002:
			if (!can(command)) return 1;
			u->disembark_passengers(civ3::game_state, u->x, u->y);
			if (mine_screen()) static_cast<::civ3::Window*>(&self->main_gui)->refresh();
			return 1;
		case 0x10000004:
			if (can(command)) set_mode(ui::airlift_mode);
			return 1;
		case 0x10000008: {
			if (!can(command)) return 1;
			const int32_t x = u->x, y = u->y;
			map::tile_at(civ3::game_state, x, y)->is_water();
			if (map::tile_at(civ3::game_state, x, y)->has_city()) return 1;
			if (map::tile_at(civ3::game_state, x, y)->get_overlays(0) & 0x1000001fu)
				u->attack_tile(civ3::game_state, u->x, u->y, false);
			return 1;
		}
		case 0x10000010:
			if (!can(command)) return 1;
			if (u->has_ability(civ3::game_state, 0x14))
				set_mode(ui::bombard_mode);
			else
				self->set_mode_range(ui::bombard_mode, civ3::scenario::unit_type(civ3::game_state, u->type)->bombard_range, u->x, u->y);
			return 1;
		case 0x10000020:
			if (can(command))
				self->set_mode_range(ui::airdrop_mode, civ3::scenario::unit_type(civ3::game_state, u->type)->operational_range, u->x, u->y);
			return 1;
		case 0x10000040: {
			if (!can(command)) return 1;
			Unit* army = u->form_army(civ3::game_state);
			if (army && u->owner == civ3::screen_player()) self->select_unit(army, 0u);
			return 1;
		}
		case 0x10000080:
			if (can(command) && map::city_at(civ3::game_state, u->x, u->y)) u->hurry_production(civ3::game_state);
			return 1;
		case 0x10000100: {
			if (!can(command)) return 1;
			if (mine_screen() && !civ3::net::is_multiplayer() &&
			    !self->confirm_upgrade(u))
				return 1;
			Unit* upgraded = u->upgrade(civ3::game_state, false);
			if (civ3::screen_player() == upgraded->owner && !civ3::net::is_multiplayer())
				self->select_unit(upgraded, 0u);
			return 1;
		}
		case 0x10000200:
			if (can(command)) u->rescue_captive(civ3::game_state);
			return 1;
		case 0x10008000:
			if (can(command)) set_mode(ui::teleport_mode);
			return 1;
		case 0x10100000:
			if (!can(command)) return 1;
			if (civ3::net::is_multiplayer() || self->confirm_sacrifice(u))
				u->sacrifice(civ3::game_state);
			return 1;
		case 0x10200000:
			if (can(command)) u->start_science_age(civ3::game_state);
			return 1;
		default: return 0;
		}
	case biq::UnitType::worker_actions:
		switch (command) {
		case 0x20000001:
			if (can(command) && !static_cast<uint32_t>(the_map().colony_blocked(civ3::game_state, u->x, u->y, u->owner)))
				u->build_colony(civ3::game_state);
			return 1;
		case 0x20000002:
			if (can(command) && !the_map().city_site_blocked(civ3::game_state, u->x, u->y, u->owner, true) &&
			    (civ3::net::is_multiplayer() ||
			     u->confirm_war(civ3::game_state, static_cast<uint8_t>(map::tile_at(civ3::game_state, u->x, u->y)->get_territory()), true))) {
				if (mine_screen()) game::map_music_next_track(civ3::game_state);
				self->found_city();
			}
			// Every attempt at founding a city counts toward tutorial achievements.
			if (mine_screen() && !civ3::net::is_multiplayer() && the_tutorial().on)
				achievement_city_tries() += 1;
			return 1;
		case 0x20000004:
			if (can(command) && job(ui::road)) {
				begin(ui::road);
				if (mine_screen()) game::map_music_next_track(civ3::game_state);
			}
			return 1;
		case 0x20000008:
			if (can(command) && job(ui::railroad)) begin(ui::railroad);
			return 1;
		case 0x20000010:
			if (can(command)) {
				if (job(ui::fortress)) u->set_state(civ3::game_state, ui::fortress.state);
			} else if (can(0x20010000) && job(ui::barricade)) {
				u->set_state(civ3::game_state, ui::barricade.state);
			}
			return 1;
		case 0x20000020:
			if (can(command) && job(ui::mine)) begin(ui::mine);
			return 1;
		case 0x20000040: self->irrigate(u); return 1;
		case 0x20000080:
			if (can(command) && job(ui::clear_forest)) begin(ui::clear_forest);
			return 1;
		case 0x20000100:
			if (can(command) && job(ui::clear_jungle)) begin(ui::clear_jungle);
			return 1;
		case 0x20000200:
			if (can(command) && job(ui::plant_forest)) u->set_state(civ3::game_state, ui::plant_forest.state);
			return 1;
		case 0x20000400:
			if (can(command) && job(ui::clear_pollution)) u->set_state(civ3::game_state, ui::clear_pollution.state);
			return 1;
		case 0x20000800: self->automate(u); return 1;
		case 0x20001000: self->join_city(u); return 1;
		case 0x20002000: self->build_airfield(u); return 1;
		case 0x20004000: self->build_radar_tower(u); return 1;
		case 0x20008000: self->build_outpost(u); return 1;
		case 0x20010000: self->build_barricade(u); return 1;
		default: return 0;
		}
	case biq::UnitType::air_missions:
		switch (command) {
		case 0x30000001: self->bombing(u); return 1;
		case 0x30000002: self->recon(u); return 1;
		case 0x30000004: self->intercept(u); return 1;
		case 0x30000008: self->rebase(u); return 1;
		case 0x30000010: self->precision_strike(u); return 1;
		default: return 0;
		}
	case biq::UnitType::actions_mix:
		switch (command) {
		case 0x40000001: self->sentry_wait(u); return 1;
		case 0x40000002: self->auto_bombard(u); return 1;
		case 0x40000004:
			// Build colony at target tile (mode 0x13).
			if (can(command)) self->job_to_tile(u, 0x13);
			return 1;
		case 0x40000008: self->road_to_tile(u); return 1;
		case 0x40000010: self->railroad_to_tile(u); return 1;
		case 0x40000020: self->auto_trade_routes(u); return 1;
		case 0x40000040: self->auto_irrigate(u); return 1;
		case 0x40000080: self->auto_clear_forest(u); return 1;
		case 0x40000100: self->auto_clear_swamp(u); return 1;
		case 0x40000200: self->auto_clear_pollution(u); return 1;
		case 0x40000400: self->auto_city_actions(u); return 1;
		case 0x40000800: self->auto_save_tiles(u); return 1;
		case 0x40001000: self->auto_air_bombard(u); return 1;
		case 0x40002000: self->auto_precision_strike(u); return 1;
		case 0x40004000: self->auto_save_city_tiles(u); return 1;
		case 0x40008000: self->go_to_city(u); return 1;
		case 0x40010000: self->rename_unit(u); return 1;
		default: return 0;
		}
	default:
		return 1;
	}
}

namespace civ3::ui {

namespace {

constexpr uint32_t none = 0xffffffffu;

} // namespace

} // namespace civ3::ui

void civ3::MainScreen::upgrade_all_units(int32_t type) {
	MainScreen* self = this;
	Popup* form = static_cast<Popup*>(civ3::ui::get_popup_form());
	const auto each = [&](const auto& fn) {
		IdList* units = &the_unit_list();
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* u = find_unit(units, id);
			if (u && u->owner == self->screen_player && u->type == type && u->can_perform_command(civ3::game_state, 0x10000100u))
				fn(u);
		}
	};
	int32_t count = 0;
	uint32_t cost = 0;
	each([&](Unit* u) {
		++count;
		cost += static_cast<uint32_t>(u->upgrade_cost(civ3::game_state));
	});
	const auto tell = [&](const char* key) {
		const uint32_t flags = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? Popup::not_now : 0u;
		form->form_set_text(civ3::script_path().ptr(), key, static_cast<int32_t>(ui::none), nullptr, flags, nullptr);
		form->show(0, 0);
	};
	const char* const name(civ3::the_scenario().unit_types[type].name.ptr());
	if (!count) {
		engine::text_param_string(0, name, -1, -1);
		tell(::civ3::source_literals::str_no_units_to_upgrade_all.ptr());
		return;
	}
	Player* owner = player(civ3::game_state, self->screen_player);
	if (static_cast<int32_t>(cost) > static_cast<int32_t>(static_cast<uint32_t>(owner->gold_rest) + static_cast<uint32_t>(owner->gold_key))) {
		engine::text_param_int(0, static_cast<int32_t>(cost));
		tell(::civ3::source_literals::str_no_gold_to_upgrade_all.ptr());
		return;
	}
	ZeroFilled<GamePopup> popup_storage;
	GamePopup* popup = popup_storage.get();
	engine::text_param_string(0, name, -1, -1);
	engine::text_param_int(0, count);
	engine::text_param_int(1, static_cast<int32_t>(cost));
	popup->set_script_text(static_cast<const char*>(script_path().ptr()), source_literals::str_upgrade_all.ptr(), -1, 0, 0, 0);
	if (!static_cast<uint32_t>(popup->show(0, 0))) {
		each([&](Unit* u) {
			if (u == self->current_unit_holder.current_unit && !static_cast<uint8_t>(civ3::net::is_multiplayer()))
				self->select_unit(u->upgrade(civ3::game_state, false), 0u);
			else
				u->upgrade(civ3::game_state, false);
		});
	}
}

