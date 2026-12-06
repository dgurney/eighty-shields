//! The windows' classes' methods that their original vtables hold, each the
//! function its slot holds: the `Window` base's, and the controls' that
//! forward to their files' functions. A slot that the original's vtable
//! lacks (past its end, or a purecall) traps.

use civ3_base::diagnostics::vtable_dropped_trap;
use civ3_engine::audio_helpers::{biq_record_destruct, engine_zero_argument};
use civ3_engine::game::folded_methods::{
	method_noop_1, method_noop_2, method_noop_3, method_zero_1, method_zero_2, method_zero_3,
	method_zero_4,
};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::timer::Word;

use crate::city::city_form_life;
use crate::controls::{list_box_form, tagged_list_box};

use crate::check_box::CheckBox;
use crate::choice_grid::ChoiceGrid;
use crate::context_menu::ContextMenu;
use crate::controls::button_input::control_ignore;
use crate::controls::check_box_form::{
	check_box_delete, check_box_part_attach, check_box_slot_6c, check_box_slot_58,
	check_box_slot_70, check_box_slot_78, check_box_slot_90, check_box_slot_98, check_box_slot_f0,
	check_box_surface_delete,
};
use crate::controls::choice_grid::choice_grid_attach_thunk;
use crate::controls::choice_grid_input::{
	choice_grid_slot_6c, choice_grid_slot_7c, choice_grid_slot_9c, choice_grid_slot_58,
	choice_grid_slot_74, choice_grid_slot_78, choice_grid_slot_80, choice_grid_slot_84,
	choice_grid_slot_88, choice_grid_slot_90, choice_grid_slot_98, choice_grid_slot_f0,
	engine_noop_2,
};
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::drop_list::{
	drop_list_delete, drop_list_part_attach, drop_list_slot_1c, drop_list_slot_6c,
	drop_list_slot_9c, drop_list_slot_18, drop_list_slot_58, drop_list_slot_64, drop_list_slot_70,
	drop_list_slot_78, drop_list_slot_84, drop_list_slot_90, drop_list_slot_98, drop_list_slot_e4,
	drop_list_slot_e8, drop_list_slot_f0, drop_list_surface_delete,
};
use crate::controls::picker::drop_list_slot_74;
use crate::controls::window;
use crate::controls::{Button, Control};
use crate::drop_list::DropList;
use crate::engine::form::{ModalPoll, SurfaceAt, Window};
use crate::file_window::FileWindow;
use crate::game_popup::NoticePopup;
use crate::list_box::{ListBox, TaggedListBox};
use crate::picker::{PickerField, PickerPopup};
use crate::popup::{GamePopup, Popup, PopupChoices};
use crate::radio_list::RadioList;
use crate::screen_statics::RightClickMenu;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::TextField;
use crate::text_field_group::TextFieldGroup;

/// A slot's integer argument as the folded methods take it.
fn int(value: i32) -> Word {
	Word::Integer(value as u32)
}

/// A slot's window argument as the folded methods take it.
fn window_word(window: Option<WindowId>) -> Word {
	window.map_or(Word::Integer(0), Word::Window)
}

