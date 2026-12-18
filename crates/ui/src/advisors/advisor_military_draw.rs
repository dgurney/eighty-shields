//! The military advisor's panels: its maintenance, tabs, titles and
//! leaders, its map, and its rows by city.

use civ3_base::text::cstr;
use civ3_engine::graphics::drawing_helpers::color_from_rgb;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_game::city::{City, CityOrder, CityRef};
use civ3_game::game::{Game, clamp_int};
use civ3_game::map::map::minimap_place;
use civ3_game::player::Leader;
use civ3_game::state::{player, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_military_text::{
	debug_bit, draw_text_rect, fit_text, give_owner_palette, style_chosen, style_gold, style_green,
	style_lit, style_red, unit_icon,
};
use crate::advisor_text::{
	self, draw_temp_at, set_font, style_black, temp, temp_append, temp_append_int, temp_clear,
};
use crate::advisors::advisor_base::{advisors, screen_player};
use crate::advisors::advisor_military::{military_draw_text_in, screen, screen_mut};
use crate::city::city_draw::city_draw_garrisoned_units;
use crate::controls::button_input::draw_sprite;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{jgl_surface_of, surface_width};
use crate::map_view::MiniMap;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

/// A label of the screen's (`labels()[k]`).
pub(crate) fn label(cx: &UiCx<'_>, id: WindowId, k: usize) -> Vec<u8> {
	screen(cx, id).label(k).view().to_vec()
}

/// The form's surface's colour of a clear, 0xff without its jgl surface.
pub(crate) fn clear_colour(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match jgl_surface_of(cx, SurfaceAt::Form(id)) {
		Some(own) => cx.es.jgl_state.surfaces[own].clear_colour(),
		None => 0xff,
	}
}

/// The unit, where its handle still names one: none for a unit the game has
/// ended since the screen kept it.
pub(crate) fn live_unit(cx: &UiCx<'_>, unit: Option<UnitRef>) -> Option<UnitRef> {
	unit.filter(|&u| cx.gs.units.get(u).is_some())
}

/// The city, where its handle still names one (as `live_unit`).
pub(crate) fn live_city(cx: &UiCx<'_>, city: Option<CityRef>) -> Option<CityRef> {
	city.filter(|&c| cx.gs.cities.get(c).is_some())
}

/// Whether the screen's player has the other's military map.
pub(crate) fn has_military_map(cx: &UiCx<'_>, other: i32) -> bool {
	let me = screen_player(cx);
	player(cx.gs, me as u32).contact[other as usize] & Leader::MILITARY_MAP != 0
}

/// `text` drawn in a rectangle of the screen's, which the drawing is given
/// and may change (`draw_text_rect` on `&screen->rect`).
fn draw_in_field(
	cx: &mut UiCx<'_>,
	id: WindowId,
	font: Option<civ3_engine::drawing::FontRef>,
	field: impl Fn(&mut MilitaryAdvisor) -> &mut UiRect,
) {
	let mut rect = *field(screen_mut(cx, id));
	draw_text_rect(cx, SurfaceAt::Form(id), font, &mut rect);
	*field(screen_mut(cx, id)) = rect;
}

/// "<label> <civilization> - <government>" of a player.
fn text_of_player(cx: &mut UiCx<'_>, id: WindowId, player_slot: i32) {
	use crate::source_literals::STR_HYPHEN;
	use civ3_base::literals::source::STR_SPACE;
	let first = label(cx, id, 0);
	temp_append(cx, &first);
	temp_append(cx, STR_SPACE.get());
	let name = Leader::civ_formal_name(&mut cx.rules(), player_slot);
	temp_append(cx, &name);
	temp_append(cx, STR_SPACE.get());
	temp_append(cx, STR_HYPHEN);
	temp_append(cx, STR_SPACE.get());
	let government = player(cx.gs, player_slot as u32).government;
	let name = scenario::government(cx.gs, government).name.view().to_vec();
	temp_append(cx, &name);
}

impl MilitaryAdvisor {
	/// The units' maintenance (0x0056e830): those the player pays for, the
	/// free ones and the gold they cost.
	pub fn draw_money_stats(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let font = advisor_text::font(cx, 0xe);
		let centered = |cx: &mut UiCx<'_>, x: u32, y: u32, w: u32| {
			let text = temp(cx);
			let length = cstr::len(&text) as u32 as i32;
			Buffer::draw_text_centered_in(cx, surface, font, &text, x, y, w, length);
		};
		let me = screen_player(cx);
		style_gold(cx, surface);
		temp_clear(cx);
		let text = label(cx, id, 21);
		temp_append(cx, &text);
		draw_temp_at(cx, surface, font, 0x1ab, 0x60);
		temp_clear(cx);
		let units = player(cx.gs, me as u32).unit_count;
		let free = Leader::maintenance_free_units(cx.gs, me);
		temp_append_int(cx, units - free);
		centered(cx, 0x1ab, 0x73, 0x44);
		temp_clear(cx);
		let text = label(cx, id, 22);
		temp_append(cx, &text);
		style_green(cx, surface);
		draw_temp_at(cx, surface, font, 0x1a0, 0x92);
		temp_clear(cx);
		let government = player(cx.gs, me as u32).government;
		let count = Leader::units_supported_for_free(cx.gs, me, government);
		temp_append_int(cx, count);
		centered(cx, 0x191, 0xa6, 0x78);
		temp_clear(cx);
		style_red(cx, surface);
		let text = label(cx, id, 23);
		temp_append(cx, &text);
		draw_temp_at(cx, surface, font, 0x190, 0xc4);
		temp_clear(cx);
		let government = player(cx.gs, me as u32).government;
		let cost = Leader::unit_support_cost(cx.gs, me, government);
		temp_append_int(cx, cost);
		temp_append(cx, civ3_base::literals::source::STR_SPACE.get());
		let text = label(cx, id, 14);
		temp_append(cx, &text);
		centered(cx, 0x18c, 0xd7, 0x82);
		temp_clear(cx);
	}

	/// The lists' tabs (0x0056ec30): by city or by unit type, each side's
	/// chosen one lit, the one under the pointer lighter.
	pub fn draw_view_select(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let font = advisor_text::font(cx, 0xc);
		let by_city = |cx: &UiCx<'_>| screen(cx, id).our_cities != 0;
		let theirs_by_city = |cx: &UiCx<'_>| screen(cx, id).shown_cities != 0;
		let tab_rect = |cx: &UiCx<'_>, k: usize| screen(cx, id).tabs[k];
		let in_rect = |cx: &mut UiCx<'_>, k: usize| {
			draw_in_field(cx, id, font, |s| &mut s.tabs[k]);
		};
		// A tab's colour: the one chosen, the one the pointer is on, or black.
		let tab = |cx: &mut UiCx<'_>, chosen: bool, which: i32| {
			if chosen {
				style_chosen(cx, surface);
			} else if screen(cx, id).pointed_tab == which {
				style_lit(cx, surface);
			} else {
				style_black(cx, surface);
			}
		};
		temp_clear(cx);
		style_black(cx, surface);
		let text = label(cx, id, 5);
		temp_append(cx, &text);
		let (t0, t2) = (tab_rect(cx, 0), tab_rect(cx, 2));
		draw_temp_at(cx, surface, font, t0.left.wrapping_sub(0x32), t0.top + 2);
		draw_temp_at(cx, surface, font, t2.left.wrapping_sub(0x32), t2.top + 2);
		temp_clear(cx);
		let chosen = by_city(cx);
		tab(cx, chosen, 0);
		let text = label(cx, id, 6);
		temp_append(cx, &text);
		in_rect(cx, 0);
		let chosen = theirs_by_city(cx);
		tab(cx, chosen, 2);
		in_rect(cx, 2);
		temp_clear(cx);
		style_black(cx, surface);
		let text = label(cx, id, 8);
		temp_append(cx, &text);
		let (t0, t2) = (tab_rect(cx, 0), tab_rect(cx, 2));
		draw_temp_at(cx, surface, font, t2.right + 2, t2.top + 2);
		draw_temp_at(cx, surface, font, t0.right + 2, t0.top + 2);
		temp_clear(cx);
		let chosen = !by_city(cx);
		tab(cx, chosen, 1);
		let text = label(cx, id, 7);
		temp_append(cx, &text);
		in_rect(cx, 1);
		let chosen = !theirs_by_city(cx);
		tab(cx, chosen, 3);
		let text = temp(cx);
		let mut rect = tab_rect(cx, 3);
		military_draw_text_in(cx, surface, font, Some(&text), &mut rect);
		screen_mut(cx, id).tabs[3] = rect;
		advisor_text::style(cx, surface, color_from_rgb(0, 0, 0));
	}

	/// The title, the two players' headings, and the war or peace between
	/// them (0x0056f0a0).
	pub fn draw_titles(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let font = advisor_text::font(cx, 0x18);
		set_font(cx, surface, font);
		style_black(cx, surface);
		temp_clear(cx);
		let text = label(cx, id, 24);
		temp_append(cx, &text);
		// The title's rectangle, where the original's frame has it.
		let mut rect = UiRect {
			left: 0xf7,
			top: 0x15,
			right: 0x309,
			bottom: 0x2f,
		};
		text_spread(cx.es.temp_str.data_mut(), 0x20, 2);
		let back = SurfaceAt::Form(advisors(cx));
		let width = surface_width(cx, back);
		cx.with_surfaces(back, surface, |calls, back, onto| {
			back.copy_same_area(calls.es(), Some(onto), 0, 0x15, width, 0x2f - 0x15)
		});
		let text = temp(cx);
		Buffer::draw_text_in_rect(
			cx,
			surface,
			&text,
			&mut rect,
			cstr::len(&text) as u32 as i32,
		);
		let font = advisor_text::font(cx, 0x10);
		temp_clear(cx);
		let me = screen_player(cx);
		text_of_player(cx, id, me);
		draw_in_field(cx, id, font, |s| &mut s.our_heading);
		advisor_text::font(cx, 0x10);
		style_black(cx, surface);
		temp_clear(cx);
		if screen(cx, id).chooser_pointed_at != 0 {
			style_lit(cx, surface);
		}
		let font = advisor_text::font(cx, 0x10);
		temp_clear(cx);
		let shown = screen(cx, id).shown_player;
		if shown <= 0 {
			let text = label(cx, id, 9);
			temp_append(cx, &text);
			draw_in_field(cx, id, font, |s| &mut s.shown_heading);
		} else {
			text_of_player(cx, id, shown);
			draw_in_field(cx, id, font, |s| &mut s.shown_heading);
			temp_clear(cx);
			let small = advisor_text::font(cx, 0xc);
			let me = screen_player(cx);
			let war = player(cx.gs, me as u32).at_war[shown as usize] != 0;
			if war {
				style_red(cx, surface);
			} else {
				style_green(cx, surface);
			}
			let text = label(cx, id, if war { 3 } else { 4 });
			temp_append(cx, &text);
			draw_temp_at(cx, surface, small, 0x356, 0x12a);
			temp_clear(cx);
		}
		style_black(cx, surface);
	}

	/// The leaders' panel (0x0056f6b0): its heading, then the first of the
	/// player's leaders (counting them anew where the one kept is none of
	/// them), its picture and its name.
	pub fn draw_leader_info(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		// The palette and the name's rectangle, where the original's frame
		// has them.
		let mut palette = [0u8; 0x300];
		let font = advisor_text::font(cx, 0xe);
		temp_clear(cx);
		let text = label(cx, id, 25);
		temp_append(cx, &text);
		draw_temp_at(cx, surface, font, 0x268, 0x72);
		let leading = |cx: &UiCx<'_>, unit: UnitRef| {
			Unit::is_leader(cx.gs, unit) && cx.gs.units[unit].owner == screen_player(cx)
		};
		let mut n = 0;
		let first = live_unit(cx, screen(cx, id).first_leader);
		if let Some(first) = first
			&& leading(cx, first)
		{
			n = screen(cx, id).leader_count;
		} else {
			let screen = screen_mut(cx, id);
			screen.leader_count = 0;
			screen.first_leader = None;
			let mut unit_id = 0;
			while unit_id <= cx.gs.unit_list.last {
				if let Some(unit) = cx.gs.unit_list.object(unit_id)
					&& leading(cx, unit)
				{
					let screen = screen_mut(cx, id);
					if screen.first_leader.is_none() {
						screen.first_leader = Some(unit);
					}
					n += 1;
				}
				unit_id += 1;
			}
			screen_mut(cx, id).leader_count = n;
		}
		let panel = screen(cx, id).leaders_panel;
		let room = panel.right - panel.left;
		if n > 1 && n * 0x20 > room {
			clamp_int((room - 0x20) / (n - 1), 1, 0x20);
		}
		let Some(unit) = live_unit(cx, screen(cx, id).first_leader) else {
			return;
		};
		let me = screen_player(cx);
		if cx.gs.units[unit].owner != me {
			return;
		}
		let (r#type, owner) = (cx.gs.units[unit].r#type, cx.gs.units[unit].owner);
		let icon = unit_icon(cx, r#type, owner);
		give_owner_palette(cx, me, icon, &mut palette);
		if let Some(icon) = icon {
			draw_sprite(cx, icon, surface, 0x290, 0x91);
		}
		let font = advisor_text::font(cx, 0xc);
		set_font(cx, surface, font);
		temp_clear(cx);
		let name = if cx.gs.units[unit].name[0] != 0 {
			cx.gs.units[unit].name.view().to_vec()
		} else {
			scenario::unit_type(cx.gs, r#type).name.view().to_vec()
		};
		temp_append(cx, &name);
		let mut rect = UiRect {
			left: 0x24b,
			top: 0xba,
			right: 0x2f1,
			bottom: 0xce,
		};
		let text = temp(cx);
		Buffer::draw_text_in_rect(
			cx,
			surface,
			&text,
			&mut rect,
			cstr::len(&text) as u32 as i32,
		);
	}

	/// A button of the screen pressed (0x0056f970): the last bar is its
	/// window's business; a row's arrows scroll its row, the lists' arrows
	/// turn their pages.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0x17 {
			if let Some(parent) = cx.ui.windows.window(id).parent {
				dispatch::on_button_clicked(cx, parent, 0);
			}
			return;
		}
		let up = |column: &mut i32| *column = (*column as u32).wrapping_add(1) as i32;
		let down = |column: &mut i32| {
			if *column > 0 {
				*column -= 1;
			}
		};
		let screen = screen_mut(cx, id);
		let (mine, theirs) = (screen.our_cities != 0, screen.shown_cities != 0);
		if button < 0x18 {
			let row = (button / 6) as u32 as usize;
			match button % 4 {
				0 => up(&mut screen.row_columns[if mine { 0 } else { 2 }][row]),
				1 => up(&mut screen.row_columns[if theirs { 1 } else { 3 }][row]),
				2 => down(&mut screen.row_columns[if mine { 0 } else { 2 }][row]),
				3 => down(&mut screen.row_columns[if theirs { 1 } else { 3 }][row]),
				_ => {}
			}
		} else {
			match button {
				0x18 => down(if mine {
					&mut screen.first_city_row[0]
				} else {
					&mut screen.first_type_row[0]
				}),
				0x19 => up(if mine {
					&mut screen.first_city_row[0]
				} else {
					&mut screen.first_type_row[0]
				}),
				0x1a => down(if theirs {
					&mut screen.first_city_row[1]
				} else {
					&mut screen.first_type_row[1]
				}),
				0x1b => up(if theirs {
					&mut screen.first_city_row[1]
				} else {
					&mut screen.first_type_row[1]
				}),
				_ => {}
			}
		}
		dispatch::redraw(cx, id);
	}

	/// The advisors' map drawn in its box (0x00570010), the lines across
	/// the tile at (x, y) where one is given, and the box redrawn where
	/// asked.
	pub fn draw_minimap(cx: &mut UiCx<'_>, id: WindowId, redraw: bool, x: i32, y: i32) {
		// The rectangle and the tile's place on the map, where the
		// original's frame has them.
		let holder = screen(cx, id)
			.minimap
			.expect("the military advisor's map is the advisors' from its making");
		let surface = SurfaceAt::Form(id);
		let (mut left, mut top) = (0x50, 0x5a);
		let (fit, drawn, width, height, box_width, box_height) = {
			let map = MiniMap::of(cx.ui, holder);
			(
				map.aspect,
				map.drawn.0,
				map.width,
				map.height,
				map.box_width,
				map.box_height,
			)
		};
		if fit > 1 {
			top = (box_height - height) / 2 + 0x5a;
		} else if fit < 1 {
			left = (box_width - width) / 2 + 0x50;
		}
		let (l, t) = (left as u32, top as u32);
		let (w, h) = (width as u32, height as u32);
		let mut rect = UiRect {
			left: l as i32,
			top: t as i32,
			right: w.wrapping_add(l) as i32,
			bottom: h.wrapping_add(t) as i32,
		};
		let back = clear_colour(cx, id);
		GraphicWindow::fill_rect(cx, id, l, t, w, h, back);
		cx.with_surfaces(SurfaceAt::Engine(drawn), surface, |calls, drawn, onto| {
			drawn.copy_area(calls.es(), Some(onto), 0, 0, l, t, w, h)
		});
		if x >= 0 || y >= 0 {
			let (map_x, map_y) = minimap_place(cx.gs, x, y, w as i32, h as i32).unwrap_or((0, 0));
			let gl = &mut cx.es.opengl_renderer;
			gl.set_line_alpha(0xc0);
			gl.set_line_width(1);
			// RGB555's: the original asks `JGLSys::screen_mask` (slot 0xb4), which
			// answers 0 (jgl's BufferFormat).
			gl.set_line_color(0x800003ff);
			let across = (map_y as u32).wrapping_add(t);
			gl.draw_line(
				l as i32,
				across as i32,
				w.wrapping_add(l) as i32,
				across as i32,
			);
			let along = (map_x as u32).wrapping_add(l);
			gl.draw_line(
				along as i32,
				t as i32,
				along as i32,
				h.wrapping_add(t) as i32,
			);
		}
		if redraw {
			GraphicWindow::redraw_rect(cx, id, Some(&mut rect));
		}
	}

	/// A row of a list by city (0x00572340): the city's name, its units on
	/// its tile (where the player may see them), the unit it builds with
	/// the turns left, and the row's bar shown where more than fit.
	pub fn draw_unit_row_by_city(
		cx: &mut UiCx<'_>,
		id: WindowId,
		city: CityRef,
		row: i32,
		_: bool,
		_: u32,
	) {
		// What city_draw_garrisoned_units and city_order_turns are given, and the
		// palette, where the original's frame has them.
		let mut drawn_width = 0;
		let mut more_count = 0;
		let mut order = CityOrder::default();
		let mut palette = [0u8; 0x300];
		let surface = SurfaceAt::Form(id);
		let k = row as u32 as usize;
		let font12 = advisor_text::font(cx, 0xc);
		advisor_text::font(cx, 0x14);
		let font8 = advisor_text::font(cx, 8);
		let font = advisor_text::font(cx, 0xc);
		set_font(cx, surface, font);
		let owner = i32::from(cx.gs.cities[city].owner);
		let mine = owner == screen_player(cx);
		let scroll = screen(cx, id).row_columns[usize::from(!mine)][k];
		let name_rect = if mine {
			screen(cx, id).our_city_names[k]
		} else {
			screen(cx, id).shown_city_names[k]
		};
		temp_clear(cx);
		style_black(cx, surface);
		let name = cx.gs.cities[city].name.view().to_vec();
		temp_append(cx, &name);
		fit_text(cx, surface);
		let name_y = (name_rect.bottom - name_rect.top) / 2 + name_rect.top - 3;
		draw_temp_at(cx, surface, font12, name_rect.left + 0xa, name_y);
		temp_clear(cx);
		style_gold(cx, surface);
		// The original's third argument picks another drawing, 0x00573b20,
		// by its only call (0x00572561, under the test at 0x0057254e). Its
		// only caller (the call at 0x00572293) always pushes 1, so that code
		// never runs and is dropped. The same caller shows only rows that
		// pass `seen`, so the original's byte that `more` stands for (frame
		// +0x13) is always set before it is read.
		let mut more = scroll > 0;
		let seen = mine || debug_bit(cx, 8) || has_military_map(cx, owner);
		if seen {
			let mut rest = if mine {
				screen(cx, id).our_unit_rows[k]
			} else {
				screen(cx, id).shown_unit_rows[k]
			};
			more = city_draw_garrisoned_units(
				cx,
				city,
				Some(surface),
				&mut rest,
				scroll,
				Some(&mut drawn_width),
				1,
				&mut more_count,
			);
			let screen = screen_mut(cx, id);
			*(if mine {
				&mut screen.our_unit_rows[k]
			} else {
				&mut screen.shown_unit_rows[k]
			}) = rest;
		}
		let sees_orders = mine || Game::has_debug_bit(cx.gs, 8) || has_military_map(cx, owner);
		let mut over = false;
		if sees_orders && cx.gs.cities[city].order.r#type == 2 {
			// The unit it builds, its picture at the row's end and the turns
			// left by its side; where what city_draw_garrisoned_units drew leaves no room,
			// a line more to scroll.
			let r#type = cx.gs.cities[city].order.id as u32;
			order.id = r#type as i32;
			order.r#type = 2;
			let rest = if mine {
				screen(cx, id).our_unit_rows[k]
			} else {
				screen(cx, id).shown_unit_rows[k]
			};
			let y = rest.top + 5;
			let icon = unit_icon(cx, r#type as i32, owner);
			let right = rest.right;
			if drawn_width + 0x20 > right - rest.left {
				more_count += 1;
				over = true;
			} else {
				give_owner_palette(cx, owner, icon, &mut palette);
				if let Some(icon) = icon {
					draw_sprite(cx, icon, surface, right - 0x20, y);
				}
				temp_clear(cx);
				let turns = City::order_turns(cx.gs, city, &mut order, true);
				temp_append_int(cx, turns);
				temp_append(cx, civ3_base::literals::source::STR_SPACE.get());
				let text = label(cx, id, 12);
				temp_append(cx, &text);
				style_gold(cx, surface);
				draw_temp_at(cx, surface, font8, rest.right - 0x20, rest.top);
			}
		}
		let side = usize::from(!mine);
		let bar = screen(cx, id).row_bars[side][k].id;
		if over || more {
			ScrollBar::set_range(cx, bar, 0, more_count);
			screen_mut(cx, id).row_ranges[side][k] = more_count;
			ScrollBar::set_position(cx, bar, scroll);
			if Window::shown(cx, bar) == 0 {
				dispatch::show(cx, bar, 0);
			}
		} else {
			dispatch::hide(cx, bar);
			screen_mut(cx, id).row_ranges[side][k] = 0;
		}
	}

	/// The player's cities, a row each from the list's page (0x00572190),
	/// where the screen's player may see them; their count kept.
	pub fn draw_units_by_city(cx: &mut UiCx<'_>, id: WindowId, player_slot: i32) {
		let side = usize::from(player_slot != screen_player(cx));
		let first = screen(cx, id).first_city_row[side];
		let mut row = 0;
		let mut stopped = false;
		let mut city_id = 0;
		while city_id <= cx.gs.city_list.last {
			let at = cx.gs.city_list.object(city_id);
			city_id += 1;
			let Some(city) = at else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != player_slot {
				continue;
			}
			if player_slot != screen_player(cx)
				&& !debug_bit(cx, 8)
				&& !has_military_map(cx, player_slot)
			{
				continue;
			}
			if row < first {
				row += 1;
				continue;
			}
			if row >= first + 6 {
				stopped = true;
				break;
			}
			MilitaryAdvisor::draw_unit_row_by_city(cx, id, city, row - first, true, 0);
			row += 1;
		}
		let total = if stopped {
			player(cx.gs, player_slot as u32).city_count
		} else {
			row
		};
		let side = usize::from(player_slot != screen_player(cx));
		screen_mut(cx, id).city_row_count[side] = total;
	}
}
