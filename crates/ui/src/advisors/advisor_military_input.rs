//! The military advisor's input, its menus and its making.

use civ3_base::x86::divide_error;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::{spot_add, spot_check};
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::game::clamp_int;
use civ3_game::interface::Network;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::state::{player, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::advisor_base::AdvisorChild;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_military_text::debug_bit;
use crate::advisor_text::{self, temp, temp_append, temp_append_int, temp_clear};
use crate::advisors::advisor_base::{advisors, screen_player, sound};
use crate::advisors::advisor_military::{rows_reset, screen, screen_mut};
use crate::advisors::advisor_military_draw::{has_military_map, label};
use crate::advisors_form::AdvisorWindow;
use crate::civilopedia::Civilopedia;
use crate::context_menu::PullDown;
use crate::controls::FlatButton;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::window::window_hide;
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::main::main_screen::label_at;
use crate::main_screen::Console;
use crate::scroll_bar::ScrollBar;
use crate::source_literals::{STR_COLON_SHORT, STR_MOUSEOVERLEFTRIGHT, STR_MOUSEOVERRIGHT};
use crate::state::UiCx;
use civ3_base::literals::source::{STR_CLOSE_PAREN, STR_DOT, STR_OPEN_PAREN, STR_SLASH, STR_SPACE};

mod source_literals {
	pub const STR_GCON_LEADERS: &[u8] = b"GCON_Leaders";
}
use source_literals::STR_GCON_LEADERS;

/// A menu's chosen item's value, or -1 for no item.
fn chosen_value(cx: &mut UiCx<'_>, menu: WindowId) -> i32 {
	let i = PullDown::selected(cx, menu);
	if (0..0x100).contains(&i) {
		cx.ui.windows.part::<PullDown>(menu).items[i as usize].id
	} else {
		-1
	}
}

/// The advisors' form closed, where the advisor it shows may close.
fn close_advisors(cx: &mut UiCx<'_>) {
	let form = advisors(cx);
	if Window::shown(cx, form) != 0 && AdvisorWindow::can_close_shown(cx, form) {
		dispatch::release_modal(cx, form);
		window_hide(cx, form);
	}
}

/// The main screen's map centred on the unit.
fn center_on(cx: &mut UiCx<'_>, unit: UnitRef) {
	let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	let main = cx.ui.console.id;
	Console::center_on(cx, main, x, y, 0, 0);
}

fn hide_list_bars(cx: &mut UiCx<'_>, id: WindowId) {
	for k in 0..6 {
		let (ours, theirs) = {
			let screen_data = screen(cx, id);
			(screen_data.row_bars[0][k].id, screen_data.row_bars[1][k].id)
		};
		dispatch::hide(cx, ours);
		dispatch::hide(cx, theirs);
	}
}

/// What a wheel's step does to a value within 0 and its limit: a step up
/// lowers it. Whether it changed.
fn wheel_value(position: &mut i32, limit: i32, delta: i32) -> bool {
	let v = *position;
	if delta > 0 {
		if v <= 0 {
			return false;
		}
		*position = v - 1;
		return true;
	}
	if delta == 0 || v >= limit {
		return false;
	}
	*position = v + 1;
	true
}

fn reset_row_scrolls(cx: &mut UiCx<'_>, id: WindowId) {
	screen_mut(cx, id).row_columns = [[0; 6]; 4];
}

/// The id of the region of the screen's map of regions at (x, y).
fn region_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> Option<u32> {
	spot_check(&screen(cx, id).hit_regions, x, y).map(|hit| hit.id)
}

/// A frame's context menu (the original's ZeroFilled one): made,
/// constructed, given to `f`, then destructed and freed.
fn frame_menu<T>(cx: &mut UiCx<'_>, f: impl FnOnce(&mut UiCx<'_>, WindowId) -> T) -> T {
	let menu = cx.ui.windows.make::<PullDown>(cx.es).id;
	PullDown::construct(cx, menu);
	let result = f(cx, menu);
	PullDown::destruct(cx, menu);
	cx.ui.windows.free(cx.es, menu);
	result
}

/// The two lists made anew, with no leaders kept.
fn reset_lists(cx: &mut UiCx<'_>, id: WindowId) {
	let screen = screen_mut(cx, id);
	screen.leader_count = 0;
	screen.first_leader = None;
	rows_reset(cx, id, false);
	rows_reset(cx, id, true);
}

