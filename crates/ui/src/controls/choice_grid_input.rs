//! The grid's paint and input: a press selects the picture under it, the
//! arrows move the selection, and the other presses go to the grid's
//! handlers, which nothing sets.

use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;
use civ3_engine::ui::map::regions::spot_check;

use crate::choice_grid::SpriteBoxState;
use crate::dispatch;
use crate::engine::form::SurfaceAt;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::list_box::ListBoxBase;
use crate::state::UiCx;

/// The id of the picture's region under (x, y), where there is one.
fn picture_at(cx: &UiCx<'_>, grid: WindowId, x: i32, y: i32) -> Option<u32> {
	spot_check(&SpriteBoxState::of(&cx.ui.windows, grid).regions, x, y).map(|hit| hit.id)
}

/// The old selection and the new one drawn, and the grid shown.
fn redraw_selection(cx: &mut UiCx<'_>, grid: WindowId, old: u32) -> u32 {
	SpriteBoxState::draw_item(cx, grid, old as i32);
	let selected = cx.ui.windows.part::<ListBoxBase>(grid).selected;
	SpriteBoxState::draw_item(cx, grid, selected);
	dispatch::update(cx, grid)
}

/// A press that would go to one of the grid's handlers with the picture's
/// id: -1 off the pictures, else 0, as no handler is set.
fn press(cx: &UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	if picture_at(cx, grid, x, y).is_some() {
		0
	} else {
		u32::MAX
	}
}

/// The grid's paint: its parent's background under it, then each
/// picture. Its result is what the original's eax holds: the pictures'
/// count, or (without a parent) what no caller reads.
pub fn choice_grid_paint(cx: &mut UiCx<'_>, grid: WindowId) -> Word {
	let Some(parent) = cx.ui.windows.window(grid).parent else {
		return Word::Integer(0);
	};
	let surface = SurfaceAt::Form(grid);
	let height = surface_height(cx, surface);
	let width = surface_width(cx, surface);
	let part = cx.ui.windows.part::<ListBoxBase>(grid);
	let (x, y) = (part.x as u32, part.y as u32);
	cx.with_surfaces(SurfaceAt::Form(parent), surface, |calls, from, onto| {
		from.copy_area(
			civ3_engine::pcx::BufferOwner::es(calls),
			Some(onto),
			x,
			y,
			0,
			0,
			width,
			height,
		);
	});
	let count = SpriteBoxState::of(&cx.ui.windows, grid).pictures.list.count;
	for i in 0..count {
		SpriteBoxState::draw_item(cx, grid, i);
	}
	Word::Integer(count as u32)
}

/// A press: the picture under it selected (its handler, which nothing
/// sets, told), the old and new selection drawn; -1 off the pictures.
pub fn choice_grid_select_at(cx: &mut UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	let Some(picture_id) = picture_at(cx, grid, x, y) else {
		return u32::MAX;
	};
	let old = cx.ui.windows.part::<ListBoxBase>(grid).selected as u32;
	let index = SpriteBoxState::find(cx, grid, picture_id as i32);
	cx.ui.windows.part_mut::<ListBoxBase>(grid).selected = index;
	redraw_selection(cx, grid, old)
}

pub fn choice_grid_left_button_down(cx: &mut UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	press(cx, grid, x, y)
}

pub fn choice_grid_left_released(cx: &mut UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	press(cx, grid, x, y)
}

pub fn choice_grid_right_up(cx: &mut UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	press(cx, grid, x, y)
}

pub fn choice_grid_right_down(cx: &mut UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	press(cx, grid, x, y)
}

pub fn choice_grid_right_released(cx: &mut UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	press(cx, grid, x, y)
}

pub fn choice_grid_left_double_click(cx: &mut UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	press(cx, grid, x, y)
}

pub fn choice_grid_right_double_click(cx: &mut UiCx<'_>, grid: WindowId, x: i32, y: i32) -> u32 {
	press(cx, grid, x, y)
}

/// A key: the arrows (and the keypad's) move the selection a picture up
/// or down, or a column across, within the grid; 1 for those, the
/// selection drawn again where it moved, 0 for the others.
pub fn choice_grid_key(cx: &mut UiCx<'_>, grid: WindowId, key: u32) -> u32 {
	enum Move {
		Left,
		Up,
		Right,
		Down,
	}
	let movement = match key {
		0x25 | 0x64 => Move::Left,
		0x26 | 0x68 => Move::Up,
		0x27 | 0x66 => Move::Right,
		0x28 | 0x62 => Move::Down,
		_ => return 0,
	};
	let count = SpriteBoxState::of(&cx.ui.windows, grid).pictures.list.count;
	let part = cx.ui.windows.part_mut::<ListBoxBase>(grid);
	let sel = part.selected;
	match movement {
		Move::Up => {
			if sel == 0 {
				return 1;
			}
			part.selected = sel - 1;
		}
		Move::Down => {
			if sel == count - 1 {
				return 1;
			}
			part.selected = sel + 1;
		}
		Move::Left => {
			if part.columns == 1 {
				return 1;
			}
			let per = part.column_rows;
			if sel < per {
				return 1;
			}
			part.selected = sel - per;
		}
		Move::Right => {
			let cols = part.columns;
			if cols == 1 {
				return 1;
			}
			let per = part.column_rows;
			if sel >= (cols - 1) * per {
				return 1;
			}
			part.selected = per + sel;
			if part.selected > count - 1 {
				part.selected = sel;
				return 1;
			}
		}
	}
	redraw_selection(cx, grid, sel as u32);
	1
}

/// The focus's change: redrawn.
pub fn choice_grid_refresh(cx: &mut UiCx<'_>, grid: WindowId) -> u32 {
	dispatch::redraw(cx, grid)
}
