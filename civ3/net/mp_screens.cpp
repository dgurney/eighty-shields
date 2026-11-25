// The network game's waits for the screens and units, and its run of the
// game's loop (civ3/include/civ3/net/mp_screens.h).

#include "civ3/net/screen_views.h"
#include "civ3/game/clamp.h"
#include "civ3/game/native/id_list.h"
#include "civ3/game/unit.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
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


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool shown(rc::Cpu& c, uint32_t window) { return civ3::direct<civ3::engine::window_shown>(c,
	civ3::Window(c, window)) != 0; }

// The screens that a network game's step closes, in mp_pump's order
// (0x004698d9..0x004699ac), between the advisors' and the tile's menu.
const std::array<uint32_t, 9> closed_screens(const rc::Cpu& c) {
	return {
	screens::city_form(c).addr, screens::civilopedia(c).addr,      screens::demographics(c).addr, screens::era_splash(c).addr,    screens::governor(c).addr,
	screens::aerial_view(c).addr, screens::spaceship_screen(c).addr, screens::wonder_movie(c).addr, screens::wonders_screen(c).addr,
	};
}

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
	return civ3::direct<civ3::clamp_int>(c, static_cast<int32_t>(u32(full) - u32(u.damage())), 0, 9999);
}

// The unit with the id where the list holds it, and not the item base alone.
Unit listed_unit(const rc::Cpu& c, int32_t id) {
	const IdList units = the_unit_list(c);
	if (!units.slots().get() || id < 0 || id > units.last()) return {c, 0u};
	const uint32_t item = units.slots()[u32(id)].item();
	return {c, item ? item - IdList::item_base : 0u};
}

Unit current_unit(const rc::Cpu& c) { return {c, civ3::the_main_screen(c).current_unit().get()}; }

void select(rc::Cpu& c, Unit u) {
	direct<ui::main_screen_select_unit>(c, the_main_screen(c), u.addr, 0u);
}

void refresh_main_gui(rc::Cpu& c) { direct<ui::window_refresh>(c, Form(c, civ3::the_main_gui(c).addr)); }

} // namespace

void pump(rc::Cpu& c, MpObject) {
	if (net_globals::diplomacy_form_is_open(c))
		direct<ui::diplomacy_form_leave>(c, screens::diplomacy_form(c), uint8_t{0});
	if (shown(c, screens::advisors(c).addr) && shown(c, screens::advisors(c).addr) &&
	    direct<ui::advisors_can_close>(c, screens::advisors(c))) {
		::civ3::Window(c, screens::advisors(c).addr).end_modal(c);
		direct<ui::window_close>(c, Window(c, screens::advisors(c).addr));
	}
	for (const uint32_t screen : closed_screens(c))
		if (shown(c, screen)) direct<ui::window_close>(c, Window(c, screen));
	if (shown(c, screens::right_click_menu(c).addr)) direct<ui::window_dismiss>(c, Window(c, screens::right_click_menu(c).addr));
}

bool screens_free(rc::Cpu& c, MpObject, bool espionage_too, bool advisors_too) {
	if (net_globals::diplomacy_form_is_open(c)) return false;
	if (advisors_too && shown(c, screens::advisors(c).addr)) return false;
	for (const uint32_t screen : closed_screens(c))
		if (shown(c, screen)) return false;
	if (shown(c, screens::right_click_menu(c).addr) || shown(c, screens::espionage_screen(c).addr)) return false;
	if (espionage_too && net_globals::mp_espionage_pending(c)) return false;
	for (const uint32_t screen : {screens::palace_view(c).addr, screens::victory_status(c).addr, screens::preferences_screen(c).addr})
		if (shown(c, screen)) return false;
	const uint32_t popup = net_globals::popup_running(c).get();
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
		if (net_globals::quit_game(c)) break;
		direct<poll>(c);
		const Unit cur = current_unit(c);
		if (!cur || !can_move(c, cur)) {
			if (the_game(c).preferences() & Game::no_unit_cycle)
				select(c, Unit(c, 0u));
			else
				direct<unit_wait>(c, self);
		}
		const int32_t player = screen_player(c);
		if (!current_unit(c) && !self.run_sent()[u32(player)] && !net_globals::quit_game(c) &&
		    (game_type(c) == 0 || game_type(c) == game_type_1)) {
			const RunGameMessage message = make_in_frame<RunGameMessage>(c);
			message.player() = player;
			// The head's time overwritten with the player's mark (0x004696b1).
			message.head().time() = u32(screen_player(c) * 5 + 0x20d) * 2;
			send(c, self, message);
			self.run_sent()[u32(screen_player(c))] = 1;
		}
	} while (!direct<victory::check>(c, false));
	civ3::direct<civ3::game::deferred_deletions_flush>(c);
}

bool check_current_combat(rc::Cpu& c, MpObject self, int32_t x, int32_t y) {
	// The holders of the tile a battle's unit faces, a local of the original's
	// frame (0x00469801).
	constexpr uint32_t depth = 0x14;
	bool shown_here = false;
	for (UnitIdNode node(c, self.attacks().first()); node; node = UnitIdNode(c, node.next())) {
		const Unit u = listed_unit(c, node.id());
		if (!u) continue;
		const TileHolders holders = Frame(c).local<TileHolders>(depth);
		direct_at<units::holders_toward>(c, depth, u, u.attack_direction(), gaddr<TileHolders>(holders.addr));
		if (u.x() == x && u.y() == y) {
			shown_here = true;
			continue;
		}
		const uint32_t part = u.unknown_22c().addr;
		if (part && civ3::direct_at<civ3::units::opponent>(c, depth, civ3::UnitBattle(c, part)).addr) {
			const Unit opponent(c, civ3::direct_at<civ3::units::opponent>(c, depth, civ3::UnitBattle(c, part)).addr);
			if (opponent.x() == x && Unit(c, civ3::direct_at<civ3::units::opponent>(c, depth,
				civ3::UnitBattle(c, part)).addr).y() == y) {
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
	const uint32_t name = Frame(c).local<uint8_t>(depth).addr;
	const Popup popup(c, direct_at<ui::get_popup_form>(c, depth).addr);
	direct_at<players::next_city_name>(c, depth, civ3::player(c, u32(self.screen_player())), gaddr<char>(name),
	                                   City(c, 0u));
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
		// strcat onto the emptied text: the name, as the network game takes
		// it without asking.
		civ3::entered_text(c).bytes()[0] = 0;
		Bytes entered(c, civ3::entered_text(c).addr);
		const Bytes proposed(c, name);
		for (uint32_t k = 0;; ++k) {
			const uint8_t byte = proposed.at<uint8_t>(k);
			entered.at<uint8_t>(k) = byte;
			if (!byte) break;
		}
		return true;
	}
	Popup(c, popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_newcity.ptr(), 0x17, name, 0x44, 0);
	return direct_at<ui::popup_show>(c, depth, popup, 0, 0) == 0;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_pump, civ3::net::pump);
CIV3_ADAPTER(screens_free, civ3::net::screens_free);
CIV3_ADAPTER(mp_unit_wait, civ3::net::unit_wait);
CIV3_ADAPTER(mp_run_game, civ3::net::run_game);
CIV3_ADAPTER(mp_check_current_combat, civ3::net::check_current_combat);
CIV3_ADAPTER(main_screen_ask_city_name, civ3::net::ask_city_name);
