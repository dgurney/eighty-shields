//! What the main screen does on the map: a tile's right click, the debug
//! key's popup, what a mode does at a tile, the tile's menu and its
//! actions, the tile's info box and the debug key's choice of a player.

use civ3_base::FixedString;
use civ3_base::crt::strings::{same_ignoring_case, write_decimal};
use civ3_base::literals::source as literals;
use civ3_engine::files::string_trim;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::City;
use civ3_game::game::Game;
use civ3_game::interface::Network;
use civ3_game::map::Civ3World;
use civ3_game::map::map::{city_at, first_unit_at};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{find_city, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::aerial_view::CityView;
use crate::civilopedia::Civilopedia;
use crate::context_menu::{MenuItem, PullDown};
use crate::controls::FlatButton;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::message_pump::cursor_update;
use crate::governor::Governor;
use crate::main::main_gui::sprite_onto;
use crate::main::main_screen::{frame_popup, label_at, label_or_none};
use crate::main::main_screen_start::tile_seen;
use crate::main::main_screen_tile_menu::city_choose_espionage;
use crate::main_screen::{Console, MenuUnitItem};
use crate::popup::popup::popup_form;
use crate::popup::popup_reset::close_popups;
use crate::popup::{BasePopup, Dialogs, GamePopup};
use crate::screen_statics::{Civ3PullDown, TileStatsWindow};
use crate::source_literals::STR_BAD_CITY_NAME;
use crate::state::UiCx;

mod source_literals {
	pub const STR_CONFIRM_ABANDON_CITY: &[u8] = b"CONFIRM_ABANDON_CITY";
	pub const STR_DEBUG_UNIT: &[u8] = b"EDITORUNIT";
	pub const STR_EDITOR_WHO: &[u8] = b"EDITORWHO";
	pub const STR_MP_ABANDON_CITY_TIMER: &[u8] = b"MP_ABANDON_CITY_TIMER";
	pub const STR_RENAME_CITY: &[u8] = b"RENAME_CITY";
	pub const STR_TILE_INFO_PCX: &[u8] = b"art\\TileInfo.pcx";
}

const NONE: u32 = 0xffff_ffff;
/// The debug mode's show-all copy.
const REVEAL_ALL: u32 = 0x08;
/// The cursor sprites of the editor's, from the twelfth (editor_cursor_images).
const EDITOR_CURSORS: usize = 12;
/// The shift and control keys' virtual keys.
const SHIFT_KEY: u32 = 0x10;
const CONTROL_KEY: u32 = 0x11;

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Console {
	cx.ui.windows.part::<Console>(id)
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Console {
	cx.ui.windows.part_mut::<Console>(id)
}

/// The popup's text from the game's script, through its vtable's slot.
fn set_script_text(
	cx: &mut UiCx<'_>,
	popup: WindowId,
	key: &[u8],
	choice: i32,
	text: Option<&[u8]>,
	flags: u32,
) {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(cx, popup, &script, key, choice, text, flags, None);
}

/// A number's text appended to the temporary string. The number's buffer
/// holds any number.
fn append_number(cx: &mut UiCx<'_>, v: i32) {
	let mut digits = FixedString::<12>::new();
	write_decimal(digits.data_mut(), v);
	cx.es.temp_str.append(digits.view());
}

/// A label's text appended to the temporary string.
fn append_label(cx: &mut UiCx<'_>, offset: u32) {
	let text = label_at(cx, offset);
	cx.es.temp_str.append(&text);
}

impl Console {
	/// A right click on the tile (`x`, `y`) at (`sx`, `sy`) on the screen
	/// (0x004ea210): with Shift on a city that the screen player owns, its
	/// production's menu; else the tile's menu where it has such a city or
	/// a unit that the player sees or is in contact with, its info
	/// otherwise. Then the map's drag state is reset
	/// (right_click_menu_scroll).
	pub fn right_click_tile(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, sx: i32, sy: i32) {
		let city = city_at(cx.gs, x, y);
		let unit = Console::unit_at(cx, id, x, y, None);
		let player = screen(cx, id).screen_player;
		let own_city = city.is_some_and(|c| i32::from(cx.gs.cities[c].owner) == player)
			|| (city.is_some() && Game::has_debug_bit(cx.gs, REVEAL_ALL));
		let mut known_unit = false;
		if let Some(unit_ref) = unit {
			known_unit = Game::has_debug_bit(cx.gs, REVEAL_ALL);
			if !known_unit {
				let seen = tile_seen(cx.gs, cx.gs.units[unit_ref].x, cx.gs.units[unit_ref].y);
				let bit = 1u32 << (cx.gs.players[player as usize].id as u32 & 31);
				known_unit =
					seen & bit != 0 || Unit::owner_on_military_map_of(cx.gs, unit_ref, player);
			}
		}
		let shift = civ3_window::input::is_key_down(cx, SHIFT_KEY);
		if let Some(city) = city
			&& shift
			&& own_city
		{
			Console::production_menu(cx, id, city, sx, sy);
		} else if own_city || known_unit {
			Console::right_click_menu(cx, id, x, y, sx, sy);
		} else {
			let info = cx.ui.tile_info.id;
			open_tile_info(cx, info, sx, sy, player);
		}
		let menu = cx.ui.right_click_menu.id;
		cx.ui.windows.part_mut::<Civ3PullDown>(menu).scroll.reset();
	}

	/// The debug key's popup (Shift+F1 with the debug bits' 4; 0x004e3680):
	/// the unit to create, of a type the scenario has, with its buttons All
	/// (a toggle [guess]), Player (Console::choose_player) and
	/// Experience (a popup of the four levels), shown again after each;
	/// then the create-unit mode (12) at the tile under the mouse. On the
	/// stack.
	pub fn debug_key(cx: &mut UiCx<'_>, id: WindowId) {
		frame_popup(cx, |cx, popup| {
			let mut player_at = screen(cx, id).screen_player;
			loop {
				cx.ui.popup_player_list = 6;
				let script = cx.ui.script_path.view().to_vec();
				BasePopup::form_set_text(
					cx,
					popup,
					&script,
					source_literals::STR_DEBUG_UNIT,
					-1,
					None,
					BasePopup::CANCEL,
					None,
				);
				let count = cx.gs.scenario.unit_type_count as u32 as i32;
				for t in 0..count {
					cx.es.temp_str.data_mut()[0] = 0;
					let name = scenario::unit_type(cx.gs, t).name.view().to_vec();
					cx.es.temp_str.assign(&name);
					let text = cx.es.temp_str.view().to_vec();
					let choices = BasePopup::choices(cx, popup);
					Dialogs::add_choice(cx, choices, Some(&text), t);
					if t == cx.ui.debug_unit_type {
						cx.ui.windows.part_mut::<BasePopup>(popup).preset = t;
					}
				}
				let chosen = BasePopup::exec(cx, popup, 0, None);
				cx.ui.popup_player_list = 0;
				if chosen < 0 {
					return;
				}
				cx.ui.debug_unit_type = chosen;
				match cx.ui.windows.part::<BasePopup>(popup).answer_button {
					1 => {
						// All: the toggle of every player's [guess].
						cx.ui.debug_unit_all = u32::from(cx.ui.debug_unit_all == 0);
						continue;
					}
					2 => {
						let who = Console::choose_player(cx, player_at, 0);
						if who >= 0 {
							player_at = who;
						}
						continue;
					}
					3 => {
						BasePopup::clear_choices(cx, popup, 0, 0);
						cx.ui.popup_player_list = 6;
						let chosen_level = cx.ui.debug_unit_experience;
						for k in 0..4 {
							cx.es.temp_str.data_mut()[0] = 0;
							let name = scenario::record(cx.gs.scenario.experience.as_deref(), k)
								.name
								.view()
								.to_vec();
							cx.es.temp_str.assign(&name);
							let text = cx.es.temp_str.view().to_vec();
							let choices = BasePopup::choices(cx, popup);
							Dialogs::add_choice(cx, choices, Some(&text), k);
							if k == chosen_level {
								cx.ui.windows.part_mut::<BasePopup>(popup).preset = k;
							}
						}
						cx.ui.debug_unit_experience = BasePopup::exec(cx, popup, 0, None);
						continue;
					}
					_ => {}
				}
				// The unit to create, which the mode's click on a tile makes.
				let experience = cx.ui.debug_unit_experience;
				let screen_data = screen_mut(cx, id);
				screen_data.debug_type = chosen;
				screen_data.debug_player = player_at;
				screen_data.debug_experience = experience;
				const CREATE_UNIT: i32 = 12;
				if screen(cx, id).mode != CREATE_UNIT {
					let screen_data = screen_mut(cx, id);
					screen_data.mode = CREATE_UNIT;
					screen_data.invalid_target_cursor = 0;
					let sprite = cx.ui.cursor_sprites[EDITOR_CURSORS];
					let (hot_x, hot_y) = (
						cx.ui.cursor_hot_x[EDITOR_CURSORS],
						cx.ui.cursor_hot_y[EDITOR_CURSORS],
					);
					Window::set_cursor_image(cx, id, Some(sprite), hot_x, hot_y);
					cursor_update(cx);
				}
				screen_mut(cx, id).mode_range = -1;
				let (mouse_x, mouse_y) = (screen(cx, id).mouse_x, screen(cx, id).mouse_y);
				let (tile_x, tile_y, on_map) = Console::pixel_to_tile(cx, id, mouse_x, mouse_y);
				if !on_map {
					Console::mode_target(cx, id, tile_x, tile_y);
					let mode = screen(cx, id).mode;
					if mode != 0 && mode != Window::ARROW_CURSOR {
						Console::mode_path(cx, id);
					}
				}
				return;
			}
		});
	}

	/// What the mode does at the tile (`x`, `y`) that it was clicked on
	/// (0x004e6db0): a command of the selected unit, or in a network game
	/// the message that asks the host for it, by `mode`; without a unit,
	/// the debug key's unit created (12) or the city's rally point (20) or
	/// continental rally point (21). The units' control refreshed after
	/// each that did something.
	pub fn handle_cursor_action(cx: &mut UiCx<'_>, id: WindowId, mode: i32, x: i32, y: i32) {
		let mp = |cx: &UiCx<'_>| is_multiplayer(cx.gs);
		let gui = screen(cx, id).game_interface.id;
		if let Some(cur) = screen(cx, id).current_unit_holder.current_unit {
			let unit_id = cx.gs.units[cur].id;
			let mut done = true;
			match mode {
				1 => {
					let (ux, uy) = (cx.gs.units[cur].x, cx.gs.units[cur].y);
					let n = cx.gs.scenario.map.neighbor_index(ux, uy, x, y, 9);
					if n == -1 {
						if mp(cx) {
							crate::net::senders::send_goto(cx, cur, x, y);
						} else {
							Unit::set_orders(&mut cx.rules(), cur, Unit::GO_TO);
							cx.gs.units[cur].goto_x = x;
							cx.gs.units[cur].goto_y = y;
						}
					} else if mp(cx) {
						let main = cx.ui.console.id;
						let selected = screen(cx, main)
							.current_unit_holder
							.current_unit
							.expect("the selected unit");
						cx.ui.send_move_unit(cx.gs, cx.es, selected, n);
					} else {
						Console::move_unit(cx, id, Some(cur), n, false);
					}
				}
				4 => {
					if mp(cx) {
						crate::net::senders::send_cursor_action(cx, unit_id, x, y, 0);
					} else {
						Unit::airdrop(&mut cx.rules(), cur, x, y);
					}
				}
				2 | 3 | 14 => {
					let kind = match mode {
						2 => Unit::ROAD_TO,
						3 => Unit::RAILROAD_TO,
						_ => Unit::COLONY,
					};
					if mp(cx) {
						crate::net::senders::send_construct_to(cx, unit_id, x, y, kind);
					} else {
						Console::set_road_or_colony_to(cx, cur, x, y, kind);
					}
				}
				6 => {
					if mp(cx) {
						crate::net::senders::send_bombard(cx, unit_id, x, y, 0);
					} else {
						Unit::bombard(&mut cx.rules(), cur, x, y);
					}
				}
				7 => {
					if mp(cx) {
						crate::net::senders::send_cursor_action(cx, unit_id, x, y, 1);
					} else {
						Unit::bombard(&mut cx.rules(), cur, x, y);
					}
				}
				8..=11 => {
					if mp(cx) {
						crate::net::senders::send_cursor_action(cx, unit_id, x, y, mode - 6);
					} else if mode == 8 {
						Unit::airlift(&mut cx.rules(), cur, x, y);
					} else if mode == 9 {
						Unit::recon_on(&mut cx.rules(), cur, x, y);
					} else if mode == 10 {
						Unit::rebase(&mut cx.rules(), cur, x, y);
					} else {
						Unit::precision_bomb(&mut cx.rules(), cur, x, y);
					}
				}
				15 => {
					if mp(cx) {
						crate::net::senders::send_bombard(cx, unit_id, x, y, 1);
					} else {
						Console::set_unit_auto_artillery(cx, Some(cur), x, y, Unit::AUTO_BOMBARD);
					}
				}
				16 | 17 => {
					if mp(cx) {
						crate::net::senders::send_cursor_action(cx, unit_id, x, y, mode - 10);
					} else {
						let kind = if mode == 16 {
							Unit::AUTO_AIR_BOMBARD
						} else {
							Unit::AUTO_PRECISION_STRIKE
						};
						Console::set_unit_auto_artillery(cx, Some(cur), x, y, kind);
					}
				}
				18 | 19 => {
					let ctrl = screen(cx, id).joining_ctrl;
					if mp(cx) {
						crate::net::senders::send_stack_movement(
							cx,
							unit_id,
							x,
							y,
							(mode - 18) as u8,
							ctrl,
						);
					} else if mode == 18 {
						Console::join(cx, id, cur, x, y, ctrl);
					} else {
						Console::join_air(cx, id, cur, x, y, ctrl);
					}
				}
				22 => {
					if let Some(pad) = Unit::telepad_available(&mut cx.rules(), cur, x, y, true) {
						if mp(cx) {
							crate::net::senders::send_teleport(cx, cur, pad, x, y);
						} else {
							Unit::teleport_to_telepad(&mut cx.rules(), cur, pad, x, y);
						}
					}
				}
				_ => done = false,
			}
			if done {
				dispatch::redraw(cx, gui);
				return;
			}
		}
		let mode_city = screen(cx, id).mode_city;
		match mode {
			12 => 'create: {
				if mp(cx) {
					break 'create;
				}
				if !Game::has_debug_bit(cx.gs, 4) {
					break 'create;
				}
				if civ3_window::input::is_key_down(cx, SHIFT_KEY) {
					break 'create;
				}
				if civ3_window::input::is_key_down(cx, CONTROL_KEY) {
					break 'create;
				}
				if mp(cx) {
					let screen_data = screen(cx, id);
					let (player, r#type, experience) = (
						screen_data.debug_player,
						screen_data.debug_type,
						screen_data.debug_experience,
					);
					crate::net::senders::send_create_unit(cx, player, r#type, experience, x, y);
				} else {
					Console::create_unit(cx, id, x, y);
				}
			}
			20 => {
				if mp(cx) {
					crate::net::senders::send_set_rally_point(cx, mode_city, x, y);
				} else if let Some(at) = find_city(cx.gs, mode_city) {
					let city = &mut cx.gs.cities[at];
					city.rally_x = i32::from(x as i16);
					city.rally_y = i32::from(y as i16);
				}
			}
			21 => {
				// A city gone since the mode began sets nothing, where the
				// original reads through null.
				if let Some(at) = find_city(cx.gs, mode_city) {
					if mp(cx) {
						let city_id = cx.gs.cities[at].id;
						crate::net::senders::send_set_continent_rally_point(cx, city_id, x, y);
					} else {
						City::set_landmass_rally(cx.gs, at, x, y);
					}
				}
			}
			_ => return,
		}
		let main = cx.ui.console.id;
		screen_mut(cx, main).render.keep_cursor = 1;
		dispatch::redraw(cx, gui);
	}

	/// The menu of the tile (`x`, `y`) that was right-clicked at (`sx`,
	/// `sy`) on the screen (0x004e8850), opened on the menu bar's context
	/// menu, and what its item chosen does: Terrain Info; where the units
	/// there show, the units, ordered, with Wake All, Fortify All and Wake
	/// Transported for more than one of the player's; for a city of the
	/// player's (or with the debug bits' 8), its items; and the
	/// Civilopedia's entries of the units' types. A unit of the player's
	/// chosen with Shift held is selected and the menu opened again.
	pub fn right_click_menu(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, sx: i32, sy: i32) {
		let mut next = 0;
		let menu = cx.ui.right_click_menu.id;
		let type_count = cx.gs.scenario.unit_type_count as u32 as i32;
		let player = screen(cx, id).screen_player;
		let clear = |cx: &mut UiCx<'_>| cx.es.temp_str.data_mut()[0] = 0;
		let add = |cx: &mut UiCx<'_>, item: i32| {
			let text = cx.es.temp_str.view().to_vec();
			PullDown::add_item(cx, menu, item, Some(&text), false, None);
		};
		let add_colored = |cx: &mut UiCx<'_>, item: i32, colored: u32| {
			let text = cx.es.temp_str.view().to_vec();
			PullDown::add_item_and_set_color(cx, menu, item, Some(&text), colored as i32);
		};
		let separator = |cx: &mut UiCx<'_>| {
			PullDown::add_separator(cx, menu, 0);
		};
		// The units of the tile of `unit_ref`, by the walk the originals inline,
		// but `unit_ref` and those the main screen hides.
		let others = |cx: &mut UiCx<'_>, next: &mut i32, unit_ref: UnitRef| -> Vec<UnitRef> {
			let mut found = Vec::new();
			let (ux, uy) = (cx.gs.units[unit_ref].x, cx.gs.units[unit_ref].y);
			let mut unit_id = first_unit_at(cx.gs, ux, uy, next);
			while unit_id != -1 {
				if let Some(v) = cx.gs.unit_list.object(unit_id)
					&& v != unit_ref
					&& Console::hides_unit(cx, id, v) == 0
				{
					found.push(v);
				}
				let slot = *next;
				unit_id = cx.gs.tile_units.get(slot, next);
			}
			found
		};

		let city = city_at(cx.gs, x, y);
		let mut unit = Console::unit_at(cx, id, x, y, None);
		let mut city_menu = false;
		if let Some(c) = city {
			city_menu = i32::from(cx.gs.cities[c].owner) == player;
			if !city_menu {
				city_menu = Game::has_debug_bit(cx.gs, REVEAL_ALL);
			}
		}
		let mut shows_units = false;
		if let Some(unit_ref) = unit {
			let (ux, uy) = (cx.gs.units[unit_ref].x, cx.gs.units[unit_ref].y);
			shows_units = Game::has_debug_bit(cx.gs, REVEAL_ALL)
				|| Leader::sees_tile(cx.gs, player, ux, uy)
				|| Unit::owner_on_military_map_of(cx.gs, unit_ref, player);
		}
		// The types of the units listed, whose Civilopedia entries it
		// offers: a strategy's under its base type.
		let mut types = vec![0u8; type_count.max(0) as usize];
		screen_mut(cx, id).units_listed = 0;

		loop {
			PullDown::init(cx, menu, None);
			let terrain = label_or_none(cx, civ3_game::labels::TERRAIN_INFO);
			PullDown::add_item(cx, menu, 1, terrain.as_deref(), false, None);
			if shows_units {
				separator(cx);
				let first = Console::unit_at(cx, id, x, y, None).expect("a unit the tile shows");
				let n = 1 + others(cx, &mut next, first).len() as i32;
				let items = &mut cx.ui.menu_unit_items;
				let last = items.last;
				items.erase(0, last);
				let mut blank = MenuUnitItem::default();
				crate::controls::menu_unit_items::menu_unit_item_construct(cx.gs, &mut blank, None);
				cx.ui.menu_unit_items.resize((n + 1) as u32, &blank);
				for e in cx.ui.menu_unit_items.items_mut() {
					crate::controls::menu_unit_items::menu_unit_item_construct(cx.gs, e, None);
				}
				unit = Console::unit_at(cx, id, x, y, None);
				let u = unit.expect("a unit the tile shows");
				let mut listed = vec![u];
				listed.extend(others(cx, &mut next, u));
				for (k, v) in listed.into_iter().enumerate() {
					let e = &mut cx.ui.menu_unit_items.items_mut()[k];
					crate::controls::menu_unit_items::menu_unit_item_construct(cx.gs, e, Some(v));
				}
				// Ordered by a bubble sort, the blank items last.
				let count = cx.ui.menu_unit_items.items().len();
				let mut swapped = true;
				let mut pass = 0;
				while pass < count && swapped {
					swapped = false;
					for i in 0..count.saturating_sub(1) {
						let items = cx.ui.menu_unit_items.items_mut();
						if items[i].before(cx.gs, &items[i + 1]) == 0 {
							continue;
						}
						swapped = true;
						items.swap(i, i + 1);
					}
					pass += 1;
				}
				let (mut wake, mut fortify, mut transported) = (0, 0, 0);
				cx.ui.menu_font = font_get(cx, 0xe, 1);
				// The coloured items' colours [guess: red], RGB555's: the
				// original asks `JGLSys::screen_mask` (slot 0xb4), which answers 0.
				cx.ui.menu_item_colors.shadow = -1;
				cx.ui.menu_item_colors.text = 0x8000_7c00u32 as i32;
				for k in 0..n as usize {
					let item = cx.ui.menu_unit_items.items()[k];
					let Some(v) = item.unit else {
						continue;
					};
					let base = scenario::unit_type(cx.gs, cx.gs.units[v].r#type).base_type;
					let listed_type = if base != -1 {
						base
					} else {
						cx.gs.units[v].r#type
					};
					types[listed_type as usize] = 1;
					screen_mut(cx, id).units_listed = 1;
					item.write_text(cx);
					let colored =
						u32::from(item.colored != 0 || cx.gs.units[v].princess_race != -1);
					let item_id = type_count + cx.gs.units[v].id + 0x13;
					add_colored(cx, item_id, colored);
					if item.in_army != 0 {
						PullDown::disable_item(cx, menu, item_id);
					}
					if cx.gs.units[v].owner != player {
						continue;
					}
					if item.idle != 0 {
						fortify += 1;
					} else if item.depth > 0 {
						transported += i32::from(item.in_army == 0);
					} else {
						wake += 1;
					}
				}
				if wake > 1 {
					clear(cx);
					append_label(cx, civ3_game::labels::WAKE_ALL);
					cx.es.temp_str.append(literals::STR_SPACE.get());
					cx.es.temp_str.append(literals::STR_OPEN_PAREN.get());
					append_number(cx, wake);
					cx.es.temp_str.append(literals::STR_SPACE.get());
					append_label(cx, civ3_game::labels::UNITS);
					cx.es.temp_str.append(literals::STR_CLOSE_PAREN.get());
					add_colored(cx, 2, 0);
				}
				if fortify > 1 {
					clear(cx);
					cx.es.temp_str.append(literals::STR_SPACE.get());
					append_label(cx, civ3_game::labels::FORTIFY_ALL);
					cx.es.temp_str.append(literals::STR_SPACE.get());
					cx.es.temp_str.append(literals::STR_OPEN_PAREN.get());
					append_number(cx, fortify);
					cx.es.temp_str.append(literals::STR_SPACE.get());
					append_label(cx, civ3_game::labels::UNITS);
					cx.es.temp_str.append(literals::STR_CLOSE_PAREN.get());
					add_colored(cx, 4, 0);
				}
				if transported > 1 {
					clear(cx);
					append_label(cx, civ3_game::labels::WAKE_TRANSPORTED);
					cx.es.temp_str.append(literals::STR_OPEN_PAREN.get());
					append_number(cx, transported);
					cx.es.temp_str.append(literals::STR_CLOSE_PAREN.get());
					add_colored(cx, 3, 0);
				}
			}
			if city_menu {
				let city = city.expect("the tile's city");
				let name = cx.gs.cities[city].name.view().to_vec();
				let item = |cx: &mut UiCx<'_>, item_id: i32, offset: u32| {
					clear(cx);
					append_label(cx, offset);
					add(cx, item_id);
				};
				separator(cx);
				clear(cx);
				append_label(cx, civ3_game::labels::ZOOM);
				cx.es.temp_str.append(literals::STR_SPACE.get());
				append_label(cx, civ3_game::labels::TO);
				cx.es.temp_str.append(literals::STR_SPACE.get());
				cx.es.temp_str.append(&name);
				add_colored(cx, 5, 0);
				clear(cx);
				append_label(cx, civ3_game::labels::RENAME);
				cx.es.temp_str.append(literals::STR_SPACE.get());
				cx.es.temp_str.append(&name);
				add(cx, 6);
				if cx.gs.scenario.game_setup.is_scenario == 0 {
					item(cx, 7, civ3_game::labels::AERIAL_VIEW);
				}
				separator(cx);
				if cx.gs.cities[city].status & 1 != 0 {
					item(cx, 8, civ3_game::labels::DISORDER_REPORT);
				}
				item(cx, 9, civ3_game::labels::CHANGE_PRODUCTION);
				item(cx, 10, civ3_game::labels::HURRY_PRODUCTION);
				if City::can_draft_citizen(cx.gs, city, None) {
					item(cx, 11, civ3_game::labels::DRAFT_CITIZEN);
				}
				if City::can_do_espionage(&mut cx.rules(), city) {
					item(cx, 12, civ3_game::labels::CONDUCT_ESPIONAGE);
				}
				item(cx, 13, civ3_game::labels::CONTACT_GOVERNOR);
				item(cx, 14, civ3_game::labels::SET_RALLY_POINT);
				item(cx, 15, civ3_game::labels::SET_CONTINENTAL_RALLY_POINT);
				// A rally point, read as words, where both are set.
				let city_data = &cx.gs.cities[city];
				if city_data.rally_x as i16 != -1 && city_data.rally_y as i16 != -1 {
					item(cx, 16, civ3_game::labels::CLEAR_RALLY_POINT);
				}
				item(cx, 17, civ3_game::labels::CLEAR_CONTINENTAL_RALLY_POINT);
				// Abandon City: unless the game's rules have 0x400 [guess:
				// one city challenge], where the player has another city or
				// a unit that can found one.
				if cx.gs.game.flags & 0x400 == 0 {
					let mut can = cx.gs.players[player as usize].city_count != 1;
					let mut unit_id = 0;
					while !can && unit_id <= cx.gs.unit_list.last {
						can = cx.gs.unit_list.object(unit_id).is_some_and(|v| {
							let unit = &cx.gs.units[v];
							unit.owner == player
								&& (scenario::unit_type(cx.gs, unit.r#type).actions
									[UnitPrototype::WORKER_ACTIONS as usize]
									>> 1)
									& 1
									!= 0
						});
						unit_id += 1;
					}
					if can {
						item(cx, 18, civ3_game::labels::ABANDON_CITY);
					}
				}
			}
			if screen(cx, id).units_listed != 0 {
				separator(cx);
				for i in 0..type_count {
					if types[i as usize] == 0 {
						continue;
					}
					clear(cx);
					append_label(cx, civ3_game::labels::CIVILOPEDIA_ENTRY_FOR);
					cx.es.temp_str.append(literals::STR_SPACE.get());
					let name = scenario::unit_type(cx.gs, i).name.view().to_vec();
					cx.es.temp_str.append(&name);
					add_colored(cx, i + 0x13, 0);
				}
			}
			// A long menu in columns [guess].
			let count = cx.ui.windows.part::<PullDown>(menu).count;
			if count > 0x2a {
				PullDown::split(cx, menu, 0, count - 1, 0x2a);
			}
			PullDown::show(cx, menu, sx, sy, None);
			let m = cx.ui.windows.part::<PullDown>(menu);
			let mut chosen = m.chosen;
			if chosen != -1 && m.items[chosen as usize].flags & MenuItem::DISABLED != 0 {
				chosen = -1;
			}
			let item_id = if (0..PullDown::CAPACITY).contains(&chosen) {
				m.items[chosen as usize].id
			} else {
				-1
			};
			cx.ui.windows.part_mut::<Civ3PullDown>(menu).scroll.reset();
			let unit_id = |cx: &UiCx<'_>| cx.gs.units[unit.expect("the tile's unit")].id;
			match item_id {
				-2 | -1 => {}
				1 => {
					let info = cx.ui.tile_info.id;
					open_tile_info(cx, info, sx, sy, player);
				}
				2 => {
					let of = unit_id(cx);
					if is_multiplayer(cx.gs) {
						crate::net::senders::send_wake_all(cx, of);
					} else {
						Console::wake_all(cx, id, of);
					}
				}
				3 => {
					let of = unit_id(cx);
					if is_multiplayer(cx.gs) {
						crate::net::senders::send_wake_transported(cx, of);
					} else {
						Console::wake_transported(cx, id, of);
					}
				}
				4 => {
					let of = unit_id(cx);
					if is_multiplayer(cx.gs) {
						crate::net::senders::send_fortify_all(cx, of);
					} else {
						Console::fortify_all(cx, id, of);
					}
				}
				5 => City::zoom_to(&mut cx.rules(), city.expect("the tile's city"), 0),
				6 => rename_city(cx, id, city.expect("the tile's city")),
				7 => {
					if cx.gs.scenario.game_setup.is_scenario == 0 {
						let view = cx.ui.city_view.id;
						CityView::goto_city(cx, view, city);
					}
				}
				8 => Console::disorder_report(cx, id, city.expect("the tile's city"), false),
				9 => Console::production_menu(cx, id, city.expect("the tile's city"), sx, sy),
				10 => City::hurry_production(&mut cx.rules(), city.expect("the tile's city"), 0),
				11 => {
					let city = city.expect("the tile's city");
					if is_multiplayer(cx.gs) {
						let city_id = cx.gs.cities[city].id;
						crate::net::senders::send_right_click_citizen(
							cx,
							city_id,
							NONE as i32,
							NONE as i32,
							NONE as i32,
							0,
						);
					} else {
						City::draft_citizen(&mut cx.rules(), city);
					}
				}
				12 => city_choose_espionage(cx, city.expect("the tile's city")),
				13 => {
					let governor = cx.ui.governor.id;
					let city_id = cx.gs.cities[city.expect("the tile's city")].id;
					cx.ui.windows.part_mut::<Governor>(governor).city = city_id;
					Governor::open_dialog(cx, governor);
				}
				14 | 15 => {
					// The rally point's modes, which a click on a tile ends
					// (Console::handle_cursor_action).
					let mode = if item_id == 14 { 20 } else { 21 };
					let city_id = cx.gs.cities[city.expect("the tile's city")].id;
					screen_mut(cx, id).mode_city = city_id;
					let screen_data = screen(cx, id);
					if screen_data.invalid_target_cursor != 0 || screen_data.mode != mode {
						let screen_data = screen_mut(cx, id);
						screen_data.mode = mode;
						screen_data.invalid_target_cursor = 0;
						let cursor = EDITOR_CURSORS + if item_id == 14 { 8 } else { 9 };
						let sprite = cx.ui.cursor_sprites[cursor];
						Window::set_cursor_image(cx, id, Some(sprite), 0, 0);
						cursor_update(cx);
					}
				}
				16 => {
					if is_multiplayer(cx.gs) {
						let mode_city = screen(cx, id).mode_city;
						crate::net::senders::send_set_rally_point(
							cx,
							mode_city,
							NONE as i32,
							NONE as i32,
						);
					} else {
						let city_data = &mut cx.gs.cities[city.expect("the tile's city")];
						city_data.rally_x = -1;
						city_data.rally_y = -1;
					}
				}
				17 => City::set_landmass_rally(
					cx.gs,
					city.expect("the tile's city"),
					NONE as i32,
					NONE as i32,
				),
				18 => abandon(cx, id, city.expect("the tile's city")),
				_ => {
					// A type's Civilopedia entry, or a unit: one of the
					// player's selected (and the menu opened again with Shift
					// held), another's [guess: its info].
					if item_id < type_count + 0x13 {
						let pedia = cx.ui.civilopedia.id;
						let link = Civilopedia::entry_index(cx.ui, pedia, item_id - 0x13, 9) as u32;
						Civilopedia::view_entry(cx, pedia, link as i32, true);
					} else if let Some(v) = cx.gs.unit_list.object(item_id - type_count - 0x13) {
						if cx.gs.units[v].owner != player {
							Console::other_unit(cx, id, v, true);
						} else {
							Unit::select(&mut cx.rules(), v);
							if civ3_window::input::is_key_down(cx, SHIFT_KEY) {
								continue;
							}
						}
					}
				}
			}
			break;
		}
	}

	/// Its Player button's popup (0x004e3370): the nouns of the players in
	/// the game from `first` on, `chosen` the default where it is one; the
	/// player picked, or -1.
	pub fn choose_player(cx: &mut UiCx<'_>, chosen: i32, first: i32) -> i32 {
		frame_popup(cx, |cx, popup| {
			cx.ui.popup_player_list = 6;
			let script = cx.ui.script_path.view().to_vec();
			// The game popup's own slot, called explicitly.
			GamePopup::start_popup(
				cx,
				popup,
				&script,
				source_literals::STR_EDITOR_WHO,
				-1,
				None,
				0x40,
				None,
			);
			for p in first..32 {
				let race = cx.gs.players[p as usize].id as u32;
				if cx.gs.game.active_players & (1u32 << (race & 0x1f)) == 0 {
					continue;
				}
				let noun = Leader::civ_noun(&mut cx.rules(), p);
				let choices = BasePopup::choices(cx, popup);
				Dialogs::add_choice(cx, choices, Some(&noun), p);
			}
			if chosen >= 0 {
				cx.ui.windows.part_mut::<BasePopup>(popup).preset = chosen;
			}
			let picked = BasePopup::exec(cx, popup, 0, None);
			cx.ui.popup_player_list = 0;
			picked
		})
	}
}

