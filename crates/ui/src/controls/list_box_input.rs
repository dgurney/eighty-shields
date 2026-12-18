//! The list box's paint, mouse and keys, which its vtables' thunks reach
//! with the form. Its rows are drawn by its own vtable's slot 0
//! (0x00617540), with the row and, in `list_box_shown_row`, the row's
//! place among those shown.

use crate::engine::auto_sound::event;
use civ3_base::x86::checked_div;
use civ3_engine::audio::SoundProxy;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;
use civ3_window::input::{is_key_down, key, key_to_char};

use crate::controls::list_box::list_box_selected_id;
use crate::controls::list_box_draw::{draw_background, draw_frame_lines};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::window::window_helpers::{reset_clip, surface_bounds};
use crate::list_box::{ListBox, ListBoxBase};
use crate::state::UiCx;

/// The cursor's row's lines (its item's tag), 0 for a list with no first
/// node.
fn cursor_lines(es: &EngineState, rows: &NameList) -> i32 {
	if rows.list.first.is_none() {
		return 0;
	}
	let item = rows.list.current(&es.name_nodes).expect("a row's item");
	es.name_items[item].tag as i32
}

/// The row under the mouse at (`x`, `y`) among those shown: below the
/// part's top margin, by the column and row sizes where the box has
/// columns, else by the rows' lines from the first shown. None where it is
/// above the rows, or none is.
fn row_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> Option<i32> {
	let list = cx.ui.windows.part_mut::<ListBox>(id);
	let top = list.top;
	let p = &mut list.part;
	let mut below = y - p.top_margin;
	if below < 0 {
		return None;
	}
	if p.columns != 1 {
		return Some(
			checked_div(x - p.margin, p.column_width + p.gap, "list_box_row_at") * p.column_rows
				+ checked_div(below, p.row_height + p.gap, "list_box_row_at"),
		);
	}
	p.rows.seek(cx.es, top - 1);
	let mut k = 0;
	for _ in 0..p.rows.list.count {
		if below < 0 {
			break;
		}
		k += 1;
		p.rows.list.advance(&cx.es.name_nodes);
		let lines = if p.rows.list.cursor.is_some() {
			cursor_lines(cx.es, &p.rows)
		} else {
			0
		};
		below -= (p.gap + p.row_height) * lines;
	}
	if p.rows.list.count <= 0 || k == 0 {
		return None;
	}
	Some(k - 1)
}

/// A row drawn by the box's own vtable, its place among those shown first.
fn draw_row(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
	cx.ui.list_box_shown_row = row - cx.ui.windows.part::<ListBox>(id).top;
	dispatch::draw_row(cx, id, row);
}

/// The events of the box are the parent's to handle.
fn dispatch_to_parent(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.window_system.event_window = cx.ui.windows.window(id).parent;
}

/// Each mark of the rows from the cursor's next on, `n` of them, set to
/// `on`.
fn mark_next(cx: &mut UiCx<'_>, id: WindowId, n: i32, on: u32) {
	for _ in 0..n {
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		rows.list.advance(&cx.es.name_nodes);
		let item = rows.list.current(&cx.es.name_nodes).expect("a row's item");
		cx.es.name_items[item].metadata = on;
	}
}

/// The moves of the mouse to (`x`, `y`) (0x00618cb0): the row under it
/// hovered, and selected where the box's look asks; the old and new
/// hovered rows drawn, with the box's sound; over the selected row the
/// hover goes.
pub fn list_box_mouse_move(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	if list.part.rows.list.count == 0 {
		return;
	}
	let old = list.part.hovered_row;
	list.mouse_x = x;
	list.mouse_y = y;
	let Some(k) = row_at(cx, form, x, y) else {
		return;
	};
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	let row = list.top + k;
	if row >= list.part.rows.list.count {
		return;
	}
	if row == list.part.selected {
		if list.part.hovered_row == -1 {
			return;
		}
		list.part.hovered_row = -1;
		draw_row(cx, form, old);
	} else {
		list.part.hovered_row = row;
		if list.look & 1 != 0 {
			ListBox::set_selected_pos(cx, form, row, 1);
		}
		let hovered = cx.ui.windows.part::<ListBoxBase>(form).hovered_row;
		if hovered == old {
			return;
		}
		if old != -1 {
			draw_row(cx, form, old);
		}
		let hovered = cx.ui.windows.part::<ListBoxBase>(form).hovered_row;
		draw_row(cx, form, hovered);
	}
	GraphicWindow::blit(cx, form);
}

