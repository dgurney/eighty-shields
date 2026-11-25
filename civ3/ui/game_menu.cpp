// The game menu (globals::game_menu, the interface's menu button and
// Ctrl-M's; game_menu_show): a game popup of a class of its own, its
// constructor, deleting destructors and its key handler, which picks its
// items by letter.

#include "civ3/engine/native/form.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/ui/list_box.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/native/game_menu.h"
#include "civ3/game/prefs.h"
#include "civ3/game/save.h"
#include "civ3/game/victory.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_gmenu_main, "GMENU_MAIN");
CIV3_STRING(str_gmenu_map, "GMENU_MAP");
CIV3_STRING(str_main_font_size, "MainFontSize");
CIV3_STRING(str_mp_no_load, "MP_NO_LOAD");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"

namespace {

using civ3::GamePopup;
using civ3::Popup;
using civ3::ui::GameMenu;
using rc::Cpu;

// Its form part, 0x274 into it as a game popup's; the screen it shows (0
// the Map menu, game_menu_show_map's GMENU_MAP, and 7 the game's main menu,
// game_menu_show's GMENU_MAIN) and its flags, of which bit 7 Escape clears
// outside screen 7 and the main menu's Q item sets.
constexpr int32_t map_menu = 0, main_menu = 7;
constexpr uint32_t escape = 0x1b, escape_flag = 0x80;

// An item chosen: the menu closed, its result the item's.
uint32_t choose(Cpu& c, Popup self, int32_t item) {
	self.form().window().close(c);
	self.result() = item;
	return 1;
}

void set_list_fonts(Cpu& c, uint32_t depth, GameMenu menu, Popup popup) {
	const int32_t size = civ3::direct_at<civ3::prefs::read_int>(c, depth,
		::source_literals::str_main_font_size.ptr(), 0x10, 0);
	// The original leaves each set of font arguments pushed until all three calls return.
	constexpr int32_t styles[] = {0, 4, 2};
	for (uint32_t k = 0; k < 3; ++k)
		menu.fonts()[k] = civ3::ui::font_get_at(c, depth + 0xc * (k + 1), size, styles[k], 0);
	civ3::direct_at<civ3::ui::list_part_set_fonts>(c, depth, popup.choices_part(), *menu.fonts()[0],
	                                         menu.fonts()[1].get(), menu.fonts()[2].get());
}

} // namespace

// The constructor: the popup's, the head's form at 0x2138, no advisor, then
// its vtables.
civ3::GamePopup civ3::ui::game_menu_construct(rc::Cpu& c, const civ3::GamePopup self) {
	civ3::direct<civ3::ui::popup_construct>(c, self.popup());
	civ3::direct<civ3::engine::form_construct>(c, self.head());
	self.with_advisor() = 0;
	self.popup().form().window().vfptr() = CIV3_VTABLE(game_menu_vtable);
	self.popup().form().surface().vtable() = CIV3_VTABLE(game_menu_part_vtable).addr;
	return self;
}
CIV3_ADAPTER(game_menu_construct, civ3::ui::game_menu_construct);

// The deleting destructor, and its form part's.
// Its destructor (0x0056c590): the game popup's, inlined as popup_destruct
// inlines its members; it sets no vtable of its own.
void civ3::ui::game_menu_destruct(rc::Cpu& c, GamePopup self) {
	destruct_game_popup<popup_destruct_inlines>(c, 0, self);
}
CIV3_ADAPTER(game_menu_destruct, civ3::ui::game_menu_destruct);

civ3::GamePopup civ3::ui::game_menu_delete(rc::Cpu& c, GamePopup self, uint32_t flags) {
	direct<game_menu_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}
CIV3_ADAPTER(game_menu_delete, civ3::ui::game_menu_delete);

