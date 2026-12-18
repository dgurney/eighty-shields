//! The military advisor's lists by type, their bars, and its draw.

use civ3_base::text::cstr;
use civ3_engine::graphics::drawing_helpers::color_from_rgb;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::City;
use civ3_game::game::Game;
use civ3_game::int_vector::vector_out_of_range;
use civ3_game::player::Leader;
use civ3_game::state::{GameState, player, scenario};
use civ3_game::unit::unit_screens::icon_index;

use crate::advisor_base::AdvisorChild;
use crate::advisor_military::{MilitaryAdvisor, UnitRows};
use crate::advisor_military_text::{
	debug_bit, fit_text, give_owner_palette, style_gold, style_red,
};
use crate::advisor_text::{
	self, draw_temp_at, set_font, style_black, temp, temp_append, temp_append_int, temp_clear,
};
use crate::advisors::AdvisorAi;
use crate::advisors::advisor_base::{advisors, screen_player, sound};
use crate::advisors::advisor_military::{screen, screen_mut};
use crate::advisors::advisor_military_draw::{
	clear_colour, has_military_map, label, live_city, live_unit,
};
use crate::advisors::advisor_military_rows::{unit_rows_at, unit_rows_reset};
use crate::controls::button_input::draw_sprite;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::main::main_screen_city_site::lines_on;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

fn shown_player(cx: &UiCx<'_>, id: WindowId) -> i32 {
	screen(cx, id).shown_player
}

fn type_count(gs: &GameState) -> i32 {
	gs.scenario.unit_type_count as u32 as i32
}

/// A unit type's family (its record's 0xa0, the type it is a kind of).
fn family(gs: &GameState, unit_type: i32) -> i32 {
	scenario::unit_type(gs, unit_type).base_type
}

/// Whether a type is `family` or one of its kin.
fn of_family(gs: &GameState, r#type: i32, f: i32) -> bool {
	r#type == f || family(gs, r#type) == f
}

/// How many units of type `k` player `player_slot` has: none past its array, or
/// without one.
fn has_units(gs: &GameState, player_slot: i32, k: i32) -> i32 {
	player(gs, player_slot as u32)
		.unit_type_counts
		.as_ref()
		.and_then(|counts| counts.get(k as u32 as usize))
		.map_or(0, |&n| i32::from(n))
}

/// Whether a unit type is a great leader.
fn is_great_leader(gs: &GameState, unit_type: i32) -> bool {
	scenario::unit_type(gs, unit_type).has_ability(UnitPrototype::GREAT_LEADER as i32)
}

/// How a caller tests the debug bit: as the header inlines it, or by the
/// game's call.
#[derive(Clone, Copy)]
enum Debug {
	Inline,
	Called,
}

/// Whether the player's units and cities may be listed: its military map
/// or a spy, or the debug bit; `debug` is how this caller tests the bit.
fn see_units(cx: &mut UiCx<'_>, other: i32, debug: Debug) -> bool {
	let debugging = match debug {
		Debug::Inline => debug_bit(cx, 8),
		Debug::Called => Game::has_debug_bit(cx.gs, 8),
	};
	if debugging {
		return true;
	}
	let me = screen_player(cx);
	let you = player(cx.gs, me as u32);
	you.contact[other as usize] & Leader::MILITARY_MAP != 0 || you.spy[other as usize] != 0
}

/// Whether the screen's player may see the other's units by its military
/// map or the debug bit, as the original tests them inline.
fn sees(cx: &mut UiCx<'_>, other: i32) -> bool {
	if debug_bit(cx, 8) {
		return true;
	}
	has_military_map(cx, other)
}

/// A list's bar: shown with the rows past its page's six where `more`,
/// else hidden, with the range kept.
fn arrange_bar(cx: &mut UiCx<'_>, id: WindowId, k: usize, page: i32, more: bool, count: i32) {
	let bar = screen(cx, id).page_bars[k].id;
	if more {
		ScrollBar::set_range(cx, bar, 0, count - 6);
		screen_mut(cx, id).panel_row_limits[k] = count - 6;
		ScrollBar::set_position(cx, bar, page);
		if Window::shown(cx, bar) == 0 {
			dispatch::show(cx, bar, 0);
		}
	} else {
		dispatch::hide(cx, bar);
		screen_mut(cx, id).panel_row_limits[k] = 0;
	}
}

