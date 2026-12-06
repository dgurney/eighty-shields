//! The drop list's destruction, its pointer's move (which focuses it in
//! its parent) and its choice (which closes it), and its vtable thunks,
//! which reach the list box's functions with the list box's form.

use civ3_engine::audio_helpers::engine_noop_argument;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::controls::Control;
use crate::controls::list_box::list_box_attach;
use crate::controls::list_box_form::{
	list_box_chosen, list_box_forget_hover, list_box_form_slot_e8, list_box_notice_78,
	list_box_notice_98, list_box_scroll, list_box_wheel,
};
use crate::controls::list_box_input::{
	list_box_key_down, list_box_mouse_down, list_box_mouse_move, list_box_paint,
};
use crate::dispatch;
use crate::drop_list::DropList;
use crate::list_box::ListBox;
use crate::state::UiCx;

impl DropList {
	/// The destructor (0x00621fb0): no picker, then the list box's
	/// destructor.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.part_mut::<DropList>(id).picker = None;
		ListBox::destruct(cx, id);
	}
}

/// The drop list's scalar deleting destructor.
fn delete_drop_list(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	DropList::destruct(cx, form);
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, form);
	}
}

/// The pointer's move: the list focused in its parent, then the list
/// box's move.
pub fn drop_list_mouse_move(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	let parent = cx
		.ui
		.windows
		.window(form)
		.parent
		.expect("a drop list is in its picker's parent");
	dispatch::focus(cx, parent, Some(form));
	list_box_mouse_move(cx, form, x, y)
}

/// The choice: the list closed, then the list box's choice.
pub fn drop_list_chosen(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	dispatch::close(cx, form);
	list_box_chosen(cx, form, x as u32, y as u32);
}

// The form's and the list part's thunks undo the construction displacement
// of their virtual base; here each reaches the window.

pub fn drop_list_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_drop_list(cx, form, flags);
}

pub fn drop_list_surface_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_drop_list(cx, form, flags);
}

pub fn drop_list_part_delete(cx: &mut UiCx<'_>, part: WindowId, flags: u32) {
	delete_drop_list(cx, part, flags);
}

pub fn drop_list_slot_18(cx: &mut UiCx<'_>, form: WindowId) -> Option<WindowId> {
	Control::parent_slot_20(cx, form)
}

pub fn drop_list_slot_1c(
	cx: &mut UiCx<'_>,
	form: WindowId,
	bar: Option<WindowId>,
) -> Option<WindowId> {
	Control::parent_slot_24(cx, form, bar)
}

pub fn drop_list_slot_58(cx: &mut UiCx<'_>, form: WindowId) -> u32 {
	list_box_paint(cx, form)
}

pub fn drop_list_slot_64(cx: &mut UiCx<'_>, form: WindowId, delta: i32, x: i32, y: i32) {
	list_box_wheel(cx, form, delta, x as u32, y as u32);
}

pub fn drop_list_slot_6c(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	drop_list_mouse_move(cx, form, x, y)
}

pub fn drop_list_slot_70(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	list_box_forget_hover(cx, form, x as u32, y as u32);
}

pub fn drop_list_slot_78(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_mouse_down(cx, form, x, y)
}

pub fn drop_list_slot_84(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_notice_78(cx, form, x as u32, y as u32)
}

pub fn drop_list_slot_90(cx: &mut UiCx<'_>, form: WindowId, key: u32) -> u32 {
	list_box_key_down(cx, form, key)
}

pub fn drop_list_slot_98(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	drop_list_chosen(cx, form, x, y);
}

pub fn drop_list_slot_9c(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_notice_98(cx, form, x as u32, y as u32)
}

pub fn drop_list_slot_e4(cx: &mut UiCx<'_>, form: WindowId, how: i32, value: i32) -> u32 {
	list_box_form_slot_e8(cx, form, how as u32, value as u32)
}

pub fn drop_list_slot_e8(cx: &mut UiCx<'_>, form: WindowId, how: i32, value: i32) {
	list_box_scroll(cx, form, how, value);
}

pub fn drop_list_slot_f0(cx: &mut UiCx<'_>, form: WindowId, state: u32) -> u32 {
	engine_noop_argument(Word::Integer(state))
}

pub fn drop_list_part_attach(
	cx: &mut UiCx<'_>,
	part: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> i32 {
	list_box_attach(cx, part, parent, x, y, flags)
}

pub fn drop_list_part_paint(cx: &mut UiCx<'_>, part: WindowId) -> u32 {
	list_box_paint(cx, part)
}