civ3::GamePopup civ3::ui::game_menu_part_delete(rc::Cpu& c, Surface part, uint32_t flags) {
	return direct<game_menu_delete>(c, GamePopup(c, Form::from_surface(part).addr), flags);
}
CIV3_ADAPTER(game_menu_part_delete, civ3::ui::game_menu_part_delete);

// A key (its character, then its virtual key): on the Map menu C, G, L, M
// and Z (either case) choose items 1, 0, 4, 2 and 5; on the main menu L,
// M, N, P, Q, R and S choose 1, 0, 2, 3, 6, 4 and 5, Q setting the screen's
// bit in the flags. Another key is the popup's (popup_movable2).
uint32_t civ3::ui::game_menu_key(rc::Cpu& c, GameMenu self, uint32_t ch, uint32_t vk) {
	const Popup popup = self.popup().popup();
	const Field<int32_t> screen = self.screen();
	Field<uint32_t> flags = self.flags();
	if (vk == escape && screen != main_menu) flags = flags & ~escape_flag;
	const uint32_t upper = ch >= 'a' && ch <= 'z' ? ch - ('a' - 'A') : ch;
	const bool letter = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
	if (screen == map_menu && letter) {
		switch (upper) {
		case 'C': return choose(c, popup, 1);
		case 'G': return choose(c, popup, 0);
		case 'L': return choose(c, popup, 4);
		case 'M': return choose(c, popup, 2);
		case 'Z': return choose(c, popup, 5);
		default: break;
		}
	} else if (screen == main_menu && letter) {
		switch (upper) {
		case 'L': return choose(c, popup, 1);
		case 'M': return choose(c, popup, 0);
		case 'N': return choose(c, popup, 2);
		case 'P': return choose(c, popup, 3);
		case 'Q': {
			popup.form().window().close(c);
			const uint32_t bit = 1u << (static_cast<uint32_t>(screen.get()) & 31);
			popup.result() = 6;
			flags = flags | bit;
			return 1;
		}
		case 'R': return choose(c, popup, 4);
		case 'S': return choose(c, popup, 5);
		default: break;
		}
	}
	return direct<popup_movable2>(c, popup, ch, vk);
}
CIV3_ADAPTER(game_menu_key, civ3::ui::game_menu_key);