/// The tile menu's rename of a city: its name asked on a popup on the
/// stack until it is neither empty nor another city's, without case, or
/// the popup is put away; then the name the field holds taken (sent in a
/// network game; lstrcpynA's at most 23 bytes and a NUL), as the original
/// takes it after either.
pub(crate) fn rename_city(cx: &mut UiCx<'_>, id: WindowId, city: civ3_game::city::CityRef) {
	frame_popup(cx, |cx, popup| {
		loop {
			let name = cx.gs.cities[city].name.view().to_vec();
			text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
			set_script_text(
				cx,
				popup,
				source_literals::STR_RENAME_CITY,
				0x17,
				Some(&name),
				0x44,
			);
			// The name taken unless it is empty or another city's.
			if BasePopup::exec(cx, popup, 0, None) as u32 != 0 {
				break;
			}
			string_trim(cx.es.entered_text[0].data_mut());
			let entered = cx.es.entered_text[0].view().to_vec();
			let mut ok = !entered.is_empty();
			let mut i = 0;
			while ok && i <= cx.gs.city_list.last {
				if let Some(other) = cx.gs.city_list.object(i)
					&& other != city
					&& !entered.is_empty()
					&& same_ignoring_case(cx.gs.cities[other].name.view(), &entered)
				{
					ok = false;
				}
				i += 1;
			}
			if ok {
				break;
			}
			let flags = if is_multiplayer(cx.gs) {
				BasePopup::NONBLOCKING
			} else {
				0
			};
			set_script_text(cx, popup, STR_BAD_CITY_NAME, NONE as i32, None, flags);
			BasePopup::exec(cx, popup, 0, None);
		}
		let entered = cx.es.entered_text[0].view().to_vec();
		if is_multiplayer(cx.gs) {
			cx.ui.send_city_rename(cx.gs, cx.es, city, &entered);
		} else {
			cx.gs.cities[city].name.assign_capped(&entered, 0x18);
			dispatch::redraw(cx, id);
		}
	});
}

