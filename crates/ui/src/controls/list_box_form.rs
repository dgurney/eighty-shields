//! The list box's methods of its form's part, whatever the class (the
//! deleting destructor; the parent's slots 0x20 and 0x24 asked where the
//! window's flags have 0x40; the row under the mouse forgotten; the
//! parent's release of the left button; the form's slots 0x78 and 0x98 with
//! `list_box_notice` set; the form's slot 0xe8; the scroll bar's notice; a
//! row chosen; the wheel), and its vtables' thunks. The original's thunks
//! undo the construction displacement of their virtual base; here each
//! takes the window.

use civ3_engine::audio::SoundProxy;
use civ3_engine::audio_helpers::engine_noop_argument;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::controls::Control;
use crate::controls::list_box::{list_box_attach, list_box_selected_id};
use crate::controls::list_box_input::{
	list_box_key_down, list_box_mouse_down, list_box_mouse_move, list_box_paint,
};
use crate::dispatch;
use crate::engine::form::{Form, Window};
use crate::list_box::{ListBox, ListBoxBase};
use crate::state::UiCx;

/// The event hook (0x98 in the window) that a choice plays: list_box_chosen
/// (0x006187e0)'s sound.
const choice_hook: usize = 33;

fn parent_of(cx: &UiCx<'_>, id: WindowId) -> Option<WindowId> {
	cx.ui.windows.window(id).parent
}

fn forget_hover(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.part_mut::<ListBoxBase>(id).hovered_row = -1;
}

/// The deleting destructor: the box's destructor, and its storage freed for
/// flag 1.
pub fn list_box_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	ListBox::destruct(cx, form);
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, form);
	}
}

impl Control {
	/// The parent's slot 0x20 (its scroll bar made), asked where the
	/// window's flags have 0x40; none otherwise.
	pub fn parent_slot_20(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		let window = cx.ui.windows.window(id);
		let parent = window.parent;
		if window.flags & ListBox::flag_40 == 0 {
			return None;
		}
		let parent = parent?;
		dispatch::make_scroll_bar(cx, parent)
	}

	/// The parent's slot 0x24 (its scroll bar let go), asked where the
	/// window's flags have 0x40; the bar itself otherwise.
	pub fn parent_slot_24(
		cx: &mut UiCx<'_>,
		id: WindowId,
		bar: Option<WindowId>,
	) -> Option<WindowId> {
		let window = cx.ui.windows.window(id);
		let parent = window.parent;
		if window.flags & ListBox::flag_40 == 0 {
			return bar;
		}
		let Some(parent) = parent else {
			return bar;
		};
		dispatch::release_scroll_bar(cx, parent, bar)
	}
}

/// The row under the mouse forgotten (slot 0x70), and the box redrawn.
pub fn list_box_forget_hover(cx: &mut UiCx<'_>, form: WindowId, _: u32, _: u32) {
	forget_hover(cx, form);
	dispatch::refresh(cx, form);
}

/// The parent's release of the left button (its slot 0x74).
pub fn list_box_parent_slot_74(cx: &mut UiCx<'_>, form: WindowId, x: u32, y: u32) {
	if let Some(parent) = parent_of(cx, form) {
		dispatch::left_button_up(cx, parent, x as i32, y as i32);
	}
}

/// The form's slot 0x78 with `list_box_notice` set.
pub fn list_box_notice_78(cx: &mut UiCx<'_>, form: WindowId, x: u32, y: u32) -> u32 {
	cx.ui.list_box_notice = 1;
	let result = dispatch::left_button_down(cx, form, x as i32, y as i32);
	cx.ui.list_box_notice = 0;
	result
}

/// The form's slot 0x98 with `list_box_notice` set.
pub fn list_box_notice_98(cx: &mut UiCx<'_>, form: WindowId, x: u32, y: u32) -> u32 {
	cx.ui.list_box_notice = 1;
	let result = dispatch::left_double_click(cx, form, x as i32, y as i32);
	cx.ui.list_box_notice = 0;
	result
}

/// The form's slot 0xe8.
pub fn list_box_form_slot_e8(cx: &mut UiCx<'_>, form: WindowId, how: u32, value: u32) -> u32 {
	dispatch::scroll_moved(cx, form, how as i32, value as i32)
}

/// The scroll bar's notice (`how` -2 a column, -1 a row): the box scrolled
/// there (the row selected after a key's scroll), redrawn where its top
/// moved, else its old and new selected rows drawn, and blitted.
pub fn list_box_scroll(cx: &mut UiCx<'_>, form: WindowId, how: i32, value: i32) {
	cx.ui.ui_defaults.handling = parent_of(cx, form);
	let b = cx.ui.windows.part_mut::<ListBox>(form);
	let top = b.top;
	let selected = b.part.selected;
	if how == -2 {
		b.top = b.part.column_rows * value;
	} else if how == -1 {
		b.top = value;
	}
	if cx.ui.scroll_bar_keyed != 0 {
		let top = cx.ui.windows.part::<ListBox>(form).top;
		ListBox::select_row(cx, form, top, 1);
	}
	if cx.ui.windows.part::<ListBox>(form).top != top {
		forget_hover(cx, form);
		dispatch::refresh(cx, form);
		return;
	}
	let now = cx.ui.windows.part::<ListBoxBase>(form).selected;
	if selected != now {
		dispatch::draw_row(cx, form, selected);
		let now = cx.ui.windows.part::<ListBoxBase>(form).selected;
		dispatch::draw_row(cx, form, now);
	}
	Form::blit(cx, form);
}