/// A press of the mouse at (`x`, `y`) (0x00616b30): the row under it
/// selected. In a box of marks a row other than the selected one also
/// changes the marks: without Ctrl they are all cleared first; with Shift
/// those from the selected row to it are set, else its own is turned over.
/// The parent's slot 0xd4 gets -1 where the part's look asks.
pub fn list_box_mouse_down(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	dispatch_to_parent(cx, form);
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	if list.part.rows.list.count == 0 {
		return;
	}
	list.mouse_x = x;
	list.mouse_y = y;
	let Some(k) = row_at(cx, form, x, y) else {
		return;
	};
	let list = cx.ui.windows.part::<ListBox>(form);
	if k >= list.shown {
		return;
	}
	let row = list.top + k;
	if row >= list.part.rows.list.count {
		return;
	}
	if list.multi_select != 0 && row != list.part.selected {
		if !is_key_down(cx, key::CONTROL) {
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(form).rows;
			rows.seek(cx.es, -1);
			let count = rows.list.count.max(0);
			mark_next(cx, form, count, 0);
		}
		if is_key_down(cx, key::SHIFT) {
			let selected = cx.ui.windows.part::<ListBoxBase>(form).selected;
			if row > selected {
				let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(form).rows;
				rows.seek(cx.es, selected - 1);
				mark_next(cx, form, row - selected + 1, 1);
			} else {
				let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(form).rows;
				rows.seek(cx.es, row - 1);
				mark_next(cx, form, selected - row + 1, 1);
			}
		} else {
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(form).rows;
			rows.seek(cx.es, row);
			let item = rows.list.current(&cx.es.name_nodes).expect("a row's item");
			let mark = &mut cx.es.name_items[item].metadata;
			*mark = u32::from(*mark == 0);
		}
	}
	ListBox::set_selected_pos(cx, form, row, 1);
	if cx.ui.windows.part::<ListBoxBase>(form).flags & ListBoxBase::TELLS_PARENT != 0
		&& let Some(parent) = cx.ui.windows.window(form).parent
	{
		dispatch::on_button_clicked(cx, parent, -1);
	}
}

/// The paint (0x006182b0): the rows that fit counted from the top (a box
/// of one column), the background (the box's hook's, the parent's, the
/// frame's sprites, the parent's surface copied under a box with the window
/// flag 0x80000, or its colour), the frame's lines, then the rows shown of
/// each column.
pub fn list_box_paint(cx: &mut UiCx<'_>, form: WindowId) {
	let Some(parent) = cx.ui.windows.window(form).parent else {
		return;
	};
	cx.ui.window_system.event_window = Some(parent);
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	if list.part.columns == 1 && list.top >= 0 {
		list.shown = 0;
		let top = list.top;
		list.part.rows.seek(cx.es, top);
		let mut lines = 0;
		if list.part.column_rows > 0 {
			for _ in top..list.part.rows.list.count {
				lines += cursor_lines(cx.es, &list.part.rows);
				list.part.rows.list.advance(&cx.es.name_nodes);
				list.shown += 1;
				if lines >= list.part.column_rows {
					break;
				}
			}
		}
	}
	reset_clip(cx, SurfaceAt::Form(form));
	let hook = cx.ui.windows.part::<ListBox>(form).draw_row_background;
	let hooked = hook.is_some_and(|hook| hook.call(cx, form, 0, 0, None) != 0);
	if !hooked && dispatch::on_dialog_back_draw(cx, parent) == 0 {
		draw_background(cx, form);
	}
	let mut rect: UiRect = surface_bounds(cx, SurfaceAt::Form(form)).unwrap_or_default();
	let list_box = cx.ui.windows.part::<ListBoxBase>(form);
	let (count, light, dark) = (
		list_box.frame_width,
		list_box.frame_colors[0],
		list_box.frame_colors[1],
	);
	draw_frame_lines(cx, form, &mut rect, count, light, dark);
	if cx.ui.windows.part::<ListBoxBase>(form).rows.list.count == 0 {
		return;
	}
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	let top = list.top;
	list.part.rows.seek(cx.es, top - 1);
	cx.ui.list_box_shown_row = 0;
	let mut column = 0;
	while column < cx.ui.windows.part::<ListBoxBase>(form).columns {
		column += 1;
		let mut lines = 0;
		if cx.ui.windows.part::<ListBoxBase>(form).column_rows <= 0 {
			continue;
		}
		loop {
			let row = cx.ui.windows.part::<ListBox>(form).top + cx.ui.list_box_shown_row;
			dispatch::draw_row(cx, form, row);
			let next = cx.ui.list_box_shown_row + 1;
			cx.ui.list_box_shown_row = next;
			let list = cx.ui.windows.part::<ListBox>(form);
			if next == list.part.rows.list.count - list.top {
				break;
			}
			lines += cursor_lines(cx.es, &list.part.rows);
			if lines >= list.part.column_rows {
				break;
			}
		}
	}
}

