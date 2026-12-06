//! The choice controls' form and list-part slots of the popup's choices,
//! which forward to the control the script chose. The controls share the
//! choices' window and list part, which the functions take (`entry`).

use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::controls::Control;
use crate::controls::check_box_form::{
	check_box_chosen, check_box_forget_hover, check_box_key_down, check_box_mouse_move,
	check_box_paint, check_box_press, check_box_refresh,
};
use crate::controls::choice_grid_input::{
	choice_grid_key, choice_grid_paint, choice_grid_press_7c, choice_grid_press_9c,
	choice_grid_press_78, choice_grid_press_80, choice_grid_press_84, choice_grid_press_88,
	choice_grid_press_98, choice_grid_refresh, choice_grid_select_at, engine_noop_2,
};
use crate::controls::choice_lists_draw::{
	radio_list_key_down, radio_list_mouse_down, radio_list_mouse_move, radio_list_paint,
};
use crate::controls::list_box_form::{
	list_box_chosen, list_box_forget_hover, list_box_parent_slot_74, list_box_scroll,
	list_box_wheel,
};
use crate::controls::list_box_input::{
	list_box_key_down, list_box_mouse_down, list_box_mouse_move, list_box_paint,
};
use crate::controls::radio_list::{radio_list_chosen, radio_list_forget_hover, radio_list_refresh};
use crate::controls::text_field::text_field_group_paint;
use crate::engine::form::Window;
use crate::engine::text::text_field_thunks::{text_field_focus_next, text_field_set_focus};
use crate::popup::PopupChoices as Choices;
use crate::state::UiCx;

fn kind(cx: &UiCx<'_>, entry: WindowId) -> u32 {
	cx.ui.windows.part::<Choices>(entry).kind
}

pub fn popup_choices_parent_slot_20(cx: &mut UiCx<'_>, entry: WindowId) -> Option<WindowId> {
	if kind(cx, entry) != Choices::list_kind {
		return None;
	}
	Control::parent_slot_20(cx, entry)
}

pub fn popup_choices_parent_slot_24(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	bar: Option<WindowId>,
) -> Option<WindowId> {
	if kind(cx, entry) != Choices::list_kind {
		return bar;
	}
	Control::parent_slot_24(cx, entry, bar)
}

pub fn popup_choices_paint(cx: &mut UiCx<'_>, entry: WindowId) -> Word {
	match kind(cx, entry) {
		Choices::check_kind => check_box_paint(cx, entry),
		Choices::list_kind => Word::Integer(list_box_paint(cx, entry)),
		Choices::text_kind => {
			text_field_group_paint(cx, entry);
			Word::Integer(0)
		}
		Choices::grid_kind => choice_grid_paint(cx, entry),
		Choices::radio_kind => Word::Integer(radio_list_paint(cx, entry)),
		kind => Word::Integer(kind.wrapping_sub(1)),
	}
}

pub fn popup_choices_wheel(cx: &mut UiCx<'_>, entry: WindowId, delta: i32, x: i32, y: i32) -> u32 {
	let kind = kind(cx, entry);
	if kind != Choices::list_kind {
		return kind.wrapping_sub(2);
	}
	list_box_wheel(cx, entry, delta, x as u32, y as u32);
	0
}

pub fn popup_choices_scroll(cx: &mut UiCx<'_>, entry: WindowId, how: i32, value: i32) -> u32 {
	let kind = kind(cx, entry);
	if kind != Choices::list_kind {
		return kind.wrapping_sub(2);
	}
	list_box_scroll(cx, entry, how, value);
	0
}

