//! The text field group's virtual-base thunks. Its constructor (0x0061f4a0)
//! leaves a displacement before the form's and list part's vtables for the
//! thunks to subtract before reaching the method; here each takes the
//! window that holds the group (the group's own, or the popup's choices).

use civ3_engine::regions::WindowId;

use crate::controls::list_part::list_part_destruct;
use crate::controls::text_field::{edit_group_attach, edit_group_paint};
use crate::edit_group::EditGroupState;
use crate::engine::form::{GraphicWindow, Window};
use crate::state::UiCx;

/// The group's destructor (its state's, then its virtual bases': its list
/// part's and its form's), and its storage freed where `free`.
pub fn text_field_delete(cx: &mut UiCx<'_>, group: WindowId, free: bool) {
	EditGroupState::destruct(cx, group);
	list_part_destruct(cx, group);
	GraphicWindow::destruct(cx, group);
	if free {
		cx.ui.windows.free(cx.es, group);
	}
}

/// (0x006201a0) The focus given to the first field, or cleared from every
/// field.
pub fn text_field_set_focus(cx: &mut UiCx<'_>, group: WindowId, has_focus: u32) {
	let fields = EditGroupState::of(&cx.ui.windows, group).fields;
	if has_focus != 0 {
		if let Some(first) = fields[0] {
			crate::dispatch::on_dialog_focus(cx, first, has_focus);
		}
		return;
	}
	for field in fields.iter().take(EditGroupState::COUNT as usize).flatten() {
		crate::dispatch::on_dialog_focus(cx, *field, 0);
	}
}

/// (0x006201f0) The selected control of the form's list advanced where it
/// has one, otherwise the window's ordinary focus.
pub fn text_field_focus_next(cx: &mut UiCx<'_>, group: WindowId) {
	let controls = &cx.ui.windows.window(group).controls;
	if controls.count != 0 && controls.first.is_some() {
		let cursor = controls.cursor.expect("a list with nodes has its cursor");
		if let Some(selected) = cx.ui.control_nodes[cursor].control {
			crate::dispatch::pass_dialog_focus(cx, selected);
			return;
		}
	}
	Window::pass_dialog_focus(cx, group);
}

pub fn text_field_paint_thunk(cx: &mut UiCx<'_>, entry: WindowId) {
	edit_group_paint(cx, entry);
}

pub fn text_field_button_paint_thunk(cx: &mut UiCx<'_>, entry: WindowId) {
	edit_group_paint(cx, entry);
}

pub fn text_field_set_focus_thunk(cx: &mut UiCx<'_>, entry: WindowId, has_focus: u32) {
	text_field_set_focus(cx, entry, has_focus);
}

pub fn text_field_focus_next_thunk(cx: &mut UiCx<'_>, entry: WindowId) {
	text_field_focus_next(cx, entry);
}

pub fn text_field_make_thunk(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> u32 {
	edit_group_attach(cx, entry, parent, x, y, flags)
}
