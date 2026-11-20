// What the main screen's menu of a tile carries out
// (civ3/include/civ3/ui/main_screen.h): the units of a transport's tile or of
// a tile woken, the tile's idle units fortified, and a city abandoned.

#include "platform/timer.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(main_screen_box_action);
CIV3_HAND_WRITTEN(tile_first_unit_at);
CIV3_HAND_WRITTEN(unit_select);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(main_screen_select_unit);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(map_tile);
CIV3_HAND_WRITTEN(city_raze);
CIV3_HAND_WRITTEN(unit_activate);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(espionage_screen_open);
CIV3_RECOMPILED(mp_check_current_combat);
CIV3_RECOMPILED(mp_send_unit_moved);
CIV3_RECOMPILED(mp_send_unit_animation);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; }

constexpr int32_t no_orders = 0, fortified = 1;
// A unit's message of its move, the network game's code of the menu's
// actions, and its fortification's animation.
constexpr uint32_t moved_code = 0x42d, fortify_animation = 7;

// The unit's transport or army, by the unit list.
Unit container_of(rc::Cpu& c, Unit u) { return find_unit(the_unit_list(c), u.container()); }

// Whether a network battle holds the unit: its opponent is still a unit, or
// a battle goes on at its tile.
bool in_battle(rc::Cpu& c, uint32_t depth, Unit u) {
	if (find_unit(the_unit_list(c), u.opponent())) return true;
	return static_cast<uint8_t>(method_at(c, depth, civ3_mp_check_current_combat, globals::mp_object, {u32(u.x()), u32(u.y())})) != 0;
}

// The units of a tile walked from its first, the walk's cursor at `next`,
// until `each` says to stop.
template <class Each> void walk(rc::Cpu& c, uint32_t next, int32_t first, Each each) {
	const IdList units = the_unit_list(c);
	for (int32_t id = first; id != -1; id = units::Stack{c, next}.after())
		if (const Unit u = find_unit(units, id)) {
			if (!each(u)) return;
		}
}

// The first unit of the tile (x, y), the cursor at `next`, or -1 off the map.
int32_t first_unit(rc::Cpu& c, uint32_t depth, uint32_t next, int32_t x, int32_t y) {
	if (!direct_at<map::in_bounds>(c, depth, the_map(c), x, y)) return -1;
	return units::Stack{c, next}.first(direct_at<map::tile_at>(c, depth, x, y), depth);
}

} // namespace

void main_screen_wake_transported(rc::Cpu& c, MainScreen self, int32_t transport) {
	// The units loaded on the transport's tile (any loaded unit there, not
	// only the transport's), but in armies, woken; the walk's cursor in the
	// argument's slot, as the original has it.
	constexpr uint32_t depth = 4;
	const uint32_t next = c.esp + 4;
	const Unit t = find_unit(the_unit_list(c), transport);
	if (!t) return;
	const int32_t first = static_cast<int32_t>(call_at(c, depth, civ3_tile_first_unit_at, {u32(t.x()), u32(t.y()), next}));
	walk(c, next, first, [&](Unit u) {
		const auto loaded = [&] {
			if (!u.state() || u.container() == -1) return false;
			const Unit in = container_of(c, u);
			return in && !direct_at<units::has_ability>(c, depth + 4, in, 0x12);
		};
		if (multiplayer(c, depth + 4)) {
			if (loaded()) method_at(c, depth + 4, civ3_unit_activate, u.addr);
		} else if (u.owner() == self.screen_player() && loaded()) {
			method_at(c, depth + 4, civ3_unit_select, u.addr);
		}
		return true;
	});
}