/// The keys (0x00616fc0): the arrows and the keypad's move the selection
/// by a row up and down and by a column's rows left and right (in a box of
/// columns), scrolling the box to keep it shown, and tell the box's
/// callback, the parent (its slot 0x104) and the parent's selection sound;
/// another key's character (MapVirtualKeyA's) selects the next row from
/// the selected one whose text starts with it, in either case. 1 for those
/// keys, else 0.
pub fn list_box_key_down(cx: &mut UiCx<'_>, form: WindowId, key: u32) -> u32 {
	const FUNCTION: &str = "list_box_key_down";
	dispatch_to_parent(cx, form);
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	let count = list.part.rows.list.count;
	list.mouse_x = -1;
	list.mouse_y = -1;
	let mut columns = checked_div(count, list.part.column_rows, FUNCTION);
	if list.part.column_rows * columns < count {
		columns += 1;
	}
	let last_shown = list.shown + list.top - 1;
	if list.part.selected == -1 {
		list.part.selected = 0;
	}
	let (old_top, old) = (list.top, list.part.selected);
	let (top, shown, cr) = (list.top, list.shown, list.part.column_rows);
	match key {
		// VK_UP, VK_NUMPAD8
		0x26 | 0x68 => {
			if old == 0 {
				return 1;
			}
			list.part.selected = old - 1;
			// A box of columns scrolls back by the rows shown (the
			// original's jump into the Left key's code keeps them where that
			// has the column's rows).
			if shown < count && list.part.selected < top {
				list.top = if list.part.columns == 1 {
					list.part.selected
				} else {
					top - shown
				};
			}
		}
		// VK_DOWN, VK_NUMPAD2
		0x28 | 0x62 => {
			if shown < count {
				if list.part.columns == 1 {
					if (old + 1 > cr + top - 1 || old == count - 1) && top < count - 1 {
						list.top = top + 1;
					}
				} else {
					if old + 1 > last_shown && cr + top <= count - 1 {
						list.top = top + shown;
					}
					if list.part.selected == count - 1 && list.top < cr * (columns - 1) {
						list.top += shown;
					}
				}
			}
			if list.part.selected < count - 1 {
				list.part.selected += 1;
			}
		}
		// VK_LEFT, VK_NUMPAD4
		0x25 | 0x64 => {
			if list.part.columns == 1 {
				return 0;
			}
			if old >= cr {
				list.part.selected = old - cr;
			}
			if shown < count && list.part.selected < top {
				list.top = top - list.part.column_rows;
			}
		}
		// VK_RIGHT, VK_NUMPAD6
		0x27 | 0x66 => {
			if list.part.columns == 1 {
				return 0;
			}
			if shown < count {
				if old >= (list.part.columns - 1) * cr + top {
					if top + cr <= count - 1 {
						list.top = top + cr;
					}
				} else {
					let before_last = (columns - 1) * cr;
					if old >= top + before_last && top < before_last {
						list.top = top + cr;
					}
				}
			}
			if list.part.selected < (columns - 1) * list.part.column_rows {
				list.part.selected += list.part.column_rows;
			}
			list.part.selected = list.part.selected.min(count - 1);
		}
		_ => {
			if key.wrapping_sub(0x60) <= 0xf && key != 0x6c {
				return 0;
			}
			let ch = key_to_char(key & 0xfff8ffff) & 0xffff;
			if ch & 0xff == 0 {
				return 0;
			}
			let selected = list.part.selected;
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(form).rows;
			rows.seek(cx.es, selected);
			// The C runtime's tolower in the C locale, which the game never
			// leaves, on the letter as a signed char.
			let letter = i32::from(ch as u8 as i8);
			let lower = i32::from((ch as u8).to_ascii_lowercase() as i8);
			for _ in 0..rows.list.count {
				rows.list.advance(&cx.es.name_nodes);
				let first = rows.list.cursor.map_or(0, |node| {
					let item = cx.es.name_nodes[node].item.expect("a row's item");
					let name = cx.es.name_items[item].name.as_deref().unwrap_or_default();
					i32::from(name.first().copied().unwrap_or(0) as i8)
				});
				if first == letter || first == lower {
					let index = rows.list.index;
					ListBox::set_selected_pos(cx, form, index, 1);
					return 1;
				}
			}
			return 0;
		}
	}
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	let selected = list.part.selected;
	if selected < list.top || selected >= list.shown + list.top {
		list.top = selected;
	}
	let (top, columns) = (list.top, list.part.columns);
	Window::scroll_v_to(cx, form, top);
	Window::scroll_h_to(cx, form, checked_div(top, columns, FUNCTION));
	if let Some(on_select) = cx.ui.windows.part::<ListBox>(form).on_select {
		let id = list_box_selected_id(cx, form);
		on_select.call(cx, id);
	}
	if let Some(parent) = cx.ui.windows.window(form).parent {
		let id = list_box_selected_id(cx, form);
		dispatch::on_selected(cx, parent, id);
	}
	if let Some(parent) = cx.ui.windows.window(form).parent
		&& let Some(hook) = cx.ui.windows.window(parent).event_hooks[event::SELECTED]
	{
		SoundProxy::play(cx.es, hook);
	}
	if cx.ui.windows.part::<ListBox>(form).top != old_top {
		cx.ui.windows.part_mut::<ListBoxBase>(form).hovered_row = -1;
		dispatch::redraw(cx, form);
		return 1;
	}
	if old != cx.ui.windows.part::<ListBoxBase>(form).selected {
		draw_row(cx, form, old);
		let selected = cx.ui.windows.part::<ListBoxBase>(form).selected;
		draw_row(cx, form, selected);
	}
	GraphicWindow::blit(cx, form);
	1
}
