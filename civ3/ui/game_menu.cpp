// The game menu (globals::game_menu, the interface's menu button and
// Ctrl-M's; game_menu_show): a game popup of a class of its own, its
// constructor, deleting destructors and its key handler, which picks its
// items by letter.

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/guest/override.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(popup_construct);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(prefs_read_int);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(main_screen_scroll_to);
CIV3_HAND_WRITTEN(main_screen_toggle_clean_map);
CIV3_HAND_WRITTEN(main_screen_clean_map_popup);
CIV3_HAND_WRITTEN(main_screen_cities_popup);
CIV3_HAND_WRITTEN(main_screen_load_game);
CIV3_HAND_WRITTEN(main_screen_leave);
CIV3_HAND_WRITTEN(main_screen_preferences);
CIV3_HAND_WRITTEN(main_screen_cancel);
CIV3_HAND_WRITTEN(main_screen_retire);
CIV3_HAND_WRITTEN(save_game_dialog);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(game_menu_destruct);
CIV3_HAND_WRITTEN(popup_movable2);

namespace {

using civ3::GamePopup;
using civ3::Popup;
using rc::Cpu;

// Its form part, 0x274 into it as a game popup's; the screen it shows (0
// the Map menu, game_menu_show_map's GMENU_MAP, and 7 the game's main menu,
// game_menu_show's GMENU_MAIN) and its flags, of which bit 7 Escape clears
// outside screen 7 and the main menu's Q item sets.
constexpr uint32_t part_offset = 0x274, screen_at = 0x26b4, flags_at = 0x26b8, fonts_at = 0x26bc;
constexpr int32_t map_menu = 0, main_menu = 7;
constexpr uint32_t escape = 0x1b, escape_flag = 0x80;

// An item chosen: the menu closed, its result the item's.
uint32_t choose(Cpu& c, uint32_t self, int32_t item) {
	civ3::call_virtual(c, self, civ3::Window::close_slot);
	Popup(c, self).result() = item;
	return 1;
}

} // namespace

// The constructor: the popup's, the head's form at 0x2138, no advisor, then
// its vtables.
CIV3_THISCALL(game_menu_construct, 0) {
	const GamePopup self(c, c.ecx);
	civ3::call_method(c, civ3_popup_construct, self.addr);
	civ3::call_method(c, civ3_form_construct, self.addr + GamePopup::head_at);
	self.with_advisor() = 0;
	rc::wr32(c.mem, self.addr, civ3::globals::game_menu_vtable);
	rc::wr32(c.mem, self.addr + part_offset, civ3::globals::game_menu_part_vtable);
	return self.addr;
}

// The deleting destructor, and its form part's.
// Its destructor (0x0056c590): the game popup's, inlined as popup_destruct
// inlines its members; it sets no vtable of its own.
CIV3_THISCALL(game_menu_destruct, 0) {
	civ3::ui::destruct_game_popup<civ3::ui::popup_destruct_inlines>(c, 0, civ3::GamePopup(c, c.ecx));
	return c.eax;
}