pub fn popup_choices_mouse_move(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> Word {
	match kind(cx, entry) {
		Choices::check_kind => check_box_mouse_move(cx, entry, x, y),
		Choices::list_kind => Word::Integer(list_box_mouse_move(cx, entry, x, y)),
		Choices::grid_kind => Word::Integer(engine_noop_2(Word::Window(entry), x as u32, y as u32)),
		Choices::radio_kind => Word::Integer(radio_list_mouse_move(cx, entry, x, y)),
		kind => Word::Integer(kind.wrapping_sub(1)),
	}
}

pub fn popup_choices_forget_hover(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	match kind(cx, entry) {
		Choices::check_kind => check_box_forget_hover(cx, entry, x, y),
		Choices::list_kind => {
			list_box_forget_hover(cx, entry, x as u32, y as u32);
			0
		}
		Choices::grid_kind => engine_noop_2(Word::Window(entry), x as u32, y as u32),
		Choices::radio_kind => radio_list_forget_hover(cx, entry, x, y),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_parent_slot_74(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	match kind(cx, entry) {
		Choices::list_kind => {
			list_box_parent_slot_74(cx, entry, x as u32, y as u32);
			0
		}
		Choices::grid_kind => choice_grid_select_at(cx, entry, x, y),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_mouse_down(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	match kind(cx, entry) {
		Choices::check_kind => check_box_press(cx, entry, x, y),
		Choices::list_kind => list_box_mouse_down(cx, entry, x, y),
		Choices::grid_kind => choice_grid_press_78(cx, entry, x, y),
		Choices::radio_kind => radio_list_mouse_down(cx, entry, x, y),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_key_down(cx: &mut UiCx<'_>, entry: WindowId, key: u32) -> u32 {
	match kind(cx, entry) {
		Choices::check_kind => check_box_key_down(cx, entry, key),
		Choices::list_kind => list_box_key_down(cx, entry, key),
		Choices::grid_kind => choice_grid_key(cx, entry, key),
		Choices::radio_kind => radio_list_key_down(cx, entry, key),
		_ => 0,
	}
}

pub fn popup_choices_chosen(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	match kind(cx, entry) {
		Choices::check_kind => check_box_chosen(cx, entry, x, y),
		Choices::list_kind => {
			list_box_chosen(cx, entry, x as u32, y as u32);
			0
		}
		Choices::grid_kind => choice_grid_press_98(cx, entry, x, y),
		Choices::radio_kind => radio_list_chosen(cx, entry, x, y),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_press_7c(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	let kind = kind(cx, entry);
	if kind != Choices::grid_kind {
		return kind;
	}
	choice_grid_press_7c(cx, entry, x, y)
}

/// A grid's press handler, 0 for another kind.
fn grid_press(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	x: i32,
	y: i32,
	press: fn(&mut UiCx<'_>, WindowId, i32, i32) -> u32,
) -> u32 {
	if kind(cx, entry) != Choices::grid_kind {
		return 0;
	}
	press(cx, entry, x, y)
}

pub fn popup_choices_press_80(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	grid_press(cx, entry, x, y, choice_grid_press_80)
}
pub fn popup_choices_press_84(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	grid_press(cx, entry, x, y, choice_grid_press_84)
}
pub fn popup_choices_press_88(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	grid_press(cx, entry, x, y, choice_grid_press_88)
}
pub fn popup_choices_press_9c(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	grid_press(cx, entry, x, y, choice_grid_press_9c)
}

pub fn popup_choices_refresh(cx: &mut UiCx<'_>, entry: WindowId, state: u32) -> u32 {
	match kind(cx, entry) {
		Choices::check_kind => check_box_refresh(cx, entry, state),
		Choices::list_kind => {
			civ3_engine::audio_helpers::engine_noop_argument(Word::Integer(state))
		}
		Choices::text_kind => {
			text_field_set_focus(cx, entry, state);
			0
		}
		Choices::grid_kind => choice_grid_refresh(cx, entry, state),
		Choices::radio_kind => radio_list_refresh(cx, entry, state),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_focus_next(cx: &mut UiCx<'_>, entry: WindowId) -> u32 {
	match kind(cx, entry) {
		Choices::check_kind | Choices::list_kind | Choices::grid_kind | Choices::radio_kind => {
			Window::advance_focus(cx, entry);
			0
		}
		Choices::text_kind => {
			text_field_focus_next(cx, entry);
			0
		}
		kind => kind.wrapping_sub(1),
	}
}

/// The list part's slot 4: the choices attached, 7 without a kind.
pub fn popup_choices_attach(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> u32 {
	Choices::attach(cx, entry, parent, x, y, flags, 7)
}

pub fn popup_choices_slot_18(cx: &mut UiCx<'_>, entry: WindowId) -> Option<WindowId> {
	popup_choices_parent_slot_20(cx, entry)
}
pub fn popup_choices_slot_1c(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	bar: Option<WindowId>,
) -> Option<WindowId> {
	popup_choices_parent_slot_24(cx, entry, bar)
}
pub fn popup_choices_slot_58(cx: &mut UiCx<'_>, entry: WindowId) -> Word {
	popup_choices_paint(cx, entry)
}
pub fn popup_choices_slot_64(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	delta: i32,
	x: i32,
	y: i32,
) -> u32 {
	popup_choices_wheel(cx, entry, delta, x, y)
}
pub fn popup_choices_slot_6c(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> Word {
	popup_choices_mouse_move(cx, entry, x, y)
}
pub fn popup_choices_slot_70(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_forget_hover(cx, entry, x, y)
}
pub fn popup_choices_slot_74(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_parent_slot_74(cx, entry, x, y)
}
pub fn popup_choices_slot_78(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_mouse_down(cx, entry, x, y)
}
pub fn popup_choices_slot_7c(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_press_7c(cx, entry, x, y)
}
pub fn popup_choices_slot_80(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_press_80(cx, entry, x, y)
}
pub fn popup_choices_slot_84(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_press_84(cx, entry, x, y)
}
pub fn popup_choices_slot_88(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_press_88(cx, entry, x, y)
}
pub fn popup_choices_slot_90(cx: &mut UiCx<'_>, entry: WindowId, key: u32) -> u32 {
	popup_choices_key_down(cx, entry, key)
}
pub fn popup_choices_slot_98(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_chosen(cx, entry, x, y)
}
pub fn popup_choices_slot_9c(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_press_9c(cx, entry, x, y)
}
pub fn popup_choices_slot_e4(cx: &mut UiCx<'_>, entry: WindowId, how: i32, value: i32) -> u32 {
	popup_choices_scroll(cx, entry, how, value)
}
pub fn popup_choices_slot_f0(cx: &mut UiCx<'_>, entry: WindowId, state: u32) -> u32 {
	popup_choices_refresh(cx, entry, state)
}
pub fn popup_choices_slot_12c(cx: &mut UiCx<'_>, entry: WindowId) -> u32 {
	popup_choices_focus_next(cx, entry)
}
pub fn popup_choices_part_paint(cx: &mut UiCx<'_>, part: WindowId) -> Word {
	popup_choices_paint(cx, part)
}
pub fn popup_choices_part_attach(
	cx: &mut UiCx<'_>,
	part: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> u32 {
	popup_choices_attach(cx, part, parent, x, y, flags)
}
