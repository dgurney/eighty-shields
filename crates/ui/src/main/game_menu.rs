//! The game's menu, its keys and its two screens, the main one and the
//! map's.

use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_game::net::multiplayer::is_multiplayer;

use crate::controls::list_box::list_part_set_fonts;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_redraw;
use crate::dispatch;
use crate::game_menu::MainMenu;
use crate::main::main_screen::label_or_none;
use crate::main_screen::Console;
use crate::popup::{BasePopup, GamePopup};
use crate::state::UiCx;

mod source_literals {
	pub const STR_GMENU_MAIN: &[u8] = b"GMENU_MAIN";
	pub const STR_GMENU_MAP: &[u8] = b"GMENU_MAP";
	pub const STR_MAIN_FONT_SIZE: &[u8] = b"MainFontSize";
	pub const STR_MP_NO_LOAD: &[u8] = b"MP_NO_LOAD";
}

// Screen IDs (0 = Civ3World* menu, 7 = Main menu); bit 7 suppresses action on
// Escape/Q.
const MAP_MENU: i32 = 0;
const MAIN_MENU: i32 = 7;
const ESCAPE: u32 = 0x1b;
const ESCAPE_FLAG: u32 = 0x80;

/// The menu closed with `item` as its answer.
fn choose(cx: &mut UiCx<'_>, popup: WindowId, item: i32) -> u32 {
	dispatch::hide(cx, popup);
	cx.ui.windows.part_mut::<BasePopup>(popup).result = item;
	1
}

/// The list's fonts, of the preferences' MainFontSize: plain, then its two
/// styles.
fn set_list_fonts(cx: &mut UiCx<'_>, menu: WindowId) {
	let size = civ3_game::prefs::read_int(
		&mut cx.rules(),
		source_literals::STR_MAIN_FONT_SIZE,
		0x10,
		0,
	);
	const STYLES: [i32; 3] = [0, 4, 2];
	for (k, style) in STYLES.into_iter().enumerate() {
		let font = font_get(cx, size, style);
		cx.ui.windows.part_mut::<MainMenu>(menu).fonts[k] = font;
	}
	let choices = cx.ui.windows.part::<BasePopup>(menu).choices_storage.id;
	let fonts = cx.ui.windows.part::<MainMenu>(menu).fonts;
	list_part_set_fonts(cx, choices, fonts[0], fonts[1], fonts[2]);
}

/// A popup's text from the game's script, through its slot 0x170.
fn set_script_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], flags: u32) -> i32 {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(cx, popup, &script, key, -1, None, flags, None)
}

