//! The text field group's virtual-base thunks. Its constructor (0x0061f4a0)
//! leaves a displacement before the form's and list part's vtables for the
//! thunks to subtract before reaching the method; here each takes the
//! window that holds the group (the group's own, or the popup's choices).

use civ3_engine::regions::WindowId;

use crate::controls::list_part::list_part_destruct;
use crate::controls::text_field::{text_field_group_make, text_field_group_paint};
use crate::engine::form::{Form, Window};
use crate::state::UiCx;
use crate::text_field_group::TextFieldGroupState;

/// The group's destructor (its state's, then its virtual bases': its list
/// part's and its form's), and its storage freed for flag 1.
fn destroy(cx: &mut UiCx<'_>, group: WindowId, flags: u32) -> WindowId {
	TextFieldGroupState::destruct(cx, group);
	list_part_destruct(cx, group);
	Form::destruct(cx, group);
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, group);
	}
	group
}

/// (0x006201a0) The focus given to the first field, or cleared from every
/// field.
pub fn text_field_set_focus(cx: &mut UiCx<'_>, group: WindowId, has_focus: u32) {
	let fields = TextFieldGroupState::of(&cx.ui.windows, group).fields;
	if has_focus != 0 {
		if let Some(first) = fields[0] {
			crate::dispatch::set_focus(cx, first, has_focus);
		}
		return;
	}
	for field in fields
		.iter()
		.take(TextFieldGroupState::COUNT as usize)
		.flatten()
	{
		crate::dispatch::set_focus(cx, *field, 0);
	}
}

/// (0x006201f0) The selected control of the form's list advanced where it
/// has one, otherwise the window's ordinary focus.
pub fn text_field_focus_next(cx: &mut UiCx<'_>, group: WindowId) {
	let controls = &cx.ui.windows.window(group).controls;
	if controls.count != 0 && controls.first.is_some() {
		let cursor = controls.cursor.expect("a list with nodes has its cursor");
		if let Some(selected) = cx.ui.control_nodes[cursor].control {
			crate::dispatch::advance_focus(cx, selected);
			return;
		}
	}
	Window::advance_focus(cx, group);
}

pub fn text_field_delete(cx: &mut UiCx<'_>, entry: WindowId, flags: u32) -> WindowId {
	destroy(cx, entry, flags)
}

pub fn text_field_surface_delete(cx: &mut UiCx<'_>, entry: WindowId, flags: u32) -> WindowId {
	destroy(cx, entry, flags)
}

pub fn text_field_button_delete(cx: &mut UiCx<'_>, entry: WindowId, flags: u32) -> WindowId {
	destroy(cx, entry, flags)
}

pub fn text_field_paint_thunk(cx: &mut UiCx<'_>, entry: WindowId) {
	text_field_group_paint(cx, entry);
}

pub fn text_field_button_paint_thunk(cx: &mut UiCx<'_>, entry: WindowId) {
	text_field_group_paint(cx, entry);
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
	text_field_group_make(cx, entry, parent, x, y, flags)
}
