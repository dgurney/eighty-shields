#include "civ3/engine/window.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/ui/list_box.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/game_menu.h"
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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace {

using civ3::GamePopup;
using civ3::Popup;
using civ3::ui::GameMenu;

// Screen IDs (0 = Map menu, 7 = Main menu); bit 7 suppresses action on Escape/Q.
constexpr int32_t map_menu = 0, main_menu = 7;
constexpr uint32_t escape = 0x1b, escape_flag = 0x80;

uint32_t choose(Popup self, int32_t item) {
	self.form().window().close();
	self.result() = item;
	return 1;
}

void set_list_fonts(GameMenu menu, Popup popup) {
	const int32_t size = civ3::prefs::read_int(::source_literals::str_main_font_size.ptr(), 0x10, 0);
	constexpr int32_t styles[] = {0, 4, 2};
	for (uint32_t k = 0; k < 3; ++k)
		menu.fonts()[k] = civ3::ui::font_get(size, styles[k]);
	civ3::ui::list_part_set_fonts(popup.choices_part(), *menu.fonts()[0], *menu.fonts()[1], *menu.fonts()[2]);
}

} // namespace

civ3::GamePopup civ3::ui::game_menu_construct(const civ3::GamePopup self) {
	civ3::ui::popup_construct(self.popup());
	civ3::engine::form_construct(self.head());
	self.with_advisor() = 0;
	self.popup().form().window().vfptr() = CIV3_VTABLE(game_menu_vtable);
	self.popup().form().surface().vtable() = CIV3_VTABLE(game_menu_part_vtable);
	return self;
}

// 0x0056c590
void civ3::ui::game_menu_destruct(GamePopup self) {
	game_popup_destruct(self);
}

civ3::GamePopup civ3::ui::game_menu_delete(GamePopup self, uint32_t flags) {
	game_menu_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

civ3::GamePopup civ3::ui::game_menu_part_delete(Surface part, uint32_t flags) {
	return game_menu_delete(Form::from_surface(part).as<GamePopup>(), flags);
}

uint32_t civ3::ui::game_menu_key(GameMenu self, uint32_t ch, uint32_t vk) {
	const Popup popup = self.popup().popup();
	const int32_t screen = self.screen();
	Field<uint32_t> flags = self.flags();
	if (vk == escape && screen != main_menu) flags = flags & ~escape_flag;
	const uint32_t upper = ch >= 'a' && ch <= 'z' ? ch - ('a' - 'A') : ch;
	const bool letter = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
	if (screen == map_menu && letter) {
		switch (upper) {
		case 'C': return choose(popup, 1);
		case 'G': return choose(popup, 0);
		case 'L': return choose(popup, 4);
		case 'M': return choose(popup, 2);
		case 'Z': return choose(popup, 5);
		default: break;
		}
	} else if (screen == main_menu && letter) {
		switch (upper) {
		case 'L': return choose(popup, 1);
		case 'M': return choose(popup, 0);
		case 'N': return choose(popup, 2);
		case 'P': return choose(popup, 3);
		case 'Q': {
			popup.form().window().close();
			const uint32_t bit = 1u << (static_cast<uint32_t>(screen) & 31);
			popup.result() = 6;
			flags = flags | bit;
			return 1;
		}
		case 'R': return choose(popup, 4);
		case 'S': return choose(popup, 5);
		default: break;
		}
	}
	return popup_movable2(popup, ch, vk);
}

uint32_t civ3::ui::game_menu_show_map(const GameMenu self) {
	const Popup popup = self.popup().popup();
	self.screen() = map_menu;
	const auto label = text_labels()[the_scenario().map_zoomed() ? 0x1f4 : 0x1f5].get();
	const gaddr<char> title = engine::text_buffer_check_ptr(the_text_buffer(), gaddr<const char>(label));
	engine::text_param_string(0, title.as<const char>(), -1, -1);
	popup.set_script_text(script_path().ptr().as<const char>(), ::source_literals::str_gmenu_map.ptr(), -1, 0, 0x40, 0);
	set_list_fonts(self, popup);
	const uint32_t item = static_cast<uint32_t>(popup_show(popup, 0, 0));
	if (self.flags() & 1) return item;
	const civ3::MainScreen screen = civ3::the_main_screen();
	switch (item) {
	case 0:
		civ3::the_map_renderer().toggle_grid();
		return (civ3::ui::window_refresh(screen.as<civ3::Form>()), 0u);
	case 1:
		if (const civ3::Unit unit = Unit(civ3::the_main_screen().current_unit().get())) {
			const civ3::Unit u = unit;
			return (civ3::ui::main_screen_center_on(screen, u.x().get(), u.y().get(), 0, 0, 0), 0u);
		}
		return item;
	case 2: return (civ3::ui::main_screen_toggle_clean_map(screen), 0u);
	case 3: return (civ3::ui::main_screen_clean_map_popup(screen), 0u);
	case 4: return (civ3::ui::main_screen_cities_popup(screen), 0u);
	case 5: {
		the_scenario().map_zoomed() = the_scenario().map_zoomed().get() == 0;
		const civ3::MainScreen ms = screen;
		return (civ3::ui::main_screen_scroll_to(screen, ms.scroll_x().get(), ms.scroll_y().get(), 0, 1), 0u);
	}
	default: return item;
	}
}

uint32_t civ3::ui::game_menu_show(const GameMenu self) {
	const Popup popup = self.popup().popup();
	self.screen() = main_menu;
	self.flags() = 0;
	popup.set_script_text(script_path().ptr().as<const char>(), ::source_literals::str_gmenu_main.ptr(), -1, 0, 0x40, 0);
	set_list_fonts(self, popup);
	const uint32_t item = static_cast<uint32_t>(popup_show(popup, 0, 0));
	if (self.flags() & escape_flag) return item;
	const civ3::Game game = civ3::the_game();
switch (item) {
	case 0: return game_menu_show_map(self);
	case 1:
		if (civ3::net::is_multiplayer() || game.is_offline_mp()) {
			const Popup no_load = Popup(get_popup_form());
			no_load.set_script_text(script_path().ptr().as<const char>(), ::source_literals::str_mp_no_load.ptr(), -1, 0, 0x4000, 0);
			return static_cast<uint32_t>(popup_show(no_load, 0, 0));
		}
		return (civ3::ui::main_screen_load_game(civ3::the_main_screen()), 0u);
	case 2: return civ3::ui::main_screen_leave(civ3::the_main_screen());
	case 3: return (civ3::ui::main_screen_preferences(civ3::the_main_screen()), 0u);
	case 4: return (civ3::ui::main_screen_retire(civ3::the_main_screen()), 0u);
	case 5:
		if (civ3::net::is_multiplayer()) {
			civ3::net::save_game(civ3::the_mp_object());
			return 0u;
		}
		if (!game.is_pbem()) return (civ3::save::save_game_dialog(), 0u);
		return 0u;
	case 6: return (civ3::ui::main_screen_cancel(civ3::the_main_screen()), 0u);
	default: return item;
	}
}
