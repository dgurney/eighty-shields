//! The game's menu, its keys and its two screens, the main one and the
//! map's.

use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::controls::list_box::list_part_set_fonts;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_refresh;
use crate::dispatch;
use crate::game_menu::GameMenu;
use crate::main::main_screen::label_or_none;
use crate::main_screen::MainScreen;
use crate::popup::{GamePopup, Popup};
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_gmenu_main = b"GMENU_MAIN");
	civ3_base::string!(pub str_gmenu_map = b"GMENU_MAP");
	civ3_base::string!(pub str_main_font_size = b"MainFontSize");
	civ3_base::string!(pub str_mp_no_load = b"MP_NO_LOAD");
}

// Screen IDs (0 = Map* menu, 7 = Main menu); bit 7 suppresses action on
// Escape/Q.
const map_menu: i32 = 0;
const main_menu: i32 = 7;
const escape: u32 = 0x1b;
const escape_flag: u32 = 0x80;

/// The menu closed with `item` as its answer.
fn choose(cx: &mut UiCx<'_>, popup: WindowId, item: i32) -> u32 {
	dispatch::close(cx, popup);
	cx.ui.windows.part_mut::<Popup>(popup).result = item;
	1
}

/// The list's fonts, of the preferences' MainFontSize: plain, then its two
/// styles.
fn set_list_fonts(cx: &mut UiCx<'_>, menu: WindowId) {
	let size = civ3_game::prefs::read_int(
		&mut cx.rules(),
		source_literals::str_main_font_size.get(),
		0x10,
		0,
	);
	const styles: [i32; 3] = [0, 4, 2];
	for k in 0..3 {
		let font = font_get(cx, size, styles[k]);
		cx.ui.windows.part_mut::<GameMenu>(menu).fonts[k] = font;
	}
	let choices = cx.ui.windows.part::<Popup>(menu).choices_storage.id;
	let fonts = cx.ui.windows.part::<GameMenu>(menu).fonts;
	list_part_set_fonts(cx, choices, fonts[0], fonts[1], fonts[2]);
}

/// A popup's text from the game's script, through its slot 0x170.
fn set_script_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], flags: u32) -> i32 {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::set_script_text(cx, popup, &script, key, -1, None, flags, None)
}

