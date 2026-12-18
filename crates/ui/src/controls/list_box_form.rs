//! The list box's methods of its form's part, whatever the class (the
//! deleting destructor; the parent's slots 0x20 and 0x24 asked where the
//! window's flags have 0x40; the row under the mouse forgotten; the
//! parent's release of the left button; the form's slots 0x78 and 0x98 with
//! `list_box_notice` set; the form's slot 0xe8; the scroll bar's notice; a
//! row chosen; the wheel). The original reaches them through thunks that
//! undo the construction displacement of their virtual base; here each
//! takes the window.

use crate::engine::auto_sound::event;
use civ3_engine::audio::SoundProxy;
use civ3_engine::regions::WindowId;

use crate::controls::BaseButton;
use crate::controls::list_box::list_box_selected_id;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, Window};
use crate::list_box::{ListBox, ListBoxBase};
use crate::state::UiCx;

fn parent_of(cx: &UiCx<'_>, id: WindowId) -> Option<WindowId> {
	cx.ui.windows.window(id).parent
}

fn forget_hover(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.part_mut::<ListBoxBase>(id).hovered_row = -1;
}

/// The deleting destructor, through each of the form's, surface's and list
/// part's vtables: the box's destructor, and its storage freed where `free`.
pub fn list_box_delete(cx: &mut UiCx<'_>, form: WindowId, free: bool) {
	ListBox::destruct(cx, form);
	if free {
		cx.ui.windows.free(cx.es, form);
	}
}

impl BaseButton {
	/// The parent's slot 0x20 (its scroll bar made), asked where the
	/// window's flags have 0x40; none otherwise.
	pub fn make_parent_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		let window = cx.ui.windows.window(id);
		let parent = window.parent;
		if window.flags & ListBox::CUSTOM_SCROLL_BARS == 0 {
			return None;
		}
		let parent = parent?;
		dispatch::on_listbox_scroll_create(cx, parent)
	}

	/// The parent's slot 0x24 (its scroll bar let go), asked where the
	/// window's flags have 0x40; the bar itself otherwise.
	pub fn release_parent_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		bar: Option<WindowId>,
	) -> Option<WindowId> {
		let window = cx.ui.windows.window(id);
		let parent = window.parent;
		if window.flags & ListBox::CUSTOM_SCROLL_BARS == 0 {
			return bar;
		}
		let Some(parent) = parent else {
			return bar;
		};
		dispatch::on_listbox_scroll_delete(cx, parent, bar)
	}
}

/// The row under the mouse forgotten (slot 0x70), and the box redrawn.
pub fn list_box_forget_hover(cx: &mut UiCx<'_>, form: WindowId, _: u32, _: u32) {
	forget_hover(cx, form);
	dispatch::redraw(cx, form);
}

/// The parent's release of the left button (its slot 0x74).
pub fn list_box_parent_left_button_up(cx: &mut UiCx<'_>, form: WindowId, x: u32, y: u32) {
	if let Some(parent) = parent_of(cx, form) {
		dispatch::on_left_click(cx, parent, x as i32, y as i32);
	}
}

/// The form's slot 0x78 with `list_box_notice` set.
pub fn list_box_notify_left_button_down(cx: &mut UiCx<'_>, form: WindowId, x: u32, y: u32) -> u32 {
	cx.ui.list_box_notice = 1;
	let result = dispatch::on_left_down(cx, form, x as i32, y as i32);
	cx.ui.list_box_notice = 0;
	result
}

/// The form's slot 0x98 with `list_box_notice` set.
pub fn list_box_notify_left_double_click(cx: &mut UiCx<'_>, form: WindowId, x: u32, y: u32) -> u32 {
	cx.ui.list_box_notice = 1;
	let result = dispatch::on_left_double_click(cx, form, x as i32, y as i32);
	cx.ui.list_box_notice = 0;
	result
}