// The main menu's Map menu shown (its item 0, game_menu_show): its screen
// 0, the title of the zoom it would change to (labels' 0x7d0 zoomed in, else
// 0x7d4), the script's GMENU_MAP, its list's fonts as the menu's, and the
// item chosen, but where its flags' bit 0 is set: 0 the map's grid toggled
// and the screen refreshed, 1 the selected unit centred on where there is
// one, 2 the clean map toggled, 3 and 4 the clean map's and the cities'
// popups, 5 the zoom toggled and the screen centred anew. Each but the
// centring is the original's tail jump.
uint32_t civ3::ui::game_menu_show_map(rc::Cpu& c, const GameMenu self) {
	constexpr uint32_t depth = 8;
	const Popup popup = self.popup().popup();
	self.screen() = map_menu;
	const auto label = text_labels(c)[the_scenario(c).map_zoomed() ? 0x1f4 : 0x1f5].get();
	const gaddr<char> title = direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c),
	                                                                 gaddr<const char>(label));
	direct_at<engine::text_param_string>(c, depth, 0, title.as<const char>(), -1, -1);
	popup.set_script_text_at(c, depth, gaddr<const char>(script_path(c).addr), ::source_literals::str_gmenu_map.ptr(),
	                         -1, 0, 0x40, 0);
	set_list_fonts(c, depth, self, popup);
	const uint32_t item = static_cast<uint32_t>(direct_at<popup_show>(c, depth, popup, 0, 0));
	if (self.flags() & 1) return item;
	const uint32_t screen = civ3::the_main_screen(c).addr;
	switch (item) {
	case 0:
		the_map_renderer(c).toggle_grid_at(c, 0);
		return (civ3::direct_at<civ3::ui::window_refresh>(c, 0, civ3::Form(c, screen)), civ3::previous_result(c));
	case 1:
		if (const uint32_t unit = civ3::the_main_screen(c).current_unit().get()) {
			const civ3::Unit u(c, unit);
			return (civ3::direct_at<civ3::ui::main_screen_center_on>(c, 0, civ3::MainScreen(c, screen), u.x().get(),
				u.y().get(), 0, 0, 0), civ3::previous_result(c));
		}
		return item;
	case 2: return (civ3::direct_at<civ3::ui::main_screen_toggle_clean_map>(c, 0, civ3::MainScreen(c, screen)), civ3::previous_result(c));
	case 3: return (civ3::direct_at<civ3::ui::main_screen_clean_map_popup>(c, 0, civ3::MainScreen(c, screen)), civ3::previous_result(c));
	case 4: return (civ3::direct_at<civ3::ui::main_screen_cities_popup>(c, 0, civ3::MainScreen(c, screen)), civ3::previous_result(c));
	case 5: {
		the_scenario(c).map_zoomed() = the_scenario(c).map_zoomed().get() == 0;
		const civ3::MainScreen ms(c, screen);
		return (civ3::direct_at<civ3::ui::main_screen_scroll_to>(c, 0, civ3::MainScreen(c, screen),
			ms.scroll_x().get(), ms.scroll_y().get(), 0, 1), civ3::previous_result(c));
	}
	default: return item;
	}
}
CIV3_ADAPTER(game_menu_show_map, civ3::ui::game_menu_show_map);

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
uint32_t civ3::ui::game_menu_show(rc::Cpu& c, const GameMenu self) {
	constexpr uint32_t depth = 8;
	const Popup popup = self.popup().popup();
	self.screen() = main_menu;
	self.flags() = 0;
	popup.set_script_text_at(c, depth, gaddr<const char>(script_path(c).addr), ::source_literals::str_gmenu_main.ptr(),
	                         -1, 0, 0x40, 0);
	set_list_fonts(c, depth, self, popup);
	const uint32_t item = static_cast<uint32_t>(direct_at<popup_show>(c, depth, popup, 0, 0));
	if (self.flags() & escape_flag) return item;
	const civ3::Game game = civ3::the_game(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	switch (item) {
	case 0: return direct<game_menu_show_map>(c, self);
	case 1:
		if (multiplayer() || game.is_offline_mp()) {
			const Popup no_load(c, direct_at<get_popup_form>(c, depth).addr);
			no_load.set_script_text_at(c, depth, gaddr<const char>(script_path(c).addr), ::source_literals::str_mp_no_load.ptr(),
			                          -1, 0, 0x4000, 0);
			return static_cast<uint32_t>(direct_at<popup_show>(c, depth, no_load, 0, 0));
		}
		return (civ3::direct_at<civ3::ui::main_screen_load_game>(c, 0,
			civ3::the_main_screen(c)), civ3::previous_result(c));
	case 2: return civ3::direct_at<civ3::ui::main_screen_leave>(c, 0,
		civ3::the_main_screen(c));
	case 3: return (civ3::direct_at<civ3::ui::main_screen_preferences>(c, 0,
		civ3::the_main_screen(c)), civ3::previous_result(c));
	case 4: return (civ3::direct_at<civ3::main_screen::retire>(c, 0, civ3::the_main_screen(c).addr), civ3::previous_result(c));
	case 5:
		if (multiplayer()) {
			civ3::direct<civ3::net::save_game>(c, civ3::the_mp_object(c));
			return previous_result(c);
		}
		if (!game.is_pbem()) return (civ3::direct_at<civ3::save::save_game_dialog>(c, 0), civ3::previous_result(c));
		return previous_result(c);
	case 6: return (civ3::direct_at<civ3::ui::main_screen_cancel>(c, 0,
		civ3::the_main_screen(c)), civ3::previous_result(c));
	default: return item;
	}
}
CIV3_ADAPTER(game_menu_show, civ3::ui::game_menu_show);

