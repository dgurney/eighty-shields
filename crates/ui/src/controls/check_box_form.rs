//! The check box's input (a press toggles the row under it, the keys move
//! its cursor and Space toggles), its choice, its paint, its hover, and
//! its control's construction, destruction and vtable thunks.

use civ3_base::literals::source::str_mouseoverleft;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::check_box::{CheckBox, CheckBoxChoose, CheckBoxState};
use crate::controls::button_input::set_class;
use crate::controls::list_box::{list_box_id_at, list_part_find_id};
use crate::controls::list_part::{list_part_construct, list_part_destruct};
use crate::controls::radio_list::check_box_attach;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::list_box::ListBoxBase;
use crate::state::UiCx;

/// The row under (x, y): its column's rows before it, by the part's
/// columns' and rows' sizes.
fn row_at(base: &ListBoxBase, x: i32, y: i32) -> i32 {
	let gap = base.gap;
	let column = x / (gap + base.column_width);
	let row = y / (gap + base.row_height);
	(column as u32)
		.wrapping_mul(base.column_rows as u32)
		.wrapping_add(row as u32) as i32
}

fn draw_row(cx: &mut UiCx<'_>, id: WindowId, row: i32, marked: u32, focus: u32) {
	CheckBoxState::draw_row(cx, id, row, marked, focus);
}

fn marked(cx: &mut UiCx<'_>, id: WindowId, row: i32) -> u32 {
	CheckBoxState::marked(cx, id, row as u32)
}

/// Its change told: its callback, which nothing sets.
fn changed(cx: &mut UiCx<'_>, id: WindowId) {
	if let Some(callback) = CheckBoxState::of(&cx.ui.windows, id).on_change {
		match callback {}
	}
}

/// The box's parent made the window handling the event.
fn set_dispatch(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.ui_defaults.handling = cx.ui.windows.window(id).parent;
}

/// A press: the row under it toggled, the cursor moved to it
/// (the old cursor's row drawn without it), the change told, the row drawn
/// with the cursor and the box shown.
pub fn check_box_press(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	set_dispatch(cx, id);
	let row = row_at(cx.ui.windows.part::<ListBoxBase>(id), x, y);
	let row_id = list_box_id_at(cx, id, row);
	CheckBoxState::toggle_id(cx, id, row_id);
	let cursor = CheckBoxState::of(&cx.ui.windows, id).cursor_row;
	if list_box_id_at(cx, id, cursor) != row_id {
		let old = cursor;
		let on = marked(cx, id, old);
		draw_row(cx, id, old, on, 0);
		let found = list_part_find_id(cx, id, row_id);
		CheckBoxState::of_mut(&mut cx.ui.windows, id).cursor_row = found;
	}
	changed(cx, id);
	let on = CheckBoxState::marked_id(cx, id, row_id);
	let row = list_part_find_id(cx, id, row_id);
	draw_row(cx, id, row, on, 1);
	Form::blit(cx, id)
}

/// A key: Space toggles the cursor's row, the arrows (and the
/// keypad's) move the cursor; 1 for those, 0 for the others. The original
/// moves a column on for Left and a column back for Right.
pub fn check_box_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
	set_dispatch(cx, id);
	let at = CheckBoxState::of(&cx.ui.windows, id).cursor_row;
	let on = marked(cx, id, at);
	draw_row(cx, id, at, on, 0);
	let base = cx.ui.windows.part::<ListBoxBase>(id);
	let (column_rows, count) = (base.column_rows, base.rows.list.count);
	match key {
		0x20 => {
			let row = CheckBoxState::of(&cx.ui.windows, id).cursor_row;
			CheckBoxState::toggle(cx, id, row as u32);
		}
		0x25 | 0x64 => {
			let state = CheckBoxState::of_mut(&mut cx.ui.windows, id);
			let row = state.cursor_row + column_rows;
			state.cursor_row = row;
			if row >= count {
				state.cursor_row = row - column_rows;
			}
		}
		0x26 | 0x68 => {
			let state = CheckBoxState::of_mut(&mut cx.ui.windows, id);
			let row = state.cursor_row - 1;
			state.cursor_row = if row <= 0 { 0 } else { row };
		}
		0x27 | 0x66 => {
			let state = CheckBoxState::of_mut(&mut cx.ui.windows, id);
			let row = (state.cursor_row as u32).wrapping_sub(column_rows as u32) as i32;
			state.cursor_row = row;
			if row < 0 {
				state.cursor_row = column_rows + row;
			}
		}
		0x28 | 0x62 => {
			let state = CheckBoxState::of_mut(&mut cx.ui.windows, id);
			let (row, last) = (state.cursor_row + 1, count - 1);
			state.cursor_row = if row < last { row } else { last };
		}
		_ => return 0,
	}
	changed(cx, id);
	let now = CheckBoxState::of(&cx.ui.windows, id).cursor_row;
	let on = marked(cx, id, now);
	draw_row(cx, id, now, on, 1);
	Form::blit(cx, id);
	1
}

/// Its choice (a double click): its callback given the
/// checked rows' mask, or 0 without one.
pub fn check_box_chosen(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	set_dispatch(cx, id);
	let Some(callback) = CheckBoxState::of(&cx.ui.windows, id).on_choose else {
		return 0;
	};
	let mask = cx.ui.windows.part::<ListBoxBase>(id).selected as u32;
	match callback {
		CheckBoxChoose::popup_answer_checked => {
			crate::popup::popup_setters::popup_answer_checked(cx, mask)
		}
	}
}