/// The form's slot 0xe8.
pub fn list_box_form_scroll_moved(cx: &mut UiCx<'_>, form: WindowId, how: u32, value: u32) -> u32 {
	dispatch::on_scrolling(cx, form, how as i32, value as i32)
}

/// The scroll bar's notice (`how` -2 a column, -1 a row): the box scrolled
/// there (the row selected after a key's scroll), redrawn where its top
/// moved, else its old and new selected rows drawn, and blitted.
pub fn list_box_scroll(cx: &mut UiCx<'_>, form: WindowId, how: i32, value: i32) {
	cx.ui.window_system.event_window = parent_of(cx, form);
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	let top = list.top;
	let selected = list.part.selected;
	if how == -2 {
		list.top = list.part.column_rows * value;
	} else if how == -1 {
		list.top = value;
	}
	if cx.ui.scroll_bar_keyed != 0 {
		let top = cx.ui.windows.part::<ListBox>(form).top;
		ListBox::set_selected_pos(cx, form, top, 1);
	}
	if cx.ui.windows.part::<ListBox>(form).top != top {
		forget_hover(cx, form);
		dispatch::redraw(cx, form);
		return;
	}
	let now = cx.ui.windows.part::<ListBoxBase>(form).selected;
	if selected != now {
		dispatch::draw_row(cx, form, selected);
		let now = cx.ui.windows.part::<ListBoxBase>(form).selected;
		dispatch::draw_row(cx, form, now);
	}
	GraphicWindow::blit(cx, form);
}

/// A row chosen (0x006187e0): the hover forgotten, the box's callback and
/// the parent told (its slots 0xfc and 0xf8 with `list_box_notice`), and the
/// parent's sound of a choice.
pub fn list_box_chosen(cx: &mut UiCx<'_>, form: WindowId, _: u32, _: u32) {
	cx.ui.window_system.event_window = parent_of(cx, form);
	forget_hover(cx, form);
	if let Some(callback) = cx.ui.windows.part::<ListBox>(form).on_chosen {
		let id = list_box_selected_id(cx, form);
		callback.call(cx, id);
	}
	let Some(parent) = parent_of(cx, form) else {
		return;
	};
	let id = list_box_selected_id(cx, form);
	dispatch::on_double_clicked(cx, parent, id);
	let again = parent_of(cx, form).expect("the box's parent");
	list_box_selected_id(cx, form);
	dispatch::on_double_clicked_with_id(cx, again);
	let parent = parent_of(cx, form).expect("the box's parent");
	if let Some(hook) = cx.ui.windows.window(parent).event_hooks[event::DOUBLE_CLICKED] {
		SoundProxy::play(cx.es, hook);
	}
}

/// The wheel: the box of one column scrolled by a row, up for a positive
/// `delta`, and redrawn.
pub fn list_box_wheel(cx: &mut UiCx<'_>, form: WindowId, delta: i32, _: u32, _: u32) {
	if cx.ui.windows.window(form).flags & ListBox::SCROLLS_DOWN == 0 {
		return;
	}
	let list = cx.ui.windows.part_mut::<ListBox>(form);
	let top = list.top;
	if delta > 0 {
		if top <= 0 {
			return;
		}
		list.top = top - 1;
	} else {
		if top >= list.part.rows.list.count - 1 {
			return;
		}
		list.top = top + 1;
	}
	let top = list.top;
	Window::scroll_v_to(cx, form, top);
	forget_hover(cx, form);
	dispatch::redraw(cx, form);
}

/// Slot 0x64, the wheel.
pub fn list_box_input_wheel(cx: &mut UiCx<'_>, form: WindowId, delta: i32, x: i32, y: i32) {
	list_box_wheel(cx, form, delta, x as u32, y as u32);
}

/// Slot 0x84.
pub fn list_box_right_down(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_notify_left_button_down(cx, form, x as u32, y as u32)
}

/// Slot 0x9c.
pub fn list_box_right_double_click(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_notify_left_double_click(cx, form, x as u32, y as u32)
}