impl Window {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		vtable_dropped_trap("window_vtable", 0x170, "past the class's vtable")
	}
	/// `Window* inherited_scroll_bar()`, slot 0x18.
	pub fn inherited_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		None
	}
	/// `Window* detach_scroll_bar(Window*)`, slot 0x1c.
	pub fn detach_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
	) -> Option<WindowId> {
		a0
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		civ3_engine::game::folded_methods::method_one()
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		method_noop_3(int(a0), int(a1), int(a2));
		0
	}
	/// `uint32_t input_move(int32_t, int32_t, uint32_t)`.
	pub fn input_move(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
		Window::route_move(cx, id, a0 as u32, a1 as u32, a2);
		0
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		method_noop_2(int(a0), int(a1))
	}
	/// `void input_key(uint32_t, uint32_t)`.
	pub fn input_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		Window::route_key(cx, id, a0, a1);
	}
	/// `uint32_t input_character(uint32_t)`.
	pub fn input_character(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		Window::character(cx, id, a0 as u8);
		0
	}
	/// `void input_left_down(uint32_t, int32_t, int32_t, uint32_t)`.
	pub fn input_left_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32, a2: i32, a3: u32) {
		Window::route_left_down(cx, id, a0, a1 as u32, a2 as u32, a3)
	}
	/// `uint32_t input_left_up(int32_t, int32_t, uint32_t)`.
	pub fn input_left_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
		Window::route_left_up(cx, id, a0 as u32, a1 as u32, a2);
		0
	}
	/// `void input_right_down(uint32_t, int32_t, int32_t, uint32_t)`.
	pub fn input_right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32, a2: i32, a3: u32) {
		Window::route_right_down(cx, id, a0, a1 as u32, a2 as u32, a3)
	}
	/// `uint32_t input_right_up(int32_t, int32_t, uint32_t)`.
	pub fn input_right_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
		Window::route_right_up(cx, id, a0 as u32, a1 as u32, a2);
		0
	}
	/// `void button_hovered(int32_t, uint32_t)`.
	pub fn button_hovered(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
		method_noop_2(int(a0), Word::Integer(a1))
	}
	/// `uint32_t button_repeated(int32_t)`.
	pub fn button_repeated(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		method_zero_1(int(a0))
	}
	/// `void button_released(int32_t)`.
	pub fn button_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		method_noop_1(int(a0))
	}
	/// `void button_pressed(int32_t)`.
	pub fn button_pressed(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		method_noop_1(int(a0))
	}
	/// `void button_state(int32_t, int32_t)`.
	pub fn button_state(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		method_noop_2(int(a0), int(a1))
	}
	/// `uint32_t draw_button_text(Window*, const char*, int32_t)`.
	pub fn draw_button_text(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: &[u8],
		a2: i32,
	) -> u32 {
		method_zero_3(window_word(a0), Word::Integer(0), int(a2))
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId, a0: &mut i32, a1: &mut i32) {
		vtable_dropped_trap("window_vtable", 0x180, "past the class's vtable")
	}
	/// `void advisor_screen_made()`, slot 0x184.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		vtable_dropped_trap("window_vtable", 0x184, "past the class's vtable")
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		method_noop_1(int(a0));
		0
	}
	/// `uint32_t region_mouse_move(uint32_t, uint32_t, UiRect*)`.
	pub fn region_mouse_move(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `void alternate_mouse_move(uint32_t, uint32_t)`.
	pub fn alternate_mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `uint32_t follow_number_link(uint32_t, int32_t)`, slot 0x160.
	pub fn follow_number_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		vtable_dropped_trap("window_vtable", 0x160, "past the class's vtable")
	}
	/// `uint32_t follow_name_link(uint32_t, const char*)`, slot 0x164.
	pub fn follow_name_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: &[u8]) -> u32 {
		vtable_dropped_trap("window_vtable", 0x164, "past the class's vtable")
	}
	/// `uint32_t release_key(uint32_t)`.
	pub fn release_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		method_zero_1(Word::Integer(a0))
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		method_zero_1(Word::Integer(a0))
	}
	/// `ScrollBar* make_scroll_bar()`.
	pub fn make_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		None
	}
	/// `Window* release_scroll_bar(Window*)`.
	pub fn release_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
	) -> Option<WindowId> {
		// (0x004115f0)
		a0
	}
	/// `uint32_t draw_control_background(Window*)`.
	pub fn draw_control_background(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		method_zero_1(window_word(a0))
	}
	/// `uint32_t draw_control_row(Window*, int32_t, uint32_t, UiRect*)`.
	pub fn draw_control_row(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: u32,
		a3: &mut UiRect,
	) -> u32 {
		method_zero_4(
			window_word(a0),
			int(a1),
			Word::Integer(a2),
			Word::Integer(0),
		)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		method_noop_2(int(a0), int(a1));
		0
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		method_noop_2(int(a0), int(a1));
		0
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		method_noop_2(int(a0), int(a1));
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		method_noop_2(int(a0), int(a1));
		0
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		method_noop_2(int(a0), int(a1));
		0
	}
	/// `void list_selection_notice(int32_t, uint32_t)`.
	pub fn list_selection_notice(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
		method_noop_2(int(a0), Word::Integer(a1))
	}
	/// `void list_selection(int32_t)`.
	pub fn list_selection(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		method_noop_1(int(a0))
	}
	/// `void list_row_notice(int32_t, uint32_t)`.
	pub fn list_row_notice(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
		method_noop_2(int(a0), Word::Integer(a1))
	}
	/// `void list_row_chosen(int32_t)`.
	pub fn list_row_chosen(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		method_noop_1(int(a0))
	}
	/// `void adjust_resize(int32_t*, int32_t*, uint32_t*)`.
	pub fn adjust_resize(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: &mut i32,
		a1: &mut i32,
		a2: &mut u32,
	) {
		method_noop_3(Word::Integer(0), Word::Integer(0), Word::Integer(0))
	}
	/// `void resized(uint32_t, uint32_t)`.
	pub fn resized(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `bool has_drawing_surface()`.
	pub fn has_drawing_surface(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		false
	}
	/// `void present_frame_part(Surface*, int32_t)`.
	pub fn present_frame_part(cx: &mut UiCx<'_>, id: WindowId, a0: SurfaceAt, a1: i32) {
		method_noop_2(Word::Integer(0), int(a1))
	}
	/// `uint32_t close()`, slot 0x8.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		window::window_close(cx, id);
		0
	}
	/// `void closing()`, slot 0xf8.
	pub fn closing(cx: &mut UiCx<'_>, id: WindowId) {
		biq_record_destruct();
	}
	/// `uint32_t end_modal()`, slot 0x114.
	pub fn end_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_end_modal(cx, id);
		0
	}
	/// `void focus(Window*)`, slot 0x130.
	pub fn focus(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) {
		window::window_focus(cx, id, a0)
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		method_zero_2(Word::Integer(a0), int(a1))
	}
	/// `uint32_t open(uint32_t)`, slot 0x4.
	pub fn open(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		crate::controls::window::window_open(cx, id, a0);
		0
	}
	/// `void opening()`, slot 0xfc.
	pub fn opening(cx: &mut UiCx<'_>, id: WindowId) {
		biq_record_destruct();
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		biq_record_destruct();
	}
	/// `uint32_t present()`, slot 0x128.
	pub fn present(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		biq_record_destruct()
	}
	/// `uint32_t refresh()`, slot 0x124.
	pub fn refresh(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		biq_record_destruct()
	}
	/// `void released()`, slot 0x10.
	pub fn released(cx: &mut UiCx<'_>, id: WindowId) {
		biq_record_destruct();
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		vtable_dropped_trap("window_vtable", 0x170, "past the class's vtable")
	}
	/// `int32_t run(uint32_t, uint32_t (*)(), Window*)`, slot 0x110.
	pub fn run(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: Option<ModalPoll>,
		a2: Option<WindowId>,
	) -> i32 {
		Window::run_modal(cx, id, a0, a1, a2) as i32
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		method_noop_1(Word::Integer(a0))
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		vtable_dropped_trap("window_vtable", 0x174, "past the class's vtable")
	}
	/// `uint32_t region_left_double_click(uint32_t, uint32_t, UiRect*)`.
	pub fn region_left_double_click(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `void alternate_left_double_click(uint32_t, uint32_t)`.
	pub fn alternate_left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `uint32_t region_left_up(uint32_t, uint32_t, UiRect*)`.
	pub fn region_left_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `void alternate_left_up(uint32_t, uint32_t)`.
	pub fn alternate_left_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `uint32_t region_left_down(uint32_t, uint32_t, UiRect*)`.
	pub fn region_left_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `void alternate_left_down(uint32_t, uint32_t)`.
	pub fn alternate_left_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `uint32_t region_left_released(uint32_t, uint32_t, UiRect*)`.
	pub fn region_left_released(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		method_noop_2(int(a0), int(a1));
		0
	}
	/// `void alternate_left_released(uint32_t, uint32_t)`.
	pub fn alternate_left_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `uint32_t region_right_double_click(uint32_t, uint32_t, UiRect*)`.
	pub fn region_right_double_click(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `void right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `void alternate_right_double_click(uint32_t, uint32_t)`.
	pub fn alternate_right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `uint32_t region_right_up(uint32_t, uint32_t, UiRect*)`.
	pub fn region_right_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `void alternate_right_up(uint32_t, uint32_t)`.
	pub fn alternate_right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `uint32_t region_right_down(uint32_t, uint32_t, UiRect*)`.
	pub fn region_right_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `void alternate_right_down(uint32_t, uint32_t)`.
	pub fn alternate_right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `uint32_t region_right_released(uint32_t, uint32_t, UiRect*)`.
	pub fn region_right_released(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		method_zero_3(Word::Integer(a0), Word::Integer(a1), Word::Integer(0))
	}
	/// `void right_released(uint32_t, uint32_t)`.
	pub fn right_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
	/// `void alternate_right_released(uint32_t, uint32_t)`.
	pub fn alternate_right_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		method_noop_2(Word::Integer(a0), Word::Integer(a1))
	}
}

impl CheckBox {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		check_box_delete(cx, id, flags);
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		check_box_slot_70(cx, id, a0, a1);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		check_box_slot_6c(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		check_box_slot_90(cx, id, a0)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		check_box_slot_78(cx, id, a0, a1)
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		check_box_slot_98(cx, id, a0, a1)
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		check_box_slot_58(cx, id);
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		check_box_slot_f0(cx, id, a0);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		check_box_surface_delete(cx, id, flags);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: i32,
		a3: u32,
	) -> i32 {
		check_box_part_attach(cx, id, a0, a1, a2, a3) as i32
	}
}

impl ChoiceGrid {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		vtable_dropped_trap("choice_grid_form_vtable", 0x0, "grid_complete")
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		choice_grid_slot_6c(cx, id, a0 as u32, a1 as u32);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		choice_grid_slot_6c(cx, id, a0, a1);
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		choice_grid_slot_90(cx, id, a0)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		choice_grid_slot_74(cx, id, a0, a1)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		choice_grid_slot_78(cx, id, a0, a1)
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		choice_grid_slot_98(cx, id, a0, a1)
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		choice_grid_slot_58(cx, id);
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		choice_grid_slot_f0(cx, id, a0);
	}
	/// `void right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		choice_grid_slot_9c(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		choice_grid_slot_7c(cx, id, a0, a1)
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		choice_grid_slot_80(cx, id, a0 as i32, a1 as i32);
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		choice_grid_slot_84(cx, id, a0 as i32, a1 as i32);
	}
	/// `void right_released(uint32_t, uint32_t)`.
	pub fn right_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		choice_grid_slot_88(cx, id, a0 as i32, a1 as i32);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		vtable_dropped_trap("choice_grid_surface_vtable", 0xc, "grid_complete")
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: i32,
		a3: u32,
	) -> i32 {
		choice_grid_attach_thunk(cx, id, a0, a1, a2, a3) as i32
	}
}