/// A row chosen (0x006187e0): the hover forgotten, the box's callback and
/// the parent told (its slots 0xfc and 0xf8 with `list_box_notice`), and the
/// parent's sound of a choice.
pub fn list_box_chosen(cx: &mut UiCx<'_>, form: WindowId, _: u32, _: u32) {
	cx.ui.ui_defaults.handling = parent_of(cx, form);
	forget_hover(cx, form);
	if let Some(callback) = cx.ui.windows.part::<ListBox>(form).on_chosen {
		let id = list_box_selected_id(cx, form);
		callback.call(cx, id);
	}
	let Some(parent) = parent_of(cx, form) else {
		return;
	};
	let id = list_box_selected_id(cx, form);
	dispatch::list_row_chosen(cx, parent, id);
	let notice = cx.ui.list_box_notice;
	let again = parent_of(cx, form).expect("the box's parent");
	let id = list_box_selected_id(cx, form);
	dispatch::list_row_notice(cx, again, id, notice);
	let parent = parent_of(cx, form).expect("the box's parent");
	if let Some(hook) = cx.ui.windows.window(parent).event_hooks[choice_hook] {
		SoundProxy::play(cx.es, hook);
	}
}

/// The wheel: the box of one column scrolled by a row, up for a positive
/// `delta`, and redrawn.
pub fn list_box_wheel(cx: &mut UiCx<'_>, form: WindowId, delta: i32, _: u32, _: u32) {
	if cx.ui.windows.window(form).flags & ListBox::scrolls_down == 0 {
		return;
	}
	let b = cx.ui.windows.part_mut::<ListBox>(form);
	let top = b.top;
	if delta > 0 {
		if top <= 0 {
			return;
		}
		b.top = top - 1;
	} else {
		if top >= b.part.rows.list.count - 1 {
			return;
		}
		b.top = top + 1;
	}
	let top = b.top;
	Window::scroll_v_to(cx, form, top);
	forget_hover(cx, form);
	dispatch::refresh(cx, form);
}

/// The form's deleting destructor.
pub fn list_box_delete_thunk(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	list_box_delete(cx, form, flags);
}

/// The surface's deleting destructor.
pub fn list_box_surface_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	list_box_delete(cx, form, flags);
}

/// The part's deleting destructor.
pub fn list_box_part_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	list_box_delete(cx, form, flags);
}

/// Slot 0x18.
pub fn list_box_slot_18(cx: &mut UiCx<'_>, form: WindowId) -> Option<WindowId> {
	Control::parent_slot_20(cx, form)
}

/// Slot 0x1c.
pub fn list_box_slot_1c(
	cx: &mut UiCx<'_>,
	form: WindowId,
	bar: Option<WindowId>,
) -> Option<WindowId> {
	Control::parent_slot_24(cx, form, bar)
}

/// Slot 0x58, the paint.
pub fn list_box_slot_58(cx: &mut UiCx<'_>, form: WindowId) -> u32 {
	list_box_paint(cx, form)
}

/// Slot 0x64, the wheel.
pub fn list_box_slot_64(cx: &mut UiCx<'_>, form: WindowId, delta: i32, x: i32, y: i32) {
	list_box_wheel(cx, form, delta, x as u32, y as u32);
}

/// Slot 0x6c.
pub fn list_box_slot_6c(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_mouse_move(cx, form, x, y)
}

/// Slot 0x70.
pub fn list_box_slot_70(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	list_box_forget_hover(cx, form, x as u32, y as u32);
}

/// Slot 0x74.
pub fn list_box_slot_74(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	list_box_parent_slot_74(cx, form, x as u32, y as u32);
}

/// Slot 0x78.
pub fn list_box_slot_78(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_mouse_down(cx, form, x, y)
}

/// Slot 0x84.
pub fn list_box_slot_84(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_notice_78(cx, form, x as u32, y as u32)
}

/// Slot 0x90.
pub fn list_box_slot_90(cx: &mut UiCx<'_>, form: WindowId, key: u32) -> u32 {
	list_box_key_down(cx, form, key)
}

/// Slot 0x98.
pub fn list_box_slot_98(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) {
	list_box_chosen(cx, form, x as u32, y as u32);
}

/// Slot 0x9c.
pub fn list_box_slot_9c(cx: &mut UiCx<'_>, form: WindowId, x: i32, y: i32) -> u32 {
	list_box_notice_98(cx, form, x as u32, y as u32)
}

/// Slot 0xe4.
pub fn list_box_slot_e4(cx: &mut UiCx<'_>, form: WindowId, how: i32, value: i32) -> u32 {
	list_box_form_slot_e8(cx, form, how as u32, value as u32)
}

/// Slot 0xe8.
pub fn list_box_slot_e8(cx: &mut UiCx<'_>, form: WindowId, how: i32, value: i32) {
	list_box_scroll(cx, form, how, value);
}

/// Slot 0xf0, which keeps nothing of the focus.
pub fn list_box_slot_f0(_: &mut UiCx<'_>, _: WindowId, state: u32) -> u32 {
	engine_noop_argument(Word::Integer(state))
}

/// The part's slot 4: the attach.
pub fn list_box_part_attach(
	cx: &mut UiCx<'_>,
	part: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> i32 {
	list_box_attach(cx, part, parent, x, y, flags)
}

/// The part's paint.
pub fn list_box_part_paint(cx: &mut UiCx<'_>, part: WindowId) -> u32 {
	list_box_paint(cx, part)
}
