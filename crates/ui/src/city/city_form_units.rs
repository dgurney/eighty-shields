//! The city screen's clicks: the press on a tile of the city's or a
//! citizen, the right click's Civilopedia topics, the commands on the
//! units in the city (wake, fortify, disband, upgrade), an improvement's
//! popup and its sale, the production button's right click, and the
//! network's messages they send.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_engine::graphics::snippets::text_param_int;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::spot_check;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{City, CityRef};
use civ3_game::labels;
use civ3_game::map::occupancy::count_units_at;
use civ3_game::net::message::{GUARANTEED, MessageHead, MessageKind, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::scenario;
use civ3_game::unit::{Unit, UnitRef};

use crate::city::city_citizens::{city_cycle_specialist_type, city_tile_in_radius_clicked};
use crate::city::city_draw::city_citizen_id;
use crate::city::city_form_methods::{
	city_form, contains, form, form_mut, labels_text, rect, screen_player, shown_city,
};
use crate::city_form::{
	CityManagementWindow, MpClearQueue, MpSellImprovement, MpWorkTile, ProductionButton,
};
use crate::civilopedia::Civilopedia;
use crate::context_menu::PullDown;
use crate::controls::BaseButton;
use crate::controls::list_box::list_box_selected_id;
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::main_screen::Console;
use crate::popup::{BasePopup, GamePopup};
use crate::source_literals::{
	STR_GCON_COMMERCE, STR_GCON_CULTURE, STR_GCON_FOOD, STR_GCON_HAPPY_FACES, STR_GCON_MAINTENANCE,
	STR_GCON_RESEARCH, STR_GCON_RESOURCES_LUXURY, STR_GCON_RESOURCES_STRATEGIC, STR_GCON_SHIELDS,
};
use crate::state::UiCx;

pub(crate) const STR_GCON_CORRUPTION: &[u8] = b"GCON_Corruption";
pub(crate) const STR_GCON_HURRY_PRODUCTION: &[u8] = b"GCON_Hurry_Production";
pub(crate) const STR_GCON_MOODS: &[u8] = b"GCON_Moods";
pub(crate) const STR_GCON_POLLUTION: &[u8] = b"GCON_Pollution";
const STR_IMPROVEMENT_SCRAP: &[u8] = b"IMPROVEMENT_SCRAP";
const STR_S_COLON_S: &[u8] = b"%s: %s";

/// The player's city, or another's for anyone outside a network game with
/// the debug bits' 4, which a network game clears.
fn controls(cx: &mut UiCx<'_>, city: CityRef) -> bool {
	crate::city::city_form_methods::controls_inline(cx, city)
}

fn open_pedia(cx: &mut UiCx<'_>, key: &[u8]) {
	tooltip_hide(cx);
	let pedia = cx.ui.civilopedia.id;
	Civilopedia::view_entry_by_key(cx, pedia, key, true);
}

/// The network message of `kind` and `size`, made in the original's frame
/// and sent with the fields `fields` gives past its head (their bytes in
/// its layout), where the connection is up: its kind is none of the few
/// that go out in any state of it.
fn send(cx: &mut UiCx<'_>, kind: MessageKind, size: u32, fields: &[u8]) {
	let mut head = MessageHead::default();
	crate::net::message::make(cx, &mut head, kind, size, 0, TO_ALL);
	if cx.gs.mp_peer.started() {
		crate::net::layer_state::message_send(cx, TO_ALL, &mut head, fields, GUARANTEED);
	}
}

/// The basic orders available from the city's unit menu.
const FORTIFY_COMMAND: u32 = 4;
const DISBAND_COMMAND: u32 = 8;

// The ids of the units' menu's items (MenuItem::id), and of its separator.
const WAKE: i32 = 0;
const FORTIFY: i32 = 1;
const DISBAND: i32 = 2;
const UPGRADE: i32 = 3;
const SEPARATOR: i32 = 0x270f;

// The ids of the improvement's menu's items: its sale and its Civilopedia
// entries, the improvement's, its happy faces', its culture's and its
// maintenance's.
const SELL: i32 = 0;
const IMPROVEMENT_ENTRY: i32 = 1;
const HAPPY_FACES_ENTRY: i32 = 2;
const CULTURE_ENTRY: i32 = 3;
const MAINTENANCE_ENTRY: i32 = 4;

/// The network's message of a tile of the city's worked or not
/// (0x00471940, with the tile's index among its 21), sent where the
/// connection is up.
pub fn mp_send_city_minimap_clicked(cx: &mut UiCx<'_>, city: CityRef, index: i32) {
	let (id, owner) = {
		let city_data = &cx.gs.cities[city];
		(city_data.id, u32::from(city_data.owner))
	};
	let mut fields = Vec::new();
	fields.extend(owner.to_le_bytes());
	fields.extend(index.to_le_bytes());
	fields.extend(id.to_le_bytes());
	send(cx, MpWorkTile::KIND, 0x3c, &fields);
}

/// An improvement sold (0x004747f0).
pub fn mp_send_scrap_improvement(cx: &mut UiCx<'_>, city: i32, building: i32, flag: u32) {
	let mut fields = Vec::new();
	fields.extend(city.to_le_bytes());
	fields.extend(building.to_le_bytes());
	fields.extend([flag as u8, 0, 0, 0]);
	send(cx, MpSellImprovement::KIND, 0x3c, &fields);
}

/// The queue emptied (0x00474e60).
pub fn mp_send_delete_queue_all(cx: &mut UiCx<'_>, city: i32) {
	send(cx, MpClearQueue::KIND, 0x34, &city.to_le_bytes());
}

impl CityManagementWindow {
	/// A press on a tile of the city's on the map (0x00420480): for the
	/// player's city, or another's with the debug bits' 8, the tile among
	/// its 21 worked or not (as a network message in a network game).
	/// Whether it was one.
	pub fn was_minimap_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
		let city = shown_city(cx, id);
		// The player's city, or another's with the debug bits' 8; a network
		// game clears the bits' 4 and 8 first.
		if u32::from(cx.gs.cities[city].owner) != screen_player(cx) as u32 {
			if is_multiplayer(cx.gs) {
				cx.gs.game.debug_bits &= !0x0c;
			}
			if cx.gs.game.debug_bits & 8 != 8 {
				return false;
			}
		}
		let main = cx.ui.console.id;
		let (tile_x, tile_y, on_map) = Console::pixel_to_tile(cx, main, x, y);
		if !on_map {
			return false;
		}
		let (tx, ty) = (tile_x, tile_y);
		let map = &cx.gs.scenario.map;
		if tx < 0 || tx >= map.width || ty < 0 || ty >= map.height {
			return false;
		}
		let (ccx, ccy) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		let k = cx.gs.scenario.map.neighbor_index(ccx, ccy, tx, ty, 0x15);
		if !(0..0x15).contains(&k) {
			return false;
		}
		if is_multiplayer(cx.gs) {
			mp_send_city_minimap_clicked(cx, city, k);
			return true;
		}
		play_civ_sound(&mut cx.rules(), 0xa);
		city_tile_in_radius_clicked(cx, city, k);
		dispatch::redraw(cx, id);
		true
	}

	/// The left button released (0x0041fdf0, the vtable's slot 0x74): for
	/// the player's city (or another's outside a network game with the
	/// debug bits' 4), the production list and queue closed, then a tile of
	/// the city's or a citizen clicked.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		// The pointer's place on the screen, locals whose addresses the
		// original passes on (and whose results it does not read).
		let city = shown_city(cx, id);
		if !controls(cx, city) {
			return;
		}
		let close_queue = |cx: &mut UiCx<'_>| {
			let queue = form(cx, id).queue_list.id;
			dispatch::hide(cx, queue);
			form_mut(cx, id).queue_shown = 0;
			dispatch::redraw(cx, id);
		};
		let window = form(cx, id).queue_window.id;
		dispatch::hide(cx, window);
		if form(cx, id).list_shown != 0 {
			let list = form(cx, id).production_list.id;
			crate::list_box::ClickOnlyListBox::clear_values(cx, list);
			crate::list_box::ListBox::close(cx, list);
			form_mut(cx, id).list_shown = 0;
			let queue = form(cx, id).queue_list.id;
			if Window::shown(cx, queue) != 0 && form(cx, id).queue_shown != 0 {
				close_queue(cx);
			}
		}
		if form(cx, id).queue_shown != 0 {
			close_queue(cx);
		}
		tooltip_hide(cx);
		let (mut screen_x, mut screen_y) = (x, y);
		Window::to_screen(cx, id, &mut screen_x, &mut screen_y);
		if CityManagementWindow::was_minimap_click(cx, id, x, y) {
			return;
		}
		let mut citizens = rect(form(cx, id).citizens_box);
		if !contains(&citizens, x, y) {
			return;
		}
		let city = shown_city(cx, id);
		let index = city_citizen_id(cx, city, x, y, &mut citizens);
		let Some(citizen) = cx.gs.cities[city].citizens.object(index) else {
			return;
		};
		city_cycle_specialist_type(cx, city, citizen, Some(id));
		CityManagementWindow::citizen_bubble_text(cx, id, x, y, true, true);
	}

	/// The right button pressed (0x0041ffb0, the vtable's slot 0x80): the
	/// Civilopedia's topic of the part of the screen under the mouse (the
	/// corruption, the citizens' moods, the culture, the resources, the
	/// commerce, shields and food, the pollution, the hurry), or the menu of
	/// a unit of the city's list.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, raw_x: u32, raw_y: u32) {
		let (x, y) = (raw_x as i32, raw_y as i32);
		let city = shown_city(cx, id);
		if !controls(cx, city) {
			return;
		}
		tooltip_hide(cx);
		// The screen's middle's offset, where its parts are drawn.
		let background = form(cx, id).background.0;
		let (bw, bh) = {
			let s = &cx.es.sprites[background];
			(s.width, s.height)
		};
		let left = (cx.gs.scenario.screen_width - bw) / 2;
		let top = (cx.gs.scenario.screen_height - bh) / 2;
		let region =
			spot_check(&cx.ui.windows.window(id).regions, x, y).map_or(-1, |hit| hit.index);
		match region {
			3 => {
				if cx.gs.cities[city].yields[1] != 0 {
					return open_pedia(cx, STR_GCON_CORRUPTION);
				}
			}
			7 => {
				if cx.gs.cities[city].yields[2] != 0 {
					return open_pedia(cx, STR_GCON_CORRUPTION);
				}
			}
			8 => return open_pedia(cx, STR_GCON_FOOD),
			9 => return open_pedia(cx, STR_GCON_SHIELDS),
			10 => return open_pedia(cx, civ3_base::literals::source::STR_GCON_TREASURY),
			11 => return open_pedia(cx, STR_GCON_RESEARCH),
			12 => return open_pedia(cx, STR_GCON_HAPPY_FACES),
			_ => {}
		}
		let mut citizens = rect(form(cx, id).citizens_box);
		if contains(&citizens, x, y) {
			city_citizen_id(cx, city, x, y, &mut citizens);
			return open_pedia(cx, STR_GCON_MOODS);
		}
		if contains(&rect(form(cx, id).units_box), x, y)
			&& let Some(row) = CityManagementWindow::unit_row_at(cx, id, x, y)
		{
			let first = form(cx, id).first_unit_row;
			CityManagementWindow::handle_garrison_menu(cx, id, x, y, first + row);
			return;
		}
		if contains(&rect(form(cx, id).culture_box), x, y) {
			open_pedia(cx, STR_GCON_CULTURE);
		}
		let inside = |l: i32, t: i32, r: i32, b: i32| {
			contains(
				&UiRect {
					left: l,
					top: t,
					right: r,
					bottom: b,
				},
				x,
				y,
			)
		};
		if inside(left, top, left + 0x12e, top + 0x57) {
			return open_pedia(cx, STR_GCON_RESOURCES_STRATEGIC);
		}
		if inside(
			left + 0x9c,
			top + 0x1fe,
			left + 0x9c + 0x7d,
			top + 0x1fe + 0xcc,
		) {
			if x > left + 0xd6 && x < left + 0x10e {
				return open_pedia(cx, STR_GCON_HAPPY_FACES);
			}
			return open_pedia(cx, STR_GCON_RESOURCES_LUXURY);
		}
		let (commerce, units) = (form(cx, id).commerce_box, form(cx, id).units_box);
		if inside(commerce[0], commerce[1], left + 0x300, units[1]) {
			return open_pedia(cx, STR_GCON_COMMERCE);
		}
		if inside(left + 0x11a, top + 0x1fe, left + 0x38e, top + 0x22c) {
			return open_pedia(cx, STR_GCON_SHIELDS);
		}
		if inside(left + 0x11a, top + 0x22e, left + 0x383, top + 0x25c) {
			return open_pedia(cx, STR_GCON_FOOD);
		}
		if inside(left + 0x9b, top + 0x2cb, left + 0x118, top + 0x2ff) {
			return open_pedia(cx, STR_GCON_POLLUTION);
		}
		if contains(&rect(form(cx, id).hurry_box), x, y) {
			open_pedia(cx, STR_GCON_HURRY_PRODUCTION);
		}
	}

	/// The menu of the commands on the `row`th unit in the city
	/// (0x00422440): woken, fortified, disbanded or upgraded (in a network
	/// game as messages, a disbanding or an upgrade once the player
	/// confirms it).
	pub fn handle_garrison_menu(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, row: i32) {
		// The context menu, a window of the original's frame.
		let menu = cx.ui.windows.make::<PullDown>(cx.es).id;
		PullDown::construct(cx, menu);
		CityManagementWindow::unit_menu_body(cx, id, x, y, row, menu);
		PullDown::destruct(cx, menu);
		cx.ui.windows.free(cx.es, menu);
	}

	fn unit_menu_body(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, row: i32, menu: WindowId) {
		let mut slot = 0;
		let city = shown_city(cx, id);
		crate::popup::popup::popup_form(cx);
		let (ccx, ccy) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		let units = count_units_at(cx.gs, ccx, ccy, 0, -1, -1, -1);
		if units == 0 || row > units - 1 {
			return;
		}
		// The unit of the row: the tile's `row`th unit of the list. The walk
		// finds it: the count above is of the same units (the ones the list
		// holds), and the original takes the slot it ends on for one only
		// where it does not.
		let map = &cx.gs.scenario.map;
		let mut unit: Option<UnitRef> = None;
		if map.in_bounds(ccx, ccy) {
			let index = (((map.width >> 1) as u32)
				.wrapping_mul(ccy as u32)
				.wrapping_add((ccx as u32 & 0xffff) >> 1)
				& 0xffff) as i32;
			let tile = cx.gs.scenario.map.tile(cx.gs, index);
			let first = cx.gs.tiles[tile].stack_index();
			let mut uid = cx.gs.tile_units.get(first, &mut slot);
			let mut k = 0;
			while uid != -1 {
				if let Some(object) = cx.gs.unit_list.object(uid) {
					if k == row {
						unit = Some(object);
						break;
					}
					k += 1;
				}
				let at = slot;
				uid = cx.gs.tile_units.get(at, &mut slot);
			}
		}
		let unit = unit.expect("the counted unit of the row");
		PullDown::init(cx, menu, None);
		if Unit::containing_army(cx.gs, unit).is_none() {
			let mut any = false;
			let mut items = 0;
			let add = |cx: &mut UiCx<'_>, item: i32, text: Option<Vec<u8>>| {
				PullDown::add_item(cx, menu, item, text.as_deref(), false, None);
			};
			let can = |cx: &mut UiCx<'_>, command: u32| {
				Unit::can_perform_action(&mut cx.rules(), unit, command)
			};
			// Woken where it sleeps or fortifies or is not the unit chosen;
			// fortified; disbanded; upgraded, named with its new type.
			let main = cx.ui.console.id;
			if cx.gs.units[unit].orders != 0
				|| cx
					.ui
					.windows
					.part::<Console>(main)
					.current_unit_holder
					.current_unit
					!= Some(unit)
			{
				let text = form(cx, id).garrison_texts[1].clone();
				add(cx, WAKE, text);
				any = true;
				items = 1;
			}
			if cx.gs.units[unit].orders != 1 && can(cx, FORTIFY_COMMAND) {
				let text = form(cx, id).garrison_texts[2].clone();
				add(cx, FORTIFY, text);
				any = true;
				items += 1;
			}
			if can(cx, DISBAND_COMMAND) {
				let text = form(cx, id).garrison_texts[3].clone();
				add(cx, DISBAND, text);
				any = true;
				items += 1;
			}
			if can(cx, UnitPrototype::UPGRADE_ACTION) {
				if any {
					PullDown::add_separator(cx, menu, SEPARATOR);
				}
				cx.es.temp_str.data_mut()[0] = 0;
				let label = form(cx, id).garrison_texts[4].clone().unwrap_or_default();
				cx.es.temp_append(&label);
				cx.es
					.temp_append(civ3_base::literals::source::STR_SPACE.get());
				let r#type = Unit::upgrade_type(cx.gs, unit);
				let name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
				cx.es.temp_append(&name);
				let text = cx.es.temp_str.view().to_vec();
				add(cx, UPGRADE, Some(text));
				items += 1;
			}
			if items != 0 {
				PullDown::show(cx, menu, x, y, None);
				let chosen = PullDown::selected(cx, menu);
				if (0..PullDown::CAPACITY).contains(&chosen) {
					let issue = |cx: &mut UiCx<'_>, command: u32| {
						let main = cx.ui.console.id;
						Console::issue_command(cx, main, command, Some(unit));
					};
					let item = cx.ui.windows.part::<PullDown>(menu).items[chosen as usize].id;
					match item {
						WAKE => {
							if is_multiplayer(cx.gs) {
								crate::net::senders::send_unit_activate(cx, unit);
							} else {
								Unit::select(&mut cx.rules(), unit);
							}
						}
						FORTIFY => {
							if is_multiplayer(cx.gs) {
								let uid = cx.gs.units[unit].id;
								crate::net::senders::send_unit_action(cx, uid, FORTIFY_COMMAND);
							} else {
								issue(cx, FORTIFY_COMMAND);
							}
						}
						DISBAND => {
							if is_multiplayer(cx.gs) {
								let main = cx.ui.console.id;
								if Console::confirm_disband(cx, main, unit) != 0 {
									let uid = cx.gs.units[unit].id;
									crate::net::senders::send_unit_action(cx, uid, DISBAND_COMMAND);
								}
							} else {
								issue(cx, DISBAND_COMMAND);
								// Its rows back to the first, as the scroll bar's
								// change to 0 would.
								dispatch::on_scrolling(cx, id, 0, 0);
							}
						}
						UPGRADE => {
							if is_multiplayer(cx.gs) {
								if Console::confirm_upgrade(cx, unit) != 0 {
									let uid = cx.gs.units[unit].id;
									crate::net::senders::send_unit_action(
										cx,
										uid,
										UnitPrototype::UPGRADE_ACTION,
									);
								}
							} else {
								issue(cx, UnitPrototype::UPGRADE_ACTION);
							}
						}
						_ => {}
					}
				}
			}
		}
		dispatch::on_redraw(cx, id);
	}

	/// An improvement's menu (0x00422b90): its sale where it can be sold,
	/// which asks first, and its Civilopedia's entries, the improvement's
	/// and those of its happy faces, its maintenance and its culture.
	pub fn handle_improvement_right_click(cx: &mut UiCx<'_>, id: WindowId, building: i32) {
		// The context menu, a window of the original's frame.
		let menu = cx.ui.windows.make::<PullDown>(cx.es).id;
		PullDown::construct(cx, menu);
		CityManagementWindow::improvement_popup_body(cx, id, building, menu);
		PullDown::destruct(cx, menu);
		cx.ui.windows.free(cx.es, menu);
	}

	fn improvement_popup_body(cx: &mut UiCx<'_>, id: WindowId, building: i32, menu: WindowId) {
		let (mut pointer_x, mut pointer_y) = (0, 0);
		let pedia = cx.ui.civilopedia.id;
		let add = |cx: &mut UiCx<'_>, item: i32, text: Option<Vec<u8>>| {
			PullDown::add_item(cx, menu, item, text.as_deref(), false, None);
		};
		// A choice of "Civilopedia: <name>", the name the improvement's or
		// the Civilopedia entry's of a key.
		let pedia_choice = |cx: &mut UiCx<'_>, item: i32, name: Option<Vec<u8>>| {
			let civilopedia = labels_text(cx, labels::CIVILOPEDIA);
			let text = sprintf(
				STR_S_COLON_S,
				&[
					Arg::Text(civilopedia.as_deref()),
					Arg::Text(name.as_deref()),
				],
			);
			cx.es.temp_str.assign_truncated(&text);
			let text = cx.es.temp_str.view().to_vec();
			add(cx, item, Some(text));
		};
		let entry_name = |cx: &mut UiCx<'_>, key: &[u8]| {
			cx.es.temp_str.data_mut()[0] = 0;
			let entry = Civilopedia::find_key(cx, pedia, key) as u32 as i32;
			Civilopedia::entry_name(cx, pedia, entry)
		};
		PullDown::init(cx, menu, None);
		let b = building as u32;
		let city = shown_city(cx, id);
		if City::has_unprotected_improvement(cx.gs, city, b as i32) {
			let text = labels_text(cx, labels::SELL);
			add(cx, SELL, text);
		}
		cx.es.temp_str.data_mut()[0] = 0;
		let civilopedia = labels_text(cx, labels::CIVILOPEDIA);
		let name = scenario::building(cx.gs, b as i32).name.view().to_vec();
		let text = sprintf(
			STR_S_COLON_S,
			&[Arg::Text(civilopedia.as_deref()), Arg::from(&name[..])],
		);
		cx.es.temp_str.assign_truncated(&text);
		let text = cx.es.temp_str.view().to_vec();
		add(cx, IMPROVEMENT_ENTRY, Some(text));
		let record = scenario::building(cx.gs, b as i32).clone();
		if record.happy_all_cities > 0 || record.happy > 0 {
			let name = entry_name(cx, STR_GCON_HAPPY_FACES);
			pedia_choice(cx, HAPPY_FACES_ENTRY, name);
		}
		if record.maintenance > 0 {
			let name = entry_name(cx, STR_GCON_MAINTENANCE);
			pedia_choice(cx, MAINTENANCE_ENTRY, name);
		}
		if record.culture > 0 {
			let name = entry_name(cx, STR_GCON_CULTURE);
			pedia_choice(cx, CULTURE_ENTRY, name);
		}
		Window::from_pointer(cx, id, &mut pointer_x, &mut pointer_y);
		PullDown::show(cx, menu, pointer_x, pointer_y, None);
		let chosen = PullDown::selected(cx, menu);
		if !(0..PullDown::CAPACITY).contains(&chosen) {
			return;
		}
		let item = cx.ui.windows.part::<PullDown>(menu).items[chosen as usize].id;
		match item {
			SELL => {
				// Its sale, when the player answers the question's first
				// choice. The popup is a window of the original's frame.
				let popup = cx.ui.windows.make::<GamePopup>(cx.es).id;
				GamePopup::construct(cx, popup);
				let gold = City::improvement_gold(cx.gs, city, b as i32);
				text_param_int(cx.es, 0, gold);
				let shields = City::improvement_shields(cx.gs, city, b as i32);
				text_param_int(cx.es, 1, shields);
				let script = cx.ui.script_path.view().to_vec();
				dispatch::start_popup(cx, popup, &script, STR_IMPROVEMENT_SCRAP, -1, None, 0, None);
				if BasePopup::exec(cx, popup, 0, None) == 0 {
					if is_multiplayer(cx.gs) {
						let city_id = cx.gs.cities[city].id;
						mp_send_scrap_improvement(cx, city_id, building, 1);
					} else {
						City::sell_improvement(&mut cx.rules(), city, building, 1);
					}
					dispatch::redraw(cx, id);
				}
				GamePopup::destruct(cx, popup);
				cx.ui.windows.free(cx.es, popup);
			}
			IMPROVEMENT_ENTRY => {
				tooltip_hide(cx);
				let kind = civilopedia_kind(cx.gs, b);
				let link = Civilopedia::entry_index(cx.ui, pedia, building, kind as i32);
				Civilopedia::view_entry(cx, pedia, link, true);
			}
			HAPPY_FACES_ENTRY => open_pedia(cx, STR_GCON_HAPPY_FACES),
			CULTURE_ENTRY => open_pedia(cx, STR_GCON_CULTURE),
			MAINTENANCE_ENTRY => open_pedia(cx, STR_GCON_MAINTENANCE),
			_ => {}
		}
	}
}

