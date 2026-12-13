//! The choice controls' form and list-part slots of the popup's choices,
//! which forward to the control the script chose. The controls share the
//! choices' window and list part, which the functions take (`entry`).

use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::controls::BaseButton;
use crate::controls::check_box_form::{
	check_box_chosen, check_box_forget_hover, check_box_key_down, check_box_mouse_move,
	check_box_paint, check_box_press, check_box_refresh,
};
use crate::controls::choice_grid_input::{
	choice_grid_key, choice_grid_left_button_down, choice_grid_left_double_click,
	choice_grid_left_released, choice_grid_paint, choice_grid_refresh,
	choice_grid_right_double_click, choice_grid_right_down, choice_grid_right_released,
	choice_grid_right_up, choice_grid_select_at,
};
use crate::controls::choice_lists_draw::{
	radio_list_key_down, radio_list_mouse_down, radio_list_mouse_move, radio_list_paint,
};
use crate::controls::list_box_form::{
	list_box_chosen, list_box_forget_hover, list_box_parent_left_button_up, list_box_scroll,
	list_box_wheel,
};
use crate::controls::list_box_input::{
	list_box_key_down, list_box_mouse_down, list_box_mouse_move, list_box_paint,
};
use crate::controls::radio_list::{radio_list_chosen, radio_list_forget_hover, radio_list_refresh};
use crate::controls::text_field::edit_group_paint;
use crate::engine::form::Window;
use crate::engine::text::text_field_thunks::{text_field_focus_next, text_field_set_focus};
use crate::popup::Dialogs as Choices;
use crate::state::UiCx;

fn kind(cx: &UiCx<'_>, entry: WindowId) -> u32 {
	cx.ui.windows.part::<Choices>(entry).kind
}

pub fn popup_choices_make_parent_scroll_bar(
	cx: &mut UiCx<'_>,
	entry: WindowId,
) -> Option<WindowId> {
	if kind(cx, entry) != Choices::LIST_KIND {
		return None;
	}
	BaseButton::make_parent_scroll_bar(cx, entry)
}

pub fn popup_choices_release_parent_scroll_bar(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	bar: Option<WindowId>,
) -> Option<WindowId> {
	if kind(cx, entry) != Choices::LIST_KIND {
		return bar;
	}
	BaseButton::release_parent_scroll_bar(cx, entry, bar)
}

pub fn popup_choices_paint(cx: &mut UiCx<'_>, entry: WindowId) -> Word {
	match kind(cx, entry) {
		Choices::CHECK_KIND => check_box_paint(cx, entry),
		Choices::LIST_KIND => {
			list_box_paint(cx, entry);
			Word::Integer(0)
		}
		Choices::TEXT_KIND => {
			edit_group_paint(cx, entry);
			Word::Integer(0)
		}
		Choices::GRID_KIND => choice_grid_paint(cx, entry),
		Choices::RADIO_KIND => Word::Integer(radio_list_paint(cx, entry)),
		kind => Word::Integer(kind.wrapping_sub(1)),
	}
}

pub fn popup_choices_wheel(cx: &mut UiCx<'_>, entry: WindowId, delta: i32, x: i32, y: i32) -> u32 {
	let kind = kind(cx, entry);
	if kind != Choices::LIST_KIND {
		return kind.wrapping_sub(2);
	}
	list_box_wheel(cx, entry, delta, x as u32, y as u32);
	0
}

pub fn popup_choices_scroll(cx: &mut UiCx<'_>, entry: WindowId, how: i32, value: i32) -> u32 {
	let kind = kind(cx, entry);
	if kind != Choices::LIST_KIND {
		return kind.wrapping_sub(2);
	}
	list_box_scroll(cx, entry, how, value);
	0
}

