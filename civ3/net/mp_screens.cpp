// The network game's waits for the screens and units, and its run of the
// game's loop (civ3/include/civ3/net/mp_screens.h).

#include "civ3/net/screens.h"
#include "civ3/game/clamp.h"
#include "civ3/game/id_list.h"
#include "civ3/game/unit.h"
#include "civ3/net/layer_globals.h"
#include "civ3/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/globals.h"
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

// The screens that a network game's step closes, in mp_pump's order
// (0x004698d9..0x004699ac), between the advisors' and the tile's menu.
const std::array<Window*, 9> closed_screens() {
	return {
	static_cast<Window*>(&the_city_form()),        static_cast<Window*>(&the_civilopedia()), static_cast<Window*>(&the_demographics()),
	static_cast<Window*>(&the_era_splash()),       static_cast<Window*>(&the_governor()),    static_cast<Window*>(&the_aerial_view()),
	static_cast<Window*>(&the_spaceship_screen()), static_cast<Window*>(&the_wonder_splash()), static_cast<Window*>(&the_wonders_screen()),
	};
}

// Whether clamp_int(v, 0, 9999) answers for a unit's points left as the
// callers inline it: whether there are any, the difference's sign first
// (mp_unit_wait's at 0x004689fc..0x00468a0c).
bool any_left(uint32_t full, uint32_t used) {
	const auto left = static_cast<int32_t>(full - used);
	return left > 0;
}

bool alive(Unit* u) { return any_left(static_cast<uint32_t>(u->max_hit_points(civ3::game_state)), static_cast<uint32_t>(u->damage)); }
bool can_move(Unit* u) { return any_left(static_cast<uint32_t>(u->max_move_points(civ3::game_state)), static_cast<uint32_t>(u->moves_used)); }

// The unit's hit points left, by clamp_int as the original calls it
// (0x0046893d..0x0046894f).
int32_t hit_points_left(Unit* u) {
	const int32_t full = u->max_hit_points(civ3::game_state);
	return civ3::clamp_int(static_cast<int32_t>(static_cast<uint32_t>(full) - static_cast<uint32_t>(u->damage)), 0, 9999);
}

// The unit with the id where the list holds it, and not the item base alone.
Unit* listed_unit(int32_t id) {
	IdList* units = &the_unit_list();
	if (!units->slots || id < 0 || id > units->last) return nullptr;
	return static_cast<Unit*>(units->slots[id].object_address());
}

Unit* current_unit() { return civ3::the_main_screen().current_unit_holder.current_unit; }

void select(Unit* u) {
	the_main_screen().select_unit(u, 0u);
}

void refresh_main_gui() { ui::window_refresh(static_cast<Form*>(&civ3::the_main_gui())); }

} // namespace

} // namespace civ3::net

void civ3::MpObject::pump() {
	if (diplomacy_form_is_open())
		the_diplomacy_form().leave(uint8_t{0});
	if (civ3::engine::is_window_shown(static_cast<Window*>(&the_advisors())) && civ3::engine::is_window_shown(static_cast<Window*>(&the_advisors())) &&
	    the_advisors().can_close_shown()) {
		static_cast<::civ3::Window*>(&the_advisors())->end_modal();
		ui::window_close(static_cast<Window*>(&the_advisors()));
	}
	for (Window* screen : net::closed_screens())
		if (civ3::engine::is_window_shown(screen)) ui::window_close(screen);
	if (civ3::engine::is_window_shown(static_cast<Window*>(&the_right_click_menu()))) ui::window_dismiss(static_cast<Window*>(&the_right_click_menu()));
}

bool civ3::MpObject::screens_free(bool espionage_too, bool advisors_too) {
	if (diplomacy_form_is_open()) return false;
	if (advisors_too && civ3::engine::is_window_shown(static_cast<Window*>(&the_advisors()))) return false;
	for (Window* screen : net::closed_screens())
		if (civ3::engine::is_window_shown(screen)) return false;
	if (civ3::engine::is_window_shown(static_cast<Window*>(&the_right_click_menu())) || civ3::engine::is_window_shown(static_cast<Window*>(&the_espionage_screen()))) return false;
	if (espionage_too && mp_espionage_pending()) return false;
	for (Window* screen : {static_cast<Window*>(&the_palace_view()), static_cast<Window*>(&the_victory_status()),
	                            static_cast<Window*>(&the_audio_preferences())})
		if (civ3::engine::is_window_shown(screen)) return false;
	Popup* popup(static_cast<Popup*>(popup_running()));
	if (popup && civ3::engine::is_window_shown(static_cast<Window*>(popup)) && !(popup->flags & Popup::not_now)) return false;
	return true;
}

