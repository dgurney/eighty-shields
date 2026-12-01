// What the main screen's menu of a tile carries out
// (civ3/include/civ3/ui/main_screen.h): the units of a transport's tile or of
// a tile woken, the tile's idle units fortified, and a city abandoned.

#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/globals.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_whichicon, "WHICHICON");

} // namespace source_literals
} // namespace

#include "civ3/ui/state.h"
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
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

constexpr int32_t no_orders = 0, fortified = 1;
// A unit's message of its move, the network game's code of the menu's
// actions, and its fortification's animation.
constexpr uint32_t moved_code = 0x42d, fortify_animation = 7;

// The unit's transport or army, by the unit list.
Unit* container_of(Unit* u) { return find_unit(&the_unit_list(), u->container); }

// Whether a network battle holds the unit: its opponent is still a unit, or
// a battle goes on at its tile.
bool in_battle(Unit* u) {
	if (find_unit(&the_unit_list(), u->opponent)) return true;
	return the_mp_object().MpObject::check_current_combat(u->x, u->y);
}

// The units of a tile walked from its first, the walk's cursor at `next`,
// until `each` says to stop.
template <class Each> void walk(int32_t* next, int32_t first, Each each) {
	IdList* units = &the_unit_list();
	for (int32_t id = first; id != -1; id = units::Stack{next}.after(civ3::game_state))
		if (Unit* u = find_unit(units, id)) {
			if (!each(u)) return;
		}
}

// The first unit of the tile (x, y), the cursor at `next`, or -1 off the map.
int32_t first_unit(int32_t* next, int32_t x, int32_t y) {
	if (!the_map().in_bounds(x, y)) return -1;
	return units::Stack{next}.first(civ3::game_state, map::tile_at(civ3::game_state, x, y));
}

} // namespace

} // namespace civ3::ui

void civ3::MainScreen::wake_transported(int32_t transport) {
	MainScreen* self = this;
	int32_t transport_slot_storage = transport;
	// The units loaded on the transport's tile (any loaded unit there, not
	// only the transport's), but in armies, woken; the walk's cursor in the
	// argument's slot, as the original has it.
	int32_t* const next = &transport_slot_storage;
	Unit* t = find_unit(&the_unit_list(), transport);
	if (!t) return;
	const int32_t first = civ3::map::first_unit_at(civ3::game_state, t->x, t->y, next);
	ui::walk(next, first, [&](Unit* u) {
		const auto loaded = [&] {
			if (!u->state || u->container == -1) return false;
			Unit* in = ui::container_of(u);
			return in && !in->has_ability(civ3::game_state, 0x12);
		};
		if (civ3::net::is_multiplayer()) {
			if (loaded()) u->activate(civ3::game_state);
		} else if (u->owner == self->screen_player && loaded()) {
			u->select(civ3::game_state);
		}
		return true;
	});
}

void civ3::MainScreen::wake_all(int32_t of) {
	MainScreen* self = this;
	int32_t of_slot_storage = of;
	// The tile's units with orders outside transports and armies woken; in a
	// network game each sent, and the walk stops at a unit a battle holds.
	int32_t* const next = &of_slot_storage;
	Unit* unit = find_unit(&the_unit_list(), of);
	if (!unit) return;
	const int32_t first = ui::first_unit(next, unit->x, unit->y);
	ui::walk(next, first, [&](Unit* u) {
		if (civ3::net::is_multiplayer()) {
			if (!u->state || u->container != -1) return true;
			if (ui::in_battle(u)) return false;
			u->activate(civ3::game_state);
			the_mp_object().MpObject::send_unit_moved(u, u->id + ui::moved_code);
		} else if (u->owner == self->screen_player && u->state && u->container == -1) {
			u->select(civ3::game_state);
		}
		return true;
	});
}

void civ3::MainScreen::fortify_all(int32_t of) {
	MainScreen* self = this;
	int32_t of_slot_storage = of;
	// The tile's idle units fortified; in a network game each one's
	// animation and move sent, the selected one selected again, and the walk
	// stops at a unit a battle holds.
	int32_t* const next = &of_slot_storage;
	Unit* unit = find_unit(&the_unit_list(), of);
	if (!unit) return;
	const int32_t first = ui::first_unit(next, unit->x, unit->y);
	ui::walk(next, first, [&](Unit* u) {
		if (civ3::net::is_multiplayer()) {
			if (u->state != ui::no_orders) return true;
			if (ui::in_battle(u)) return false;
			// The animation's time, taken with -1 already pushed as its last
			// argument, as the original has it.
			const uint32_t now = platform::timer::milliseconds();
			the_mp_object().MpObject::queue_animation(u, ui::fortify_animation, -1, uint8_t{0}, -1, -1, -1, uint8_t{0}, now, -1);
			u->set_state(civ3::game_state, ui::fortified);
			the_mp_object().MpObject::send_unit_moved(u, u->id + ui::moved_code);
			if (u == civ3::the_main_screen().current_unit_holder.current_unit)
				civ3::the_main_screen().select_unit(nullptr, 0);
		} else if (u->owner == self->screen_player && u->state == ui::no_orders) {
			u->set_state(civ3::game_state, ui::fortified);
		}
		return true;
	});
}

