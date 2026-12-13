//! The drop list's destruction, its pointer's move (which focuses it in
//! its parent) and its choice (which closes it); its other slots are the
//! list box's functions, which take the list box's form.

use civ3_engine::regions::WindowId;

use crate::controls::list_box_form::{
	list_box_chosen, list_box_notify_left_button_down, list_box_notify_left_double_click,
	list_box_wheel,
};
use crate::controls::list_box_input::{list_box_mouse_down, list_box_mouse_move};
use crate::dispatch;
use crate::drop_list::ComboBoxListBox;
use crate::list_box::ListBox;
use crate::state::UiCx;

impl ComboBoxListBox {
	/// The destructor (0x00621fb0): no picker, then the list box's
	/// destructor.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.part_mut::<ComboBoxListBox>(id).picker = None;
		ListBox::destruct(cx, id);
	}
}

/// The drop list's deleting destructor, through its form's, surface's and
/// list part's vtables.
pub fn delete_drop_list(cx: &mut UiCx<'_>, form: WindowId, free: bool) {
	ComboBoxListBox::destruct(cx, form);
	if free {
		cx.ui.windows.free(cx.es, form);
	}
}

/// The pointer's move: the list focused in its parent, then the list
/// box's move.
pub fn drop_list_mouse_move(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	let parent = cx
		.ui
		.windows
		.window(form)
		.parent
		.expect("a drop list is in its picker's parent");
	dispatch::set_dialog_focus(cx, parent, Some(form));
	list_box_mouse_move(cx, form, x, y);
}

/// The choice: the list closed, then the list box's choice.
pub fn drop_list_chosen(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	dispatch::hide(cx, form);
	list_box_chosen(cx, form, x as u32, y as u32);
}

pub fn drop_list_input_wheel(cx: &mut UiCx<'_>, form: WindowId, delta: i32, x: i32, y: i32) {
	list_box_wheel(cx, form, delta, x as u32, y as u32);
}

pub fn drop_list_left_button_down(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	list_box_mouse_down(cx, form, x, y);
}

pub fn drop_list_right_down(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_notify_left_button_down(cx, form, x as u32, y as u32)
}

pub fn drop_list_left_double_click(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	drop_list_chosen(cx, form, x, y);
}

pub fn drop_list_right_double_click(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_notify_left_double_click(cx, form, x as u32, y as u32)
}