impl GameMenu {
	/// Its constructor: the game popup's, with its own vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(game_menu_vtable);
		cx.ui
			.windows
			.part_mut::<crate::engine::form::Form>(id)
			.surface
			.surface_vtable
			.vtable = civ3_base::vtable!(game_menu_part_vtable);
	}

	/// Its destructor (0x0056c590): its vtables, then the game popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(game_menu_vtable);
		cx.ui
			.windows
			.part_mut::<crate::engine::form::Form>(id)
			.surface
			.surface_vtable
			.vtable = civ3_base::vtable!(game_menu_part_vtable);
		GamePopup::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		GameMenu::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: its surface part's, of the menu the
	/// part is of.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		GameMenu::delete_instance(cx, id, flags);
	}

	/// A key of the menu: Escape keeps the main menu's flag only there; a
	/// letter of an item of the shown menu chooses it (the main menu's Q
	/// answers 6 with its own bit set); any other key is the popup's own
	/// (Popup::movable2).
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, ch: u32, vk: u32) -> u32 {
		let screen = cx.ui.windows.part::<GameMenu>(id).screen;
		if vk == escape && screen != main_menu {
			cx.ui.windows.part_mut::<GameMenu>(id).flags &= !escape_flag;
		}
		let upper = if (b'a' as u32..=b'z' as u32).contains(&ch) {
			ch - (b'a' - b'A') as u32
		} else {
			ch
		};
		let letter =
			(b'A' as u32..=b'Z' as u32).contains(&ch) || (b'a' as u32..=b'z' as u32).contains(&ch);
		if screen == map_menu && letter {
			match upper as u8 {
				b'C' => return choose(cx, id, 1),
				b'G' => return choose(cx, id, 0),
				b'L' => return choose(cx, id, 4),
				b'M' => return choose(cx, id, 2),
				b'Z' => return choose(cx, id, 5),
				_ => {}
			}
		} else if screen == main_menu && letter {
			match upper as u8 {
				b'L' => return choose(cx, id, 1),
				b'M' => return choose(cx, id, 0),
				b'N' => return choose(cx, id, 2),
				b'P' => return choose(cx, id, 3),
				b'Q' => {
					dispatch::close(cx, id);
					let bit = 1u32 << (screen as u32 & 31);
					cx.ui.windows.part_mut::<Popup>(id).result = 6;
					cx.ui.windows.part_mut::<GameMenu>(id).flags |= bit;
					return 1;
				}
				b'R' => return choose(cx, id, 4),
				b'S' => return choose(cx, id, 5),
				_ => {}
			}
		}
		Popup::movable2(cx, id, ch, vk)
	}

	/// The map's menu (GMENU_MAP, its title the map's zoom's label): the
	/// grid toggled, the map centred on the selected unit, the clean map
	/// toggled or its settings, the cities' list, or the zoom toggled.
	pub fn show_map(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		cx.ui.windows.part_mut::<GameMenu>(id).screen = map_menu;
		// A label the labels' table does not hold leaves the parameter as it
		// was, as text_param_string does with the text buffer's null.
		let title = label_or_none(
			cx,
			4 * if cx.gs.scenario.map_zoomed != 0 {
				0x1f4
			} else {
				0x1f5
			},
		);
		if let Some(title) = title {
			text_param_string(cx.es, 0, &title, -1, -1);
		}
		set_script_text(cx, id, source_literals::str_gmenu_map.get(), 0x40);
		set_list_fonts(cx, id);
		let item = Popup::show(cx, id, 0, None) as u32;
		if cx.ui.windows.part::<GameMenu>(id).flags & 1 != 0 {
			return item;
		}
		let screen = cx.ui.main_screen.id;
		match item {
			0 => {
				crate::map::map_renderer::toggle_grid(cx);
				window_refresh(cx, screen);
				0
			}
			1 => {
				let selected = cx
					.ui
					.windows
					.part::<MainScreen>(screen)
					.current_unit_holder
					.current_unit;
				if let Some(u) = selected {
					let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
					MainScreen::center_on(cx, screen, x, y, 0, 0, 0);
					return 0;
				}
				item
			}
			2 => {
				MainScreen::toggle_clean_map(cx, screen);
				0
			}
			3 => {
				MainScreen::clean_map_popup(cx, screen);
				0
			}
			4 => {
				MainScreen::cities_popup(cx, screen);
				0
			}
			5 => {
				let zoomed = &mut cx.gs.scenario.map_zoomed;
				*zoomed = u8::from(*zoomed == 0);
				let s = cx.ui.windows.part::<MainScreen>(screen);
				let (x, y) = (s.scroll_x, s.scroll_y);
				MainScreen::scroll_to(cx, screen, x, y, 0, 1);
				0
			}
			_ => item,
		}
	}

	/// The game's main menu (GMENU_MAIN): the map's menu, the load (but in
	/// a network or hotseat game, MP_NO_LOAD), the main menu, the
	/// preferences, the retirement, the save (in a network game its own,
	/// none in an email game) and the quit.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let menu = cx.ui.windows.part_mut::<GameMenu>(id);
		menu.screen = main_menu;
		menu.flags = 0;
		set_script_text(cx, id, source_literals::str_gmenu_main.get(), 0x40);
		set_list_fonts(cx, id);
		let item = Popup::show(cx, id, 0, None) as u32;
		if cx.ui.windows.part::<GameMenu>(id).flags & escape_flag != 0 {
			return item;
		}
		let screen = cx.ui.main_screen.id;
		match item {
			0 => GameMenu::show_map(cx, id),
			1 => {
				if is_multiplayer(cx.gs) || cx.gs.game.is_offline_mp != 0 {
					let no_load = crate::popup::popup::get_popup_form(cx);
					set_script_text(cx, no_load, source_literals::str_mp_no_load.get(), 0x4000);
					return Popup::show(cx, no_load, 0, None) as u32;
				}
				MainScreen::load_game(cx, screen);
				0
			}
			2 => MainScreen::leave(cx, screen),
			3 => {
				MainScreen::preferences(cx, screen);
				0
			}
			4 => {
				MainScreen::retire(cx, screen);
				0
			}
			5 => {
				if is_multiplayer(cx.gs) {
					crate::net::senders::save_game(cx);
					return 0;
				}
				if cx.gs.game.is_pbem == 0 {
					civ3_game::save::save::save_game_dialog(&mut cx.rules());
				}
				0
			}
			6 => {
				MainScreen::cancel(cx, screen);
				0
			}
			_ => item,
		}
	}
}
