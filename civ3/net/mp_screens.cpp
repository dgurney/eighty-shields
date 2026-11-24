// The network game's waits for the screens and units, and its run of the
// game's loop (civ3/include/civ3/net/mp_screens.h).

#include "civ3/net/mp_screens.h"

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/victory.h"
#include "civ3/net/message.h"
#include "civ3/net/messages.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/net/poll.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(unit_opponent);
CIV3_HAND_WRITTEN(deferred_deletions_flush);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool shown(rc::Cpu& c, uint32_t window) { return call_method(c, civ3_window_shown, window) != 0; }

// The screens that a network game's step closes, in mp_pump's order
// (0x004698d9..0x004699ac), between the advisors' and the tile's menu.
constexpr uint32_t closed_screens[] = {
	globals::city_form, globals::civilopedia,      globals::demographics, globals::era_splash,    globals::governor,
	globals::aerial_view, globals::spaceship_screen, globals::wonder_movie, globals::wonders_screen,
};

// Whether clamp_int(v, 0, 9999) answers for a unit's points left as the
// callers inline it: whether there are any, the difference's sign first
// (mp_unit_wait's at 0x004689fc..0x00468a0c).
bool any_left(uint32_t full, uint32_t used) {
	const auto left = static_cast<int32_t>(full - used);
	return left > 0;
}

bool alive(rc::Cpu& c, Unit u) { return any_left(u32(direct<units::max_hit_points>(c, u)), u32(u.damage())); }
bool can_move(rc::Cpu& c, Unit u) { return any_left(u32(direct<units::max_move_points>(c, u)), u32(u.moves_used())); }

// The unit's hit points left, by clamp_int as the original calls it
// (0x0046893d..0x0046894f).
int32_t hit_points_left(rc::Cpu& c, Unit u) {
	const int32_t full = direct<units::max_hit_points>(c, u);
	return static_cast<int32_t>(call(c, civ3_clamp_int, {u32(full) - u32(u.damage()), 0, 9999}));
}

// The unit with the id where the list holds it, and not the item base alone.
Unit listed_unit(const rc::Cpu& c, int32_t id) {
	const IdList units = the_unit_list(c);
	if (!units.slots().get() || id < 0 || id > units.last()) return {c, 0u};
	const uint32_t item = units.slots()[u32(id)].item();
	return {c, item ? item - IdList::item_base : 0u};
}

Unit current_unit(const rc::Cpu& c) { return {c, Field<uint32_t>(c.mem, globals::current_unit).get()}; }

void select(rc::Cpu& c, Unit u) {
	direct<ui::main_screen_select_unit>(c, the_main_screen(c), u.addr, 0u);
}

void refresh_main_gui(rc::Cpu& c) { direct<ui::window_refresh>(c, Form(c, globals::main_gui)); }

} // namespace

void pump(rc::Cpu& c, MpObject) {
	if (Field<uint8_t>(c.mem, globals::diplomacy_form_is_open))
		direct<ui::diplomacy_form_leave>(c, DiplomacyForm(c, globals::diplomacy_form), uint8_t{0});
	if (shown(c, globals::advisors) && shown(c, globals::advisors) &&
	    direct<ui::advisors_can_close>(c, AdvisorsForm(c, globals::advisors))) {
		call_virtual(c, globals::advisors, Window::end_modal_slot);
		direct<ui::window_close>(c, Window(c, globals::advisors));
	}
	for (const uint32_t screen : closed_screens)
		if (shown(c, screen)) direct<ui::window_close>(c, Window(c, screen));
	if (shown(c, globals::right_click_menu)) direct<ui::window_dismiss>(c, Window(c, globals::right_click_menu));
}

bool screens_free(rc::Cpu& c, MpObject, bool espionage_too, bool advisors_too) {
	if (Field<uint8_t>(c.mem, globals::diplomacy_form_is_open)) return false;
	if (advisors_too && shown(c, globals::advisors)) return false;
	for (const uint32_t screen : closed_screens)
		if (shown(c, screen)) return false;
	if (shown(c, globals::right_click_menu) || shown(c, globals::espionage_screen)) return false;
	if (espionage_too && Field<uint8_t>(c.mem, globals::mp_espionage_pending)) return false;
	for (const uint32_t screen : {globals::palace_view, globals::victory_status, globals::preferences_screen})
		if (shown(c, screen)) return false;
	const uint32_t popup = Field<uint32_t>(c.mem, globals::popup_running).get();
	if (popup && shown(c, popup) && !(Popup(c, popup).flags() & Popup::not_now)) return false;
	return true;
}