/// The tile menu's abandonment of a city, asked first on a popup on the
/// stack: in a network game the other players told, with the city's
/// size's level, and the abandonment sent.
fn abandon(cx: &mut UiCx<'_>, id: WindowId, city: civ3_game::city::CityRef) {
	frame_popup(cx, |cx, popup| {
		let name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
		set_script_text(
			cx,
			popup,
			source_literals::STR_CONFIRM_ABANDON_CITY,
			NONE as i32,
			None,
			BasePopup::CANCEL,
		);
		if BasePopup::exec(cx, popup, 0, None) as u32 != 0 {
			return;
		}
		let player = screen(cx, id).screen_player;
		let city_id = cx.gs.cities[city].id;
		if is_multiplayer(cx.gs) {
			// The other players are told, with the city's size's level.
			let form = popup_form(cx);
			text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
			let size = cx.gs.cities[city].population.size;
			let max_size = |k: usize| cx.gs.scenario.rules.city_level_max_size[k];
			let level = if size > max_size(1) {
				2
			} else {
				i32::from(size > max_size(0))
			};
			text_param_int(cx.es, 0, level + 1);
			let flags = if is_multiplayer(cx.gs) {
				BasePopup::NONBLOCKING
			} else {
				0
			};
			set_script_text(
				cx,
				form,
				source_literals::STR_MP_ABANDON_CITY_TIMER,
				NONE as i32,
				None,
				flags,
			);
			BasePopup::exec(cx, form, 0, None);
			crate::net::senders::send_abandon_city(cx, city_id, player, 0);
		} else {
			Console::abandon_city(cx, id, city_id, player);
		}
	});
}

