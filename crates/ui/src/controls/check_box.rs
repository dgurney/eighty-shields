//! The check box's state: its construction and reset, its rows added, and
//! its checked rows (its list part's `selected`, a bitmask) by row and by
//! id.

use civ3_base::x86::bit;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::check_box::CheckBoxState;
use crate::controls::list_part::list_part_reset;
use crate::dispatch;
use crate::engine::form::Form;
use crate::list_box::ListBoxBase;
use crate::state::UiCx;

/// Its fields as its constructor and reset leave them, its pictures the
/// check boxes' marks.
fn reset_fields(cx: &mut UiCx<'_>, id: WindowId) {
	let images = cx.ui.check_box_images;
	let state = CheckBoxState::of_mut(&mut cx.ui.windows, id);
	state.cursor_row = 0;
	state.on_change = None;
	state.on_choose = None;
	state.images = images;
}

/// The rows' cursor on the row of `row_id` (past the last without one),
/// and its index.
fn seek(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) -> u32 {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
	if let Some(first) = rows.list.first {
		rows.list.index = 0;
		rows.list.cursor = Some(first);
		for _ in 0..rows.list.count {
			let node = &cx.es.name_nodes[rows.list.cursor.expect("a circle")];
			if node.id == row_id {
				break;
			}
			rows.list.index += 1;
			rows.list.cursor = node.next;
		}
	}
	rows.list.index as u32
}

impl CheckBoxState {
	/// The constructor (0x0061de30, after its virtual bases where it is the
	/// most derived class): its fields, and its part's last row under the
	/// mouse cleared.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		reset_fields(cx, id);
		cx.ui.windows.part_mut::<ListBoxBase>(id).unknown_f8 = 0;
	}

	/// The destructor (0x0061df10, before its virtual bases' destructors
	/// where it is the most derived class, 0x0052e3e0): its reset.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		CheckBoxState::reset_control(cx, id);
	}

	/// (0x0061df70) Its fields reset, its list part reset and its form
	/// reset.
	pub fn reset_control(cx: &mut UiCx<'_>, id: WindowId) {
		reset_fields(cx, id);
		list_part_reset(cx, id);
		Form::reset_form(cx, id);
	}

	/// (0x0061e130) A row of `text` and `row_id` added, checked where
	/// `checked` says: 3 without a text, 4 where the row is not added.
	pub fn set_text(
		cx: &mut UiCx<'_>,
		id: WindowId,
		text: Option<&[u8]>,
		row_id: i32,
		checked: u32,
	) -> i32 {
		let Some(text) = text else {
			return 3;
		};
		let count = cx.ui.windows.part::<ListBoxBase>(id).rows.list.count;
		CheckBoxState::mark(cx, id, count as u32, checked);
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		rows.name = Some(civ3_base::text::cstr::view(text).to_vec());
		rows.unknown_20 = Word::Integer(0);
		rows.tag = 0;
		if rows.add(cx.es, row_id) != 0 { 4 } else { 0 }
	}

	/// (0x0061e1a0) The row of `row_id` checked where it was not, and not
	/// where it was.
	pub fn toggle_id(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) {
		let on = if CheckBoxState::marked_id(cx, id, row_id) != 0 {
			0
		} else {
			1
		};
		CheckBoxState::mark_id(cx, id, row_id, on);
	}

	/// (0x0061e200) The row of `row_id` checked or not.
	pub fn mark_id(cx: &mut UiCx<'_>, id: WindowId, row_id: i32, on: u32) {
		let row = seek(cx, id, row_id);
		CheckBoxState::mark(cx, id, row, on);
	}

	/// (0x0061e290) Whether the row of `row_id` is checked: its bit.
	pub fn marked_id(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) -> u32 {
		let row = seek(cx, id, row_id);
		CheckBoxState::marked(cx, id, row)
	}

	/// (0x0061e1d0) Row `row` checked where it was not, and not where it
	/// was.
	pub fn toggle(cx: &mut UiCx<'_>, id: WindowId, row: u32) {
		let on = if CheckBoxState::marked(cx, id, row) != 0 {
			0
		} else {
			1
		};
		CheckBoxState::mark(cx, id, row, on);
	}

	/// (0x0061e300) Row `row`'s bit set or cleared.
	pub fn mark(cx: &mut UiCx<'_>, id: WindowId, row: u32, on: u32) {
		let base = cx.ui.windows.part_mut::<ListBoxBase>(id);
		let mask = base.selected as u32;
		base.selected = if on != 0 {
			mask | bit(row as i32)
		} else {
			mask & !bit(row as i32)
		} as i32;
	}

	/// (0x0061e340) Row `row`'s bit.
	pub fn marked(cx: &mut UiCx<'_>, id: WindowId, row: u32) -> u32 {
		cx.ui.windows.part::<ListBoxBase>(id).selected as u32 & bit(row as i32)
	}

	/// (0x0061e360) The checked rows' mask set, and the box redrawn.
	pub fn set_checked(cx: &mut UiCx<'_>, id: WindowId, mask: u32) {
		cx.ui.windows.part_mut::<ListBoxBase>(id).selected = mask as i32;
		dispatch::refresh(cx, id);
	}

	/// Whether any row is checked.
	pub fn any_checked(cx: &UiCx<'_>, id: WindowId) -> bool {
		cx.ui.windows.part::<ListBoxBase>(id).selected != 0
	}
}