impl MilitaryAdvisor {
	/// The wheel (0x00575fa0): without shift, the page of the list under
	/// the pointer where its bars show it has one; else the scroll of the
	/// row under it, or of a bottom panel.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		tooltip_hide(cx);
		let shift = civ3_window::input::is_key_down(&mut *cx, civ3_window::input::key::SHIFT);
		let shown = |cx: &mut UiCx<'_>, bar: usize| {
			let bar = screen(cx, id).page_bars[bar].id;
			Window::shown(cx, bar) != 0
		};
		let left = x < 0x200;
		// Without shift, the list's page, where its bars show it has one.
		if !shift {
			let paged = if left {
				shown(cx, 0) || shown(cx, 2)
			} else {
				shown(cx, 1) || shown(cx, 3)
			};
			if paged {
				if !left && screen(cx, id).shown_player == -1 {
					return;
				}
				let screen_data = screen_mut(cx, id);
				let cities = (if left {
					screen_data.our_cities
				} else {
					screen_data.shown_cities
				}) != 0;
				let side = usize::from(!left);
				let limit = screen_data.panel_row_limits[side + if cities { 0 } else { 2 }];
				let page = if cities {
					&mut screen_data.first_city_row[side]
				} else {
					&mut screen_data.first_type_row[side]
				};
				if wheel_value(page, limit, if delta <= 0 { -1 } else { 1 }) {
					reset_row_scrolls(cx, id);
					dispatch::redraw(cx, id);
				}
				return;
			}
		}
		if !left && screen(cx, id).shown_player == -1 {
			return;
		}
		// Else the row under the pointer's scroll, among all eight
		// rectangles.
		let side = usize::from(!left);
		for k in 0..8 {
			// The wheel also tests the first two adjacent name rectangles.
			let rect: UiRect = {
				let screen_data = screen(cx, id);
				let (hit_rows, name_rows) = if left {
					(&screen_data.our_hit_rows, &screen_data.our_city_names)
				} else {
					(&screen_data.shown_hit_rows, &screen_data.shown_city_names)
				};
				if k < 6 { hit_rows[k] } else { name_rows[k - 6] }
			};
			if x < rect.left || x > rect.right || y > rect.bottom || y < rect.top {
				continue;
			}
			let screen_data = screen_mut(cx, id);
			let cities = (if left {
				screen_data.our_cities
			} else {
				screen_data.shown_cities
			}) != 0;
			let column = 6 * (side + if cities { 0 } else { 2 }) + k;
			let range = 6 * side + k;
			let limit = if range < 12 {
				screen_data.row_ranges[range / 6][range % 6]
			} else {
				screen_data.capture_ranges[range - 12]
			};
			let position = if column < 24 {
				&mut screen_data.row_columns[column / 6][column % 6]
			} else {
				&mut screen_data.panel_columns[column - 24]
			};
			if wheel_value(position, limit, delta) {
				dispatch::redraw(cx, id);
			}
		}
		// Or a bottom panel's.
		let in_y = (0x28a..=0x2bc).contains(&y);
		let (first, middle, end) = if left {
			(0x86, 0x13e, 0x1e6)
		} else {
			(0x24c, 0x304, 0x3ac)
		};
		let panel = 2 * side;
		let screen_data = screen_mut(cx, id);
		let changed = if x >= first && x <= middle && in_y {
			let limit = screen_data.capture_ranges[panel];
			wheel_value(&mut screen_data.panel_columns[panel], limit, delta)
		} else if x >= middle && x <= end && in_y {
			let limit = screen_data.capture_ranges[panel + 1];
			wheel_value(&mut screen_data.panel_columns[panel + 1], limit, delta)
		} else {
			false
		};
		if changed {
			dispatch::redraw(cx, id);
		}
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c (0x0056fbc0): the
	/// word box's, the tabs lit, the player chooser lit, the leaders'
	/// panel's cursor, and the unit or city under the pointer kept, with
	/// their sounds.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, raw_x: u32, raw_y: u32) {
		let (x, y) = (raw_x as i32, raw_y as i32);
		// What the region and the hit test leave, where the original's frame
		// has them.
		let mut unit_at: Option<UnitRef>;
		let mut city_at: Option<CityRef>;
		let refresh = |cx: &mut UiCx<'_>| {
			dispatch::redraw(cx, id);
		};
		let pointer_cursor = |cx: &mut UiCx<'_>| {
			if cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR != 0
				&& screen(cx, id).map_cursor == 0
			{
				const CITY_CURSOR_INDEX: usize = 13;
				let (sprite, hot_x, hot_y) = (
					cx.ui.cursor_sprites[CITY_CURSOR_INDEX],
					cx.ui.cursor_hot_x[CITY_CURSOR_INDEX],
					cx.ui.cursor_hot_y[CITY_CURSOR_INDEX],
				);
				Window::set_cursor_image(cx, id, Some(sprite), hot_x, hot_y);
				screen_mut(cx, id).map_cursor = 1;
			}
		};
		let tab = |cx: &mut UiCx<'_>, chooser: u8, when: bool, which: i32| {
			if (chooser != 0) != when {
				return;
			}
			screen_mut(cx, id).pointed_tab = which;
			cx.ui.windows.part_mut::<AdvisorChild>(id).mouse_away = -1;
			if screen(cx, id).highlighted_tab != which {
				screen_mut(cx, id).highlighted_tab = which;
				refresh(cx);
			}
		};
		AdvisorChild::word_box_move(cx, x, y);
		screen_mut(cx, id).pointed_tab = -1;
		// The original leaves the unit and the city at 0 before its calls.
		unit_at = None;
		city_at = None;
		let found = region_at(cx, id, x, y);
		let hit = found.is_some();
		// The original reads its local even where the map found no region
		// and left it unset; use -1 instead.
		let region = found.map_or(-1, |region| region as i32);
		let area = |cx: &UiCx<'_>| cx.ui.windows.part::<AdvisorChild>(id).mouse_away;
		let set_area = |cx: &mut UiCx<'_>, v: i32| {
			cx.ui.windows.part_mut::<AdvisorChild>(id).mouse_away = v;
		};
		if hit {
			match region as u32 {
				0 => {
					let chooser = screen(cx, id).our_cities;
					tab(cx, chooser, false, 0);
				}
				1 => {
					let chooser = screen(cx, id).our_cities;
					tab(cx, chooser, true, 1);
				}
				2 => {
					let chooser = screen(cx, id).shown_cities;
					tab(cx, chooser, false, 2);
				}
				3 => {
					let chooser = screen(cx, id).shown_cities;
					tab(cx, chooser, true, 3);
				}
				4 => {
					let was = screen(cx, id).chooser_highlighted == 1;
					screen_mut(cx, id).chooser_pointed_at = 1;
					set_area(cx, -1);
					if was {
						return;
					}
					screen_mut(cx, id).chooser_highlighted = 1;
					refresh(cx);
					return;
				}
				6 => {
					pointer_cursor(cx);
					if area(cx) == 1 {
						return;
					}
					set_area(cx, 1);
					return;
				}
				7 => {
					pointer_cursor(cx);
					if area(cx) == 2 {
						return;
					}
					set_area(cx, 2);
					return;
				}
				_ => {}
			}
		}
		let (pointed, lit) = {
			let screen_data = screen(cx, id);
			(screen_data.pointed_tab, screen_data.highlighted_tab)
		};
		if pointed != lit {
			screen_mut(cx, id).highlighted_tab = pointed;
			refresh(cx);
			if pointed != -1 {}
		}
		let over = screen(cx, id).chooser_highlighted != 0;
		screen_mut(cx, id).chooser_pointed_at = 0;
		if over {
			screen_mut(cx, id).chooser_highlighted = 0;
			refresh(cx);
			if screen(cx, id).chooser_pointed_at != 0 {}
		}
		if region != 6 && region != 7 && screen(cx, id).map_cursor != 0 {
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
			screen_mut(cx, id).map_cursor = 0;
		}
		MilitaryAdvisor::hit(cx, id, x, y, &mut unit_at, &mut city_at);
		let (unit, city) = (unit_at, city_at);
		let (hovered_unit, hovered_city) = {
			let screen_data = screen(cx, id);
			(screen_data.hovered_unit, screen_data.hovered_city)
		};
		if hovered_unit != unit || hovered_city != city {
			let who = match (unit, city) {
				(Some(u), _) => cx.gs.units[u].owner,
				(None, Some(c)) => i32::from(cx.gs.cities[c].owner),
				(None, None) => -1,
			};
			if unit.is_some() || city.is_some() {
				let _name = if who == screen_player(cx) {
					STR_MOUSEOVERLEFTRIGHT
				} else {
					STR_MOUSEOVERRIGHT.get()
				};
				set_area(cx, -1);
			}
			let screen_data = screen_mut(cx, id);
			screen_data.hovered_unit = unit;
			screen_data.hovered_city = city;
			refresh(cx);
		}
		let form = advisors(cx);
		AdvisorWindow::hover_tabs(cx, form, x, y);
	}

	/// The player chooser's menu (0x00570e20): each other player in the
	/// game that the player has met (or any, outside a network game with
	/// the debug bits' 4); the one chosen shown.
	pub fn choose_player(cx: &mut UiCx<'_>, id: WindowId) {
		let saved = screen(cx, id).menu_state;
		let across = (cx.gs.scenario.screen_width - 0x400) / 2;
		let down = (cx.gs.scenario.screen_height - 0x300) / 2;
		frame_menu(cx, |cx, menu| {
			screen_mut(cx, id).menu_state = 4;
			dispatch::redraw(cx, id);
			PullDown::init(cx, menu, None);
			let mut count = 0;
			for player_slot in 1..32 {
				let me = screen_player(cx);
				let in_game = cx.gs.game.active_players
					& (1u32 << (player(cx.gs, player_slot as u32).id as u32 & 31))
					!= 0;
				if !in_game || player_slot == me {
					continue;
				}
				if player(cx.gs, me as u32).contact[player_slot as usize] & 1 == 0 {
					if is_multiplayer(cx.gs) {
						continue;
					}
					if is_multiplayer(cx.gs) {
						cx.gs.game.debug_bits &= !0x0c;
					}
					if cx.gs.game.debug_bits & 4 != 4 {
						continue;
					}
				}
				temp_clear(cx);
				let text = label(cx, id, 2);
				temp_append(cx, &text);
				temp_append(cx, STR_SPACE.get());
				temp_append(cx, STR_COLON_SHORT);
				temp_append(cx, STR_SPACE.get());
				let name = Leader::civ_formal_name(&mut cx.rules(), player_slot);
				temp_append(cx, &name);
				let text = temp(cx);
				PullDown::add_item(cx, menu, player_slot, Some(&text), false, None);
				count += 1;
			}
			if count != 0 {
				let chooser = screen(cx, id).chooser_box;
				let x = (chooser.right as u32).wrapping_add(across as u32) as i32;
				let y = (chooser.top as u32).wrapping_add(down as u32) as i32;
				PullDown::show(cx, menu, x, y, None);
				if chosen_value(cx, menu) >= 0 {
					screen_mut(cx, id).shown_player = chosen_value(cx, menu);
				}
			}
			screen_mut(cx, id).menu_state = saved;
		});
	}

	/// A unit's menu (0x005711c0): for the player's own unit outside an
	/// army, its strengths and moves (activating it), disband, fortify and
	/// upgrade; its type's Civilopedia entry; and the chosen command done.
	pub fn unit_right_click_menu(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		unit: Option<UnitRef>,
	) {
		// The menu and its place, where the original's frame has them.
		let (mut at_x, mut at_y) = (x, y);
		frame_menu(cx, |cx, menu| {
			PullDown::init(cx, menu, None);
			if let Some(unit_ref) = unit {
				let can = |cx: &mut UiCx<'_>, command: u32| {
					Unit::can_perform_action(&mut cx.rules(), unit_ref, command)
				};
				let r#type = cx.gs.units[unit_ref].r#type;
				let type_name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
				let me = screen_player(cx);
				if cx.gs.units[unit_ref].owner == me
					&& Unit::containing_army(cx.gs, unit_ref).is_none()
				{
					temp_clear(cx);
					// The activation's label (Labels 0x400 or 0x3fc), empty
					// where the labels have none.
					let orders = cx.gs.units[unit_ref].orders;
					let activate = label_at(
						cx,
						if orders == Unit::FORTIFIED {
							0x400
						} else {
							0x3fc
						},
					);
					temp_append(cx, &activate);
					temp_append(cx, STR_SPACE.get());
					let name = if cx.gs.units[unit_ref].name[0] != 0 {
						cx.gs.units[unit_ref].name.view().to_vec()
					} else {
						type_name
					};
					temp_append(cx, &name);
					temp_append(cx, STR_SPACE.get());
					temp_append(cx, STR_SPACE.get());
					temp_append_int(cx, Unit::attack_strength(cx.gs, unit_ref));
					let bombard = scenario::unit_type(cx.gs, r#type).bombard_strength;
					if bombard > 0 {
						temp_append(cx, STR_OPEN_PAREN.get());
						temp_append_int(cx, bombard);
						temp_append(cx, STR_CLOSE_PAREN.get());
					}
					temp_append(cx, STR_DOT.get());
					temp_append_int(cx, Unit::defence_strength(cx.gs, unit_ref));
					temp_append(cx, STR_DOT.get());
					let rate = cx.gs.scenario.rules.road_movement_rate;
					let used = cx.gs.units[unit_ref].moves_used;
					let max = Unit::max_move_points(cx.gs, unit_ref);
					let left = clamp_int(max - used, 0, 0x270f);
					if rate == 0 {
						divide_error("MilitaryAdvisor::unit_right_click_menu");
					}
					temp_append_int(cx, (left + rate - 1) / rate);
					temp_append(cx, STR_SLASH.get());
					let rate2 = cx.gs.scenario.rules.road_movement_rate;
					let most = Unit::max_move_points(cx.gs, unit_ref);
					if rate2 == 0 {
						divide_error("MilitaryAdvisor::unit_right_click_menu");
					}
					temp_append_int(cx, most / rate2);
					let text = temp(cx);
					PullDown::add_item(cx, menu, 0, Some(&text), false, None);
					if can(cx, 8) {
						let text = label(cx, id, 15);
						PullDown::add_item(cx, menu, 2, Some(&text), false, None);
					}
					if cx.gs.units[unit_ref].orders != Unit::FORTIFIED && can(cx, 4) {
						let text = label(cx, id, 16);
						PullDown::add_item(cx, menu, 1, Some(&text), false, None);
					}
					if can(cx, UnitPrototype::UPGRADE_ACTION) {
						temp_clear(cx);
						let text = label(cx, id, 17);
						temp_append(cx, &text);
						temp_append(cx, STR_SPACE.get());
						let upgrade = Unit::upgrade_type(cx.gs, unit_ref) as u32 as i32;
						let name = scenario::unit_type(cx.gs, upgrade).name.view().to_vec();
						temp_append(cx, &name);
						temp_append(cx, STR_SPACE.get());
						let text = label(cx, id, 18);
						temp_append(cx, &text);
						let cost = Unit::upgrade_cost(cx.gs, unit_ref);
						temp_append_int(cx, cost);
						temp_append(cx, STR_SPACE.get());
						let text = label(cx, id, 19);
						temp_append(cx, &text);
						let text = label(cx, id, 20);
						temp_append(cx, &text);
						let text = temp(cx);
						PullDown::add_item(cx, menu, 3, Some(&text), false, None);
					}
				}
				temp_clear(cx);
				let text = label(cx, id, 31);
				temp_append(cx, &text);
				temp_append(cx, STR_SPACE.get());
				let r#type = cx.gs.units[unit_ref].r#type;
				let name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
				temp_append(cx, &name);
				let text = temp(cx);
				PullDown::add_item(cx, menu, 8, Some(&text), false, None);
			}
			Window::to_screen(cx, id, &mut at_x, &mut at_y);
			PullDown::show(cx, menu, at_x, at_y, None);
			let action = chosen_value(cx, menu);
			let Some(unit) = unit else {
				return;
			};
			let mp = |cx: &UiCx<'_>| is_multiplayer(cx.gs);
			let send = |cx: &mut UiCx<'_>, command: u32| {
				let unit_id = cx.gs.units[unit].id;
				crate::net::senders::send_unit_action(cx, unit_id, command);
			};
			match action {
				0 => {
					close_advisors(cx);
					if mp(cx) {
						cx.ui.send_unit_activate(cx.gs, cx.es, unit);
					} else {
						Unit::select(&mut cx.rules(), unit);
						center_on(cx, unit);
					}
				}
				1 => {
					if mp(cx) {
						send(cx, 4);
					} else {
						Unit::set_orders(&mut cx.rules(), unit, Unit::FORTIFIED);
						dispatch::redraw(cx, id);
					}
				}
				2 => {
					let main = cx.ui.console.id;
					if Console::confirm_disband(cx, main, unit) != 0 {
						if mp(cx) {
							send(cx, 8);
							reset_lists(cx, id);
						} else {
							Unit::disband(&mut cx.rules(), unit);
							reset_lists(cx, id);
							dispatch::redraw(cx, id);
						}
					}
				}
				3 => {
					if mp(cx) {
						send(cx, UnitPrototype::UPGRADE_ACTION);
						reset_lists(cx, id);
					} else {
						Unit::upgrade(&mut cx.rules(), unit, false);
						reset_lists(cx, id);
						dispatch::redraw(cx, id);
					}
				}
				8 => {
					let civilopedia = cx.ui.civilopedia.id;
					if Unit::has_ability(cx.gs, unit, 0x13) {
						Civilopedia::view_entry_by_key(cx, civilopedia, STR_GCON_LEADERS, true);
					} else {
						let r#type = cx.gs.units[unit].r#type;
						let link = Civilopedia::entry_index(cx.ui, civilopedia, r#type, 9);
						Civilopedia::view_entry(cx, civilopedia, link, true);
					}
				}
				_ => {}
			}
		});
	}

	/// A right click (0x005710d0): the government's or the leaders'
	/// Civilopedia entry on their panels, then the unit's menu, or the
	/// player's city's production menu.
	pub fn right_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		// The hit's unit and city, where the original's frame has them.
		let mut unit_at: Option<UnitRef> = None;
		let mut city_at: Option<CityRef> = None;
		MilitaryAdvisor::hit(cx, id, x, y, &mut unit_at, &mut city_at);
		if let Some(region) = region_at(cx, id, x, y) {
			let region = region as i32;
			let civilopedia = cx.ui.civilopedia.id;
			if region == 6 {
				let me = screen_player(cx);
				let government = player(cx.gs, me as u32).government;
				let link = Civilopedia::entry_index(cx.ui, civilopedia, government, 4);
				Civilopedia::view_entry(cx, civilopedia, link, true);
			} else if region == 7 && unit_at.is_none() {
				Civilopedia::view_entry_by_key(cx, civilopedia, STR_GCON_LEADERS, true);
			}
		}
		if unit_at.is_some() {
			MilitaryAdvisor::unit_right_click_menu(cx, id, x, y, unit_at);
		} else if let Some(city) = city_at
			&& i32::from(cx.gs.cities[city].owner) == screen_player(cx)
		{
			let main = cx.ui.console.id;
			Console::production_menu(cx, main, city, x, y);
		}
	}

	/// A left click (0x00571d00): the word box's; on the leaders' panel the
	/// map centred on each of the player's leaders; a tab or the player
	/// chooser; else the unit's place on the map, or the player's city's
	/// s.
	pub fn left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let mut unit_at: Option<UnitRef> = None;
		let mut city_at: Option<CityRef> = None;
		AdvisorChild::word_box_click(cx, id, x, y);
		let panel = screen(cx, id).leaders_panel;
		// The leaders' panel: the map centred on each of the player's leaders.
		if x >= panel.left && x <= panel.right && y <= panel.bottom && y >= panel.top {
			let mut unit_id = 0;
			while unit_id <= cx.gs.unit_list.last {
				let at = cx.gs.unit_list.object(unit_id);
				unit_id += 1;
				let Some(u) = at else {
					continue;
				};
				if !Unit::is_leader(cx.gs, u) || cx.gs.units[u].owner != screen_player(cx) {
					continue;
				}
				close_advisors(cx);
				center_on(cx, u);
			}
			return;
		}
		let tab_sound = |cx: &mut UiCx<'_>| {
			sound(cx, 0x1a);
			hide_list_bars(cx, id);
			dispatch::redraw(cx, id);
		};
		if let Some(region) = region_at(cx, id, x, y) {
			match region {
				0 => {
					if screen(cx, id).our_cities != 0 {
						return;
					}
					screen_mut(cx, id).our_cities = 1;
					tab_sound(cx);
				}
				1 => {
					if screen(cx, id).our_cities == 0 {
						return;
					}
					screen_mut(cx, id).our_cities = 0;
					reset_lists(cx, id);
					tab_sound(cx);
				}
				2 => {
					if screen(cx, id).shown_cities != 0 {
						return;
					}
					screen_mut(cx, id).shown_cities = 1;
					reset_lists(cx, id);
					tab_sound(cx);
				}
				3 => {
					if screen(cx, id).shown_cities == 0 {
						return;
					}
					screen_mut(cx, id).shown_cities = 0;
					tab_sound(cx);
				}
				4 => {
					MilitaryAdvisor::choose_player(cx, id);
					let screen_data = screen_mut(cx, id);
					screen_data.first_city_row[1] = 0;
					screen_data.first_type_row[1] = 0;
					for k in 0..6 {
						let bar = screen(cx, id).row_bars[1][k].id;
						dispatch::hide(cx, bar);
						let screen_data = screen_mut(cx, id);
						screen_data.row_columns[1][k] = 0;
						screen_data.row_columns[3][k] = 0;
					}
					hide_list_bars(cx, id);
					dispatch::redraw(cx, id);
				}
				_ => {}
			}
			return;
		}
		MilitaryAdvisor::hit(cx, id, x, y, &mut unit_at, &mut city_at);
		if let Some(unit) = unit_at
			&& Self::locate(cx, unit)
		{
			return;
		}
		if let Some(city) = city_at
			&& i32::from(cx.gs.cities[city].owner) == screen_player(cx)
		{
			dispatch::hide(cx, id);
			City::zoom_to(&mut cx.rules(), city, 0x72);
		}
	}

	pub(crate) fn locate(cx: &mut UiCx<'_>, unit: UnitRef) -> bool {
		let owner = cx.gs.units[unit].owner;
		if owner == screen_player(cx) || debug_bit(cx, 8) || has_military_map(cx, owner) {
			close_advisors(cx);
			center_on(cx, unit);
			return true;
		}
		false
	}

	/// `void on_advisor_init()`, slot 0x184 (the screen's making): its
	/// state cleared, its rectangles, regions and rows placed, its bars and
	/// close button made.
	pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
		let screen_data = screen_mut(cx, id);
		screen_data.leader_count = 0;
		screen_data.first_leader = None;
		rows_reset(cx, id, false);
		rows_reset(cx, id, true);
		let screen_data = screen_mut(cx, id);
		screen_data.unused_tip_text.data_mut()[0] = 0;
		screen_data.map_cursor = 0;
		screen_data.closing = 0;
		let base = &mut screen_data.advisor;
		base.said_at = 0;
		base.faded_at = 0;
		base.fade = 0;
		base.fading = 0;
		screen_data.sounded_unit = None;
		screen_data.sounded_city = None;
		screen_data.pointed_tab = -1;
		screen_data.highlighted_tab = -1;
		screen_data.advisor.mouse_away = -1;
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let screen_data = screen_mut(cx, id);
		screen_data.screen_left = (width - 0x400) / 2;
		screen_data.panel_row_limits = [0; 4];
		screen_data.capture_ranges = [0; 4];
		screen_data.screen_top = (height - 0x300) / 2;
		scroll_bar_defaults_small(cx);
		screen_mut(cx, id).row_ranges = [[0; 6]; 2];
		let font = advisor_text::font(cx, 0xa);
		let screen_data = screen_mut(cx, id);
		screen_data.caption_font = font;
		let set_rect = |rect: &mut UiRect, l: i32, t: i32, r: i32, b: i32| {
			rect.left = l;
			rect.top = t;
			rect.right = r;
			rect.bottom = b;
		};
		set_rect(
			&mut screen_data.leader_controls[0],
			0x184,
			0x5c,
			0x21a,
			0x8a,
		);
		set_rect(
			&mut screen_data.leader_controls[1],
			0x184,
			0x8e,
			0x21a,
			0xbc,
		);
		set_rect(
			&mut screen_data.leader_controls[2],
			0x224,
			0x6e,
			0x320,
			0xd0,
		);
		set_rect(&mut screen_data.our_heading, 0x4f, 0xf9, 0x211, 0x121);
		set_rect(&mut screen_data.shown_heading, 0x230, 0xf9, 0x3bb, 0x121);
		set_rect(&mut screen_data.tabs[0], 0x9d, 0x141, 0xb5, 0x14d);
		set_rect(&mut screen_data.tabs[1], 0xc2, 0x141, 0xda, 0x14d);
		set_rect(&mut screen_data.tabs[2], 0x25a, 0x141, 0x272, 0x14d);
		set_rect(&mut screen_data.tabs[3], 0x27f, 0x141, 0x297, 0x14d);
		set_rect(&mut screen_data.unused_header_box, 0x29a, 0, 0x42a, 0x7d);
		set_rect(&mut screen_data.leaders_panel, 0x26e, 0x90, 0x322, 0xc5);
		set_rect(
			&mut screen_data.leader_controls[3],
			0x238,
			0x104,
			0x244,
			0x11c,
		);
		set_rect(&mut screen_data.chooser_box, 0x24c, 0x104, 0x260, 0x118);
		set_rect(
			&mut screen_data.capture_panels[0],
			0x9c,
			0x2a9,
			0x136,
			0x2c9,
		);
		set_rect(
			&mut screen_data.capture_panels[1],
			0x154,
			0x2a9,
			0x1ac,
			0x2c9,
		);
		set_rect(
			&mut screen_data.capture_panels[2],
			0x262,
			0x2a9,
			0x2fc,
			0x2c9,
		);
		set_rect(
			&mut screen_data.capture_panels[3],
			0x31a,
			0x2a9,
			0x372,
			0x2c9,
		);
		let regions = [
			screen_data.tabs[0],
			screen_data.tabs[1],
			screen_data.tabs[2],
			screen_data.tabs[3],
			screen_data.shown_heading,
			screen_data.leader_controls[0],
			screen_data.leader_controls[1],
			screen_data.leader_controls[2],
		];
		for (k, rect) in regions.iter().enumerate() {
			let map = &mut cx.ui.windows.part_mut::<MilitaryAdvisor>(id).hit_regions;
			spot_add(
				cx.es,
				map,
				k as i32,
				0,
				rect.left,
				rect.top,
				rect.right - rect.left,
				rect.bottom - rect.top,
				None,
			);
		}
		let screen_data = screen_mut(cx, id);
		for k in 0..6 {
			let top = 0x165 + 0x2d * k as i32;
			let bottom = top + 0x2d;
			set_rect(&mut screen_data.our_hit_rows[k], 0x67, top, 0x211, bottom);
			set_rect(&mut screen_data.our_city_names[k], 0x67, top, 0xb7, bottom);
			set_rect(&mut screen_data.our_unit_rows[k], 0xb7, top, 0x211, bottom);
			set_rect(
				&mut screen_data.shown_hit_rows[k],
				0x225,
				top,
				0x3b0,
				bottom,
			);
			set_rect(
				&mut screen_data.shown_city_names[k],
				0x22c,
				top,
				0x27c,
				bottom,
			);
			set_rect(
				&mut screen_data.shown_unit_rows[k],
				0x27c,
				top,
				0x3b0,
				bottom,
			);
		}
		reset_row_scrolls(cx, id);
		let screen_data = screen_mut(cx, id);
		screen_data.shown_player = -1;
		screen_data.hovered_unit = None;
		screen_data.hovered_city = None;
		MilitaryAdvisor::lay_out_rows(cx, id);
		let advisors_form = advisors(cx);
		let screen_data = screen_mut(cx, id);
		screen_data.first_type_row = [0; 2];
		screen_data.type_row_count = [0; 2];
		screen_data.first_city_row = [0; 2];
		screen_data.city_row_count = [0; 2];
		screen_data.panel_columns = [0; 4];
		screen_data.our_cities = 1;
		screen_data.shown_cities = 0;
		screen_data.minimap = Some(advisors_form);
		screen_data.chooser_pointed_at = 0;
		screen_data.chooser_highlighted = 0;
		let make_bar =
			|cx: &mut UiCx<'_>, bar: WindowId, x: i32, y: i32, w: i32, h: i32, bar_id: i32| {
				ScrollBar::create(cx, bar, x, y, w, h, Some(id), bar_id, 0);
			};
		let list_bar = cx.ui.list_bar_sprite;
		for k in 0..6 {
			let (bar, other, ours, theirs) = {
				let screen_data = screen(cx, id);
				(
					screen_data.row_bars[0][k].id,
					screen_data.row_bars[1][k].id,
					(
						screen_data.our_type_scrolls[k],
						screen_data.our_city_scrolls[k],
					),
					(
						screen_data.shown_type_scrolls[k],
						screen_data.shown_city_scrolls[k],
					),
				)
			};
			let x = ours.0[0];
			make_bar(cx, bar, x, ours.0[1] - 2, ours.1[0] - x, 0xa, k as i32 + 4);
			cx.ui.windows.part_mut::<ScrollBar>(bar).colors[1] = Some(list_bar);
			dispatch::hide(cx, bar);
			let other_x = theirs.0[0];
			make_bar(
				cx,
				other,
				other_x,
				theirs.0[1] - 2,
				theirs.1[0] - other_x - 8,
				0xa,
				k as i32 + 0xc,
			);
			cx.ui.windows.part_mut::<ScrollBar>(other).colors[1] = Some(list_bar);
			dispatch::hide(cx, other);
		}
		for k in 0..4 {
			let (bar, edge) = {
				let screen_data = screen(cx, id);
				let edge = if k % 2 != 0 {
					screen_data.right_list_edge
				} else {
					screen_data.left_list_edge
				};
				(screen_data.page_bars[k].id, edge)
			};
			make_bar(cx, bar, edge.left, edge.top, 0xa, 0x11e, k as i32);
		}
		const CAPTURE_X: [i32; 4] = [0x94, 0x14c, 0x25a, 0x312];
		const CAPTURE_WIDTH: [i32; 4] = [0x9e, 0x8c, 0x9e, 0x8c];
		for k in 0..4 {
			let bar = screen(cx, id).capture_bars[k].id;
			make_bar(
				cx,
				bar,
				CAPTURE_X[k],
				0x2da,
				CAPTURE_WIDTH[k],
				0xa,
				k as i32 + 0x14,
			);
			cx.ui.windows.part_mut::<ScrollBar>(bar).colors[1] = Some(list_bar);
		}
		let button = screen(cx, id).close_button.id;
		FlatButton::create_button(
			cx,
			button,
			None,
			0x17,
			0x3b8,
			0x2ce,
			0x48,
			0x30,
			Some(id),
			0,
		);
		let images = cx.ui.advisor_close_sprites;
		cx.ui.windows.part_mut::<FlatButton>(button).images = images.map(Some);
		temp_clear(cx);
		// "Exit" (Labels 0x6f0), empty where the labels have none, as the
		// unit menu's activation is.
		let exit = label_at(cx, 0x6f0);
		temp_append(cx, &exit);
		let text = temp(cx);
		FlatButton::set_bubble_text(cx, button, Some(&text));
		dispatch::hide(cx, button);
	}
}