impl ContextMenu {
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		engine_noop_2(Word::Window(id), a0 as u32, a1 as u32);
	}
	/// `uint32_t close()`, slot 0x8.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		window_dismiss(cx, id);
		0
	}
}

impl RightClickMenu {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::game::folded_methods::form_poll_network(cx)
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		RightClickMenu::wheel(cx, id, a0, a1, a2);
		0
	}
}

impl Control {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		Control::reset(cx, id);
		0
	}
	/// `uint32_t release_key(uint32_t)`.
	pub fn release_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		engine_zero_argument(a0)
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		engine_zero_argument(a0)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		Control::click(cx, id, a0 as u32, a1 as u32);
		0
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		Control::press(cx, id, a0 as u32, a1 as u32);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		control_ignore(Word::Window(id), a0, a1 as u32)
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		Control::button_up(cx, id, a0 as u32, a1 as u32);
		0
	}
}

impl Button {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		Button::reset_button(cx, id);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		Button::reset_button(cx, id)
	}
}

impl FileWindow {
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		FileWindow::clicked(cx, id, a0);
		0
	}
	/// `Window* release_scroll_bar(Window*)`.
	pub fn release_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
	) -> Option<WindowId> {
		None
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		FileWindow::list_slot_e4(cx, id, a0, a1)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		FileWindow::list_slot_e8(cx, id, a0, a1)
	}
	/// `void list_selection(int32_t)`.
	pub fn list_selection(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		FileWindow::chosen(cx, id, a0 as u32);
	}
	/// `void list_row_chosen(int32_t)`.
	pub fn list_row_chosen(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		FileWindow::ok(cx, id, a0 as u32);
	}
	/// `uint32_t close()`, slot 0x8.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		FileWindow::hide(cx, id);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		FileWindow::on_key(cx, id, a0, a1 as u32);
		0
	}
	/// `uint32_t open(uint32_t)`, slot 0x4.
	pub fn open(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		FileWindow::show(cx, id, a0);
		0
	}
}