void main_screen_wake_all(rc::Cpu& c, MainScreen self, int32_t of) {
	// The tile's units with orders outside transports and armies woken; in a
	// network game each sent, and the walk stops at a unit a battle holds.
	constexpr uint32_t depth = 0xc;
	const uint32_t next = c.esp + 4;
	const Unit unit = find_unit(the_unit_list(c), of);
	if (!unit) return;
	const int32_t first = first_unit(c, depth + 4, next, unit.x(), unit.y());
	walk(c, next, first, [&](Unit u) {
		if (multiplayer(c, depth)) {
			if (!u.state() || u.container() != -1) return true;
			if (in_battle(c, depth, u)) return false;
			method_at(c, depth, civ3_unit_activate, u.addr);
			method_at(c, depth, civ3_mp_send_unit_moved, globals::mp_object, {u.addr, u32(u.id()) + moved_code});
		} else if (u.owner() == self.screen_player() && u.state() && u.container() == -1) {
			method_at(c, depth, civ3_unit_select, u.addr);
		}
		return true;
	});
}

void main_screen_fortify_all(rc::Cpu& c, MainScreen self, int32_t of) {
	// The tile's idle units fortified; in a network game each one's
	// animation and move sent, the selected one selected again, and the walk
	// stops at a unit a battle holds.
	constexpr uint32_t depth = 0xc;
	const uint32_t next = c.esp + 4;
	const Unit unit = find_unit(the_unit_list(c), of);
	if (!unit) return;
	const int32_t first = first_unit(c, depth, next, unit.x(), unit.y());
	walk(c, next, first, [&](Unit u) {
		if (multiplayer(c, depth)) {
			if (u.state() != no_orders) return true;
			if (in_battle(c, depth, u)) return false;
			// The animation's time, taken with -1 already pushed as its last
			// argument, as the original has it.
			const uint32_t now = civ3::platform_at<platform::timer::milliseconds>(c, depth + 4);
			method_at(c, depth, civ3_mp_send_unit_animation, globals::mp_object,
			          {u.addr, fortify_animation, 0xffffffff, 0, 0xffffffff, 0xffffffff, 0xffffffff, 0, now, 0xffffffff});
			method_at(c, depth, civ3_unit_set_state, u.addr, {u32(fortified)});
			method_at(c, depth, civ3_mp_send_unit_moved, globals::mp_object, {u.addr, u32(u.id()) + moved_code});
			if (u.addr == rc::rd32(c.mem, globals::current_unit))
				method_at(c, depth, civ3_main_screen_select_unit, globals::main_screen, {0, 0});
		} else if (u.owner() == self.screen_player() && u.state() == no_orders) {
			method_at(c, depth, civ3_unit_set_state, u.addr, {u32(fortified)});
		}
		return true;
	});
}

void main_screen_abandon_city(rc::Cpu& c, MainScreen self, int32_t id, int32_t by) {
	constexpr uint32_t depth = 0x18;
	const City city = find_city(the_city_list(c), id);
	if (!city) return;
	// The player of the most of its citizens' race (the last of a tie)
	// counts the abandonment against the abandoning player.
	const Game game = the_game(c);
	int32_t most = 0, people = 0;
	for (int32_t k = 1; k < 32; ++k) {
		const Player p = player(c, u32(k));
		if (!(game.player_bits() & 1u << (u32(p.id()) & 31))) continue;
		const int32_t n = direct_at<cities::count_citizens_of_race>(c, depth, city, p.race().get());
		if (n >= most) {
			most = n;
			people = k;
		}
	}
	if (people != by) player(c, u32(people)).relations()[u32(by)][Player::abandoned_cities] += 1;
	const int32_t x = city.x(), y = city.y();
	method_at(c, depth, civ3_city_raze, city.addr, {u32(int32_t{city.owner()}), 0});
	// The map drawn anew where the screen's player sees the tile.
	if (!static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_tile_on_screen, self.addr, {u32(x), u32(y), 0, 0}))) return;
	const auto tile = [&] {
		const uint32_t index = (u32((the_map(c).width() >> 1) * y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
		return Tile(c, method_at(c, depth, civ3_map_tile, globals::map, {index}));
	};
	const uint32_t a = tile().visible()[0];
	const uint32_t b = tile().visible()[1];
	const uint32_t d = tile().visible()[2];
	const uint32_t recon = tile().visible_by_recon();
	const uint32_t seen = u32(player(c, u32(self.screen_player())).id());
	if (((recon | d) | b | a) & 1u << (seen & 31)) Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
}

namespace {

// A city box's icons (City::hud_icons' kinds): the spy's, the capital's
// and the embassy's; the mouse's buttons of an action on one.
constexpr int32_t spy_icon = 0, capital_icon = 1, embassy_icon = 2, left_button = 0, right_button = 2;
// The labels of the icons' choices: the espionage's and the embassy's, of
// the screen's player's own city and of another's (Text\labels.txt).
constexpr uint32_t espionage_own = 0x2ec, embassy_own = 0x2f0, espionage_other = 0x2f4, embassy_other = 0x2f8;

constexpr GamePopupInlines icon_inlines{Inline::once, Inline::whole, Inline::whole, Inline::once, Inline::once};

} // namespace

void main_screen_box_action(rc::Cpu& c, MainScreen, City, int32_t icon, int32_t button) {
	// The right button opens the icon's Civilopedia page; the left the
	// espionage screen, but on the capital's icon.
	if (button == right_button) {
		if (icon == embassy_icon)
			method_at(c, 0, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_embassies, 1});
		else if (icon == spy_icon)
			method_at(c, 0, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_espionage, 1});
	} else if (button == left_button && icon != -1 && icon != capital_icon) {
		method_at(c, 0, civ3_espionage_screen_open, globals::espionage_screen, {0xffffffff});
	}
}

