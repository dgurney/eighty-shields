// The network game's waits for the screens and units, and its run of the
// game's loop (civ3/include/civ3/net/mp_screens.h).

#include "civ3/net/screen_views.h"
#include "civ3/game/clamp.h"
#include "civ3/game/id_list.h"
#include "civ3/game/unit.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/net/mp_screens.h"

#include "civ3/engine/snippets.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/victory.h"
#include "civ3/net/message.h"
#include "civ3/net/messages.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/era_splash.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/screen_fit.h"
#include "civ3/net/poll.h"
#include "civ3/ui/state.h"
#include "civ3/ui/wonder_splash.h"
#include "civ3/engine/state.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"

namespace civ3::net {

namespace {

// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.

// The screens that a network game's step closes, in mp_pump's order
// (0x004698d9..0x004699ac), between the advisors' and the tile's menu.
const std::array<Window, 9> closed_screens() {
	return {
	the_city_form().as<Window>(),        the_civilopedia().as<Window>(), the_demographics().as<Window>(),
	the_era_splash().as<Window>(),       the_governor().as<Window>(),    the_aerial_view().as<Window>(),
	the_spaceship_screen().as<Window>(), the_wonder_splash().as<Window>(), the_wonders_screen().as<Window>(),
	};
}

// Whether clamp_int(v, 0, 9999) answers for a unit's points left as the
// callers inline it: whether there are any, the difference's sign first
// (mp_unit_wait's at 0x004689fc..0x00468a0c).
bool any_left(uint32_t full, uint32_t used) {
	const auto left = static_cast<int32_t>(full - used);
	return left > 0;
}

bool alive(Unit u) { return any_left(static_cast<uint32_t>(units::max_hit_points(u)), static_cast<uint32_t>(u.damage())); }
bool can_move(Unit u) { return any_left(static_cast<uint32_t>(units::max_move_points(u)), static_cast<uint32_t>(u.moves_used())); }

// The unit's hit points left, by clamp_int as the original calls it
// (0x0046893d..0x0046894f).
int32_t hit_points_left(Unit u) {
	const int32_t full = units::max_hit_points(u);
	return civ3::clamp_int(static_cast<int32_t>(static_cast<uint32_t>(full) - static_cast<uint32_t>(u.damage())), 0, 9999);
}

// The unit with the id where the list holds it, and not the item base alone.
Unit listed_unit(int32_t id) {
	const IdList units = the_unit_list();
	if (!units.slots().get() || id < 0 || id > units.last()) return Unit::none();
	return Unit(units.slots()[id].object_address().as<Unit>());
}

Unit current_unit() { return {civ3::the_main_screen().current_unit().get()}; }

void select(Unit u) {
	ui::main_screen_select_unit(the_main_screen(), u, 0u);
}

void refresh_main_gui() { ui::window_refresh(civ3::the_main_gui().as<Form>()); }

} // namespace

void pump(MpObject) {
	if (diplomacy_form_is_open())
		ui::diplomacy_form_leave(the_diplomacy_form(), uint8_t{0});
	if (civ3::engine::is_window_shown(the_advisors().as<Window>()) && civ3::engine::is_window_shown(the_advisors().as<Window>()) &&
	    ui::advisors_can_close(the_advisors())) {
		the_advisors().as<::civ3::Window>().end_modal();
		ui::window_close(the_advisors().as<Window>());
	}
	for (const Window screen : closed_screens())
		if (civ3::engine::is_window_shown(screen)) ui::window_close(screen);
	if (civ3::engine::is_window_shown(the_right_click_menu().menu().as<Window>())) ui::window_dismiss(the_right_click_menu().menu().as<Window>());
}

bool screens_free(MpObject, bool espionage_too, bool advisors_too) {
	if (diplomacy_form_is_open()) return false;
	if (advisors_too && civ3::engine::is_window_shown(the_advisors().as<Window>())) return false;
	for (const Window screen : closed_screens())
		if (civ3::engine::is_window_shown(screen)) return false;
	if (civ3::engine::is_window_shown(the_right_click_menu().menu().as<Window>()) || civ3::engine::is_window_shown(the_espionage_screen().as<Window>())) return false;
	if (espionage_too && mp_espionage_pending()) return false;
	for (const Window screen : {the_palace_view().as<Window>(), the_victory_status().as<Window>(),
	                            the_audio_preferences().as<Window>()})
		if (civ3::engine::is_window_shown(screen)) return false;
	const Popup popup(popup_running().get().as<Popup>());
	if (popup && civ3::engine::is_window_shown(popup.as<Window>()) && !(popup.flags() & Popup::not_now)) return false;
	return true;
}

void unit_wait(MpObject self) {
	const Unit before = current_unit();
	const MainScreen screen = the_main_screen();
	if (ui::main_screen_player_sits_out(screen, civ3::screen_player()) || !may_act(self)) {
		select(Unit::none());
		return;
	}
	if (self.step() - self.progress_from() <= 2) return;
	if (before && !hit_points_left(before)) select(Unit::none());
	Unit next = ui::main_screen_next_unit(screen);
	if (next && !hit_points_left(next)) next = Unit::none();
	select(next);
	if (current_unit() == before) {
		if (current_unit()) {
			select(Unit::none());
			refresh_main_gui();
			return;
		}
	} else if (current_unit()) {
		refresh_main_gui();
		return;
	}
	ui::main_screen_assemble_units(screen);
	const Unit u = ui::main_screen_next_unit(screen);
	if (u && alive(u) && can_move(u) && !units::has_escorters(u) && units::escortee(u) <= 0 &&
	    !u.state()) {
		const Unit cur = current_unit();
		if (!(cur && can_move(cur) && !check_current_combat(self, cur.x(), cur.y()))) {
			select(u);
			ui::main_screen_show_tile(screen, u.x(), u.y());
		}
	}
	if (current_unit() != before) refresh_main_gui();
}

void run_game(MpObject self) {
	do {
		if (quit_game()) break;
		// A new resolution taken while the game runs.
		ui::screen_fit_on_map();
		poll();
		const Unit cur = current_unit();
		if (!cur || !can_move(cur)) {
			if (the_game().preferences() & Game::no_unit_cycle)
				select(Unit::none());
			else
				unit_wait(self);
		}
		const int32_t player = civ3::screen_player();
		if (!current_unit() && !self.run_sent()[player] && !quit_game() &&
		    (game_type() == 0 || game_type() == game_type_1)) {
			RunGameMessage::Layout message_storage{};
			const RunGameMessage message = make_message<RunGameMessage>(message_storage);
			message.player() = player;
			// The head's time overwritten with the player's mark (0x004696b1).
			message.head().time() = static_cast<uint32_t>(civ3::screen_player() * 5 + 0x20d) * 2;
			send(self, message);
			self.run_sent()[civ3::screen_player()] = 1;
		}
	} while (!victory::check(false));
	civ3::game::deferred_deletions_flush();
}

bool check_current_combat(MpObject self, int32_t x, int32_t y) {
	// The holders of the tile a battle's unit faces, a local of the original's
	// frame (0x00469801).
	bool shown_here = false;
	for (UnitIdNode node(self.attacks().first()); node; node = UnitIdNode(node.next())) {
		const Unit u = listed_unit(node.id());
		if (!u) continue;
		civ3::storage_t<TileHolders> holders_storage{};
		const TileHolders holders = civ3::local_view<TileHolders>(holders_storage);
		units::holders_toward(u, u.attack_direction(), holders.ptr().as<TileHolders>());
		if (u.x() == x && u.y() == y) {
			shown_here = true;
			continue;
		}
		const UnitBattle part = u.battle();
		if (part && civ3::units::opponent(part)) {
			const Unit opponent = civ3::units::opponent(part);
			if (opponent.x() == x && civ3::units::opponent(part).y() == y) {
				shown_here = true;
				continue;
			}
		}
		if (holders.x() == x && holders.y() == y) shown_here = true;
	}
	return shown_here;
}

bool ask_city_name(MainScreen self) {
	uint8_t name_storage[0x104]{};
	// The proposed name, a local of the original's frame (0x004da07e) that
	// the name's maker and the popup's field are given.
	const gaddr<char> name = civ3::local_view<uint8_t[0x104]>(name_storage).ptr().as<char>();
	const Popup popup = Popup(ui::get_popup_form());
	players::next_city_name(civ3::player(self.screen_player()), name, City::none());
	if (civ3::net::is_multiplayer()) {
		// strcat onto the emptied text: the name, as the network game takes
		// it without asking.
		snippet_state::entered_text()[0].bytes()[0] = 0;
		Bytes entered = civ3::bytes_of(snippet_state::entered_text());
		const Bytes proposed(name);
		for (uint32_t k = 0;; ++k) {
			const uint8_t byte = proposed.at<uint8_t>(k);
			entered.at<uint8_t>(k) = byte;
			if (!byte) break;
		}
		return true;
	}
	popup.set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_newcity.ptr(), 0x17, name, 0x44, 0);
	return ui::popup_show(popup, 0, 0) == 0;
}

} // namespace civ3::net