impl ListBox {
	/// `Window* inherited_scroll_bar()`, slot 0x18.
	pub fn inherited_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		list_box_form::list_box_slot_18(cx, id)
	}
	/// `Window* detach_scroll_bar(Window*)`, slot 0x1c.
	pub fn detach_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
	) -> Option<WindowId> {
		list_box_form::list_box_slot_1c(cx, id, a0)
	}
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		list_box_form::list_box_delete_thunk(cx, id, flags);
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		list_box_form::list_box_slot_64(cx, id, a0, a1, a2);
		0
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		list_box_form::list_box_slot_70(cx, id, a0, a1);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		list_box_form::list_box_slot_6c(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		list_box_form::list_box_slot_90(cx, id, a0)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		list_box_form::list_box_slot_74(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		list_box_form::list_box_slot_78(cx, id, a0, a1)
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		list_box_form::list_box_slot_98(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		list_box_form::list_box_slot_e4(cx, id, a0, a1)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		list_box_form::list_box_slot_e8(cx, id, a0, a1);
		0
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		list_box_form::list_box_slot_58(cx, id);
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		list_box_form::list_box_slot_f0(cx, id, a0);
	}
	/// `void right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		list_box_form::list_box_slot_9c(cx, id, a0 as i32, a1 as i32);
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		list_box_form::list_box_slot_84(cx, id, a0 as i32, a1 as i32);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		list_box_form::list_box_surface_delete(cx, id, flags);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: i32,
		a3: u32,
	) -> i32 {
		list_box_form::list_box_part_attach(cx, id, a0, a1, a2, a3)
	}
	/// `void draw_row(int32_t)`.
	pub fn draw_row(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		ListBox::draw_list_row(cx, id, a0);
	}
}

impl DropList {
	/// `Window* inherited_scroll_bar()`, slot 0x18.
	pub fn inherited_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		drop_list_slot_18(cx, id)
	}
	/// `Window* detach_scroll_bar(Window*)`, slot 0x1c.
	pub fn detach_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
	) -> Option<WindowId> {
		drop_list_slot_1c(cx, id, a0)
	}
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		drop_list_delete(cx, id, flags);
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		drop_list_slot_64(cx, id, a0, a1, a2);
		0
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		drop_list_slot_70(cx, id, a0, a1)
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		drop_list_slot_6c(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		drop_list_slot_90(cx, id, a0)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		drop_list_slot_74(cx, id, a0, a1)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		drop_list_slot_78(cx, id, a0, a1)
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		drop_list_slot_98(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		drop_list_slot_e4(cx, id, a0, a1)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		drop_list_slot_e8(cx, id, a0, a1);
		0
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		drop_list_slot_58(cx, id);
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		drop_list_slot_f0(cx, id, a0);
	}
	/// `void right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		drop_list_slot_9c(cx, id, a0 as i32, a1 as i32);
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		drop_list_slot_84(cx, id, a0 as i32, a1 as i32);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		drop_list_surface_delete(cx, id, flags);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: i32,
		a3: u32,
	) -> i32 {
		drop_list_part_attach(cx, id, a0, a1, a2, a3)
	}
}