pub fn popup_choices_mouse_move(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> Word {
	match kind(cx, entry) {
		Choices::CHECK_KIND => check_box_mouse_move(cx, entry, x, y),
		Choices::LIST_KIND => {
			list_box_mouse_move(cx, entry, x, y);
			Word::Integer(0)
		}
		Choices::GRID_KIND => Word::Integer(0),
		Choices::RADIO_KIND => Word::Integer(radio_list_mouse_move(cx, entry, x, y)),
		kind => Word::Integer(kind.wrapping_sub(1)),
	}
}

pub fn popup_choices_forget_hover(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	match kind(cx, entry) {
		Choices::CHECK_KIND => check_box_forget_hover(cx, entry),
		Choices::LIST_KIND => {
			list_box_forget_hover(cx, entry, x as u32, y as u32);
			0
		}
		Choices::GRID_KIND => 0,
		Choices::RADIO_KIND => radio_list_forget_hover(cx, entry),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_parent_left_button_up(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	x: i32,
	y: i32,
) -> u32 {
	match kind(cx, entry) {
		Choices::LIST_KIND => {
			list_box_parent_left_button_up(cx, entry, x as u32, y as u32);
			0
		}
		Choices::GRID_KIND => choice_grid_select_at(cx, entry, x, y),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_mouse_down(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	match kind(cx, entry) {
		Choices::CHECK_KIND => check_box_press(cx, entry, x, y),
		Choices::LIST_KIND => {
			list_box_mouse_down(cx, entry, x, y);
			0
		}
		Choices::GRID_KIND => choice_grid_left_button_down(cx, entry, x, y),
		Choices::RADIO_KIND => {
			radio_list_mouse_down(cx, entry, x, y);
			0
		}
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_key_down(cx: &mut UiCx<'_>, entry: WindowId, key: u32) -> u32 {
	match kind(cx, entry) {
		Choices::CHECK_KIND => check_box_key_down(cx, entry, key),
		Choices::LIST_KIND => list_box_key_down(cx, entry, key),
		Choices::GRID_KIND => choice_grid_key(cx, entry, key),
		Choices::RADIO_KIND => radio_list_key_down(cx, entry, key),
		_ => 0,
	}
}

pub fn popup_choices_chosen(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	match kind(cx, entry) {
		Choices::CHECK_KIND => check_box_chosen(cx, entry),
		Choices::LIST_KIND => {
			list_box_chosen(cx, entry, x as u32, y as u32);
			0
		}
		Choices::GRID_KIND => choice_grid_left_double_click(cx, entry, x, y),
		Choices::RADIO_KIND => radio_list_chosen(cx, entry),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_left_released(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	let kind = kind(cx, entry);
	if kind != Choices::GRID_KIND {
		return kind;
	}
	choice_grid_left_released(cx, entry, x, y)
}

/// A grid's press handler, 0 for another kind.
fn grid_press(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	x: i32,
	y: i32,
	press: fn(&mut UiCx<'_>, WindowId, i32, i32) -> u32,
) -> u32 {
	if kind(cx, entry) != Choices::GRID_KIND {
		return 0;
	}
	press(cx, entry, x, y)
}

pub fn popup_choices_right_up(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	grid_press(cx, entry, x, y, choice_grid_right_up)
}
pub fn popup_choices_right_down(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	grid_press(cx, entry, x, y, choice_grid_right_down)
}
pub fn popup_choices_right_released(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	grid_press(cx, entry, x, y, choice_grid_right_released)
}
pub fn popup_choices_right_double_click(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	grid_press(cx, entry, x, y, choice_grid_right_double_click)
}

pub fn popup_choices_refresh(cx: &mut UiCx<'_>, entry: WindowId, state: u32) -> u32 {
	match kind(cx, entry) {
		Choices::CHECK_KIND => check_box_refresh(cx, entry),
		Choices::LIST_KIND => 0,
		Choices::TEXT_KIND => {
			text_field_set_focus(cx, entry, state);
			0
		}
		Choices::GRID_KIND => choice_grid_refresh(cx, entry),
		Choices::RADIO_KIND => radio_list_refresh(cx, entry),
		kind => kind.wrapping_sub(1),
	}
}

pub fn popup_choices_focus_next(cx: &mut UiCx<'_>, entry: WindowId) -> u32 {
	match kind(cx, entry) {
		Choices::CHECK_KIND | Choices::LIST_KIND | Choices::GRID_KIND | Choices::RADIO_KIND => {
			Window::pass_dialog_focus(cx, entry);
			0
		}
		Choices::TEXT_KIND => {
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

pub fn popup_choices_form_inherited_scroll_bar(
	cx: &mut UiCx<'_>,
	entry: WindowId,
) -> Option<WindowId> {
	popup_choices_make_parent_scroll_bar(cx, entry)
}
pub fn popup_choices_form_detach_scroll_bar(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	bar: Option<WindowId>,
) -> Option<WindowId> {
	popup_choices_release_parent_scroll_bar(cx, entry, bar)
}
pub fn popup_choices_form_paint(cx: &mut UiCx<'_>, entry: WindowId) -> Word {
	popup_choices_paint(cx, entry)
}
pub fn popup_choices_form_input_wheel(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	delta: i32,
	x: i32,
	y: i32,
) -> u32 {
	popup_choices_wheel(cx, entry, delta, x, y)
}
pub fn popup_choices_form_mouse_move(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> Word {
	popup_choices_mouse_move(cx, entry, x, y)
}
pub fn popup_choices_form_input_leave(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_forget_hover(cx, entry, x, y)
}
pub fn popup_choices_form_left_button_up(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	x: i32,
	y: i32,
) -> u32 {
	popup_choices_parent_left_button_up(cx, entry, x, y)
}
pub fn popup_choices_form_left_button_down(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	x: i32,
	y: i32,
) -> u32 {
	popup_choices_mouse_down(cx, entry, x, y)
}
pub fn popup_choices_form_left_released(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_left_released(cx, entry, x, y)
}
pub fn popup_choices_form_right_up(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_right_up(cx, entry, x, y)
}
pub fn popup_choices_form_right_down(cx: &mut UiCx<'_>, entry: WindowId, x: i32, y: i32) -> u32 {
	popup_choices_right_down(cx, entry, x, y)
}
pub fn popup_choices_form_right_released(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	x: i32,
	y: i32,
) -> u32 {
	popup_choices_right_released(cx, entry, x, y)
}
pub fn popup_choices_form_press_key(cx: &mut UiCx<'_>, entry: WindowId, key: u32) -> u32 {
	popup_choices_key_down(cx, entry, key)
}
pub fn popup_choices_form_left_double_click(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	x: i32,
	y: i32,
) -> u32 {
	popup_choices_chosen(cx, entry, x, y)
}
pub fn popup_choices_form_right_double_click(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	x: i32,
	y: i32,
) -> u32 {
	popup_choices_right_double_click(cx, entry, x, y)
}
pub fn popup_choices_form_scroll_tracked(
	cx: &mut UiCx<'_>,
	entry: WindowId,
	how: i32,
	value: i32,
) -> u32 {
	popup_choices_scroll(cx, entry, how, value)
}
pub fn popup_choices_form_set_focus(cx: &mut UiCx<'_>, entry: WindowId, state: u32) -> u32 {
	popup_choices_refresh(cx, entry, state)
}
pub fn popup_choices_form_advance_focus(cx: &mut UiCx<'_>, entry: WindowId) -> u32 {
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