void city_espionage_menu(rc::Cpu& c, City self) {
	// The box's icons but the capital's: one acted on at once; of more, the
	// one the screen's player chooses in a popup, on the stack where the
	// original has it.
	constexpr uint32_t depth = 0x26e0, popup_at = 0x26c0;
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
		const uint32_t popup = c.esp - popup_at;
		construct_game_popup(c, depth, GamePopup(c, popup));
		c.ecx = popup;
		call_indirect_at(c, depth, rc::rd32(c.mem, globals::popup_vtable + Popup::text_slot),
		                 {globals::script_path, globals::str_whichicon, 0xffffffff, 0, 0, 0});
		const bool own = int32_t{self.owner()} == Field<int32_t>(c.mem, globals::screen_player);
		for (uint32_t k = 0; k < 3; ++k) {
			const int32_t kind = self.hud_icons()[3 * k];
			if (kind <= -1 || kind == capital_icon) continue;
			rc::wr8(c.mem, globals::temp_str, 0);
			if (kind == spy_icon || kind == embassy_icon) {
				const uint32_t label = kind == spy_icon ? (own ? espionage_own : espionage_other) : (own ? embassy_own : embassy_other);
				const uint32_t text = method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
				                                {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + label)});
				uint32_t end = globals::temp_str;
				while (rc::rd8(c.mem, end)) ++end;
				for (uint32_t from = text;; ++from, ++end) {
					const uint8_t b = rc::rd8(c.mem, from);
					rc::wr8(c.mem, end, b);
					if (!b) break;
				}
			}
			method_at(c, depth, civ3_popup_add_choice, popup + Popup::choices_at, {globals::temp_str, u32(kind)});
		}
		icon = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}));
		destruct_game_popup<icon_inlines>(c, depth, GamePopup(c, popup));
	}
	if (icon != -1)
		method_at(c, depth, civ3_main_screen_box_action, globals::main_screen, {self.addr, u32(icon), u32(left_button)});
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_wake_transported, civ3::ui::main_screen_wake_transported);
CIV3_ADAPTER(main_screen_wake_all, civ3::ui::main_screen_wake_all);
CIV3_ADAPTER(main_screen_fortify_all, civ3::ui::main_screen_fortify_all);
CIV3_ADAPTER(main_screen_abandon_city, civ3::ui::main_screen_abandon_city);
CIV3_ADAPTER(main_screen_box_action, civ3::ui::main_screen_box_action);
CIV3_ADAPTER(city_espionage_menu, civ3::ui::city_espionage_menu);