impl PopupChoices {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		civ3_base::diagnostics::vtable_dropped_trap(
			"popup_choices_form_vtable",
			0x170,
			"past the class's vtable",
		)
	}
	/// `Window* inherited_scroll_bar()`, slot 0x18.
	pub fn inherited_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		crate::popup::popup_choices_dispatch::popup_choices_slot_18(cx, id)
	}
	/// `Window* detach_scroll_bar(Window*)`, slot 0x1c.
	pub fn detach_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
	) -> Option<WindowId> {
		crate::popup::popup_choices_dispatch::popup_choices_slot_1c(cx, id, a0)
	}
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		crate::popup::popup_choices_parts::popup_choices_delete(cx, id, flags);
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		civ3_engine::game::folded_methods::method_one()
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_slot_64(cx, id, a0, a1, a2)
	}
	/// `uint32_t input_move(int32_t, int32_t, uint32_t)`.
	pub fn input_move(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
		crate::engine::form::Window::route_move(cx, id, a0 as u32, a1 as u32, a2);
		0
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_70(cx, id, a0, a1);
	}
	/// `void input_key(uint32_t, uint32_t)`.
	pub fn input_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::engine::form::Window::route_key(cx, id, a0, a1);
	}
	/// `uint32_t input_character(uint32_t)`.
	pub fn input_character(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		crate::engine::form::Window::character(cx, id, a0 as u8);
		0
	}
	/// `void input_left_down(uint32_t, int32_t, int32_t, uint32_t)`.
	pub fn input_left_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32, a2: i32, a3: u32) {
		crate::engine::form::Window::route_left_down(cx, id, a0, a1 as u32, a2 as u32, a3);
	}
	/// `uint32_t input_left_up(int32_t, int32_t, uint32_t)`.
	pub fn input_left_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
		crate::engine::form::Window::route_left_up(cx, id, a0 as u32, a1 as u32, a2);
		0
	}
	/// `void input_right_down(uint32_t, int32_t, int32_t, uint32_t)`.
	pub fn input_right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32, a2: i32, a3: u32) {
		crate::engine::form::Window::route_right_down(cx, id, a0, a1 as u32, a2 as u32, a3);
	}
	/// `uint32_t input_right_up(int32_t, int32_t, uint32_t)`.
	pub fn input_right_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
		crate::engine::form::Window::route_right_up(cx, id, a0 as u32, a1 as u32, a2);
		0
	}
	/// `int32_t hit_frame(int32_t, int32_t)`.
	pub fn hit_frame(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> i32 {
		crate::engine::form::Window::hit_frame(cx, id, a0, a1)
	}
	/// `void button_hovered(int32_t, uint32_t)`.
	pub fn button_hovered(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t button_repeated(int32_t)`.
	pub fn button_repeated(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		let _ = a0;
		0
	}
	/// `void button_released(int32_t)`.
	pub fn button_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		let _ = a0;
	}
	/// `void button_pressed(int32_t)`.
	pub fn button_pressed(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		let _ = a0;
	}
	/// `void button_state(int32_t, int32_t)`.
	pub fn button_state(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		let _ = (a0, a1);
	}
	/// `uint32_t draw_button_text(Window*, const char*, int32_t)`.
	pub fn draw_button_text(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: &[u8],
		a2: i32,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId, a0: &mut i32, a1: &mut i32) {
		civ3_base::diagnostics::vtable_dropped_trap(
			"popup_choices_form_vtable",
			0x180,
			"past the class's vtable",
		)
	}
	/// `void advisor_screen_made()`, slot 0x184.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_base::diagnostics::vtable_dropped_trap(
			"popup_choices_form_vtable",
			0x184,
			"past the class's vtable",
		)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		let _ = a0;
		0
	}
	/// `void advance_focus()`.
	pub fn advance_focus(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_12c(cx, id);
	}
	/// `uint32_t region_mouse_move(uint32_t, uint32_t, UiRect*)`.
	pub fn region_mouse_move(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_6c(cx, id, a0 as i32, a1 as i32);
	}
	/// `void alternate_mouse_move(uint32_t, uint32_t)`.
	pub fn alternate_mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t follow_number_link(uint32_t, int32_t)`, slot 0x160.
	pub fn follow_number_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		let _ = (a0, a1);
		1
	}
	/// `uint32_t follow_name_link(uint32_t, const char*)`, slot 0x164.
	pub fn follow_name_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: &[u8]) -> u32 {
		let _ = (a0, a1);
		1
	}
	/// `uint32_t release_key(uint32_t)`.
	pub fn release_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		let _ = a0;
		0
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_slot_90(cx, id, a0)
	}
	/// `ScrollBar* make_scroll_bar()`.
	pub fn make_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		None
	}
	/// `Window* release_scroll_bar(Window*)`.
	pub fn release_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
	) -> Option<WindowId> {
		a0
	}
	/// `uint32_t draw_control_background(Window*)`.
	pub fn draw_control_background(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		let _ = a0;
		0
	}
	/// `uint32_t draw_control_row(Window*, int32_t, uint32_t, UiRect*)`.
	pub fn draw_control_row(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: u32,
		a3: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2, a3);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_slot_74(cx, id, a0, a1)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_slot_78(cx, id, a0, a1)
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_slot_98(cx, id, a0, a1)
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_slot_e4(cx, id, a0, a1)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_slot_e4(cx, id, a0, a1)
	}
	/// `void list_selection_notice(int32_t, uint32_t)`.
	pub fn list_selection_notice(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `void list_selection(int32_t)`.
	pub fn list_selection(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		let _ = a0;
	}
	/// `void list_row_notice(int32_t, uint32_t)`.
	pub fn list_row_notice(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `void list_row_chosen(int32_t)`.
	pub fn list_row_chosen(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		let _ = a0;
	}
	/// `void adjust_resize(int32_t*, int32_t*, uint32_t*)`.
	pub fn adjust_resize(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: &mut i32,
		a1: &mut i32,
		a2: &mut u32,
	) {
		let _ = (a0, a1, a2);
	}
	/// `void resized(uint32_t, uint32_t)`.
	pub fn resized(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `bool has_drawing_surface()`.
	pub fn has_drawing_surface(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		true
	}
	/// `void draw_frame()`.
	pub fn draw_frame(cx: &mut UiCx<'_>, id: WindowId) {
		crate::engine::form::Form::draw_frame(cx, id);
	}
	/// `void draw_frame_surfaces(int32_t)`.
	pub fn draw_frame_surfaces(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		crate::engine::form::Form::draw_frame_parts(cx, id, a0);
	}
	/// `void present_frame_part(Surface*, int32_t)`.
	pub fn present_frame_part(cx: &mut UiCx<'_>, id: WindowId, a0: SurfaceAt, a1: i32) {
		let _ = (a0, a1);
	}
	/// `void paint_surface(UiRect*)`.
	pub fn paint_surface(cx: &mut UiCx<'_>, id: WindowId, a0: Option<&mut UiRect>) {
		crate::engine::form::Form::paint_surface(cx, id, a0);
	}
	/// `void paint_frame(UiRect*, int32_t)`.
	pub fn paint_frame(cx: &mut UiCx<'_>, id: WindowId, a0: Option<&mut UiRect>, a1: i32) {
		crate::engine::form::Window::paint_frame(cx, id, a0, a1);
	}
	/// `uint32_t close()`, slot 0x8.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_close(cx, id);
		0
	}
	/// `void closing()`, slot 0xf8.
	pub fn closing(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `uint32_t end_modal()`, slot 0x114.
	pub fn end_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_end_modal(cx, id);
		0
	}
	/// `void focus(Window*)`, slot 0x130.
	pub fn focus(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) {
		crate::controls::window::window_focus(cx, id, a0);
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		let _ = (a0, a1);
		0
	}
	/// `uint32_t open(uint32_t)`, slot 0x4.
	pub fn open(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		crate::controls::window::window_open(cx, id, a0);
		0
	}
	/// `void opening()`, slot 0xfc.
	pub fn opening(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_58(cx, id);
	}
	/// `uint32_t present()`, slot 0x128.
	pub fn present(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::game::folded_methods::form_slot_present(cx, id)
	}
	/// `uint32_t refresh()`, slot 0x124.
	pub fn refresh(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_refresh(cx, id);
		0
	}
	/// `void released()`, slot 0x10.
	pub fn released(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_base::diagnostics::vtable_dropped_trap(
			"popup_choices_form_vtable",
			0x170,
			"past the class's vtable",
		)
	}
	/// `uint32_t resize(int32_t, int32_t, uint32_t, uint32_t)`, slot 0xc.
	pub fn resize(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32, a3: u32) -> u32 {
		crate::engine::form::Form::resize(cx, id, a0, a1, a2, a3)
	}
	/// `int32_t run(uint32_t, uint32_t (*)(), Window*)`, slot 0x110.
	pub fn run(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: Option<ModalPoll>,
		a2: Option<WindowId>,
	) -> i32 {
		crate::engine::form::Window::run_modal(cx, id, a0, a1, a2) as i32
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_f0(cx, id, a0);
	}
	/// `void draw_caption(const char*, Surface*)`.
	pub fn draw_caption(cx: &mut UiCx<'_>, id: WindowId, a0: &[u8], a1: SurfaceAt) {
		let _ = (a0, a1);
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		civ3_base::diagnostics::vtable_dropped_trap(
			"popup_choices_form_vtable",
			0x174,
			"past the class's vtable",
		)
	}
	/// `uint32_t region_left_double_click(uint32_t, uint32_t, UiRect*)`.
	pub fn region_left_double_click(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void alternate_left_double_click(uint32_t, uint32_t)`.
	pub fn alternate_left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t region_right_double_click(uint32_t, uint32_t, UiRect*)`.
	pub fn region_right_double_click(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_9c(cx, id, a0 as i32, a1 as i32);
	}
	/// `void alternate_right_double_click(uint32_t, uint32_t)`.
	pub fn alternate_right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t region_left_up(uint32_t, uint32_t, UiRect*)`.
	pub fn region_left_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void alternate_left_up(uint32_t, uint32_t)`.
	pub fn alternate_left_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t region_left_down(uint32_t, uint32_t, UiRect*)`.
	pub fn region_left_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void alternate_left_down(uint32_t, uint32_t)`.
	pub fn alternate_left_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t region_left_released(uint32_t, uint32_t, UiRect*)`.
	pub fn region_left_released(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_slot_7c(cx, id, a0, a1)
	}
	/// `void alternate_left_released(uint32_t, uint32_t)`.
	pub fn alternate_left_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t region_right_up(uint32_t, uint32_t, UiRect*)`.
	pub fn region_right_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_80(cx, id, a0 as i32, a1 as i32);
	}
	/// `void alternate_right_up(uint32_t, uint32_t)`.
	pub fn alternate_right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t region_right_down(uint32_t, uint32_t, UiRect*)`.
	pub fn region_right_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_84(cx, id, a0 as i32, a1 as i32);
	}
	/// `void alternate_right_down(uint32_t, uint32_t)`.
	pub fn alternate_right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `uint32_t region_right_released(uint32_t, uint32_t, UiRect*)`.
	pub fn region_right_released(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: u32,
		a1: u32,
		a2: &mut UiRect,
	) -> u32 {
		let _ = (a0, a1, a2);
		0
	}
	/// `void right_released(uint32_t, uint32_t)`.
	pub fn right_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_slot_88(cx, id, a0 as i32, a1 as i32);
	}
	/// `void alternate_right_released(uint32_t, uint32_t)`.
	pub fn alternate_right_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let _ = (a0, a1);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		crate::popup::popup_choices_parts::popup_choices_surface_delete(cx, id, flags);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: i32,
		a3: u32,
	) -> i32 {
		crate::popup::popup_choices_dispatch::popup_choices_part_attach(cx, id, a0, a1, a2, a3)
			as i32
	}
	/// `uint32_t make(int32_t, int32_t, int32_t, uint32_t)`.
	pub fn make(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32, a3: u32) -> u32 {
		cx.with_surface(
			crate::engine::form::SurfaceAt::Form(id),
			|calls, surface| civ3_engine::pcx::Surface::make(surface, calls, a0, a1, a2, a3),
		)
	}
	/// `uint32_t release()`.
	pub fn release(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let es = &mut *cx.es;
		cx.ui
			.windows
			.part_mut::<crate::engine::form::Form>(id)
			.surface
			.release(es)
	}
}

impl TaggedListBox {
	/// `Window* inherited_scroll_bar()`, slot 0x18.
	pub fn inherited_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		city_form_life::tagged_list_box_slot_18(cx, id)
	}
	/// `Window* detach_scroll_bar(Window*)`, slot 0x1c.
	pub fn detach_scroll_bar(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
	) -> Option<WindowId> {
		city_form_life::tagged_list_box_slot_1c(cx, id, a0)
	}
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		tagged_list_box::tagged_list_box_form_delete(cx, id, flags);
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		city_form_life::tagged_list_box_slot_64(cx, id, a0, a1 as u32, a2 as u32)
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		city_form_life::tagged_list_box_slot_70(cx, id, a0 as u32, a1 as u32);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		city_form_life::tagged_list_box_slot_6c(cx, id, a0, a1);
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		city_form_life::tagged_list_box_key_down(cx, id, a0)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		city_form_life::tagged_list_box_slot_74(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		city_form_life::tagged_list_box_slot_78(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		city_form_life::tagged_list_box_slot_98(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		city_form_life::tagged_list_box_slot_e4(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		city_form_life::tagged_list_box_slot_e8(cx, id, a0, a1)
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		city_form_life::tagged_list_box_slot_58(cx, id);
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		city_form_life::tagged_list_box_slot_f0(cx, id, a0);
	}
	/// `void right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		city_form_life::tagged_list_box_slot_9c(cx, id, a0, a1);
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		tagged_list_box::tagged_list_box_slot_84(cx, id, a0, a1);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		tagged_list_box::tagged_list_box_surface_delete(cx, id, flags);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: i32,
		a3: u32,
	) -> i32 {
		city_form_life::tagged_list_box_part_attach(cx, id, a0, a1, a2, a3) as i32
	}
}