impl MainMenu {
	/// Its constructor: the game popup's, with its own vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(MAIN_MENU_VTABLE);
		cx.ui
			.windows
			.part_mut::<crate::engine::form::GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = civ3_base::vtable!(MAIN_MENU_PART_VTABLE);
	}

	/// Its destructor (0x0056c590): its vtables, then the game popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(MAIN_MENU_VTABLE);
		cx.ui
			.windows
			.part_mut::<crate::engine::form::GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = civ3_base::vtable!(MAIN_MENU_PART_VTABLE);
		GamePopup::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		MainMenu::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: its surface part's, of the menu the
	/// part is of.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		MainMenu::delete_instance(cx, id, free);
	}

	/// A key of the menu: Escape keeps the main menu's flag only there; a
	/// letter of an item of the shown menu chooses it (the main menu's Q
	/// answers 6 with its own bit set); any other key is the popup's own
	/// (BasePopup::movable2).
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, ch: u32, vk: u32) -> u32 {
		let screen = cx.ui.windows.part::<MainMenu>(id).screen;
		if vk == ESCAPE && screen != MAIN_MENU {
			cx.ui.windows.part_mut::<MainMenu>(id).flags &= !ESCAPE_FLAG;
		}
		// The letter of an item, either case.
		let letter = u8::try_from(ch)
			.ok()
			.filter(u8::is_ascii_alphabetic)
			.map(|c| c.to_ascii_uppercase());
		if screen == MAP_MENU
			&& let Some(letter) = letter
		{
			match letter {
				b'C' => return choose(cx, id, 1),
				b'G' => return choose(cx, id, 0),
				b'L' => return choose(cx, id, 4),
				b'M' => return choose(cx, id, 2),
				b'Z' => return choose(cx, id, 5),
				_ => {}
			}
		} else if screen == MAIN_MENU
			&& let Some(letter) = letter
		{
			match letter {
				b'L' => return choose(cx, id, 1),
				b'M' => return choose(cx, id, 0),
				b'N' => return choose(cx, id, 2),
				b'P' => return choose(cx, id, 3),
				b'Q' => {
					dispatch::hide(cx, id);
					let bit = 1u32 << (screen as u32 & 31);
					cx.ui.windows.part_mut::<BasePopup>(id).result = 6;
					cx.ui.windows.part_mut::<MainMenu>(id).flags |= bit;
					return 1;
				}
				b'R' => return choose(cx, id, 4),
				b'S' => return choose(cx, id, 5),
				_ => {}
			}
		}
		BasePopup::movable2(cx, id, ch, vk)
	}

	/// The map's menu (GMENU_MAP, its title the map's zoom's label): the
	/// grid toggled, the map centred on the selected unit, the clean map
	/// toggled or its settings, the cities' list, or the zoom toggled.
	pub fn show_map(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		cx.ui.windows.part_mut::<MainMenu>(id).screen = MAP_MENU;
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
		set_script_text(cx, id, source_literals::STR_GMENU_MAP, 0x40);
		set_list_fonts(cx, id);
		let item = BasePopup::exec(cx, id, 0, None) as u32;
		if cx.ui.windows.part::<MainMenu>(id).flags & 1 != 0 {
			return item;
		}
		let screen = cx.ui.console.id;
		match item {
			0 => {
				crate::map::map_renderer::toggle_grid(cx);
				window_redraw(cx, screen);
				0
			}
			1 => {
				let selected = cx
					.ui
					.windows
					.part::<Console>(screen)
					.current_unit_holder
					.current_unit;
				if let Some(u) = selected {
					let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
					Console::center_on(cx, screen, x, y, 0, 0);
					return 0;
				}
				item
			}
			2 => {
				Console::toggle_clean_map(cx, screen);
				0
			}
			3 => {
				Console::set_map_clean_prefs(cx, screen);
				0
			}
			4 => {
				Console::locate_city(cx, screen);
				0
			}
			5 if cx.ui.phone.is_some() => {
				crate::phone::toggle_zoom(cx);
				0
			}
			5 => {
				let zoomed = &mut cx.gs.scenario.map_zoomed;
				*zoomed = u8::from(*zoomed == 0);
				let console = cx.ui.windows.part::<Console>(screen);
				let (x, y) = (console.scroll_x, console.scroll_y);
				Console::set_scroll_position(cx, screen, x, y, 1);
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
		let menu = cx.ui.windows.part_mut::<MainMenu>(id);
		menu.screen = MAIN_MENU;
		menu.flags = 0;
		set_script_text(cx, id, source_literals::STR_GMENU_MAIN, 0x40);
		set_list_fonts(cx, id);
		let item = BasePopup::exec(cx, id, 0, None) as u32;
		if cx.ui.windows.part::<MainMenu>(id).flags & ESCAPE_FLAG != 0 {
			return item;
		}
		let screen = cx.ui.console.id;
		match item {
			0 => MainMenu::show_map(cx, id),
			1 => {
				if is_multiplayer(cx.gs) || cx.gs.game.is_offline_mp != 0 {
					let no_load = crate::popup::popup::popup_form(cx);
					set_script_text(cx, no_load, source_literals::STR_MP_NO_LOAD, 0x4000);
					return BasePopup::exec(cx, no_load, 0, None) as u32;
				}
				Console::load_game(cx, screen);
				0
			}
			2 => Console::leave(cx, screen),
			3 => {
				Console::preferences(cx, screen);
				0
			}
			4 => {
				Console::retire(cx);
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
				Console::cancel(cx, screen);
				0
			}
			_ => item,
		}
	}
}
