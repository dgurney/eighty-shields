//! The military advisor's input, its menus and its making.

use civ3_base::x86::divide_error;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::{region_map_add, region_map_at};
use civ3_game::city::{City, CityRef};
use civ3_game::game::clamp_int;
use civ3_game::interface::Network;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::state::{player, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::advisor_base::Advisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_military_text::{
	debug_bit, get_font, temp, text_add, text_add_number, text_clear,
};
use crate::advisors::advisor_base::{advisors, screen_player, sound};
use crate::advisors::advisor_military::{rows_reset, screen, screen_mut};
use crate::advisors::advisor_military_draw::{has_military_map, label};
use crate::advisors_form::AdvisorsForm;
use crate::civilopedia::Civilopedia;
use crate::context_menu::ContextMenu;
use crate::controls::Button;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::window::window_close;
use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::main::main_screen::label_at;
use crate::main_screen::MainScreen;
use crate::scroll_bar::ScrollBar;
use crate::source_literals::{str_colon_short, str_mouseoverleftright, str_mouseoverright};
use crate::state::UiCx;
use civ3_base::literals::source::{
	str_close_paren, str_dot, str_mouseoverleft, str_open_paren, str_slash, str_space,
};

mod source_literals {
	civ3_base::string!(pub str_gcon_leaders = b"GCON_Leaders");
}
use source_literals::str_gcon_leaders;

/// A menu's chosen item's value, or -1 for no item.
fn chosen_value(cx: &mut UiCx<'_>, menu: WindowId) -> i32 {
	let i = ContextMenu::get_chosen(cx, menu);
	if (0..0x100).contains(&i) {
		cx.ui.windows.part::<ContextMenu>(menu).items[i as usize].id
	} else {
		-1
	}
}

/// The advisors' form closed, where the advisor it shows may close.
fn close_advisors(cx: &mut UiCx<'_>) {
	let form = advisors(cx);
	if Window::shown(cx, form) != 0 && AdvisorsForm::can_close_shown(cx, form) {
		dispatch::end_modal(cx, form);
		window_close(cx, form);
	}
}

/// The main screen's map centred on the unit.
fn center_on(cx: &mut UiCx<'_>, unit: UnitRef) {
	let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	let main = cx.ui.main_screen.id;
	MainScreen::center_on(cx, main, x, y, 0, 0, 0);
}

fn hide_list_bars(cx: &mut UiCx<'_>, id: WindowId) {
	for k in 0..6 {
		let (ours, theirs) = {
			let s = screen(cx, id);
			(s.row_bars[0][k].id, s.row_bars[1][k].id)
		};
		dispatch::close(cx, ours);
		dispatch::close(cx, theirs);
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

/// A sound of the interface, where its sounds are on.
fn feedback(cx: &mut UiCx<'_>, name: &[u8]) {
	if feedback_on(cx.es) != 0 {
		feedback_play(name);
	}
}

/// The region of the screen's map of regions at (x, y): its id, or none.
/// The caller's local keeps its value where the map finds none.
fn region_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32, at: &mut u32) -> bool {
	let mut detail = 0;
	region_map_at(&screen(cx, id).hit_regions, x, y, at, &mut detail) != -1
}

/// A frame's context menu (the original's ZeroFilled one): made,
/// constructed, given to `f`, then destructed and freed.
fn frame_menu<T>(cx: &mut UiCx<'_>, f: impl FnOnce(&mut UiCx<'_>, WindowId) -> T) -> T {
	let menu = cx.ui.windows.make::<ContextMenu>(cx.es).id;
	ContextMenu::construct(cx, menu);
	let result = f(cx, menu);
	ContextMenu::destruct(cx, menu);
	cx.ui.windows.free(cx.es, menu);
	result
}

/// The two lists made anew, with no leaders kept.
fn reset_lists(cx: &mut UiCx<'_>, id: WindowId) {
	let s = screen_mut(cx, id);
	s.leader_count = 0;
	s.first_leader = None;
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
				let s = screen_mut(cx, id);
				let cities = (if left { s.our_cities } else { s.shown_cities }) != 0;
				let side = if left { 0 } else { 1 };
				let limit = s.panel_row_limits[side + if cities { 0 } else { 2 }];
				let page = if cities {
					&mut s.first_city_row[side]
				} else {
					&mut s.first_type_row[side]
				};
				if wheel_value(page, limit, if delta <= 0 { -1 } else { 1 }) {
					reset_row_scrolls(cx, id);
					dispatch::refresh(cx, id);
				}
				return;
			}
		}
		if !left && screen(cx, id).shown_player == -1 {
			return;
		}
		// Else the row under the pointer's scroll, among all eight
		// rectangles.
		let side = if left { 0 } else { 1 };
		for k in 0..8 {
			// The wheel also tests the first two adjacent name rectangles.
			let rect: UiRect = {
				let s = screen(cx, id);
				let (hit_rows, name_rows) = if left {
					(&s.our_hit_rows, &s.our_city_names)
				} else {
					(&s.shown_hit_rows, &s.shown_city_names)
				};
				if k < 6 { hit_rows[k] } else { name_rows[k - 6] }
			};
			if x < rect.left || x > rect.right || y > rect.bottom || y < rect.top {
				continue;
			}
			let s = screen_mut(cx, id);
			let cities = (if left { s.our_cities } else { s.shown_cities }) != 0;
			let column = 6 * (side + if cities { 0 } else { 2 }) + k;
			let range = 6 * side + k;
			let limit = if range < 12 {
				s.row_ranges[range / 6][range % 6]
			} else {
				s.capture_ranges[range - 12]
			};
			let position = if column < 24 {
				&mut s.row_columns[column / 6][column % 6]
			} else {
				&mut s.panel_columns[column - 24]
			};
			if wheel_value(position, limit, delta) {
				dispatch::refresh(cx, id);
			}
		}
		// Or a bottom panel's.
		let in_y = y <= 0x2bc && y >= 0x28a;
		let (first, middle, end) = if left {
			(0x86, 0x13e, 0x1e6)
		} else {
			(0x24c, 0x304, 0x3ac)
		};
		let panel = 2 * side;
		let s = screen_mut(cx, id);
		let changed = if x >= first && x <= middle && in_y {
			let limit = s.capture_ranges[panel];
			wheel_value(&mut s.panel_columns[panel], limit, delta)
		} else if x >= middle && x <= end && in_y {
			let limit = s.capture_ranges[panel + 1];
			wheel_value(&mut s.panel_columns[panel + 1], limit, delta)
		} else {
			false
		};
		if changed {
			dispatch::refresh(cx, id);
		}
	}

	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c (0x0056fbc0): the
	/// word box's, the tabs lit, the player chooser lit, the leaders'
	/// panel's cursor, and the unit or city under the pointer kept, with
	/// their sounds.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let (x, y) = (a0 as i32, a1 as i32);
		// What the region and the hit test leave, where the original's frame
		// has them.
		let mut unit_at: Option<UnitRef>;
		let mut city_at: Option<CityRef>;
		let mut region_found = 0u32;
		let refresh = |cx: &mut UiCx<'_>| {
			dispatch::refresh(cx, id);
		};
		let pointer_cursor = |cx: &mut UiCx<'_>| {
			if cx.gs.game.preferences & 0x80000 != 0 && screen(cx, id).map_cursor == 0 {
				const city_cursor_index: usize = 13;
				let (sprite, hot_x, hot_y) = (
					cx.ui.cursor_sprites[city_cursor_index],
					cx.ui.cursor_hot_x[city_cursor_index],
					cx.ui.cursor_hot_y[city_cursor_index],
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
			cx.ui.windows.part_mut::<Advisor>(id).mouse_away = -1;
			if screen(cx, id).highlighted_tab != which {
				screen_mut(cx, id).highlighted_tab = which;
				refresh(cx);
			}
		};
		Advisor::word_box_move(cx, id, x, y);
		screen_mut(cx, id).pointed_tab = -1;
		// The original leaves the unit and the city at 0 before its calls.
		unit_at = None;
		city_at = None;
		let hit = region_at(cx, id, x, y, &mut region_found);
		// The original reads its local even where the map found no region
		// and left it unset; use -1 instead.
		let region = if hit { region_found as i32 } else { -1 };
		let area = |cx: &UiCx<'_>| cx.ui.windows.part::<Advisor>(id).mouse_away;
		let set_area = |cx: &mut UiCx<'_>, v: i32| {
			cx.ui.windows.part_mut::<Advisor>(id).mouse_away = v;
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
					if screen(cx, id).chooser_pointed_at != 0 {
						feedback(cx, str_mouseoverleft.get());
					}
					return;
				}
				6 => {
					pointer_cursor(cx);
					if area(cx) == 1 {
						return;
					}
					set_area(cx, 1);
					feedback(cx, str_mouseoverleftright.get());
					return;
				}
				7 => {
					pointer_cursor(cx);
					if area(cx) == 2 {
						return;
					}
					set_area(cx, 2);
					feedback(cx, str_mouseoverleft.get());
					return;
				}
				_ => {}
			}
		}
		let (pointed, lit) = {
			let s = screen(cx, id);
			(s.pointed_tab, s.highlighted_tab)
		};
		if pointed != lit {
			screen_mut(cx, id).highlighted_tab = pointed;
			refresh(cx);
			if pointed != -1 {
				feedback(cx, str_mouseoverleft.get());
			}
		}
		let over = screen(cx, id).chooser_highlighted != 0;
		screen_mut(cx, id).chooser_pointed_at = 0;
		if over {
			screen_mut(cx, id).chooser_highlighted = 0;
			refresh(cx);
			if screen(cx, id).chooser_pointed_at != 0 {
				feedback(cx, str_mouseoverleft.get());
			}
		}
		if region != 6 && region != 7 && screen(cx, id).map_cursor != 0 {
			Window::set_cursor(cx, id, 0x7f00);
			screen_mut(cx, id).map_cursor = 0;
		}
		MilitaryAdvisor::hit(cx, id, x, y, &mut unit_at, &mut city_at);
		let (unit, city) = (unit_at, city_at);
		let (hovered_unit, hovered_city) = {
			let s = screen(cx, id);
			(s.hovered_unit, s.hovered_city)
		};
		if hovered_unit != unit || hovered_city != city {
			let who = match (unit, city) {
				(Some(u), _) => cx.gs.units[u].owner,
				(None, Some(c)) => i32::from(cx.gs.cities[c].owner),
				(None, None) => -1,
			};
			if unit.is_some() || city.is_some() {
				let name = if who == screen_player(cx) {
					str_mouseoverleftright.get()
				} else {
					str_mouseoverright.get()
				};
				feedback(cx, name);
				set_area(cx, -1);
			}
			let s = screen_mut(cx, id);
			s.hovered_unit = unit;
			s.hovered_city = city;
			refresh(cx);
		}
		let form = advisors(cx);
		AdvisorsForm::hover_tabs(cx, form, x, y);
	}

	/// The player chooser's menu (0x00570e20): each other player in the
	/// game that the player has met (or any, outside a network game with
	/// the debug bits' 4); the one chosen shown.
	pub fn choose_player(cx: &mut UiCx<'_>, id: WindowId) {
		let saved = screen(cx, id).unknown_28d38;
		let across = (cx.gs.scenario.screen_width - 0x400) / 2;
		let down = (cx.gs.scenario.screen_height - 0x300) / 2;
		frame_menu(cx, |cx, menu| {
			screen_mut(cx, id).unknown_28d38 = 4;
			dispatch::refresh(cx, id);
			ContextMenu::create_menu(cx, menu, None);
			let mut count = 0;
			for p in 1..32 {
				let me = screen_player(cx);
				let in_game = cx.gs.game.player_bits
					& (1u32 << (player(cx.gs, p as u32).id as u32 & 31))
					!= 0;
				if !in_game || p == me {
					continue;
				}
				if player(cx.gs, me as u32).contact[p as usize] & 1 == 0 {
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
				text_clear(cx);
				let text = label(cx, id, 2);
				text_add(cx, &text);
				text_add(cx, str_space.get());
				text_add(cx, str_colon_short.get());
				text_add(cx, str_space.get());
				let name = Player::civ_formal_name(&mut cx.rules(), p);
				text_add(cx, &name);
				let text = temp(cx);
				ContextMenu::add_item(cx, menu, p, Some(&text), false, None);
				count += 1;
			}
			if count != 0 {
				let chooser = screen(cx, id).chooser_box;
				let x = (chooser.right as u32).wrapping_add(across as u32) as i32;
				let y = (chooser.top as u32).wrapping_add(down as u32) as i32;
				ContextMenu::run_at(cx, menu, x, y, None);
				if chosen_value(cx, menu) >= 0 {
					screen_mut(cx, id).shown_player = chosen_value(cx, menu);
				}
			}
			screen_mut(cx, id).unknown_28d38 = saved;
		});
	}

	/// A unit's menu (0x005711c0): for the player's own unit outside an
	/// army, its strengths and moves (activating it), disband, fortify and
	/// upgrade; its type's Civilopedia entry; and the chosen command done.
	pub fn unit_menu(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, unit: Option<UnitRef>) {
		// The menu and its place, where the original's frame has them.
		let (mut at_x, mut at_y) = (x, y);
		frame_menu(cx, |cx, menu| {
			ContextMenu::create_menu(cx, menu, None);
			if let Some(u) = unit {
				let can = |cx: &mut UiCx<'_>, command: u32| {
					Unit::can_perform_command(&mut cx.rules(), u, command)
				};
				let r#type = cx.gs.units[u].r#type;
				let type_name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
				let me = screen_player(cx);
				if cx.gs.units[u].owner == me && Unit::containing_army(cx.gs, u).is_none() {
					text_clear(cx);
					// The activation's label (Labels 0x400 or 0x3fc), empty
					// where the labels have none.
					let state = cx.gs.units[u].state;
					let activate = label_at(cx, if state == 1 { 0x400 } else { 0x3fc });
					text_add(cx, &activate);
					text_add(cx, str_space.get());
					let name = if cx.gs.units[u].name[0] != 0 {
						cx.gs.units[u].name.view().to_vec()
					} else {
						type_name.clone()
					};
					text_add(cx, &name);
					text_add(cx, str_space.get());
					text_add(cx, str_space.get());
					text_add_number(cx, Unit::attack_strength(cx.gs, u));
					let bombard = scenario::unit_type(cx.gs, r#type).bombard_strength;
					if bombard > 0 {
						text_add(cx, str_open_paren.get());
						text_add_number(cx, bombard);
						text_add(cx, str_close_paren.get());
					}
					text_add(cx, str_dot.get());
					text_add_number(cx, Unit::defence_strength(cx.gs, u));
					text_add(cx, str_dot.get());
					let rate = cx.gs.scenario.rules.road_movement_rate;
					let used = cx.gs.units[u].moves_used;
					let max = Unit::max_move_points(cx.gs, u);
					let left = clamp_int(max - used, 0, 0x270f);
					if rate == 0 {
						divide_error("MilitaryAdvisor::unit_menu");
					}
					text_add_number(cx, (left + rate - 1) / rate);
					text_add(cx, str_slash.get());
					let rate2 = cx.gs.scenario.rules.road_movement_rate;
					let most = Unit::max_move_points(cx.gs, u);
					if rate2 == 0 {
						divide_error("MilitaryAdvisor::unit_menu");
					}
					text_add_number(cx, most / rate2);
					let text = temp(cx);
					ContextMenu::add_item(cx, menu, 0, Some(&text), false, None);
					if can(cx, 8) {
						let text = label(cx, id, 15);
						ContextMenu::add_item(cx, menu, 2, Some(&text), false, None);
					}
					if cx.gs.units[u].state != 1 && can(cx, 4) {
						let text = label(cx, id, 16);
						ContextMenu::add_item(cx, menu, 1, Some(&text), false, None);
					}
					if can(cx, 0x10000100) {
						text_clear(cx);
						let text = label(cx, id, 17);
						text_add(cx, &text);
						text_add(cx, str_space.get());
						let upgrade = Unit::upgrade_type(cx.gs, u) as u32 as i32;
						let name = scenario::unit_type(cx.gs, upgrade).name.view().to_vec();
						text_add(cx, &name);
						text_add(cx, str_space.get());
						let text = label(cx, id, 18);
						text_add(cx, &text);
						let cost = Unit::upgrade_cost(cx.gs, u);
						text_add_number(cx, cost);
						text_add(cx, str_space.get());
						let text = label(cx, id, 19);
						text_add(cx, &text);
						let text = label(cx, id, 20);
						text_add(cx, &text);
						let text = temp(cx);
						ContextMenu::add_item(cx, menu, 3, Some(&text), false, None);
					}
				}
				text_clear(cx);
				let text = label(cx, id, 31);
				text_add(cx, &text);
				text_add(cx, str_space.get());
				let r#type = cx.gs.units[u].r#type;
				let name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
				text_add(cx, &name);
				let text = temp(cx);
				ContextMenu::add_item(cx, menu, 8, Some(&text), false, None);
			}
			Window::to_screen(cx, id, &mut at_x, &mut at_y);
			ContextMenu::run_at(cx, menu, at_x, at_y, None);
			let action = chosen_value(cx, menu);
			let Some(unit) = unit else {
				return;
			};
			let mp = |cx: &UiCx<'_>| is_multiplayer(cx.gs);
			let send = |cx: &mut UiCx<'_>, command: u32| {
				let unit_id = cx.gs.units[unit].id;
				crate::net::senders::send_unit_command(cx, unit_id, command);
			};
			match action {
				0 => {
					close_advisors(cx);
					if mp(cx) {
						cx.ui.unit_wake(cx.gs, cx.es, unit);
					} else {
						Unit::select(&mut cx.rules(), unit);
						center_on(cx, unit);
					}
				}
				1 => {
					if mp(cx) {
						send(cx, 4);
					} else {
						Unit::set_state(&mut cx.rules(), unit, 1);
						dispatch::refresh(cx, id);
					}
				}
				2 => {
					let main = cx.ui.main_screen.id;
					if MainScreen::confirm_disband(cx, main, unit) != 0 {
						if mp(cx) {
							send(cx, 8);
							reset_lists(cx, id);
						} else {
							Unit::disband(&mut cx.rules(), unit);
							reset_lists(cx, id);
							dispatch::refresh(cx, id);
						}
					}
				}
				3 => {
					if mp(cx) {
						send(cx, 0x10000100);
						reset_lists(cx, id);
					} else {
						Unit::upgrade(&mut cx.rules(), unit, false);
						reset_lists(cx, id);
						dispatch::refresh(cx, id);
					}
				}
				8 => {
					let civilopedia = cx.ui.civilopedia.id;
					if Unit::has_ability(cx.gs, unit, 0x13) {
						Civilopedia::open_entry(cx, civilopedia, str_gcon_leaders.get(), 1);
					} else {
						let r#type = cx.gs.units[unit].r#type;
						let link = Civilopedia::linked_entry(cx.ui, civilopedia, r#type, 9);
						Civilopedia::show_entry(cx, civilopedia, link, 1);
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
		// The hit's unit and city, where the original's frame has them, and
		// the region in `y`'s slot, which it pops.
		let mut region_found = y as u32;
		let mut unit_at: Option<UnitRef> = None;
		let mut city_at: Option<CityRef> = None;
		MilitaryAdvisor::hit(cx, id, x, y, &mut unit_at, &mut city_at);
		if region_at(cx, id, x, y, &mut region_found) {
			let region = region_found as i32;
			let civilopedia = cx.ui.civilopedia.id;
			if region == 6 {
				let me = screen_player(cx);
				let government = player(cx.gs, me as u32).government;
				let link = Civilopedia::linked_entry(cx.ui, civilopedia, government, 4);
				Civilopedia::show_entry(cx, civilopedia, link, 1);
			} else if region == 7 && unit_at.is_none() {
				Civilopedia::open_entry(cx, civilopedia, str_gcon_leaders.get(), 1);
			}
		}
		if unit_at.is_some() {
			MilitaryAdvisor::unit_menu(cx, id, x, y, unit_at);
		} else if let Some(city) = city_at
			&& i32::from(cx.gs.cities[city].owner) == screen_player(cx)
		{
			let main = cx.ui.main_screen.id;
			MainScreen::production_menu(cx, main, city, x, y);
		}
	}

	/// A left click (0x00571d00): the word box's; on the leaders' panel the
	/// map centred on each of the player's leaders; a tab or the player
	/// chooser; else the unit's place on the map, or the player's city's
	/// s.
	pub fn left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let mut region_found = y as u32;
		let mut unit_at: Option<UnitRef> = None;
		let mut city_at: Option<CityRef> = None;
		Advisor::word_box_click(cx, id, x, y);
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
			dispatch::refresh(cx, id);
		};
		if region_at(cx, id, x, y, &mut region_found) {
			match region_found {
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
					let s = screen_mut(cx, id);
					s.first_city_row[1] = 0;
					s.first_type_row[1] = 0;
					for k in 0..6 {
						let bar = screen(cx, id).row_bars[1][k].id;
						dispatch::close(cx, bar);
						let s = screen_mut(cx, id);
						s.row_columns[1][k] = 0;
						s.row_columns[3][k] = 0;
					}
					hide_list_bars(cx, id);
					dispatch::refresh(cx, id);
				}
				_ => {}
			}
			return;
		}
		MilitaryAdvisor::hit(cx, id, x, y, &mut unit_at, &mut city_at);
		if let Some(unit) = unit_at {
			let owner = cx.gs.units[unit].owner;
			if owner == screen_player(cx) || debug_bit(cx, 8) || has_military_map(cx, owner) {
				close_advisors(cx);
				center_on(cx, unit);
				return;
			}
		}
		if let Some(city) = city_at
			&& i32::from(cx.gs.cities[city].owner) == screen_player(cx)
		{
			dispatch::close(cx, id);
			City::zoom_to(&mut cx.rules(), city, 0x72);
		}
	}

	/// `void advisor_screen_made()`, slot 0x184 (the screen's making): its
	/// state cleared, its rectangles, regions and rows placed, its bars and
	/// close button made.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		let s = screen_mut(cx, id);
		s.leader_count = 0;
		s.first_leader = None;
		rows_reset(cx, id, false);
		rows_reset(cx, id, true);
		let s = screen_mut(cx, id);
		s.unknown_34b0 = 0;
		s.map_cursor = 0;
		s.closing = 0;
		let base = &mut s.advisor;
		base.said_at = 0;
		base.faded_at = 0;
		base.fade = 0;
		base.fading = 0;
		s.sounded_unit = None;
		s.sounded_city = None;
		s.pointed_tab = -1;
		s.highlighted_tab = -1;
		s.advisor.mouse_away = -1;
		let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		let s = screen_mut(cx, id);
		s.screen_left = (width - 0x400) / 2;
		s.panel_row_limits = [0; 4];
		s.capture_ranges = [0; 4];
		s.screen_top = (height - 0x300) / 2;
		scroll_bar_defaults_small(cx);
		screen_mut(cx, id).row_ranges = [[0; 6]; 2];
		let font = get_font(cx, 0xa);
		let s = screen_mut(cx, id);
		s.caption_font = font;
		let set_rect = |rect: &mut UiRect, l: i32, t: i32, r: i32, b: i32| {
			rect.left = l;
			rect.top = t;
			rect.right = r;
			rect.bottom = b;
		};
		set_rect(&mut s.leader_controls[0], 0x184, 0x5c, 0x21a, 0x8a);
		set_rect(&mut s.leader_controls[1], 0x184, 0x8e, 0x21a, 0xbc);
		set_rect(&mut s.leader_controls[2], 0x224, 0x6e, 0x320, 0xd0);
		set_rect(&mut s.our_heading, 0x4f, 0xf9, 0x211, 0x121);
		set_rect(&mut s.shown_heading, 0x230, 0xf9, 0x3bb, 0x121);
		set_rect(&mut s.tabs[0], 0x9d, 0x141, 0xb5, 0x14d);
		set_rect(&mut s.tabs[1], 0xc2, 0x141, 0xda, 0x14d);
		set_rect(&mut s.tabs[2], 0x25a, 0x141, 0x272, 0x14d);
		set_rect(&mut s.tabs[3], 0x27f, 0x141, 0x297, 0x14d);
		set_rect(&mut s.unknown_10008, 0x29a, 0, 0x42a, 0x7d);
		set_rect(&mut s.leaders_panel, 0x26e, 0x90, 0x322, 0xc5);
		set_rect(&mut s.leader_controls[3], 0x238, 0x104, 0x244, 0x11c);
		set_rect(&mut s.chooser_box, 0x24c, 0x104, 0x260, 0x118);
		set_rect(&mut s.capture_panels[0], 0x9c, 0x2a9, 0x136, 0x2c9);
		set_rect(&mut s.capture_panels[1], 0x154, 0x2a9, 0x1ac, 0x2c9);
		set_rect(&mut s.capture_panels[2], 0x262, 0x2a9, 0x2fc, 0x2c9);
		set_rect(&mut s.capture_panels[3], 0x31a, 0x2a9, 0x372, 0x2c9);
		let regions = [
			s.tabs[0],
			s.tabs[1],
			s.tabs[2],
			s.tabs[3],
			s.shown_heading,
			s.leader_controls[0],
			s.leader_controls[1],
			s.leader_controls[2],
		];
		for (k, rect) in regions.iter().enumerate() {
			let map = &mut cx.ui.windows.part_mut::<MilitaryAdvisor>(id).hit_regions;
			region_map_add(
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
		let s = screen_mut(cx, id);
		for k in 0..6 {
			let top = 0x165 + 0x2d * k as i32;
			let bottom = top + 0x2d;
			set_rect(&mut s.our_hit_rows[k], 0x67, top, 0x211, bottom);
			set_rect(&mut s.our_city_names[k], 0x67, top, 0xb7, bottom);
			set_rect(&mut s.our_unit_rows[k], 0xb7, top, 0x211, bottom);
			set_rect(&mut s.shown_hit_rows[k], 0x225, top, 0x3b0, bottom);
			set_rect(&mut s.shown_city_names[k], 0x22c, top, 0x27c, bottom);
			set_rect(&mut s.shown_unit_rows[k], 0x27c, top, 0x3b0, bottom);
		}
		reset_row_scrolls(cx, id);
		let s = screen_mut(cx, id);
		s.shown_player = -1;
		s.hovered_unit = None;
		s.hovered_city = None;
		MilitaryAdvisor::lay_out_rows(cx, id);
		let advisors_form = advisors(cx);
		let s = screen_mut(cx, id);
		s.first_type_row = [0; 2];
		s.type_row_count = [0; 2];
		s.first_city_row = [0; 2];
		s.city_row_count = [0; 2];
		s.panel_columns = [0; 4];
		s.our_cities = 1;
		s.shown_cities = 0;
		s.map_view = Some(advisors_form);
		s.chooser_pointed_at = 0;
		s.chooser_highlighted = 0;
		let make_bar =
			|cx: &mut UiCx<'_>, bar: WindowId, x: i32, y: i32, w: i32, h: i32, bar_id: i32| {
				ScrollBar::create(cx, bar, x, y, w, h, Some(id), bar_id, 0);
			};
		let list_bar = cx.ui.list_bar_sprite;
		for k in 0..6 {
			let (bar, other, ours, theirs) = {
				let s = screen(cx, id);
				(
					s.row_bars[0][k].id,
					s.row_bars[1][k].id,
					(s.our_type_scrolls[k], s.our_city_scrolls[k]),
					(s.shown_type_scrolls[k], s.shown_city_scrolls[k]),
				)
			};
			let x = ours.0[0];
			make_bar(cx, bar, x, ours.0[1] - 2, ours.1[0] - x, 0xa, k as i32 + 4);
			cx.ui.windows.part_mut::<ScrollBar>(bar).colors[1] = Some(list_bar);
			dispatch::close(cx, bar);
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
			dispatch::close(cx, other);
		}
		for k in 0..4 {
			let (bar, edge) = {
				let s = screen(cx, id);
				let edge = if k % 2 != 0 {
					s.right_list_edge
				} else {
					s.left_list_edge
				};
				(s.page_bars[k].id, edge)
			};
			make_bar(cx, bar, edge.left, edge.top, 0xa, 0x11e, k as i32);
		}
		const capture_x: [i32; 4] = [0x94, 0x14c, 0x25a, 0x312];
		const capture_width: [i32; 4] = [0x9e, 0x8c, 0x9e, 0x8c];
		for k in 0..4 {
			let bar = screen(cx, id).capture_bars[k].id;
			make_bar(
				cx,
				bar,
				capture_x[k],
				0x2da,
				capture_width[k],
				0xa,
				k as i32 + 0x14,
			);
			cx.ui.windows.part_mut::<ScrollBar>(bar).colors[1] = Some(list_bar);
		}
		let button = screen(cx, id).close_button.id;
		Button::create_button(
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
		for k in 0..3 {
			cx.ui.windows.part_mut::<Button>(button).images[k] = Some(images[k]);
		}
		text_clear(cx);
		// "Exit" (Labels 0x6f0), empty where the labels have none, as the
		// unit menu's activation is.
		let exit = label_at(cx, 0x6f0);
		text_add(cx, &exit);
		let text = temp(cx);
		Button::set_tooltip(cx, button, Some(&text));
		dispatch::close(cx, button);
	}
}