/// The info box of the tile at (`sx`, `sy`) on the screen for `player`
/// (0x005aa820, on the form tile_info): art\TileStatsWindow.pcx as its picture,
/// a window of 256 by 173 beside the tile (kept on the screen), its close
/// button; where the player has explored the tile or the debug bits show
/// everything, the tile drawn with its yields (food and commerce, then
/// shields), its terrain (or landmark) and the resource the player sees;
/// else the label 0x544 [guess: unexplored]; with the debug bits' 4, the
/// tile's place. Then it runs as a modal window. The frame's surface of
/// the picture lives to the end, as the original's.
pub fn open_tile_info(cx: &mut UiCx<'_>, id: WindowId, sx: i32, sy: i32, player: i32) {
	let mut art = Buffer::new(cx);
	open_tile_info_on(cx, id, sx, sy, player, &mut art);
	art.destruct(cx);
}

fn open_tile_info_on(
	cx: &mut UiCx<'_>,
	id: WindowId,
	sx: i32,
	sy: i32,
	player: i32,
	art: &mut Buffer,
) {
	let sprite = cx.ui.windows.part::<TileStatsWindow>(id).background.0;
	let button = cx.ui.windows.part::<TileStatsWindow>(id).close_button.id;
	let path = civ3_game::scenario::Scenario::resolve(
		&mut cx.rules(),
		source_literals::STR_TILE_INFO_PCX,
		true,
	)
	.to_vec();
	art.load_pcx(cx, &path, None, 0, 0x100, 2);
	let mut background = std::mem::take(&mut cx.es.sprites[sprite]);
	background.extract(cx.es, Some(art), 0, 0, 0x100, 0xad, 1, 1);
	cx.es.sprites[sprite] = background;
	art.close(cx.es);
	// Nothing where the point gives no tile.
	let main = cx.ui.console.id;
	let (tile_x, tile_y, on_map) = Console::pixel_to_tile(cx, main, sx, sy);
	if !on_map {
		return;
	}
	let (x, y) = (tile_x, tile_y);
	let (at_x, at_y) = Console::tile_to_point(cx, main, x, y);
	let zoomed = cx.gs.scenario.map.is_zoomed(cx.gs);
	let mut left = at_x - ((if zoomed { 0x40 } else { 0x80 }) >> 1);
	let mut top = at_y + 9 - ((if zoomed { 0x20 } else { 0x40 }) >> 1);
	if left < 0 {
		left = 0;
	}
	let width = cx.gs.scenario.screen_width as u32 as i32;
	if left + 0x100 > width {
		left = width - 0x100;
	}
	if top < 0 {
		top = 0;
	}
	let height = cx.gs.scenario.screen_height as u32 as i32;
	if top + 0xad > height {
		top = height - 0xad;
	}
	GraphicWindow::init(
		cx,
		id,
		left,
		top,
		0x100,
		0xad,
		Some(literals::STR_NONE),
		0x20,
		Some(main),
		None,
		None,
	);
	GraphicWindow::fill(cx, id, 0x8000_0000);
	// The close button, of the sprites' size, at the top right.
	let close = cx.ui.close_button_sprites;
	let (bw, bh) = (
		cx.es.sprites[close[0]].width,
		cx.es.sprites[close[0]].height,
	);
	FlatButton::create_button(cx, button, None, 0xa, 0xf6 - bw, 0xa, bw, bh, Some(id), 0);
	cx.ui.windows.part_mut::<FlatButton>(button).images = close.map(Some);
	dispatch::hide(cx, button);
	let map_tile = |cx: &UiCx<'_>| {
		let map = &cx.gs.scenario.map;
		let index = (((map.width >> 1) as u32).wrapping_mul(y as u32) + ((x as u32 & 0xffff) >> 1))
			& 0xffff;
		map.tile(cx.gs, index as i32)
	};
	let at = SurfaceAt::Form(id);
	let style = |cx: &mut UiCx<'_>| {
		let font = font_get(cx, 0xc, 0);
		cx.with_surface(at, |calls, s| {
			s.set_font(BufferOwner::es(calls), font, None, None, None);
		});
		at.get(cx).set_text_color(0x8000_0000, 0xffff_ffff, 2, 2);
	};
	let draw = |cx: &mut UiCx<'_>, left: i32, top: i32| {
		let text = cx.es.temp_str.view().to_vec();
		Buffer::draw_text(cx, at, &text, left as u32, top as u32, text.len() as i32);
	};
	let draw_background = |cx: &mut UiCx<'_>| {
		sprite_onto(cx, sprite, at, |calls, s, d| {
			s.draw(calls, Some(d), 0, 0, None)
		});
	};
	let bit = 1u32 << (cx.gs.players[player as usize].id as u32 & 31);
	let explored = cx.gs.tiles[map_tile(cx)].explored & bit != 0
		|| (!is_multiplayer(cx.gs) && Game::has_debug_bit(cx.gs, 4));
	if !explored {
		draw_background(cx);
		style(cx);
		cx.es.temp_str.data_mut()[0] = 0;
		append_label(cx, civ3_game::labels::NO_INFORMATION);
		if let Some(phone) = &mut cx.ui.phone {
			phone.tile = Default::default();
			phone.tile.name = crate::labels::text(cx.es.temp_str.view());
		}
		draw(cx, 0x1e, 0x7e);
	} else {
		let was_zoomed = cx.gs.scenario.map_zoomed;
		cx.gs.scenario.map_zoomed = 0;
		crate::map::map_renderer::paint_tile(cx, screen_player(cx), 0x80, 0x37, at, x, y);
		cx.gs.scenario.map_zoomed = was_zoomed;
		draw_background(cx);
		let owner = screen_player(cx);
		let _terrain = cx.gs.tiles[map_tile(cx)].terrain_type();
		let food = Civ3World::food_yield_at(cx.gs, x, y, owner, 0, None);
		let terrain = cx.gs.tiles[map_tile(cx)].terrain_type();
		let shields = Civ3World::shield_yield_at(cx.gs, x, y, terrain, owner, 0, None);
		let _terrain = cx.gs.tiles[map_tile(cx)].terrain_type();
		let commerce = Civ3World::commerce_yield_at(cx.gs, x, y, owner, 0, None);
		style(cx);
		cx.es.temp_str.data_mut()[0] = 0;
		append_label(cx, civ3_game::labels::FOOD);
		cx.es.temp_str.append(literals::STR_SPACE.get());
		append_number(cx, food);
		cx.es.temp_str.append(literals::STR_SPACE.get());
		cx.es.temp_str.append(literals::STR_SPACE.get());
		append_label(cx, civ3_game::labels::GOLD_YIELD);
		cx.es.temp_str.append(literals::STR_SPACE.get());
		append_number(cx, commerce);
		draw(cx, 0x62, 0x7c);
		cx.es.temp_str.data_mut()[0] = 0;
		append_label(cx, civ3_game::labels::SHIELDS);
		cx.es.temp_str.append(literals::STR_SPACE.get());
		append_number(cx, shields);
		draw(cx, 0x6e, 0x8a);
		let t = map_tile(cx);
		cx.es.temp_str.data_mut()[0] = 0;
		let landmark = cx.gs.tiles[t].is_landmark() as u8 != 0;
		let terrain = scenario::terrain(cx.gs, cx.gs.tiles[t].terrain_type());
		let name = if landmark {
			terrain.landmark_name().to_vec()
		} else {
			terrain.name().to_vec()
		};
		cx.es.temp_str.append(&name);
		if let Some(phone) = &mut cx.ui.phone {
			phone.tile = Default::default();
			phone.tile.name = crate::labels::text(&name);
			phone.tile.yields = Some([food, shields, commerce]);
		}
		draw(cx, 0x1e, 0x6e);
		let resource = if Game::has_debug_bit(cx.gs, 8) {
			cx.gs.tiles[t].resource()
		} else {
			cx.gs.tiles[t].resource_visible_to(cx.gs, player)
		};
		if resource != -1 {
			cx.es.temp_str.data_mut()[0] = 0;
			let name = scenario::resource(cx.gs, resource).name.view().to_vec();
			cx.es.temp_str.append(&name);
			if let Some(phone) = &mut cx.ui.phone {
				phone.tile.resource = crate::labels::text(&name);
			}
			draw(cx, 0x1e, 0x8a);
		}
	}
	if !is_multiplayer(cx.gs) && Game::has_debug_bit(cx.gs, 4) {
		// The tile's place, in the middle of its picture's width.
		style(cx);
		cx.es.temp_str.data_mut()[0] = 0;
		cx.es.temp_str.append(literals::STR_OPEN_PAREN.get());
		append_number(cx, x);
		cx.es.temp_str.append(literals::STR_COMMA_SPACE);
		append_number(cx, y);
		cx.es.temp_str.append(literals::STR_CLOSE_PAREN.get());
		let w = if cx.gs.scenario.map.is_zoomed(cx.gs) {
			0x40
		} else {
			0x80
		};
		let text = cx.es.temp_str.view().to_vec();
		if let Some(phone) = &mut cx.ui.phone {
			phone.tile.name.push_str(&format!(" ({x}, {y})"));
		}
		Buffer::draw_text_in(cx, at, &text, w, 0, 0x1e, 0xf, text.len() as i32);
	}
	close_popups(cx, false);
	dispatch::show(cx, id, 0);
	dispatch::show(cx, button, 0);
	dispatch::set_modal(cx, id, 0, None, None);
}

/// The player whose screen the main screen is.
fn screen_player(cx: &UiCx<'_>) -> i32 {
	screen(cx, cx.ui.console.id).screen_player
}