/// The player's city, or another's outside a network game with the debug
/// bits' 4, of the city the screen shows.
fn controls_shown(cx: &mut UiCx<'_>) -> bool {
	let screen = city_form(cx);
	let city = shown_city(cx, screen);
	controls(cx, city)
}

/// The improvements list's click (its form's slot 0x80, `this` its form):
/// the popup of the row's improvement.
pub fn improvements_list_click(cx: &mut UiCx<'_>, list: WindowId, _: u32, _: u32) {
	if !controls_shown(cx) {
		return;
	}
	let building = list_box_selected_id(cx, list);
	let screen = city_form(cx);
	CityManagementWindow::handle_improvement_right_click(cx, screen, building);
}

impl ProductionButton {
	/// The production button's right click (its slot 0x80): its tip at
	/// once, then the Civilopedia's entry of what the city builds.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, _x: u32, _y: u32) {
		if !controls_shown(cx) {
			return;
		}
		BaseButton::on_right_click(cx, id);
		let screen = city_form(cx);
		let city = shown_city(cx, screen);
		let order = cx.gs.cities[city].order;
		let pedia = cx.ui.civilopedia.id;
		if order.r#type == City::IMPROVEMENT {
			let key = scenario::building(cx.gs, order.id)
				.civilopedia
				.view()
				.to_vec();
			Civilopedia::view_entry_by_key(cx, pedia, &key, true);
			return;
		}
		if order.r#type == City::UNIT {
			let key = scenario::unit_type(cx.gs, order.id)
				.civilopedia_entry
				.view()
				.to_vec();
			Civilopedia::view_entry_by_key(cx, pedia, &key, true);
		}
	}
}