/// The two lines of a row's bar's being shown with `range` or hidden, and
/// its count.
fn show_bar(
	cx: &mut UiCx<'_>,
	id: WindowId,
	mine: bool,
	k: usize,
	more: bool,
	range: i32,
	scroll: i32,
) {
	let side = usize::from(!mine);
	let bar = screen(cx, id).row_bars[side][k].id;
	if more {
		ScrollBar::set_range(cx, bar, 0, range);
		screen_mut(cx, id).row_ranges[side][k] = range;
		ScrollBar::set_position(cx, bar, scroll);
		if Window::shown(cx, bar) == 0 {
			dispatch::show(cx, bar, 0);
		}
	} else {
		dispatch::hide(cx, bar);
		screen_mut(cx, id).row_ranges[side][k] = 0;
	}
}

/// One of the screen's two tables, taken out while it is listed.
fn take_rows(cx: &mut UiCx<'_>, id: WindowId, mine: bool) -> UnitRows {
	let screen = screen_mut(cx, id);
	std::mem::take(if mine {
		&mut screen.our_rows
	} else {
		&mut screen.shown_rows
	})
}

fn put_rows(cx: &mut UiCx<'_>, id: WindowId, mine: bool, rows: UnitRows) {
	let screen = screen_mut(cx, id);
	*(if mine {
		&mut screen.our_rows
	} else {
		&mut screen.shown_rows
	}) = rows;
}