void civ3::MpObject::unit_wait() {
	MpObject* self = this;
	Unit* before = net::current_unit();
	MainScreen* screen = &the_main_screen();
	if (screen->player_sits_out(civ3::screen_player()) || !net::may_act(self)) {
		net::select(nullptr);
		return;
	}
	if (self->step - self->progress_from <= 2) return;
	if (before && !net::hit_points_left(before)) net::select(nullptr);
	Unit* next = screen->next_unit();
	if (next && !net::hit_points_left(next)) next = nullptr;
	net::select(next);
	if (net::current_unit() == before) {
		if (net::current_unit()) {
			net::select(nullptr);
			net::refresh_main_gui();
			return;
		}
	} else if (net::current_unit()) {
		net::refresh_main_gui();
		return;
	}
	screen->assemble_units();
	Unit* u = screen->next_unit();
	if (u && net::alive(u) && net::can_move(u) && !u->has_escorters() && u->escorted_unit() <= 0 &&
	    !u->state) {
		Unit* cur = net::current_unit();
		if (!(cur && net::can_move(cur) && !self->MpObject::check_current_combat(cur->x, cur->y))) {
			net::select(u);
			screen->show_tile(u->x, u->y);
		}
	}
	if (net::current_unit() != before) net::refresh_main_gui();
}

void civ3::MpObject::run_game() {
	MpObject* self = this;
	do {
		if (quit_game()) break;
		// A new resolution taken while the game runs.
		ui::screen_fit_on_map();
		net::poll();
		Unit* cur = net::current_unit();
		if (!cur || !net::can_move(cur)) {
			if (the_game().preferences & Game::no_unit_cycle)
				net::select(nullptr);
			else
				self->MpObject::unit_wait();
		}
		const int32_t player = civ3::screen_player();
		if (!net::current_unit() && !self->run_sent[player] && !quit_game() &&
		    (net::game_type() == 0 || net::game_type() == net::game_type_1)) {
			net::RunGameMessage message_storage{};
			net::RunGameMessage* message = make_message<net::RunGameMessage>(message_storage);
			message->player = player;
			// The head's time overwritten with the player's mark (0x004696b1).
			message->head.time = static_cast<uint32_t>(civ3::screen_player() * 5 + 0x20d) * 2;
			send(self, message);
			self->run_sent[civ3::screen_player()] = 1;
		}
	} while (!victory::check(civ3::game_state, false));
	civ3::game::deferred_deletions_flush(civ3::game_state);
}

bool civ3::MpObject::check_current_combat(int32_t x, int32_t y) {
	MpObject* self = this;
	// The holders of the tile a battle's unit faces, a local of the original's
	// frame (0x00469801).
	bool shown_here = false;
	for (UnitIdNode* node = static_cast<UnitIdNode*>(self->attacks.first); node; node = static_cast<UnitIdNode*>(node->next)) {
		Unit* u = net::listed_unit(node->id);
		if (!u) continue;
		TileHolders holders_storage{};
		TileHolders* holders = &holders_storage;
		u->holders_toward(civ3::game_state, u->attack_direction, static_cast<TileHolders*>(holders));
		if (u->x == x && u->y == y) {
			shown_here = true;
			continue;
		}
		if (Unit* opponent = u->get_opponent(civ3::game_state)) {
			if (opponent->x == x && opponent->y == y) {
				shown_here = true;
				continue;
			}
		}
		if (holders->x == x && holders->y == y) shown_here = true;
	}
	return shown_here;
}

bool civ3::MainScreen::ask_city_name() {
	MainScreen* self = this;
	// The proposed name, a local of the original's frame (0x004da07e) that
	// the name's maker and the popup's field are given.
	civ3::FixedString<0x104> name{};
	Popup* popup = static_cast<Popup*>(ui::get_popup_form());
	civ3::player(civ3::game_state, self->screen_player)->name_next_city(civ3::game_state, name.ptr(), nullptr);
	if (civ3::net::is_multiplayer()) {
		// strcat onto the emptied text: the name, as the network game takes
		// it without asking.
		snippet_state::entered_text()[0][0] = 0;
		snippet_state::entered_text()[0].append(name.view());
		return true;
	}
	popup->set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_newcity.ptr(), 0x17, name.ptr(), 0x44, 0);
	return popup->show(0, 0) == 0;
}