void unit_wait(rc::Cpu& c, MpObject self) {
	const Unit before = current_unit(c);
	const MainScreen screen = the_main_screen(c);
	if (direct<ui::main_screen_player_sits_out>(c, screen, screen_player(c)) || !may_act(c, self)) {
		select(c, Unit(c, 0u));
		return;
	}
	if (self.step() - self.progress_from() <= 2) return;
	if (before && !hit_points_left(c, before)) select(c, Unit(c, 0u));
	Unit next(c, direct<ui::main_screen_next_unit>(c, screen));
	if (next && !hit_points_left(c, next)) next = Unit(c, 0u);
	select(c, next);
	if (current_unit(c) == before) {
		if (current_unit(c)) {
			select(c, Unit(c, 0u));
			refresh_main_gui(c);
			return;
		}
	} else if (current_unit(c)) {
		refresh_main_gui(c);
		return;
	}
	direct<ui::main_screen_assemble_units>(c, screen);
	const Unit u(c, direct<ui::main_screen_next_unit>(c, screen));
	if (u && alive(c, u) && can_move(c, u) && !direct<units::has_escorters>(c, u) && direct<units::escortee>(c, u) <= 0 &&
	    !u.state()) {
		const Unit cur = current_unit(c);
		if (!(cur && can_move(c, cur) && !direct<check_current_combat>(c, self, cur.x(), cur.y()))) {
			select(c, u);
			direct<ui::main_screen_show_tile>(c, screen, u.x(), u.y());
		}
	}
	if (current_unit(c) != before) refresh_main_gui(c);
}

void run_game(rc::Cpu& c, MpObject self) {
	do {
		if (Field<int32_t>(c.mem, globals::quit_game)) break;
		direct<poll>(c);
		const Unit cur = current_unit(c);
		if (!cur || !can_move(c, cur)) {
			if (the_game(c).preferences() & Game::no_unit_cycle)
				select(c, Unit(c, 0u));
			else
				direct<unit_wait>(c, self);
		}
		const int32_t player = screen_player(c);
		if (!current_unit(c) && !self.run_sent()[u32(player)] && !Field<int32_t>(c.mem, globals::quit_game) &&
		    (game_type(c) == 0 || game_type(c) == game_type_1)) {
			const RunGameMessage message = make_in_frame<RunGameMessage>(c);
			message.player() = player;
			// The head's time overwritten with the player's mark (0x004696b1).
			message.head().time() = u32(screen_player(c) * 5 + 0x20d) * 2;
			send(c, self, message);
			self.run_sent()[u32(screen_player(c))] = 1;
		}
	} while (!direct<victory::check>(c, false));
	call(c, civ3_deferred_deletions_flush);
}

bool check_current_combat(rc::Cpu& c, MpObject self, int32_t x, int32_t y) {
	// The holders of the tile a battle's unit faces, a local of the original's
	// frame (0x00469801).
	constexpr uint32_t depth = 0x14;
	bool shown_here = false;
	for (UnitIdNode node(c, self.attacks().first()); node; node = UnitIdNode(c, node.next())) {
		const Unit u = listed_unit(c, node.id());
		if (!u) continue;
		const TileHolders holders(c, c.esp - depth);
		direct_at<units::holders_toward>(c, depth, u, u.unknown_230(), gaddr<TileHolders>(holders.addr));
		if (u.x() == x && u.y() == y) {
			shown_here = true;
			continue;
		}
		const uint32_t part = u.unknown_22c().addr;
		if (part && method_at(c, depth, civ3_unit_opponent, part)) {
			const Unit opponent(c, method_at(c, depth, civ3_unit_opponent, part));
			if (opponent.x() == x && Unit(c, method_at(c, depth, civ3_unit_opponent, part)).y() == y) {
				shown_here = true;
				continue;
			}
		}
		if (holders.x() == x && holders.y() == y) shown_here = true;
	}
	return shown_here;
}

bool ask_city_name(rc::Cpu& c, MainScreen self) {
	// The proposed name, a local of the original's frame (0x004da07e) that
	// the name's maker and the popup's field are given.
	constexpr uint32_t depth = 0x18;
	const uint32_t name = c.esp - depth;
	const Popup popup(c, direct_at<ui::get_popup_form>(c, depth).addr);
	direct_at<players::next_city_name>(c, depth, civ3::player(c, u32(self.screen_player())), gaddr<char>(name),
	                                   City(c, 0u));
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
		// strcat onto the emptied text: the name, as the network game takes
		// it without asking.
		Field<uint8_t>(c.mem, globals::entered_text) = 0;
		uint32_t to = globals::entered_text;
		for (uint32_t from = name;; ++from, ++to) {
			const uint8_t b = rc::rd8(c.mem, from);
			rc::wr8(c.mem, to, b);
			if (!b) break;
		}
		return true;
	}
	virtual_at(c, depth, popup.addr, Popup::text_slot, {globals::script_path, globals::str_newcity, 0x17, name, 0x44, 0});
	return direct_at<ui::popup_show>(c, depth, popup, 0, 0) == 0;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_pump, civ3::net::pump);
CIV3_ADAPTER(screens_free, civ3::net::screens_free);
CIV3_ADAPTER(mp_unit_wait, civ3::net::unit_wait);
CIV3_ADAPTER(mp_run_game, civ3::net::run_game);
CIV3_ADAPTER(mp_check_current_combat, civ3::net::check_current_combat);
CIV3_ADAPTER(main_screen_ask_city_name, civ3::net::ask_city_name);
