// What the main screen's menu of a tile carries out
// (civ3/include/civ3/ui/main_screen.h): the units of a transport's tile or of
// a tile woken, the tile's idle units fortified, and a city abandoned.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_whichicon, "WHICHICON");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/mp_screens.h"
#include "civ3/net/senders.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

constexpr int32_t no_orders = 0, fortified = 1;
// A unit's message of its move, the network game's code of the menu's
// actions, and its fortification's animation.
constexpr uint32_t moved_code = 0x42d, fortify_animation = 7;

// The unit's transport or army, by the unit list.
Unit container_of(Unit u) { return find_unit(the_unit_list(), u.container()); }

// Whether a network battle holds the unit: its opponent is still a unit, or
// a battle goes on at its tile.
bool in_battle(Unit u) {
	if (find_unit(the_unit_list(), u.opponent())) return true;
	return net::check_current_combat(the_mp_object(), u.x(), u.y());
}

// The units of a tile walked from its first, the walk's cursor at `next`,
// until `each` says to stop.
template <class Each> void walk(gaddr<int32_t> next, int32_t first, Each each) {
	const IdList units = the_unit_list();
	for (int32_t id = first; id != -1; id = units::Stack{next}.after())
		if (const Unit u = find_unit(units, id)) {
			if (!each(u)) return;
		}
}

// The first unit of the tile (x, y), the cursor at `next`, or -1 off the map.
int32_t first_unit(gaddr<int32_t> next, int32_t x, int32_t y) {
	if (!map::in_bounds(the_map(), x, y)) return -1;
	return units::Stack{next}.first(map::tile_at(x, y));
}

} // namespace

void main_screen_wake_transported(MainScreen self, int32_t transport) {
	int32_t transport_slot_storage = transport;
	// The units loaded on the transport's tile (any loaded unit there, not
	// only the transport's), but in armies, woken; the walk's cursor in the
	// argument's slot, as the original has it.
	const gaddr<int32_t> next = civ3::local_view<int32_t>(transport_slot_storage).ptr();
	const Unit t = find_unit(the_unit_list(), transport);
	if (!t) return;
	const int32_t first = civ3::map::first_unit_at(t.x(), t.y(), next);
	walk(next, first, [&](Unit u) {
		const auto loaded = [&] {
			if (!u.state() || u.container() == -1) return false;
			const Unit in = container_of(u);
			return in && !units::has_ability(in, 0x12);
		};
		if (multiplayer()) {
			if (loaded()) civ3::units::activate(u);
		} else if (u.owner() == self.screen_player() && loaded()) {
			civ3::units::select(u);
		}
		return true;
	});
}

void main_screen_wake_all(MainScreen self, int32_t of) {
	int32_t of_slot_storage = of;
	// The tile's units with orders outside transports and armies woken; in a
	// network game each sent, and the walk stops at a unit a battle holds.
	const gaddr<int32_t> next = civ3::local_view<int32_t>(of_slot_storage).ptr();
	const Unit unit = find_unit(the_unit_list(), of);
	if (!unit) return;
	const int32_t first = first_unit(next, unit.x(), unit.y());
	walk(next, first, [&](Unit u) {
		if (multiplayer()) {
			if (!u.state() || u.container() != -1) return true;
			if (in_battle(u)) return false;
			civ3::units::activate(u);
			net::send_unit_moved(the_mp_object(), u, u.id() + moved_code);
		} else if (u.owner() == self.screen_player() && u.state() && u.container() == -1) {
			civ3::units::select(u);
		}
		return true;
	});
}

void main_screen_fortify_all(MainScreen self, int32_t of) {
	int32_t of_slot_storage = of;
	// The tile's idle units fortified; in a network game each one's
	// animation and move sent, the selected one selected again, and the walk
	// stops at a unit a battle holds.
	const gaddr<int32_t> next = civ3::local_view<int32_t>(of_slot_storage).ptr();
	const Unit unit = find_unit(the_unit_list(), of);
	if (!unit) return;
	const int32_t first = first_unit(next, unit.x(), unit.y());
	walk(next, first, [&](Unit u) {
		if (multiplayer()) {
			if (u.state() != no_orders) return true;
			if (in_battle(u)) return false;
			// The animation's time, taken with -1 already pushed as its last
			// argument, as the original has it.
			const uint32_t now = platform::timer::milliseconds();
			net::queue_animation(the_mp_object(), u, fortify_animation, -1, uint8_t{0}, -1, -1, -1, uint8_t{0}, now, -1);
			civ3::units::set_state(u, fortified);
			net::send_unit_moved(the_mp_object(), u, u.id() + moved_code);
			if (u == civ3::the_main_screen().current_unit().get())
				civ3::ui::main_screen_select_unit(civ3::the_main_screen(), civ3::Unit::none(), 0);
		} else if (u.owner() == self.screen_player() && u.state() == no_orders) {
			civ3::units::set_state(u, fortified);
		}
		return true;
	});
}

