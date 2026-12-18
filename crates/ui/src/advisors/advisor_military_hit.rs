//! The military advisor's hit test: what is under the pointer, a unit or a
//! city, on the leaders' panel, the bottom panels' rows of units taken and
//! lost, and the lists' rows.

use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::int_vector::vector_out_of_range;
use civ3_game::player::Leader;
use civ3_game::state::{player, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::advisor_military::{MilitaryAdvisor, UnitRows};
use crate::advisor_military_text::debug_bit;
use crate::advisors::advisor_base::screen_player;
use crate::advisors::advisor_military::{screen, screen_mut};
use crate::advisors::advisor_military_draw::live_unit;
use crate::advisors::advisor_military_panels::race_of;
use crate::advisors::advisor_military_rows::unit_rows_at;
use crate::main_screen::Console;
use crate::state::UiCx;

fn shown(cx: &UiCx<'_>, id: WindowId) -> i32 {
	screen(cx, id).shown_player
}

/// Whether the screen's player has `other`'s military map. An `other` outside the
/// players (the shown player's -1) has none: the original reads the word
/// before the contacts there, and whatever it holds the hit test's answer
/// is no unit and no city.
fn contact(cx: &UiCx<'_>, other: i32) -> bool {
	let me = screen_player(cx);
	(0..32).contains(&other)
		&& player(cx.gs, me as u32).contact[other as usize] & Leader::MILITARY_MAP != 0
}

fn spy(cx: &UiCx<'_>, other: i32) -> bool {
	let me = screen_player(cx);
	player(cx.gs, me as u32).spy[other as usize] != 0
}

fn race(cx: &UiCx<'_>, other: i32) -> i32 {
	player(cx.gs, other as u32).race
}

fn debug_called(cx: &mut UiCx<'_>) -> bool {
	Game::has_debug_bit(cx.gs, 8)
}

/// The inline test of the other's military map or the debug bit.
fn sees_inline(cx: &mut UiCx<'_>, player: i32) -> bool {
	debug_bit(cx, 8) || contact(cx, player)
}

/// The shown player's units and cities that the player may see by its
/// military map, a spy or the debug bit, as the lists' lookups test them.
fn sees_shown(cx: &mut UiCx<'_>, id: WindowId) -> bool {
	let shown_player = shown(cx, id);
	shown_player == screen_player(cx)
		|| debug_called(cx)
		|| contact(cx, shown_player)
		|| spy(cx, shown(cx, id))
}

/// A rectangle's left, top, right and bottom hold the point.
fn inside(rect: &UiRect, x: i32, y: i32) -> bool {
	rect.left <= x && x <= rect.right && y <= rect.bottom && rect.top <= y
}

/// The `n`th city of `player`, or none.
fn nth_city(cx: &UiCx<'_>, player: i32, n: i32) -> Option<CityRef> {
	let mut k = 0;
	let last = cx.gs.city_list.last;
	for city_id in 0..=last {
		if let Some(at) = cx.gs.city_list.object(city_id)
			&& u32::from(cx.gs.cities[at].owner) == player as u32
		{
			if k == n {
				return Some(at);
			}
			k += 1;
		}
	}
	None
}

impl MilitaryAdvisor {
	/// Whether the player may see `player`'s units: its own, by the debug bit or
	/// by the other's military map.
	pub fn sees(cx: &mut UiCx<'_>, player: i32) -> bool {
		player == screen_player(cx) || sees_inline(cx, player)
	}

	/// The unit in a taken panel's column (0x00575ae0): the player's units
	/// of another civilization's, counted from the panel's page.
	pub fn taken_unit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		out: &mut Option<UnitRef>,
		column: i32,
		player: i32,
	) {
		let mut n = 0;
		let mut unit_id = 0;
		while unit_id <= cx.gs.unit_list.last {
			let at = cx.gs.unit_list.object(unit_id);
			unit_id += 1;
			let Some(at) = at else {
				continue;
			};
			let (owner, unit_race) = (cx.gs.units[at].owner, cx.gs.units[at].race);
			// The player's units of another civilization's: taken.
			if race(cx, owner) == unit_race {
				continue;
			}
			let me = screen_player(cx);
			if owner != me {
				let shown_player = shown(cx, id);
				if owner != shown_player {
					continue;
				}
				if shown_player != me
					&& !debug_called(cx)
					&& !contact(cx, shown_player)
					&& !spy(cx, shown(cx, id))
				{
					continue;
				}
			}
			if owner == me && player == me {
				if n == screen(cx, id).panel_columns[0] + column {
					*out = Some(at);
					return;
				}
				n += 1;
			}
			let shown_player = shown(cx, id);
			if owner == shown_player && player == shown_player {
				if n == screen(cx, id).panel_columns[2] + column {
					*out = Some(at);
					return;
				}
				n += 1;
			}
		}
	}

	/// The unit in a lost panel's column (0x00575ca0): another's units of
	/// the player's civilization, counted from the panel's page.
	pub fn lost_unit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		out: &mut Option<UnitRef>,
		column: i32,
		player: i32,
	) {
		let mut n = 0;
		let mut unit_id = 0;
		while unit_id <= cx.gs.unit_list.last {
			let at = cx.gs.unit_list.object(unit_id);
			unit_id += 1;
			let Some(at) = at else {
				continue;
			};
			let owner = cx.gs.units[at].owner;
			if owner != screen_player(cx) {
				if owner != shown(cx, id) {
					continue;
				}
				let shown_player = shown(cx, id);
				if !MilitaryAdvisor::sees(cx, shown_player) && !spy(cx, shown_player) {
					continue;
				}
			}
			// Another's units of the player's civilization: lost to it.
			let unit_race = cx.gs.units[at].race;
			if race(cx, owner) == unit_race {
				continue;
			}
			let me = screen_player(cx);
			if Some(unit_race) == race_of(cx, me) && player == me {
				if n == screen(cx, id).panel_columns[1] + column {
					*out = Some(at);
					return;
				}
				n += 1;
			}
			let shown_player = shown(cx, id);
			if Some(unit_race) == race_of(cx, shown_player) && player == shown_player {
				if n == screen(cx, id).panel_columns[3] + column {
					*out = Some(at);
					return;
				}
				n += 1;
			}
		}
	}

	/// The bottom panels' unit under the point (0x00575e20): a taken
	/// panel's three columns of icons, and a lost panel's two.
	pub fn panels_hit(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, out: &mut Option<UnitRef>) {
		let taken_column = |rect: &UiRect| {
			let left = rect.left;
			if x < left + 0x12 {
				0
			} else if left + 0x3c < x && x < left + 0x4e {
				1
			} else if left + 0x78 < x && x < left + 0x8a {
				2
			} else {
				-1
			}
		};
		let panels = |cx: &mut UiCx<'_>, out: &mut Option<UnitRef>, k: usize, shown_side: bool| {
			let player_of = |cx: &UiCx<'_>| {
				if shown_side {
					shown(cx, id)
				} else {
					screen_player(cx)
				}
			};
			let (taken, lost) = {
				let screen = screen(cx, id);
				(screen.capture_panels[k], screen.capture_panels[k + 1])
			};
			if inside(&taken, x, y) {
				let column = taken_column(&taken);
				if column != -1 {
					let p = player_of(cx);
					MilitaryAdvisor::taken_unit(cx, id, out, column, p);
				}
			}
			if inside(&lost, x, y) {
				if x < lost.left + 0x12 {
					let p = player_of(cx);
					MilitaryAdvisor::lost_unit(cx, id, out, 0, p);
				}
				if lost.left + 0x3c < x && x < lost.left + 0x4e {
					let p = player_of(cx);
					MilitaryAdvisor::lost_unit(cx, id, out, 1, p);
				}
			}
		};
		panels(cx, out, 0, false);
		if shown(cx, id) < 1 {
			return;
		}
		panels(cx, out, 2, true);
	}

	/// A list by city's row's unit or city (0x00576610): the (page + row)th
	/// of `player`'s cities, the units on its tile in their order, then the unit it
	/// builds.
	#[allow(clippy::too_many_arguments)]
	pub fn find_unit_in_row_by_city(
		cx: &mut UiCx<'_>,
		id: WindowId,
		player: i32,
		page: i32,
		row: i32,
		column: i32,
		out_unit: &mut Option<UnitRef>,
		out_city: &mut Option<CityRef>,
	) {
		let mut row_slot = row;
		*out_unit = None;
		*out_city = None;
		// The row's city: the (page + row)th of `player`'s. The row can be one past
		// `player`'s last city: the hit test (0x005701c0) bounds the row on the page
		// by the list's count (0x0057055f, 0x005705fb), which
		// MilitaryAdvisor::draw_units_by_city (0x00572190) writes as all the cities
		// it counted from the list's first, or the player's city count once
		// its page is full (0x005722c4 to 0x00572324), not as the rows past
		// the page. Then the original takes the object the list's last slot
		// holds (0x005707ca), and with no slots in use the row's own value
		// (0x005707fb). Its only caller is the row's hit (0x00570680), whose
		// only caller is the hit test, from the pointer's move, right click
		// and left click (0x0056fbc0, 0x005710d0, 0x00571d00).
		let target = page + row;
		let mut n = 0;
		// With no slots in use the original's is the row's own value, which
		// is 0 there: the target is then 0, and neither the page nor the
		// row is below 0. Where the last slot holds no city, the original
		// reads through the null: no city here.
		let mut at: Option<CityRef> = None;
		let last = cx.gs.city_list.last;
		for city_id in 0..=last {
			at = cx.gs.city_list.object(city_id);
			let Some(city) = at else {
				continue;
			};
			if u32::from(cx.gs.cities[city].owner) != player as u32 {
				continue;
			}
			if n == target {
				break;
			}
			n += 1;
		}
		if n != target {
			*out_city = None;
			*out_unit = None;
			return;
		}
		let Some(city) = at else {
			return;
		};
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		let mut k = 0;
		if cx.gs.scenario.map.in_bounds(x, y) {
			// The tile's units: each the player may see, the shown player's of
			// them where the player is not the screen's; a leader only in the
			// shown player's list. `next` is the row's argument slot, as the
			// original keeps it.
			let next = &mut row_slot;
			let map = &cx.gs.scenario.map;
			let half = map.width >> 1;
			let index = ((half as u32)
				.wrapping_mul(y as u32)
				.wrapping_add(u32::from(x as u16) >> 1))
				& 0xffff;
			let tile = map.tile(cx.gs, index as i32);
			let first = cx.gs.tiles[tile].stack_index();
			let mut unit_id = cx.gs.tile_units.get(first, next);
			while unit_id != -1 {
				if let Some(unit) = cx.gs.unit_list.object(unit_id) {
					let leader = Unit::is_leader(cx.gs, unit);
					let shown_player = shown(cx, id);
					let me = screen_player(cx);
					if (!leader || player == shown_player)
						&& (player == me
							|| (cx.gs.units[unit].owner == shown_player && sees_shown(cx, id)))
					{
						if k == column {
							*out_unit = Some(unit);
							*out_city = None;
							return;
						}
						k += 1;
					}
				}
				let slot = *next;
				unit_id = cx.gs.tile_units.get(slot, next);
			}
		}
		// Past its units, the unit it builds, where the player may see it.
		let owner = i32::from(cx.gs.cities[city].owner);
		if k == column
			&& (owner as u32 == screen_player(cx) as u32 || sees_inline(cx, owner))
			&& cx.gs.cities[city].order.r#type == City::UNIT
		{
			*out_city = at;
			*out_unit = None;
			return;
		}
		*out_city = None;
		*out_unit = None;
	}

	/// A list by unit type's row's unit or city (0x00570a70): the row's
	/// units as the list made them, else the units of the row's type or
	/// its kin, then the cities building one.
	#[allow(clippy::too_many_arguments)]
	pub fn find_unit_in_row_by_unit_type(
		cx: &mut UiCx<'_>,
		id: WindowId,
		player_slot: i32,
		page: i32,
		row: i32,
		column: i32,
		out_unit: &mut Option<UnitRef>,
		out_city: &mut Option<CityRef>,
	) {
		let mine_list = player_slot == screen_player(cx);
		let i = (page + row) as u32;
		fn list<'a>(cx: &'a mut UiCx<'_>, id: WindowId, mine: bool) -> &'a mut UnitRows {
			let screen = screen_mut(cx, id);
			if mine {
				&mut screen.our_rows
			} else {
				&mut screen.shown_rows
			}
		}
		// The unit given hidden where the screen hides it from its player.
		// A unit of none, which the original reads through, is not.
		let hides = |cx: &mut UiCx<'_>, out_unit: &mut Option<UnitRef>, unit: Option<UnitRef>| {
			let Some(unit) = unit else {
				return;
			};
			let main = cx.ui.console.id;
			if Console::hides_unit(cx, main, unit) != 0 {
				*out_unit = None;
			}
		};
		// The list as made: the row's units by their place in it.
		let (player, listed, row_count) = {
			let r = list(cx, id, mine_list);
			(r.player, r.listed, r.row_count)
		};
		if player == Some(player_slot) && listed {
			if row_count <= i as i32 {
				*out_unit = None;
				*out_city = None;
				return;
			}
			let count = unit_rows_at(list(cx, id, mine_list), i).count;
			if column < count {
				let unit_id = {
					let ids = &unit_rows_at(list(cx, id, mine_list), i).units;
					if ids.len() <= column as u32 as usize {
						vector_out_of_range();
					}
					ids[column as u32 as usize]
				};
				let unit = cx.gs.unit_list.object(unit_id);
				*out_unit = unit;
				hides(cx, out_unit, unit);
				return;
			}
			*out_unit = None;
		}
		// Else the units of the row's type or its kin, then the cities
		// building one.
		let r#type = unit_rows_at(list(cx, id, mine_list), i).r#type;
		let kin = |cx: &UiCx<'_>, unit_type: i32| {
			unit_type == r#type || scenario::unit_type(cx.gs, unit_type).base_type == r#type
		};
		let mut k = 0;
		let mut unit_id = 0;
		while unit_id <= cx.gs.unit_list.last {
			let at = cx.gs.unit_list.object(unit_id);
			unit_id += 1;
			let Some(at) = at else {
				continue;
			};
			// The owner as the player sees it: none for another's unit of
			// hidden nationality.
			let me = screen_player(cx);
			let owner = cx.gs.units[at].owner;
			let hidden = Unit::has_ability(cx.gs, at, UnitPrototype::HIDDEN_NATIONALITY as i32);
			let seen = if hidden && me != -1 && me != 0 && me != owner {
				0
			} else {
				owner
			};
			if seen != player_slot || !kin(cx, cx.gs.units[at].r#type) {
				continue;
			}
			if player_slot != screen_player(cx) && (owner != shown(cx, id) || !sees_shown(cx, id)) {
				continue;
			}
			if k == column {
				*out_unit = Some(at);
				*out_city = None;
				hides(cx, out_unit, Some(at));
				return;
			}
			k += 1;
		}
		let mut city_id = 0;
		while city_id <= cx.gs.city_list.last {
			let at = cx.gs.city_list.object(city_id);
			city_id += 1;
			let Some(at) = at else {
				continue;
			};
			let owner = u32::from(cx.gs.cities[at].owner);
			if owner != player_slot as u32 {
				continue;
			}
			if owner != screen_player(cx) as u32 && !sees_inline(cx, owner as i32) {
				continue;
			}
			let order = cx.gs.cities[at].order;
			if order.r#type != City::UNIT || !kin(cx, order.id) {
				continue;
			}
			if k == column {
				*out_unit = None;
				*out_city = Some(at);
				return;
			}
			k += 1;
		}
		*out_unit = None;
		*out_city = None;
	}

	/// A list's row's unit or city (0x00570680): its icon's column, one each
	/// 32 pixels from the row's left, past the row's scroll.
	#[allow(clippy::too_many_arguments)]
	pub fn row_hit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		rect: &UiRect,
		x: i32,
		_: i32,
		row: i32,
		list: i32,
		out_unit: &mut Option<UnitRef>,
		out_city: &mut Option<CityRef>,
	) {
		let mut k = 0;
		let mut edge = rect.left + 0x20;
		while x > edge {
			k += 1;
			edge += 0x20;
		}
		let column = |cx: &UiCx<'_>, list: usize| {
			(screen(cx, id).row_columns[list][row as usize] + k) as u32 as i32
		};
		let me = screen_player(cx);
		let shown_player = shown(cx, id);
		let (first_city, first_type) = {
			let screen = screen(cx, id);
			(screen.first_city_row, screen.first_type_row)
		};
		match list {
			0 => {
				let c = column(cx, 0);
				MilitaryAdvisor::find_unit_in_row_by_city(
					cx,
					id,
					me,
					first_city[0],
					row,
					c,
					out_unit,
					out_city,
				);
			}
			1 => {
				let c = column(cx, 1);
				MilitaryAdvisor::find_unit_in_row_by_city(
					cx,
					id,
					shown_player,
					first_city[1],
					row,
					c,
					out_unit,
					out_city,
				);
			}
			2 => {
				let c = column(cx, 2);
				MilitaryAdvisor::find_unit_in_row_by_unit_type(
					cx,
					id,
					me,
					first_type[0],
					row,
					c,
					out_unit,
					out_city,
				);
			}
			3 => {
				let c = column(cx, 3);
				MilitaryAdvisor::find_unit_in_row_by_unit_type(
					cx,
					id,
					shown_player,
					first_type[1],
					row,
					c,
					out_unit,
					out_city,
				);
			}
			_ => {}
		}
	}

	/// The unit or city under the point (0x005701c0): on the leaders'
	/// panel, the bottom panels, the cities' names, or the lists' rows.
	pub fn hit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		out_unit: &mut Option<UnitRef>,
		out_city: &mut Option<CityRef>,
	) {
		// The leaders' panel: the leader chosen, else the player's first.
		let panel = screen(cx, id).leaders_panel;
		if inside(&panel, x, y) {
			if let Some(leader) = live_unit(cx, screen(cx, id).first_leader) {
				*out_unit = Some(leader);
				return;
			}
			let mut unit_id = 0;
			while unit_id <= cx.gs.unit_list.last {
				if let Some(at) = cx.gs.unit_list.object(unit_id)
					&& Unit::is_leader(cx.gs, at)
					&& cx.gs.units[at].owner == screen_player(cx)
				{
					*out_unit = Some(at);
					return;
				}
				unit_id += 1;
			}
		}
		MilitaryAdvisor::panels_hit(cx, id, x, y, out_unit);
		if out_unit.is_some() {
			return;
		}
		let (mine_by_city, shown_by_city) = {
			let screen = screen(cx, id);
			(screen.our_cities != 0, screen.shown_cities != 0)
		};
		let our_names = screen(cx, id).our_city_names;
		if x < our_names[0].right {
			// The player's cities by city.
			if mine_by_city {
				for (r, name) in our_names.iter().enumerate() {
					if !inside(name, x, y) {
						continue;
					}
					let me = screen_player(cx);
					let first = screen(cx, id).first_city_row[0];
					*out_city = nth_city(cx, me, first + r as i32);
					*out_unit = None;
					return;
				}
			}
			return;
		}
		let (shown_names, shown_heading) = {
			let screen = screen(cx, id);
			(screen.shown_city_names, screen.shown_heading)
		};
		if x < shown_names[0].right && x >= shown_heading.left {
			// The shown player's, where the player may see them.
			if !shown_by_city {
				return;
			}
			let shown_player = shown(cx, id);
			if shown_player != screen_player(cx) && !sees_inline(cx, shown_player) {
				return;
			}
			for (r, name) in shown_names.iter().enumerate() {
				if !inside(name, x, y) {
					continue;
				}
				let p = shown(cx, id);
				let first = screen(cx, id).first_city_row[1];
				let city = nth_city(cx, p, first + r as i32);
				let see = city.is_some() && (p == screen_player(cx) || sees_inline(cx, p));
				*out_city = if see { city } else { None };
				*out_unit = None;
				return;
			}
			return;
		}
		let type_rows = |cx: &mut UiCx<'_>,
		                 out_unit: &mut Option<UnitRef>,
		                 out_city: &mut Option<CityRef>,
		                 shown_side: bool,
		                 by_city: bool,
		                 list: i32| {
			let side = usize::from(shown_side);
			let (rows, count) = {
				let screen = screen(cx, id);
				let rows = if shown_side {
					screen.shown_unit_rows
				} else {
					screen.our_unit_rows
				};
				let count = if by_city {
					screen.city_row_count[side]
				} else {
					screen.type_row_count[side]
				};
				(rows, count)
			};
			for r in 0..6 {
				if r >= count {
					*out_city = None;
					*out_unit = None;
					return;
				}
				if inside(&rows[r as usize], x, y) {
					MilitaryAdvisor::row_hit(
						cx,
						id,
						&rows[r as usize],
						x,
						y,
						r,
						list,
						out_unit,
						out_city,
					);
					return;
				}
			}
		};
		let our_heading = screen(cx, id).our_heading;
		if x < our_heading.right {
			let list = if mine_by_city { 0 } else { 2 };
			type_rows(cx, out_unit, out_city, false, mine_by_city, list);
			return;
		}
		if shown(cx, id) <= 0 {
			return;
		}
		let list = if shown_by_city { 1 } else { 3 };
		type_rows(cx, out_unit, out_city, true, shown_by_city, list);
	}
}
