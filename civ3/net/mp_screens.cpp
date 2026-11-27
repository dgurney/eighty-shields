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

// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.
template <class V> bool shown(rc::Cpu& c, V screen) {
	return civ3::direct<civ3::engine::window_shown>(c, screen.template as<Window>()) != 0;
}
template <class V> bool shown(rc::Cpu& c, gaddr<V> screen) { return shown(c, Window(c, screen.template as<Window>())); }

// The screens that a network game's step closes, in mp_pump's order
// (0x004698d9..0x004699ac), between the advisors' and the tile's menu.
const std::array<Window, 9> closed_screens(const rc::Cpu& c) {
	return {
	screens::city_form(c).as<Window>(),        screens::civilopedia(c).as<Window>(), screens::demographics(c).as<Window>(),
	screens::era_splash(c).as<Window>(),       screens::governor(c).as<Window>(),    screens::aerial_view(c).as<Window>(),
	screens::spaceship_screen(c).as<Window>(), screens::wonder_movie(c).as<Window>(), screens::wonders_screen(c).as<Window>(),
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
	if (!units.slots().get() || id < 0 || id > units.last()) return Unit::none(c);
	return Unit(c, units.slots()[u32(id)].object_address().as<Unit>());
}

Unit current_unit(const rc::Cpu& c) { return {c, civ3::the_main_screen(c).current_unit().get()}; }

void select(rc::Cpu& c, Unit u) {
	direct<ui::main_screen_select_unit>(c, the_main_screen(c), u, 0u);
}

void refresh_main_gui(rc::Cpu& c) { direct<ui::window_refresh>(c, civ3::the_main_gui(c).as<Form>()); }

} // namespace

void pump(rc::Cpu& c, MpObject) {
	if (net_globals::diplomacy_form_is_open(c))
		direct<ui::diplomacy_form_leave>(c, screens::diplomacy_form(c), uint8_t{0});
	if (shown(c, screens::advisors(c).as<Window>()) && shown(c, screens::advisors(c).as<Window>()) &&
	    direct<ui::advisors_can_close>(c, screens::advisors(c))) {
		screens::advisors(c).as<::civ3::Window>().end_modal(c);
		direct<ui::window_close>(c, screens::advisors(c).as<Window>());
	}
	for (const Window screen : closed_screens(c))
		if (shown(c, screen)) direct<ui::window_close>(c, screen);
	if (shown(c, screens::right_click_menu(c).as<Window>())) direct<ui::window_dismiss>(c, screens::right_click_menu(c).as<Window>());
}

bool screens_free(rc::Cpu& c, MpObject, bool espionage_too, bool advisors_too) {
	if (net_globals::diplomacy_form_is_open(c)) return false;
	if (advisors_too && shown(c, screens::advisors(c).as<Window>())) return false;
	for (const Window screen : closed_screens(c))
		if (shown(c, screen)) return false;
	if (shown(c, screens::right_click_menu(c).as<Window>()) || shown(c, screens::espionage_screen(c).as<Window>())) return false;
	if (espionage_too && net_globals::mp_espionage_pending(c)) return false;
	for (const Window screen : {screens::palace_view(c).as<Window>(), screens::victory_status(c).as<Window>(),
	                            screens::preferences_screen(c).as<Window>()})
		if (shown(c, screen)) return false;
	const Popup popup(c, net_globals::popup_running(c).get().as<Popup>());
	if (popup && shown(c, popup.as<Window>()) && !(popup.flags() & Popup::not_now)) return false;
	return true;
}

void unit_wait(rc::Cpu& c, MpObject self) {
	const Unit before = current_unit(c);
	const MainScreen screen = the_main_screen(c);
	if (direct<ui::main_screen_player_sits_out>(c, screen, screen_player(c)) || !may_act(c, self)) {
		select(c, Unit::none(c));
		return;
	}
	if (self.step() - self.progress_from() <= 2) return;
	if (before && !hit_points_left(c, before)) select(c, Unit::none(c));
	Unit next = direct<ui::main_screen_next_unit>(c, screen);
	if (next && !hit_points_left(c, next)) next = Unit::none(c);
	select(c, next);
	if (current_unit(c) == before) {
		if (current_unit(c)) {
			select(c, Unit::none(c));
			refresh_main_gui(c);
			return;
		}
	} else if (current_unit(c)) {
		refresh_main_gui(c);
		return;
	}
	direct<ui::main_screen_assemble_units>(c, screen);
	const Unit u = direct<ui::main_screen_next_unit>(c, screen);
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
				select(c, Unit::none(c));
			else
				direct<unit_wait>(c, self);
		}
		const int32_t player = screen_player(c);
		if (!current_unit(c) && !self.run_sent()[u32(player)] && !net_globals::quit_game(c) &&
		    (game_type(c) == 0 || game_type(c) == game_type_1)) {
			RunGameMessage::Layout message_storage{};
			const RunGameMessage message = make_message<RunGameMessage>(c, message_storage);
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
		civ3::storage_t<TileHolders> holders_storage{};
		const TileHolders holders = civ3::local_view<TileHolders>(holders_storage);
		direct_at<units::holders_toward>(c, depth, u, u.attack_direction(), holders.ptr().as<TileHolders>());
		if (u.x() == x && u.y() == y) {
			shown_here = true;
			continue;
		}
		const UnitBattle part = u.battle();
		if (part && civ3::direct_at<civ3::units::opponent>(c, depth, part)) {
			const Unit opponent = civ3::direct_at<civ3::units::opponent>(c, depth, part);
			if (opponent.x() == x && civ3::direct_at<civ3::units::opponent>(c, depth,
				part).y() == y) {
				shown_here = true;
				continue;
			}
		}
		if (holders.x() == x && holders.y() == y) shown_here = true;
	}
	return shown_here;
}

bool ask_city_name(rc::Cpu& c, MainScreen self) {
	uint8_t name_storage[0x104]{};
	// The proposed name, a local of the original's frame (0x004da07e) that
	// the name's maker and the popup's field are given.
	constexpr uint32_t depth = 0x18;
	const gaddr<char> name = civ3::local_view<uint8_t[0x104]>(name_storage).ptr().as<char>();
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	direct_at<players::next_city_name>(c, depth, civ3::player(c, u32(self.screen_player())), name,
	                                   City::none(c));
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
		// strcat onto the emptied text: the name, as the network game takes
		// it without asking.
		civ3::entered_text(c).bytes()[0] = 0;
		Bytes entered = civ3::bytes_of(civ3::entered_text(c));
		const Bytes proposed(c, name);
		for (uint32_t k = 0;; ++k) {
			const uint8_t byte = proposed.at<uint8_t>(k);
			entered.at<uint8_t>(k) = byte;
			if (!byte) break;
		}
		return true;
	}
	popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), ::civ3::source_literals::str_newcity.ptr(), 0x17, name, 0x44, 0);
	return direct_at<ui::popup_show>(c, depth, popup, 0, 0) == 0;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_pump, civ3::net::pump);
CIV3_ADAPTER(screens_free, civ3::net::screens_free);
CIV3_ADAPTER(mp_unit_wait, civ3::net::unit_wait);
CIV3_ADAPTER(mp_run_game, civ3::net::run_game);
CIV3_ADAPTER(mp_check_current_combat, civ3::net::check_current_combat);
CIV3_ADAPTER(main_screen_ask_city_name, civ3::net::ask_city_name);