void main_screen_abandon_city(MainScreen self, int32_t id, int32_t by) {
	const City city = find_city(the_city_list(), id);
	if (!city) return;
	// The player of the most of its citizens' race (the last of a tie)
	// counts the abandonment against the abandoning player.
	const Game game = the_game();
	int32_t most = 0, people = 0;
	for (int32_t k = 1; k < 32; ++k) {
		const Player p = player(u32(k));
		if (!(game.player_bits() & 1u << (u32(p.id()) & 31))) continue;
		const int32_t n = cities::count_citizens_of_race(city, p.race().get());
		if (n >= most) {
			most = n;
			people = k;
		}
	}
	if (people != by) player(u32(people)).relations()[u32(by)][Player::abandoned_cities] += 1;
	const int32_t x = city.x(), y = city.y();
	civ3::cities::raze(city, int32_t{city.owner()}, false);
	// The map drawn anew where the screen's player sees the tile.
	if (!civ3::ui::main_screen_tile_on_screen(self, x, y, 0, 0)) return;
	const auto tile = [&] {
		const uint32_t index = (u32((the_map().width() >> 1) * y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		return civ3::map::tile(the_map(), static_cast<int32_t>(index));
	};
	const uint32_t a = tile().visible()[0];
	const uint32_t b = tile().visible()[1];
	const uint32_t d = tile().visible()[2];
	const uint32_t recon = tile().visible_by_recon();
	const uint32_t seen = u32(player(u32(self.screen_player())).id());
	if (((recon | d) | b | a) & 1u << (seen & 31)) civ3::cast<Animator>(self.animator()).map_redraw() = 1;
}

namespace {

CIV3_GLOBAL(espionage_screen_surface, espionage_screen, Surface);

// A city box's icons (City::hud_icons' kinds): the spy's, the capital's
// and the embassy's; the mouse's buttons of an action on one.
constexpr int32_t spy_icon = 0, capital_icon = 1, embassy_icon = 2, left_button = 0, right_button = 2;
// The labels of the icons' choices: the espionage's and the embassy's, of
// the screen's player's own city and of another's (Text\labels.txt).
constexpr uint32_t espionage_own = 0x2ec, embassy_own = 0x2f0, espionage_other = 0x2f4, embassy_other = 0x2f8;

constexpr GamePopupInlines icon_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};

} // namespace

void main_screen_box_action(MainScreen, City, int32_t icon, int32_t button) {
	// The right button opens the icon's Civilopedia page; the left the
	// espionage screen, but on the capital's icon.
	if (button == right_button) {
		if (icon == embassy_icon)
			civ3::ui::civilopedia_open(civ3::the_civilopedia(), ::civ3::source_literals::str_gcon_embassies.ptr(), 1);
		else if (icon == spy_icon)
			civ3::ui::civilopedia_open(civ3::the_civilopedia(), ::civ3::source_literals::str_gcon_espionage.ptr(), 1);
	} else if (button == left_button && icon != -1 && icon != capital_icon) {
		civ3::ui::espionage_screen_open(espionage_screen_surface().as<civ3::ui::EspionageState>(), static_cast<int32_t>(0xffffffff));
	}
}

void city_espionage_menu(City self) {
	// The box's icons but the capital's: one acted on at once; of more, the
	// one the screen's player chooses in a popup, on the stack where the
	// original has it.
	int32_t n = 0, icon = -1;
	for (uint32_t k = 0; k < 3; ++k) {
		const int32_t kind = self.hud_icons()[3 * k];
		if (kind > -1 && kind != capital_icon) {
			++n;
			icon = kind;
		}
	}
	if (!n) return;
	if (n > 1) {
		civ3::storage_t<civ3::GamePopup> popup_storage{};
		const Popup popup = civ3::local_view<civ3::GamePopup>(popup_storage).popup();
		construct_game_popup(popup.as<GamePopup>());
		const Popup form = popup;
		const auto set_text = class_method<int32_t(Popup, gaddr<const char>, gaddr<const char>, int32_t,
		                                           uint32_t, uint32_t, uint32_t)>(CIV3_VTABLE(popup_vtable), Popup::text_slot);
		set_text(form, script_path().ptr(), ::source_literals::str_whichicon.ptr(), -1, 0, 0, 0);
		const bool own = int32_t{self.owner()} == civ3::the_main_screen().screen_player();
		for (uint32_t k = 0; k < 3; ++k) {
			const int32_t kind = self.hud_icons()[3 * k];
			if (kind <= -1 || kind == capital_icon) continue;
			civ3::temp_str().bytes()[0] = 0;
			if (kind == spy_icon || kind == embassy_icon) {
				const uint32_t label = kind == spy_icon ? (own ? espionage_own : espionage_other) : (own ? embassy_own : embassy_other);
				const gaddr<const char> entry = text_labels()[label / sizeof(uint32_t)].get();
				const gaddr<char> text = engine::text_buffer_check_ptr(the_text_buffer(), entry);
				civ3::bytes_of(temp_str()).strcat(Bytes(text));
			}
			popup_add_choice(form.choices(), temp_str().ptr(), kind);
		}
		icon = civ3::ui::popup_show(popup, 0, 0);
		destruct_game_popup<icon_inlines>(popup.as<GamePopup>());
	}
	if (icon != -1)
		civ3::ui::main_screen_box_action(civ3::the_main_screen(), self, icon, left_button);
}

} // namespace civ3::ui