impl PickerField {
	/// `uint32_t input_move(int32_t, int32_t, uint32_t)`: the move's answer
	/// as the original leaves it in eax, the picker's address where it does
	/// not set the cursor. Nothing reads it (jgl's window procedure drops
	/// the sink's answer), so the picker's handle's slot stands for it.
	pub fn input_move(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
		match PickerField::move_over(cx, id, a0 as u32, a1 as u32, a2) {
			civ3_engine::timer::Word::Integer(value) => value,
			civ3_engine::timer::Word::Object(object) => object.index() + 1,
			civ3_engine::timer::Word::Window(window) => window.index() + 1,
		}
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		PickerField::toggle(cx, id, a0 as u32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		PickerField::press(cx, id, a0, a1)
	}
}

impl Popup {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		civ3_base::diagnostics::vtable_short_call_trap("Popup::load_script", 2, 7)
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::Popup::none_shown(cx, id)
	}
	/// `int32_t hit_frame(int32_t, int32_t)`.
	pub fn hit_frame(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> i32 {
		crate::popup::Popup::hit_test(cx, id, a0, a1) as i32
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId, a0: &mut i32, a1: &mut i32) {
		crate::popup::Popup::set_choices_word_14e4(cx, id, *a0 as u32);
		let _ = a1;
	}
	/// `void advisor_screen_made()`, slot 0x184.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::Popup::prepare(cx, id);
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		crate::popup::Popup::answer(cx, id, a0)
	}
	/// `uint32_t release_key(uint32_t)`.
	pub fn release_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		crate::popup::Popup::movable1(cx, id, a0)
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		crate::popup::Popup::take_answer(cx, id, a0)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::controls::choice_grid_input::engine_noop_2(Word::Window(id), a0 as u32, a1 as u32)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::popup::Popup::click_region(cx, id, a0, a1)
	}
	/// `void draw_frame_surfaces(int32_t)`.
	pub fn draw_frame_surfaces(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		crate::popup::Popup::draw_picture(cx, id, a0);
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		crate::popup::Popup::movable2(cx, id, a0, a1 as u32)
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::Popup::draw_text(cx, id);
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_base::diagnostics::vtable_short_call_trap("Popup::load_script", 1, 7)
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		civ3_engine::audio_helpers::biq_record_destruct()
	}
	/// `void refresh_answer()`.
	pub fn refresh_answer(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `uint32_t prepare_to_show()`.
	pub fn prepare_to_show(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::Popup::prepare(cx, id)
	}
	/// `void layout_window()`.
	pub fn layout_window(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `void window_created()`.
	pub fn window_created(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `void position_buttons(int32_t*, int32_t*, uint32_t*)`.
	pub fn position_buttons(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: &mut i32,
		a1: &mut i32,
		a2: &mut u32,
	) {
		let _ = (a0, a1, a2);
	}
	/// `uint32_t can_show()`.
	pub fn can_show(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		civ3_engine::game::folded_methods::method_one()
	}
	/// `uint32_t draw_background()`.
	pub fn draw_background(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		0
	}
	/// `void layout_buttons()`.
	pub fn layout_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `void finish_layout()`.
	pub fn finish_layout(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `void reset_contents()`.
	pub fn reset_contents(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `void begin_contents()`.
	pub fn begin_contents(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `uint32_t read_directive(char*)`.
	pub fn read_directive(cx: &mut UiCx<'_>, id: WindowId, a0: &[u8]) -> u32 {
		crate::popup::game_popup::popup_slot_1ac(0, 0)
	}
	/// `int32_t set_script_text(const char*, const char*, int32_t, const char*, uint32_t, Window*)`.
	pub fn set_script_text(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: &[u8],
		a1: &[u8],
		a2: i32,
		a3: Option<&[u8]>,
		a4: u32,
		a5: Option<WindowId>,
	) -> i32 {
		crate::popup::Popup::load_script(cx, id, Some(a0), Some(a1), a2, a3, a4, a5) as i32
	}
}

impl GamePopup {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		civ3_base::diagnostics::vtable_short_call_trap("GamePopup::load_game_script", 2, 7)
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::GamePopup::poll(cx, id)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		crate::popup::GamePopup::game_answer(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::popup::GamePopup::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t follow_number_link(uint32_t, int32_t)`, slot 0x160.
	pub fn follow_number_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		crate::popup::GamePopup::show_civilopedia_entry(cx, id, a0 as i32, a1)
	}
	/// `uint32_t follow_name_link(uint32_t, const char*)`, slot 0x164.
	pub fn follow_name_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: &[u8]) -> u32 {
		crate::popup::GamePopup::open_civilopedia(cx, id, a0 as i32, a1)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::popup::GamePopup::close_with_head(cx, id, a0 as u32, a1 as u32);
		0
	}
	/// `void closing()`, slot 0xf8.
	pub fn closing(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::close_head(cx, id);
	}
	/// `void opening()`, slot 0xfc.
	pub fn opening(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::show_head(cx, id);
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_base::diagnostics::vtable_short_call_trap("GamePopup::load_game_script", 1, 7)
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::GamePopup::hide_head(cx, id);
		0
	}
	/// `void refresh_answer()`.
	pub fn refresh_answer(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::hide_head(cx, id);
	}
	/// `void position_buttons(int32_t*, int32_t*, uint32_t*)`.
	pub fn position_buttons(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: &mut i32,
		a1: &mut i32,
		a2: &mut u32,
	) {
		crate::popup::GamePopup::text_limit(cx, id, a0, 0, 0);
		let _ = (a1, a2);
	}
	/// `uint32_t can_show()`.
	pub fn can_show(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::GamePopup::begin_showing(cx, id) as u32
	}
	/// `void finish_layout()`.
	pub fn finish_layout(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::place_beside_head(cx, id);
	}
	/// `void reset_contents()`.
	pub fn reset_contents(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::hide_head(cx, id);
	}
	/// `void begin_contents()`.
	pub fn begin_contents(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::reset_style(cx, id);
	}
	/// `uint32_t read_directive(char*)`.
	pub fn read_directive(cx: &mut UiCx<'_>, id: WindowId, a0: &[u8]) -> u32 {
		crate::popup::GamePopup::game_directive(cx, id, a0)
	}
	/// `int32_t set_script_text(const char*, const char*, int32_t, const char*, uint32_t, Window*)`.
	pub fn set_script_text(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: &[u8],
		a1: &[u8],
		a2: i32,
		a3: Option<&[u8]>,
		a4: u32,
		a5: Option<WindowId>,
	) -> i32 {
		crate::popup::GamePopup::load_game_script(cx, id, Some(a0), Some(a1), a2, a3, a4, a5) as i32
	}
}

impl NoticePopup {
	/// `void closing()`, slot 0xf8.
	pub fn closing(cx: &mut UiCx<'_>, id: WindowId) {
		crate::game_popup::NoticePopup::close_notice_head(cx, id);
	}
	/// `void reset_contents()`.
	pub fn reset_contents(cx: &mut UiCx<'_>, id: WindowId) {
		crate::game_popup::NoticePopup::on_closed(cx, id);
	}
}

impl PickerPopup {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		crate::controls::picker::picker_popup_delete(cx, id, flags);
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		crate::controls::choice_grid_input::engine_noop_2(Word::Window(id), a0 as u32, a1 as u32);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::controls::choice_grid_input::engine_noop_2(Word::Window(id), a0, a1);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::controls::picker::picker_popup_chosen(cx, id, a0, a1)
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		crate::controls::picker::picker_popup_surface_delete(cx, id, flags);
	}
}

impl RadioList {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		crate::controls::radio_list::radio_list_delete(cx, id, flags);
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		crate::controls::radio_list::radio_list_slot_70(cx, id, a0, a1);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		crate::controls::radio_list::radio_list_slot_6c(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		crate::controls::radio_list::radio_list_slot_90(cx, id, a0)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::controls::radio_list::radio_list_slot_78(cx, id, a0, a1)
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::controls::radio_list::radio_list_slot_98(cx, id, a0, a1)
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		crate::controls::radio_list::radio_list_slot_58(cx, id);
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		crate::controls::radio_list::radio_list_slot_f0(cx, id, a0);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		crate::controls::radio_list::radio_list_surface_delete(cx, id, flags);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: i32,
		a3: u32,
	) -> i32 {
		crate::controls::radio_list::radio_list_part_attach(cx, id, a0, a1, a2, a3) as i32
	}
}

impl ScrollBar {
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		ScrollBar::leave(cx, id, a0, a1);
	}
	/// `uint32_t button_repeated(int32_t)`.
	pub fn button_repeated(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		ScrollBar::arrow_repeat(cx, id, a0 as u32)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		ScrollBar::arrow_click(cx, id, a0 as u32);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		ScrollBar::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		ScrollBar::drop(cx, id, a0 as u32, a1 as u32);
		0
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		ScrollBar::press(cx, id, a0, a1);
		0
	}
	/// `void resized(uint32_t, uint32_t)`.
	pub fn resized(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		ScrollBar::resize_bar(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		ScrollBar::on_key(cx, id, a0, a1 as u32)
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		ScrollBar::release_drag(cx, id, a0 as u32, a1 as u32);
		0
	}
}

impl TextField {
	/// `void advance_focus()`.
	pub fn advance_focus(cx: &mut UiCx<'_>, id: WindowId) {
		TextField::focus_next(cx, id);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		TextField::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		TextField::on_key(cx, id, a0) as u32
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TextField::press_at(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TextField::redraw_2(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::advisors::advisor_espionage::window_scroll_notice(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		TextField::on_char(cx, id, a0 as i32, a1 as u32) as u32
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TextField::release_at(cx, id, a0, a1);
		0
	}
}

impl TextFieldGroup {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		crate::engine::text::text_field_thunks::text_field_delete(cx, id, flags);
	}
	/// `void advance_focus()`.
	pub fn advance_focus(cx: &mut UiCx<'_>, id: WindowId) {
		crate::engine::text::text_field_thunks::text_field_focus_next_thunk(cx, id);
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		crate::engine::text::text_field_thunks::text_field_paint_thunk(cx, id);
	}
	/// `void set_focus(uint32_t)`, slot 0xf0.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		crate::engine::text::text_field_thunks::text_field_set_focus_thunk(cx, id, a0);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		crate::engine::text::text_field_thunks::text_field_surface_delete(cx, id, flags);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		a0: Option<WindowId>,
		a1: i32,
		a2: i32,
		a3: u32,
	) -> i32 {
		crate::engine::text::text_field_thunks::text_field_make_thunk(cx, id, a0, a1, a2, a3) as i32
	}
}