impl MilitaryAdvisor {
	/// The lists' page bars arranged: each shown where its list has rows
	/// past its page and the list is the one its side shows.
	pub fn arrange(cx: &mut UiCx<'_>, id: WindowId) {
		let by_city = |cx: &UiCx<'_>, mine: bool| {
			let screen = screen(cx, id);
			(if mine {
				screen.our_cities
			} else {
				screen.shown_cities
			}) != 0
		};
		let off_page = |n: i32, page: i32| n < page || page + 6 < n;
		// The player's cities, and whether some lie off the list's page.
		{
			let mut n = 0;
			let mut more = false;
			let last = cx.gs.city_list.last;
			for city_id in 0..=last {
				let at = cx.gs.city_list.object(city_id);
				let me = cx
					.ui
					.windows
					.part::<crate::main_screen::Console>(cx.ui.console.id)
					.screen_player;
				let Some(at) = at else {
					continue;
				};
				if u32::from(cx.gs.cities[at].owner) != me as u32 {
					continue;
				}
				if off_page(n, screen(cx, id).first_city_row[0]) {
					more = true;
				}
				n += 1;
			}
			let page = screen(cx, id).first_city_row[0];
			let shown = more && by_city(cx, true);
			arrange_bar(cx, id, 0, page, shown, n);
		}
		// The shown player's that the player may see, counted before the
		// test.
		{
			let mut n = 0;
			let mut more = false;
			let mut city_id = 0;
			while city_id <= cx.gs.city_list.last {
				let at = cx.gs.city_list.object(city_id);
				city_id += 1;
				let shown = shown_player(cx, id);
				let Some(at) = at else {
					continue;
				};
				if u32::from(cx.gs.cities[at].owner) != shown as u32 {
					continue;
				}
				if shown == screen_player(cx) || sees(cx, shown) {
					n += 1;
				}
				if off_page(n, screen(cx, id).first_city_row[1]) {
					more = true;
				}
			}
			let page = screen(cx, id).first_city_row[1];
			let shown = more && by_city(cx, false);
			arrange_bar(cx, id, 1, page, shown, n);
		}
		// The player's types of no family that are not leaders: each that it
		// has units of, or a city building, of its kin.
		{
			let mut n = 0;
			let mut more = false;
			let mut t = 0;
			while t < type_count(cx.gs) {
				if family(cx.gs, t) != -1 {
					t += 1;
					continue;
				}
				if n < screen(cx, id).first_type_row[0] {
					more = true;
				}
				if is_great_leader(cx.gs, t) {
					t += 1;
					continue;
				}
				let mine = screen_player(cx);
				let mut k = 0;
				while k < type_count(cx.gs) {
					if !(k == t || family(cx.gs, k) == t) {
						k += 1;
						continue;
					}
					if has_units(cx.gs, mine, k) > 0 {
						n += 1;
						k += 1;
						continue;
					}
					let mut building = false;
					let last = cx.gs.city_list.last;
					let mut city_id = 0;
					while city_id <= last && !building {
						if let Some(city) = cx.gs.city_list.object(city_id) {
							let city_data = &cx.gs.cities[city];
							building = u32::from(city_data.owner) == mine as u32
								&& city_data.order.r#type == City::UNIT
								&& city_data.order.id == k;
						}
						city_id += 1;
					}
					if building {
						n += 1;
						break;
					}
					k += 1;
				}
				if screen(cx, id).first_type_row[0] + 6 < n {
					more = true;
				}
				t += 1;
			}
			let page = screen(cx, id).first_type_row[0];
			let shown = more && !by_city(cx, true);
			arrange_bar(cx, id, 2, page, shown, n);
		}
		// The shown player's types of no family that it has a unit of its
		// own race of, and a unit of the kin that the player may see.
		{
			let mut n = 0;
			let mut more = false;
			let mut t = 0;
			while t < type_count(cx.gs) {
				let shown = shown_player(cx, id);
				if shown == -1 {
					break;
				}
				if family(cx.gs, t) != -1 {
					t += 1;
					continue;
				}
				let mut found = false;
				if n < screen(cx, id).first_type_row[1] {
					more = true;
				}
				let mut k = 0;
				while k < type_count(cx.gs) {
					let q = shown_player(cx, id);
					if !(k == t || family(cx.gs, k) == t) || has_units(cx.gs, q, k) <= 0 {
						k += 1;
						continue;
					}
					let mut own_race = false;
					let mut unit_id = 0;
					while unit_id <= cx.gs.unit_list.last && !own_race {
						own_race = cx.gs.unit_list.object(unit_id).is_some_and(|at| {
							let unit = &cx.gs.units[at];
							unit.owner == q && unit.race == player(cx.gs, q as u32).race
						});
						unit_id += 1;
					}
					if !own_race {
						k += 1;
						continue;
					}
					let mut unit_id = 0;
					while unit_id <= cx.gs.unit_list.last {
						let at = cx.gs.unit_list.object(unit_id);
						unit_id += 1;
						let Some(at) = at else {
							continue;
						};
						if cx.gs.units[at].owner != q || cx.gs.units[at].r#type != k {
							continue;
						}
						let me = screen_player(cx);
						if q != me
							&& !sees(cx, q)
							&& player(cx.gs, me as u32).spy[shown_player(cx, id) as usize] == 0
						{
							continue;
						}
						found = true;
						break;
					}
					if found {
						n += 1;
						break;
					}
					k += 1;
				}
				if found && screen(cx, id).first_type_row[1] + 6 < n {
					more = true;
				}
				t += 1;
			}
			let page = screen(cx, id).first_type_row[1];
			let shown = more && !by_city(cx, false);
			arrange_bar(cx, id, 3, page, shown, n);
		}
	}

	/// The player's units by type (0x00572990): the list made where it is
	/// not (a row per type of no family that the player has units of, of
	/// its own race), then the page's rows drawn; the rows' count kept.
	pub fn draw_units_by_unit_type(cx: &mut UiCx<'_>, id: WindowId, player_slot: i32) {
		let mine_at_entry = player_slot == screen_player(cx);
		let page = screen(cx, id).first_type_row[usize::from(!mine_at_entry)];
		let made = |rows: &UnitRows| {
			rows.player == Some(player_slot) && rows.listed && rows.row_count >= 1
		};
		let mut total = 0;
		let mut rows = take_rows(cx, id, mine_at_entry);
		if !made(&rows) {
			unit_rows_reset(cx.gs, &mut rows);
			rows.player = Some(player_slot);
			let watched = |cx: &UiCx<'_>| {
				let shown = shown_player(cx, id);
				player_slot == shown && shown != screen_player(cx)
			};
			let mut listed = true;
			if watched(cx) {
				let shown = shown_player(cx, id);
				listed = see_units(cx, shown, Debug::Inline);
			}
			let mut unit_type = 0;
			while listed && unit_type < type_count(cx.gs) {
				if family(cx.gs, unit_type) != -1 {
					unit_type += 1;
					continue;
				}
				if player_slot != shown_player(cx, id) && is_great_leader(cx.gs, unit_type) {
					unit_type += 1;
					continue;
				}
				// Any of its family, of the player's own, not taken from
				// another.
				let mut any = false;
				let mut j = 0;
				while !any && j < type_count(cx.gs) {
					if j != unit_type && family(cx.gs, j) != unit_type {
						j += 1;
						continue;
					}
					if has_units(cx.gs, player_slot, j) <= 0 {
						j += 1;
						continue;
					}
					let mut unit_id = 0;
					while !any && unit_id <= cx.gs.unit_list.last {
						if let Some(u) = cx.gs.unit_list.object(unit_id)
							&& cx.gs.units[u].owner == player_slot
							&& !MilitaryAdvisor::unit_captured(cx, player_slot, u)
						{
							any = true;
						}
						unit_id += 1;
					}
					j += 1;
				}
				if !any {
					unit_type += 1;
					continue;
				}
				if player_slot == shown_player(cx, id) {
					let mut has = false;
					let mut unit_id = 0;
					while !has && unit_id <= cx.gs.unit_list.last {
						has = cx.gs.unit_list.object(unit_id).is_some_and(|u| {
							cx.gs.units[u].owner == player_slot
								&& of_family(cx.gs, cx.gs.units[u].r#type, unit_type)
						});
						unit_id += 1;
					}
					if !has {
						unit_type += 1;
						continue;
					}
				}
				let i = total;
				total += 1;
				// Its units emptied; what it lists it keeps counting from.
				unit_rows_at(&mut rows, i as u32).units.clear();
				let mut unit_id = 0;
				while unit_id <= cx.gs.unit_list.last {
					let at = cx.gs.unit_list.object(unit_id);
					let this_id = unit_id;
					unit_id += 1;
					let Some(u) = at else {
						continue;
					};
					if cx.gs.units[u].owner != player_slot
						|| !of_family(cx.gs, cx.gs.units[u].r#type, unit_type)
					{
						continue;
					}
					let shown = shown_player(cx, id);
					if player_slot == shown
						&& shown != screen_player(cx)
						&& !see_units(cx, shown, Debug::Called)
					{
						continue;
					}
					if cx.gs.units[u].race != player(cx.gs, player_slot as u32).race {
						continue;
					}
					let row = unit_rows_at(&mut rows, i as u32);
					// Ten more of its units' places, made 0, where it lists all
					// but one of them.
					let room = row.units.len() as i32;
					let used = row.count;
					if used >= room - 1 {
						row.units.resize((used + 0xa) as u32 as usize, 0);
					}
					let next = row.count as u32;
					row.count = next as i32 + 1;
					// The cached row refers to the unit by its list id, through
					// the vector's checked subscript.
					if row.units.len() <= next as usize {
						vector_out_of_range();
					}
					row.units[next as usize] = this_id;
				}
				unit_rows_at(&mut rows, i as u32).r#type = unit_type;
				unit_rows_at(&mut rows, i as u32).listed = true;
				if i >= rows.row_count {
					rows.row_count = total;
				}
				unit_type += 1;
			}
			rows.listed = true;
		}
		let drawn = made(&rows);
		let row_count = rows.row_count;
		put_rows(cx, id, mine_at_entry, rows);
		if drawn {
			let side = usize::from(player_slot != screen_player(cx));
			for k in 0..6 {
				let bar = screen(cx, id).row_bars[side][k].id;
				dispatch::hide(cx, bar);
			}
			let mut i = 0;
			while i < row_count {
				if i >= page && i < page + 6 {
					MilitaryAdvisor::draw_unit_row_by_unit_type(cx, id, i, i - page, player_slot);
				}
				i += 1;
			}
			total = i;
		}
		let side = usize::from(player_slot != screen_player(cx));
		screen_mut(cx, id).type_row_count[side] = total;
	}

	/// A row of a list by type (0x00572fd0): the type's name, its units'
	/// icons from the row's scroll, the row's bar, and the count.
	pub fn draw_unit_row_by_unit_type(
		cx: &mut UiCx<'_>,
		id: WindowId,
		i: i32,
		row_on_page: i32,
		player_slot: i32,
	) {
		// The palette, where the original's frame has it.
		let mut palette = [0u8; 0x300];
		let surface = SurfaceAt::Form(id);
		let mine = player_slot == screen_player(cx);
		let (r#type, count_listed, units) = {
			let screen = screen_mut(cx, id);
			let rows = if mine {
				&mut screen.our_rows
			} else {
				&mut screen.shown_rows
			};
			let row = unit_rows_at(rows, i as u32);
			(row.r#type, row.count, row.units.clone())
		};
		let k = row_on_page as u32 as usize;
		let scroll = screen(cx, id).row_columns[if mine { 2 } else { 3 }][k];
		let name_rect = if screen_player(cx) == player_slot {
			screen(cx, id).our_city_names[k]
		} else {
			screen(cx, id).shown_city_names[k]
		};
		temp_clear(cx);
		style_black(cx, surface);
		let font = advisor_text::font(cx, 0xc);
		set_font(cx, surface, font);
		let name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
		temp_append(cx, &name);
		fit_text(cx, surface);
		draw_temp_at(
			cx,
			surface,
			font,
			name_rect.left + 0xa,
			(name_rect.bottom - name_rect.top) / 2 + name_rect.top - 3,
		);
		temp_clear(cx);
		let mut more = scroll > 0;
		let rest = if player_slot == screen_player(cx) {
			screen(cx, id).our_unit_rows[k]
		} else {
			screen(cx, id).shown_unit_rows[k]
		};
		advisor_text::font(cx, 9);
		style_gold(cx, surface);
		let me = screen_player(cx);
		let icon_index = icon_index(&mut cx.rules(), r#type, me, 0) as u32;
		let (mut count, mut over, mut x) = (0, 0, 0);
		for j in 0..count_listed {
			if units.len() <= j as u32 as usize {
				vector_out_of_range();
			}
			let Some(unit) = cx.gs.unit_list.object(units[j as usize]) else {
				continue;
			};
			if cx.gs.units[unit].owner != player_slot
				|| !of_family(cx.gs, cx.gs.units[unit].r#type, r#type)
			{
				continue;
			}
			let shown = shown_player(cx, id);
			if player_slot == shown
				&& shown != screen_player(cx)
				&& !see_units(cx, shown, Debug::Called)
			{
				continue;
			}
			if cx.gs.units[unit].race != player(cx.gs, player_slot as u32).race {
				continue;
			}
			// None past the icons that the art read.
			let icon = cx
				.ui
				.unit_icons
				.as_ref()
				.and_then(|icons| icons.get(icon_index as usize))
				.copied();
			if count < scroll || x + 0x20 > rest.right - rest.left {
				more = true;
				over += 1;
			} else {
				let left = rest.left + x;
				if let Some(icon) = icon {
					let height = cx.es.sprites[icon].height;
					let y = (rest.bottom - height - rest.top) / 2 + rest.top;
					give_owner_palette(cx, player_slot, Some(icon), &mut palette);
					draw_sprite(cx, icon, surface, left, y);
				}
				temp_clear(cx);
				x += 0x20;
			}
			count += 1;
		}
		show_bar(
			cx,
			id,
			player_slot == screen_player(cx),
			k,
			more,
			over,
			scroll,
		);
		let name_again = if player_slot == screen_player(cx) {
			screen(cx, id).our_city_names[k]
		} else {
			screen(cx, id).shown_city_names[k]
		};
		temp_clear(cx);
		style_black(cx, surface);
		let font = advisor_text::font(cx, 0xc);
		let before = label(cx, id, 18);
		temp_append(cx, &before);
		temp_append_int(cx, count);
		let after = label(cx, id, 20);
		temp_append(cx, &after);
		let text = temp(cx);
		Buffer::draw_text_right_with_font(
			cx,
			surface,
			font,
			&text,
			(name_again.left + 5) as u32,
			((name_again.bottom - name_again.top) / 2 + name_again.top - 3) as u32,
			cstr::len(&text) as u32 as i32,
		);
		temp_clear(cx);
	}

	/// The screen drawn (0x005736d0): its background, its map with the
	/// lines across the unit or city under the pointer, its panels, both
	/// sides' lists, its bars arranged, and its advisor's word box.
	pub fn draw(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		lines_on(cx, surface);
		let held: Vec<WindowId> = {
			let screen = screen(cx, id);
			let mut held = Vec::new();
			for k in 0..6 {
				held.extend([
					screen.our_city_buttons[k].id,
					screen.our_type_buttons[k].id,
					screen.shown_city_buttons[k].id,
					screen.shown_type_buttons[k].id,
				]);
			}
			for k in 0..2 {
				held.extend([
					screen.our_list_buttons[k].id,
					screen.shown_list_buttons[k].id,
				]);
			}
			held
		};
		for button in held {
			dispatch::hide(cx, button);
		}
		let colour = clear_colour(cx, id);
		GraphicWindow::fill(cx, id, colour);
		let back = SurfaceAt::Form(advisors(cx));
		let height = surface_height(cx, back);
		let width = surface_width(cx, back);
		let top = screen(cx, id).screen_top as u32;
		cx.with_surfaces(back, surface, |calls, back, onto| {
			back.copy_same_area(
				calls.es(),
				Some(onto),
				0x42,
				top,
				width.wrapping_sub(0x42),
				height,
			)
		});
		let say_hidden = |cx: &mut UiCx<'_>| {
			temp_clear(cx);
			let text = label(cx, id, 11);
			temp_append(cx, &text);
			let text = temp(cx);
			AdvisorAi::set_message_no_key(cx, 2, &text);
		};
		let sees = |cx: &mut UiCx<'_>, owner: i32| {
			owner == screen_player(cx) || debug_bit(cx, 8) || has_military_map(cx, owner)
		};
		let refused = |cx: &mut UiCx<'_>| {
			MilitaryAdvisor::draw_minimap(cx, id, false, -1, -1);
			advisor_text::font(cx, 0x14);
			advisor_text::style(cx, surface, color_from_rgb(0xed, 0x1c, 0x24));
			say_hidden(cx);
		};
		let unit = live_unit(cx, screen(cx, id).hovered_unit);
		let city = live_city(cx, screen(cx, id).hovered_city);
		if let Some(unit) = unit {
			let owner = cx.gs.units[unit].owner;
			if sees(cx, owner) {
				if screen(cx, id).sounded_unit != Some(unit) {
					sound(cx, 0xf);
				}
				screen_mut(cx, id).sounded_unit = Some(unit);
				let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				MilitaryAdvisor::draw_minimap(cx, id, true, x, y);
			} else {
				refused(cx);
			}
		} else if let Some(city) = city {
			let owner = i32::from(cx.gs.cities[city].owner);
			if sees(cx, owner) {
				if screen(cx, id).sounded_city != Some(city) {
					sound(cx, 0xf);
				}
				screen_mut(cx, id).sounded_city = Some(city);
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				MilitaryAdvisor::draw_minimap(cx, id, true, x, y);
			} else {
				refused(cx);
			}
		} else {
			MilitaryAdvisor::draw_minimap(cx, id, false, -1, -1);
		}
		MilitaryAdvisor::draw_titles(cx, id);
		MilitaryAdvisor::draw_money_stats(cx, id);
		MilitaryAdvisor::draw_view_select(cx, id);
		MilitaryAdvisor::draw_leader_info(cx, id);
		MilitaryAdvisor::draw_panel_headings(cx, id);
		MilitaryAdvisor::draw_captured_units(cx, id);
		let me = screen_player(cx);
		if screen(cx, id).our_cities != 0 {
			MilitaryAdvisor::draw_units_by_city(cx, id, me);
		} else {
			MilitaryAdvisor::draw_units_by_unit_type(cx, id, me);
		}
		let shown = shown_player(cx, id);
		if screen(cx, id).shown_cities != 0 {
			if shown > 0 {
				if shown == screen_player(cx) || debug_bit(cx, 8) || has_military_map(cx, shown) {
					let shown = shown_player(cx, id);
					MilitaryAdvisor::draw_units_by_city(cx, id, shown);
				} else {
					advisor_text::font(cx, 0x14);
					style_red(cx, surface);
					say_hidden(cx);
				}
			}
		} else if shown > 0 {
			MilitaryAdvisor::draw_units_by_unit_type(cx, id, shown);
		}
		MilitaryAdvisor::arrange(cx, id);
		AdvisorChild::on_redraw(cx, id);
	}

	/// The player the screen shows (0x00574cd0), or -1.
	pub fn player_shown(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		shown_player(cx, id)
	}
}