CIV3_THISCALL(game_menu_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_game_menu_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
CIV3_HAND_WRITTEN(game_menu_delete);
CIV3_THISCALL(game_menu_part_delete, 1) { return civ3::call_method(c, civ3_game_menu_delete, c.ecx - part_offset, {A(0)}); }

// A key (its character, then its virtual key): on the Map menu C, G, L, M
// and Z (either case) choose items 1, 0, 4, 2 and 5; on the main menu L,
// M, N, P, Q, R and S choose 1, 0, 2, 3, 6, 4 and 5, Q setting the screen's
// bit in the flags. Another key is the popup's (popup_movable2).
CIV3_THISCALL(game_menu_key, 2) {
	const uint32_t self = c.ecx, ch = A(0), vk = A(1);
	const civ3::Field<int32_t> screen(c.mem, self + screen_at);
	civ3::Field<uint32_t> flags(c.mem, self + flags_at);
	if (vk == escape && screen != main_menu) flags = flags & ~escape_flag;
	const uint32_t upper = ch >= 'a' && ch <= 'z' ? ch - ('a' - 'A') : ch;
	const bool letter = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
	if (screen == map_menu && letter) {
		switch (upper) {
		case 'C': return choose(c, self, 1);
		case 'G': return choose(c, self, 0);
		case 'L': return choose(c, self, 4);
		case 'M': return choose(c, self, 2);
		case 'Z': return choose(c, self, 5);
		default: break;
		}
	} else if (screen == main_menu && letter) {
		switch (upper) {
		case 'L': return choose(c, self, 1);
		case 'M': return choose(c, self, 0);
		case 'N': return choose(c, self, 2);
		case 'P': return choose(c, self, 3);
		case 'Q': {
			civ3::call_virtual(c, self, civ3::Window::close_slot);
			const uint32_t bit = 1u << (static_cast<uint32_t>(screen.get()) & 31);
			Popup(c, self).result() = 6;
			flags = flags | bit;
			return 1;
		}
		case 'R': return choose(c, self, 4);
		case 'S': return choose(c, self, 5);
		default: break;
		}
	}
	return civ3::call_method(c, civ3_popup_movable2, self, {ch, vk});
}

// The main menu's Map menu shown (its item 0, game_menu_show): its screen
// 0, the title of the zoom it would change to (labels' 0x7d0 zoomed in, else
// 0x7d4), the script's GMENU_MAP, its list's fonts as the menu's, and the
// item chosen, but where its flags' bit 0 is set: 0 the map's grid toggled
// and the screen refreshed, 1 the selected unit centred on where there is
// one, 2 the clean map toggled, 3 and 4 the clean map's and the cities'
// popups, 5 the zoom toggled and the screen centred anew. Each but the
// centring is the original's tail jump.
CIV3_THISCALL(game_menu_show_map, 0) {
	constexpr uint32_t depth = 8;
	const uint32_t self = c.ecx;
	rc::wr32(c.mem, self + screen_at, map_menu);
	const uint32_t label = rc::rd32(c.mem, rc::rd32(c.mem, civ3::globals::text_labels) + (rc::rd8(c.mem, civ3::globals::map_zoomed) ? 0x7d0 : 0x7d4));
	const uint32_t title = civ3::method_at(c, depth, civ3_text_buffer_check_ptr, civ3::globals::text_buffer, {label});
	civ3::call_at(c, depth, civ3_text_param_string, {0, title, 0xffffffffu, 0xffffffffu});
	civ3::virtual_at(c, depth, self, Popup::text_slot, {civ3::globals::script_path, civ3::globals::str_gmenu_map, 0xffffffffu, 0, 0x40, 0});
	const uint32_t size = civ3::call_at(c, depth, civ3_prefs_read_int, {civ3::globals::str_main_font_size, 0x10, 0});
	const uint32_t styles[] = {0, 4, 2};
	for (uint32_t k = 0; k < 3; ++k)
		rc::wr32(c.mem, self + fonts_at + 4 * k, civ3::call_at(c, depth + 0xc * (k + 1), civ3_font_get, {size, styles[k], 0}));
	const uint32_t list = self + Popup::choices_vbtable;
	const uint32_t window = list + rc::rd32(c.mem, rc::rd32(c.mem, list) + 8);
	civ3::method_at(c, depth, civ3_window_set_font, window,
	                {rc::rd32(c.mem, self + fonts_at), rc::rd32(c.mem, self + fonts_at + 4), rc::rd32(c.mem, self + fonts_at + 8)});
	const uint32_t item = civ3::method_at(c, depth, civ3_popup_show, self, {0, 0});
	if (rc::rd8(c.mem, self + flags_at) & 1) return item;
	const uint32_t screen = civ3::globals::main_screen;
	switch (item) {
	case 0:
		civ3::virtual_at(c, 0, civ3::globals::map_renderer, civ3::MapRenderer::toggle_grid_slot);
		return civ3::method_at(c, 0, civ3_window_refresh, screen);
	case 1:
		if (const uint32_t unit = rc::rd32(c.mem, civ3::globals::current_unit)) {
			const civ3::Unit u(c, unit);
			return civ3::method_at(c, 0, civ3_main_screen_center_on, screen, {static_cast<uint32_t>(u.x().get()), static_cast<uint32_t>(u.y().get()), 0, 0, 0});
		}
		return item;
	case 2: return civ3::method_at(c, 0, civ3_main_screen_toggle_clean_map, screen);
	case 3: return civ3::method_at(c, 0, civ3_main_screen_clean_map_popup, screen);
	case 4: return civ3::method_at(c, 0, civ3_main_screen_cities_popup, screen);
	case 5: {
		rc::wr8(c.mem, civ3::globals::map_zoomed, rc::rd8(c.mem, civ3::globals::map_zoomed) == 0);
		const civ3::MainScreen ms(c, screen);
		return civ3::method_at(c, 0, civ3_main_screen_scroll_to, screen, {static_cast<uint32_t>(ms.scroll_x().get()), static_cast<uint32_t>(ms.scroll_y().get()), 0, 1});
	}
	default: return item;
	}
}
CIV3_HAND_WRITTEN(game_menu_show_map);

// The game's main menu shown (main_gui's, the menu button's, and Ctrl-M's,
// main_screen_key_down): its screen 7 and flags cleared, the script's
// GMENU_MAIN, its list's fonts of conquests.ini's MainFontSize (plain,
// underlined and italic: font_get's styles 0, 4 and 2), and the item chosen,
// but where its flags' bit 7 is set (the Q key's, game_menu_key): 0 the Map
// menu (game_menu_show_map), 1 loading a game (the MP_NO_LOAD
// popup in a network or hotseat game), 2 leaving the game, 3 the Hall of
// Fame, 4 retirement, 5 saving (the network game's save in one, none in a
// play-by-email game), 6 quitting. Each but the popup's is the original's
// tail jump.
CIV3_THISCALL(game_menu_show, 0) {
	constexpr uint32_t depth = 8;
	const uint32_t self = c.ecx;
	rc::wr32(c.mem, self + screen_at, main_menu);
	rc::wr32(c.mem, self + flags_at, 0);
	civ3::virtual_at(c, depth, self, Popup::text_slot, {civ3::globals::script_path, civ3::globals::str_gmenu_main, 0xffffffffu, 0, 0x40, 0});
	const uint32_t size = civ3::call_at(c, depth, civ3_prefs_read_int, {civ3::globals::str_main_font_size, 0x10, 0});
	// Their arguments stay pushed until all four calls are done.
	const uint32_t styles[] = {0, 4, 2};
	for (uint32_t k = 0; k < 3; ++k)
		rc::wr32(c.mem, self + fonts_at + 4 * k, civ3::call_at(c, depth + 0xc * (k + 1), civ3_font_get, {size, styles[k], 0}));
	const uint32_t list = self + Popup::choices_vbtable;
	const uint32_t window = list + rc::rd32(c.mem, rc::rd32(c.mem, list) + 8);
	civ3::method_at(c, depth, civ3_window_set_font, window,
	                {rc::rd32(c.mem, self + fonts_at), rc::rd32(c.mem, self + fonts_at + 4), rc::rd32(c.mem, self + fonts_at + 8)});
	const uint32_t item = civ3::method_at(c, depth, civ3_popup_show, self, {0, 0});
	if (rc::rd8(c.mem, self + flags_at) & escape_flag) return item;
	const civ3::Game game = civ3::the_game(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; };
	switch (item) {
	case 0: return civ3::method_at(c, 0, civ3_game_menu_show_map, self);
	case 1:
		if (multiplayer() || game.is_offline_mp()) {
			const uint32_t popup = civ3::call_at(c, depth, civ3_get_popup_form);
			civ3::virtual_at(c, depth, popup, Popup::text_slot,
			                 {civ3::globals::script_path, civ3::globals::str_mp_no_load, 0xffffffffu, 0, 0x4000, 0});
			return civ3::method_at(c, depth, civ3_popup_show, popup, {0, 0});
		}
		return civ3::method_at(c, 0, civ3_main_screen_load_game, civ3::globals::main_screen);
	case 2: return civ3::method_at(c, 0, civ3_main_screen_leave, civ3::globals::main_screen);
	case 3: return civ3::method_at(c, 0, civ3_main_screen_preferences, civ3::globals::main_screen);
	case 4: return civ3::method_at(c, 0, civ3_main_screen_retire, civ3::globals::main_screen);
	case 5:
		if (multiplayer()) {
			civ3::direct<civ3::net::save_game>(c, civ3::the_mp_object(c));
			return c.eax;
		}
		if (!game.is_pbem()) return civ3::call_at(c, 0, civ3_save_game_dialog);
		return c.eax;
	case 6: return civ3::method_at(c, 0, civ3_main_screen_cancel, civ3::globals::main_screen);
	default: return item;
	}
}
CIV3_HAND_WRITTEN(game_menu_show);