void civ3::MainScreen::abandon_city(int32_t id, int32_t by) {
	MainScreen* self = this;
	City* city = find_city(&the_city_list(), id);
	if (!city) return;
	// The player of the most of its citizens' race (the last of a tie)
	// counts the abandonment against the abandoning player.
	Game* game = &the_game();
	int32_t most = 0, people = 0;
	for (int32_t k = 1; k < 32; ++k) {
		Player* p = player(civ3::game_state, k);
		if (!(game->player_bits & 1u << (static_cast<uint32_t>(p->id) & 31))) continue;
		const int32_t n = city->count_citizens_of_race(p->race);
		if (n >= most) {
			most = n;
			people = k;
		}
	}
	if (people != by) player(civ3::game_state, people)->relations[by][Player::abandoned_cities] += 1;
	const int32_t x = city->x, y = city->y;
	city->raze(civ3::game_state, int32_t{city->owner}, false);
	// The map drawn anew where the screen's player sees the tile.
	if (!self->tile_on_screen(x, y, 0, 0)) return;
	const auto tile = [&] {
		const uint32_t index = (static_cast<uint32_t>((the_map().width >> 1) * y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		return the_map().tile(civ3::game_state, static_cast<int32_t>(index));
	};
	const uint32_t a = tile()->visible[0];
	const uint32_t b = tile()->visible[1];
	const uint32_t d = tile()->visible[2];
	const uint32_t recon = tile()->visible_by_recon;
	const uint32_t seen = static_cast<uint32_t>(player(civ3::game_state, self->screen_player)->id);
	if (((recon | d) | b | a) & 1u << (seen & 31)) self->animator.map_redraw = 1;
}

namespace civ3::ui {

namespace {

// A city box's icons (City::hud_icons' kinds): the spy's, the capital's
// and the embassy's; the mouse's buttons of an action on one.
constexpr int32_t spy_icon = 0, capital_icon = 1, embassy_icon = 2, left_button = 0, right_button = 2;
// The labels of the icons' choices: the espionage's and the embassy's, of
// the screen's player's own city and of another's (Text\labels.txt).
constexpr uint32_t espionage_own = 0x2ec, embassy_own = 0x2f0, espionage_other = 0x2f4, embassy_other = 0x2f8;

} // namespace

} // namespace civ3::ui

void civ3::MainScreen::box_action(City*, int32_t icon, int32_t button) {
	// The right button opens the icon's Civilopedia page; the left the
	// espionage screen, but on the capital's icon.
	if (button == ui::right_button) {
		if (icon == ui::embassy_icon)
			the_civilopedia().open_entry(::civ3::source_literals::str_gcon_embassies.ptr(), 1);
		else if (icon == ui::spy_icon)
			the_civilopedia().open_entry(::civ3::source_literals::str_gcon_espionage.ptr(), 1);
	} else if (button == ui::left_button && icon != -1 && icon != ui::capital_icon) {
		the_espionage_screen().open_on(static_cast<int32_t>(0xffffffff));
	}
}

namespace civ3::ui {

void city_espionage_menu(City* self) {
	// The box's icons but the capital's: one acted on at once; of more, the
	// one the screen's player chooses in a popup, on the stack where the
	// original has it.
	int32_t n = 0, icon = -1;
	for (uint32_t k = 0; k < 3; ++k) {
		const int32_t kind = self->hud_icons[static_cast<int32_t>(3 * k)];
		if (kind > -1 && kind != capital_icon) {
			++n;
			icon = kind;
		}
	}
	if (!n) return;
	if (n > 1) {
		ZeroFilled<GamePopup> popup_storage;
		Popup* popup = popup_storage.get();
		Popup* form = popup;
		// The game popup's own slot, called explicitly rather than virtually.
		static_cast<GamePopup*>(form)->GamePopup::set_script_text(script_path().ptr(), ::source_literals::str_whichicon.ptr(), -1, 0, 0, 0);
		const bool own = int32_t{self->owner} == civ3::the_main_screen().screen_player;
		for (uint32_t k = 0; k < 3; ++k) {
			const int32_t kind = self->hud_icons[static_cast<int32_t>(3 * k)];
			if (kind <= -1 || kind == capital_icon) continue;
			civ3::temp_str()[0] = 0;
			if (kind == spy_icon || kind == embassy_icon) {
				const uint32_t label = kind == spy_icon ? (own ? espionage_own : espionage_other) : (own ? embassy_own : embassy_other);
				const char* const entry = text_labels()[label / sizeof(uint32_t)];
				char* const text = the_text_buffer().check_ptr(entry);
				temp_str().append(cstr::view(text));
			}
			form->choices()->add_choice(temp_str().ptr(), kind);
		}
		icon = popup->show(0, 0);
	}
	if (icon != -1)
		civ3::the_main_screen().box_action(self, icon, left_button);
}

} // namespace civ3::ui