/// Its paint: its parent's background under it (unless the
/// parent draws its own), then each row, the cursor's with its focus. Its
/// result is what the original's eax holds (the row count where it has no
/// rows), which no caller reads.
pub fn check_box_paint(cx: &mut UiCx<'_>, id: WindowId) -> Word {
	let Some(parent) = cx.ui.windows.window(id).parent else {
		return Word::Integer(0);
	};
	cx.ui.ui_defaults.handling = Some(parent);
	if dispatch::draw_control_background(cx, parent, Some(id)) == 0 {
		let surface = SurfaceAt::Form(id);
		let height = surface_height(cx, surface);
		let width = surface_width(cx, surface);
		let base = cx.ui.windows.part::<ListBoxBase>(id);
		let (x, y) = (base.x as u32, base.y as u32);
		cx.with_surfaces(SurfaceAt::Form(parent), surface, |calls, from, onto| {
			from.copy_area(
				civ3_engine::pcx::SurfaceOwner::es(calls),
				Some(onto),
				x,
				y,
				0,
				0,
				width,
				height,
			);
		});
	}
	let count = cx.ui.windows.part::<ListBoxBase>(id).rows.list.count;
	if count <= 0 {
		return Word::Integer(count as u32);
	}
	let mut row = 0;
	while row < cx.ui.windows.part::<ListBoxBase>(id).rows.list.count {
		let on = marked(cx, id, row);
		let focus = u32::from(CheckBoxState::of(&cx.ui.windows, id).cursor_row == row);
		draw_row(cx, id, row, on, focus);
		row += 1;
	}
	Word::Integer(0)
}

/// Its focus's change: redrawn.
pub fn check_box_refresh(cx: &mut UiCx<'_>, id: WindowId, unused: u32) -> u32 {
	dispatch::refresh(cx, id)
}

/// The pointer's move: the pointer's sound the first time it
/// comes onto the box, and the row under it hovered (none over a checked
/// row), the box redrawn. Its result is the original's eax, which no
/// caller reads: where it changes nothing, the part's +0x20.
pub fn check_box_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> Word {
	let row = row_at(cx.ui.windows.part::<ListBoxBase>(id), x, y);
	if cx.ui.windows.part::<ListBoxBase>(id).unknown_f8 == 0 {
		if feedback_on(cx.es) != 0 {
			feedback_play(str_mouseoverleft.get());
		}
		cx.ui.windows.part_mut::<ListBoxBase>(id).unknown_f8 = -1;
	}
	let now = cx.ui.windows.part_mut::<ListBoxBase>(id);
	if now.selected as u32 & (1u32 << (row as u32 & 31)) != 0 {
		// 0x0061f1a9, 0x0061f1bb: the original returns the part's +0x20.
		if now.hovered_row == -1 {
			return Word::Window(id);
		}
		now.hovered_row = -1;
	} else {
		now.hovered_row = row;
	}
	Word::Integer(dispatch::refresh(cx, id))
}

/// The pointer gone: no row hovered, its sound again the
/// next time it comes, the box redrawn.
pub fn check_box_forget_hover(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	let base = cx.ui.windows.part_mut::<ListBoxBase>(id);
	base.unknown_f8 = 0;
	base.hovered_row = -1;
	dispatch::refresh(cx, id)
}

impl CheckBox {
	/// The constructor: its form, its list part, its state, then its
	/// vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		list_part_construct(cx, id);
		CheckBoxState::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(check_box_vtable),
			civ3_base::vtable!(check_box_surface_vtable),
		);
		cx.ui.windows.part_mut::<ListBoxBase>(id).vtable =
			civ3_base::vtable!(check_box_part_vtable);
	}

	/// The destructor: its vtables, its state's destructor,
	/// then its list part's and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(check_box_vtable),
			civ3_base::vtable!(check_box_surface_vtable),
		);
		cx.ui.windows.part_mut::<ListBoxBase>(id).vtable =
			civ3_base::vtable!(check_box_part_vtable);
		CheckBoxState::destruct(cx, id);
		list_part_destruct(cx, id);
		Form::destruct(cx, id);
	}
}

/// (0x0061f360) The check box's scalar deleting destructor.
fn delete_check_box(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
	CheckBox::destruct(cx, id);
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, id);
	}
}

// The original's thunks adjust the form's and the list part's entries to
// the whole control; here each is the window.

pub fn check_box_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_check_box(cx, form, flags);
}

pub fn check_box_surface_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_check_box(cx, form, flags);
}

pub fn check_box_part_delete(cx: &mut UiCx<'_>, part: WindowId, flags: u32) {
	delete_check_box(cx, part, flags);
}

pub fn check_box_slot_58(cx: &mut UiCx<'_>, form: WindowId) -> Word {
	check_box_paint(cx, form)
}

pub fn check_box_slot_6c(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> Word {
	check_box_mouse_move(cx, form, x, y)
}

pub fn check_box_slot_70(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	check_box_forget_hover(cx, form, x, y)
}

pub fn check_box_slot_78(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	check_box_press(cx, form, x, y)
}

pub fn check_box_slot_90(cx: &mut UiCx<'_>, form: WindowId, key: u32) -> u32 {
	check_box_key_down(cx, form, key)
}

pub fn check_box_slot_98(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	check_box_chosen(cx, form, x, y)
}

pub fn check_box_slot_f0(cx: &mut UiCx<'_>, form: WindowId, state: u32) -> u32 {
	check_box_refresh(cx, form, state)
}

pub fn check_box_part_attach(
	cx: &mut UiCx<'_>,
	part: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> u32 {
	check_box_attach(cx, part, parent, x, y, flags)
}

pub fn check_box_part_paint(cx: &mut UiCx<'_>, part: WindowId) -> Word {
	check_box_paint(cx, part)
}
