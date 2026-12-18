//! The windows' classes' methods that their original vtables hold, each the
//! function its slot holds: the `Window` base's, and the controls' that
//! forward to their files' functions. A slot whose original is one of the
//! binary's shared empty methods does nothing (and answers that method's
//! constant). A slot that the original's vtable lacks (past its end, or a
//! purecall) traps.

use civ3_base::diagnostics::vtable_dropped_trap;
use civ3_engine::regions::{UiRect, WindowId};

use crate::city::city_form_life;
use crate::controls::list_box_form::{
	list_box_chosen, list_box_delete, list_box_forget_hover, list_box_form_scroll_moved,
	list_box_notify_left_button_down, list_box_notify_left_double_click,
	list_box_parent_left_button_up, list_box_scroll, list_box_wheel,
};
use crate::controls::list_box_input::{
	list_box_key_down, list_box_mouse_down, list_box_mouse_move, list_box_paint,
};

use crate::check_box::CheckBox;
use crate::choice_grid::SpriteBox;
use crate::context_menu::PullDown;
use crate::controls::check_box_form::{
	check_box_chosen, check_box_forget_hover, check_box_key_down, check_box_mouse_move,
	check_box_paint, check_box_press, check_box_refresh, delete_check_box,
};
use crate::controls::choice_grid::choice_grid_attach;
use crate::controls::choice_grid_input::{
	choice_grid_key, choice_grid_left_button_down, choice_grid_left_double_click,
	choice_grid_left_released, choice_grid_paint, choice_grid_refresh,
	choice_grid_right_double_click, choice_grid_right_down, choice_grid_right_released,
	choice_grid_right_up, choice_grid_select_at,
};
use crate::controls::choice_lists_draw::{
	radio_list_key_down, radio_list_mouse_down, radio_list_mouse_move, radio_list_paint,
};
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::drop_list::{delete_drop_list, drop_list_chosen, drop_list_mouse_move};
use crate::controls::list_box::list_box_attach;
use crate::controls::picker::drop_list_form_chosen;
use crate::controls::radio_list::{
	delete_radio_list, radio_list_attach, radio_list_chosen, radio_list_forget_hover,
	radio_list_refresh,
};
use crate::controls::tagged_list_box::delete_tagged_list_box;
use crate::controls::window;
use crate::controls::{BaseButton, FlatButton};
use crate::drop_list::ComboBoxListBox;
use crate::edit_group::EditGroup;
use crate::engine::form::{ModalPoll, Window};
use crate::file_window::AlphaSave;
use crate::game_popup::AdvisorMessagePopup;
use crate::list_box::{ClickOnlyListBox, ListBox};
use crate::picker::{ComboBoxListPopup, ComboBoxTopBar};
use crate::popup::{BasePopup, Dialogs, GamePopup};
use crate::radio_list::RadioButton;
use crate::screen_statics::Civ3PullDown;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::EditBox;

impl Window {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		vtable_dropped_trap("window_vtable", 0x170, "past the class's vtable")
	}
	/// `Window* on_scroll_create()`, slot 0x18.
	pub fn on_scroll_create() -> Option<WindowId> {
		None
	}
	/// `Window* on_scroll_delete(Window*)`, slot 0x1c.
	pub fn on_scroll_delete(scroll_bar: Option<WindowId>) -> Option<WindowId> {
		scroll_bar
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal() -> u32 {
		1
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel() -> u32 {
		0
	}
	/// `uint32_t on_mouse_move_with_flags(int32_t, int32_t, uint32_t)`.
	pub fn on_mouse_move_with_flags(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		in_frame: u32,
	) -> u32 {
		Window::mouse_move_event(cx, id, x as u32, y as u32, in_frame);
		0
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave() {}
	/// `void on_key(uint32_t, uint32_t)`.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) {
		Window::route_key(cx, id, key, down);
	}
	/// `uint32_t on_char(uint32_t)`.
	pub fn on_char(cx: &mut UiCx<'_>, id: WindowId, character: u32) -> u32 {
		Window::character(cx, id, character as u8);
		0
	}
	/// `void on_left_button_down(uint32_t, int32_t, int32_t, uint32_t)`.
	pub fn on_left_button_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		twice: u32,
		x: i32,
		y: i32,
		in_frame: u32,
	) {
		Window::route_left_down(cx, id, twice, x as u32, y as u32, in_frame)
	}
	/// `uint32_t on_left_button_up(int32_t, int32_t, uint32_t)`.
	pub fn on_left_button_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		in_frame: u32,
	) -> u32 {
		Window::route_left_up(cx, id, x as u32, y as u32, in_frame);
		0
	}
	/// `void on_right_button_down(uint32_t, int32_t, int32_t, uint32_t)`.
	pub fn on_right_button_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		twice: u32,
		x: i32,
		y: i32,
		in_frame: u32,
	) {
		Window::route_right_down(cx, id, twice, x as u32, y as u32, in_frame)
	}
	/// `uint32_t on_right_button_up(int32_t, int32_t, uint32_t)`.
	pub fn on_right_button_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		in_frame: u32,
	) -> u32 {
		Window::route_right_up(cx, id, x as u32, y as u32, in_frame);
		0
	}
	/// `void on_button_passover(int32_t, uint32_t)`.
	pub fn on_button_passover() {}
	/// `uint32_t on_button_pressed(int32_t)`.
	pub fn on_button_pressed() -> u32 {
		0
	}
	/// `void on_button_up(int32_t)`.
	pub fn on_button_up() {}
	/// `void on_button_down(int32_t)`.
	pub fn on_button_down() {}
	/// `void on_button_toggled(int32_t, int32_t)`.
	pub fn on_button_toggled() {}
	/// `uint32_t on_button_text_draw(Window*, const char*, int32_t)`.
	pub fn on_button_text_draw() -> u32 {
		0
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen() {
		vtable_dropped_trap("window_vtable", 0x180, "past the class's vtable")
	}
	/// `void on_advisor_init()`, slot 0x184.
	pub fn on_advisor_init() {
		vtable_dropped_trap("window_vtable", 0x184, "past the class's vtable")
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked() -> u32 {
		0
	}
	/// `uint32_t on_spot_move(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_move() -> u32 {
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move() {}
	/// `void on_nc_mouse_move(uint32_t, uint32_t)`.
	pub fn on_nc_mouse_move() {}
	/// `uint32_t on_number_link_clicked(uint32_t, int32_t)`, slot 0x160.
	pub fn on_number_link_clicked() -> u32 {
		vtable_dropped_trap("window_vtable", 0x160, "past the class's vtable")
	}
	/// `uint32_t on_name_link_clicked(uint32_t, const char*)`, slot 0x164.
	pub fn on_name_link_clicked() -> u32 {
		vtable_dropped_trap("window_vtable", 0x164, "past the class's vtable")
	}
	/// `uint32_t on_key_up(uint32_t)`.
	pub fn on_key_up() -> u32 {
		0
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down() -> u32 {
		0
	}
	/// `ScrollBar* on_listbox_scroll_create()`.
	pub fn on_listbox_scroll_create() -> Option<WindowId> {
		None
	}
	/// `Window* on_listbox_scroll_delete(Window*)`.
	pub fn on_listbox_scroll_delete(scroll_bar: Option<WindowId>) -> Option<WindowId> {
		// (0x004115f0)
		scroll_bar
	}
	/// `uint32_t on_dialog_back_draw(Window*)`.
	pub fn on_dialog_back_draw() -> u32 {
		0
	}
	/// `uint32_t on_dialog_item_back_draw(Window*, int32_t, uint32_t, UiRect*)`.
	pub fn on_dialog_item_back_draw() -> u32 {
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click() -> u32 {
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down() -> u32 {
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click() -> u32 {
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled() -> u32 {
		0
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling() -> u32 {
		0
	}
	/// `void on_selected_with_id(int32_t, uint32_t)`.
	pub fn on_selected_with_id() {}
	/// `void on_selected(int32_t)`.
	pub fn on_selected() {}
	/// `void on_double_clicked_with_id(int32_t, uint32_t)`.
	pub fn on_double_clicked_with_id() {}
	/// `void on_double_clicked(int32_t)`.
	pub fn on_double_clicked() {}
	/// `void on_check_size(int32_t*, int32_t*, uint32_t*)`.
	pub fn on_check_size() {}
	/// `void on_resize(uint32_t, uint32_t)`.
	pub fn on_resize() {}
	/// `bool is_graphic_window()`.
	pub fn is_graphic_window() -> bool {
		false
	}
	/// `void on_post_redraw_nc_buffer(Surface*, int32_t)`.
	pub fn on_post_redraw_nc_buffer() {}
	/// `uint32_t hide()`, slot 0x8.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		window::window_hide(cx, id);
		0
	}
	/// `void on_hide()`, slot 0xf8.
	pub fn on_hide() {}
	/// `uint32_t release_modal()`, slot 0x114.
	pub fn release_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_release_modal(cx, id);
		0
	}
	/// `void set_dialog_focus(Window*)`, slot 0x130.
	pub fn set_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, target: Option<WindowId>) {
		window::window_set_dialog_focus(cx, id, target)
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click() -> u32 {
		0
	}
	/// `uint32_t show(uint32_t)`, slot 0x4.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, flags: u32) -> u32 {
		crate::controls::window::window_show(cx, id, flags);
		0
	}
	/// `void on_show()`, slot 0xfc.
	pub fn on_show() {}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw() {}
	/// `uint32_t update()`, slot 0x128.
	pub fn update() -> u32 {
		0
	}
	/// `uint32_t redraw()`, slot 0x124.
	pub fn redraw() -> u32 {
		0
	}
	/// `void on_lose_mouse_capture()`, slot 0x10.
	pub fn on_lose_mouse_capture() {}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		vtable_dropped_trap("window_vtable", 0x170, "past the class's vtable")
	}
	/// `int32_t set_modal(uint32_t, uint32_t (*)(), Window*)`, slot 0x110.
	pub fn set_modal(
		cx: &mut UiCx<'_>,
		id: WindowId,
		flags: u32,
		poll: Option<ModalPoll>,
		other: Option<WindowId>,
	) -> i32 {
		Window::run_modal(cx, id, flags, poll, other) as i32
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0.
	pub fn on_dialog_focus() {}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent() -> u32 {
		vtable_dropped_trap("window_vtable", 0x174, "past the class's vtable")
	}
	/// `uint32_t on_spot_left_double_click(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_left_double_click() -> u32 {
		0
	}
	/// `void on_nc_left_double_click(uint32_t, uint32_t)`.
	pub fn on_nc_left_double_click() {}
	/// `uint32_t on_spot_left_click(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_left_click() -> u32 {
		0
	}
	/// `void on_nc_left_click(uint32_t, uint32_t)`.
	pub fn on_nc_left_click() {}
	/// `uint32_t on_spot_left_down(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_left_down() -> u32 {
		0
	}
	/// `void on_nc_left_down(uint32_t, uint32_t)`.
	pub fn on_nc_left_down() {}
	/// `uint32_t on_spot_left_up(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_left_up() -> u32 {
		0
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up() -> u32 {
		0
	}
	/// `void on_nc_left_up(uint32_t, uint32_t)`.
	pub fn on_nc_left_up() {}
	/// `uint32_t on_spot_right_double_click(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_right_double_click() -> u32 {
		0
	}
	/// `void on_right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn on_right_double_click() {}
	/// `void on_nc_right_double_click(uint32_t, uint32_t)`.
	pub fn on_nc_right_double_click() {}
	/// `uint32_t on_spot_right_click(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_right_click() -> u32 {
		0
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click() {}
	/// `void on_nc_right_click(uint32_t, uint32_t)`.
	pub fn on_nc_right_click() {}
	/// `uint32_t on_spot_right_down(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_right_down() -> u32 {
		0
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down() {}
	/// `void on_nc_right_down(uint32_t, uint32_t)`.
	pub fn on_nc_right_down() {}
	/// `uint32_t on_spot_right_up(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_right_up() -> u32 {
		0
	}
	/// `void on_right_up(uint32_t, uint32_t)`.
	pub fn on_right_up() {}
	/// `void on_nc_right_up(uint32_t, uint32_t)`.
	pub fn on_nc_right_up() {}
}

impl CheckBox {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_check_box(cx, id, free);
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, _x: i32, _y: i32) {
		check_box_forget_hover(cx, id);
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		check_box_mouse_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		check_box_key_down(cx, id, key)
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		check_box_press(cx, id, x, y)
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, _x: i32, _y: i32) -> u32 {
		check_box_chosen(cx, id)
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		check_box_paint(cx, id);
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0.
	pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, _has_focus: u32) {
		check_box_refresh(cx, id);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_check_box(cx, id, free);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> i32 {
		crate::controls::radio_list::check_box_attach(cx, id, parent, x, y, flags) as i32
	}
}

impl SpriteBox {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance() {
		vtable_dropped_trap("sprite_box_form_vtable", 0x0, "grid_complete")
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70: nothing.
	pub fn on_mouse_leave() {}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c: nothing.
	pub fn on_mouse_move() {}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		choice_grid_key(cx, id, key)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		choice_grid_select_at(cx, id, x, y)
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		choice_grid_left_button_down(cx, id, x, y)
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		choice_grid_left_double_click(cx, id, x, y)
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		choice_grid_paint(cx, id);
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0.
	pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, _has_focus: u32) {
		choice_grid_refresh(cx, id);
	}
	/// `void on_right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn on_right_double_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		choice_grid_right_double_click(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		choice_grid_left_released(cx, id, x, y)
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		choice_grid_right_up(cx, id, x as i32, y as i32);
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		choice_grid_right_down(cx, id, x as i32, y as i32);
	}
	/// `void on_right_up(uint32_t, uint32_t)`.
	pub fn on_right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		choice_grid_right_released(cx, id, x as i32, y as i32);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned() {
		vtable_dropped_trap("sprite_box_surface_vtable", 0xc, "grid_complete")
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> i32 {
		choice_grid_attach(cx, id, parent, x, y, flags) as i32
	}
}

impl PullDown {
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave() {}
	/// `uint32_t hide()`, slot 0x8.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		window_dismiss(cx, id);
		0
	}
}

impl Civ3PullDown {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		crate::game::folded_methods::form_poll_network(cx)
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32) -> u32 {
		Civ3PullDown::wheel(cx, id, delta);
		0
	}
}

impl BaseButton {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		BaseButton::close(cx, id);
		0
	}
	/// `uint32_t on_key_up(uint32_t)`.
	pub fn on_key_up() -> u32 {
		0
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down() -> u32 {
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, _x: i32, _y: i32) -> u32 {
		BaseButton::click(cx, id);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, _x: i32, _y: i32) -> u32 {
		BaseButton::press(cx, id);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click() -> u32 {
		0
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId, _x: i32, _y: i32) -> u32 {
		BaseButton::button_up(cx, id);
		0
	}
}

impl FlatButton {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		FlatButton::reset_button(cx, id);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		FlatButton::reset_button(cx, id)
	}
}

impl AlphaSave {
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		AlphaSave::clicked(cx, id, button);
		0
	}
	/// `Window* on_listbox_scroll_delete(Window*)`.
	pub fn on_listbox_scroll_delete() -> Option<WindowId> {
		None
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		AlphaSave::list_scroll_tracked(cx, id, bar, position)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		AlphaSave::list_scroll_moved(cx, id, bar, position)
	}
	/// `void on_selected(int32_t)`.
	pub fn on_selected(cx: &mut UiCx<'_>, id: WindowId) {
		AlphaSave::chosen(cx, id);
	}
	/// `void on_double_clicked(int32_t)`.
	pub fn on_double_clicked(cx: &mut UiCx<'_>, id: WindowId) {
		AlphaSave::ok(cx, id);
	}
	/// `uint32_t hide()`, slot 0x8.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AlphaSave::hide_file_list(cx, id);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		AlphaSave::on_key(cx, id, character, key as u32);
		0
	}
	/// `uint32_t show(uint32_t)`, slot 0x4.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AlphaSave::show_file_list(cx, id);
		0
	}
}

impl ListBox {
	/// `Window* on_scroll_create()`, slot 0x18.
	pub fn on_scroll_create(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		BaseButton::make_parent_scroll_bar(cx, id)
	}
	/// `Window* on_scroll_delete(Window*)`, slot 0x1c.
	pub fn on_scroll_delete(
		cx: &mut UiCx<'_>,
		id: WindowId,
		scroll_bar: Option<WindowId>,
	) -> Option<WindowId> {
		BaseButton::release_parent_scroll_bar(cx, id, scroll_bar)
	}
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		list_box_delete(cx, id, free);
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		list_box_wheel(cx, id, delta, x as u32, y as u32);
		0
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		list_box_forget_hover(cx, id, x as u32, y as u32);
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		list_box_mouse_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		list_box_key_down(cx, id, key)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		list_box_parent_left_button_up(cx, id, x as u32, y as u32);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		list_box_mouse_down(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		list_box_chosen(cx, id, x as u32, y as u32);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		list_box_form_scroll_moved(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		list_box_scroll(cx, id, bar, position);
		0
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		list_box_paint(cx, id);
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0, which keeps nothing of the
	/// focus.
	pub fn on_dialog_focus() {}
	/// `void on_right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn on_right_double_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		list_box_notify_left_double_click(cx, id, x, y);
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		list_box_notify_left_button_down(cx, id, x, y);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		list_box_delete(cx, id, free);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> i32 {
		list_box_attach(cx, id, parent, x, y, flags)
	}
	/// `void draw_row(int32_t)`.
	pub fn draw_row(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
		ListBox::draw_item(cx, id, row);
	}
}

impl ComboBoxListBox {
	/// `Window* on_scroll_create()`, slot 0x18.
	pub fn on_scroll_create(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		BaseButton::make_parent_scroll_bar(cx, id)
	}
	/// `Window* on_scroll_delete(Window*)`, slot 0x1c.
	pub fn on_scroll_delete(
		cx: &mut UiCx<'_>,
		id: WindowId,
		scroll_bar: Option<WindowId>,
	) -> Option<WindowId> {
		BaseButton::release_parent_scroll_bar(cx, id, scroll_bar)
	}
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_drop_list(cx, id, free);
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		list_box_wheel(cx, id, delta, x as u32, y as u32);
		0
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		list_box_forget_hover(cx, id, x as u32, y as u32);
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		drop_list_mouse_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		list_box_key_down(cx, id, key)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		drop_list_form_chosen(cx, id)
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		list_box_mouse_down(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		drop_list_chosen(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		list_box_form_scroll_moved(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		list_box_scroll(cx, id, bar, position);
		0
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		list_box_paint(cx, id);
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0, which keeps nothing of the
	/// focus.
	pub fn on_dialog_focus() {}
	/// `void on_right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn on_right_double_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		list_box_notify_left_double_click(cx, id, x, y);
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		list_box_notify_left_button_down(cx, id, x, y);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_drop_list(cx, id, free);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> i32 {
		list_box_attach(cx, id, parent, x, y, flags)
	}
}

impl Dialogs {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		civ3_base::diagnostics::vtable_dropped_trap(
			"dialogs_form_vtable",
			0x170,
			"past the class's vtable",
		)
	}
	/// `Window* on_scroll_create()`, slot 0x18.
	pub fn on_scroll_create(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		crate::popup::popup_choices_dispatch::popup_choices_form_inherited_scroll_bar(cx, id)
	}
	/// `Window* on_scroll_delete(Window*)`, slot 0x1c.
	pub fn on_scroll_delete(
		cx: &mut UiCx<'_>,
		id: WindowId,
		scroll_bar: Option<WindowId>,
	) -> Option<WindowId> {
		crate::popup::popup_choices_dispatch::popup_choices_form_detach_scroll_bar(
			cx, id, scroll_bar,
		)
	}
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		crate::popup::popup_choices_parts::popup_choices_delete(cx, id, free);
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal() -> u32 {
		1
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_form_input_wheel(cx, id, delta, x, y)
	}
	/// `uint32_t on_mouse_move_with_flags(int32_t, int32_t, uint32_t)`.
	pub fn on_mouse_move_with_flags(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		in_frame: u32,
	) -> u32 {
		crate::engine::form::Window::mouse_move_event(cx, id, x as u32, y as u32, in_frame);
		0
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		crate::popup::popup_choices_dispatch::popup_choices_form_input_leave(cx, id, x, y);
	}
	/// `void on_key(uint32_t, uint32_t)`.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) {
		crate::engine::form::Window::route_key(cx, id, key, down);
	}
	/// `uint32_t on_char(uint32_t)`.
	pub fn on_char(cx: &mut UiCx<'_>, id: WindowId, character: u32) -> u32 {
		crate::engine::form::Window::character(cx, id, character as u8);
		0
	}
	/// `void on_left_button_down(uint32_t, int32_t, int32_t, uint32_t)`.
	pub fn on_left_button_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		twice: u32,
		x: i32,
		y: i32,
		in_frame: u32,
	) {
		crate::engine::form::Window::route_left_down(cx, id, twice, x as u32, y as u32, in_frame);
	}
	/// `uint32_t on_left_button_up(int32_t, int32_t, uint32_t)`.
	pub fn on_left_button_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		in_frame: u32,
	) -> u32 {
		crate::engine::form::Window::route_left_up(cx, id, x as u32, y as u32, in_frame);
		0
	}
	/// `void on_right_button_down(uint32_t, int32_t, int32_t, uint32_t)`.
	pub fn on_right_button_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		twice: u32,
		x: i32,
		y: i32,
		in_frame: u32,
	) {
		crate::engine::form::Window::route_right_down(cx, id, twice, x as u32, y as u32, in_frame);
	}
	/// `uint32_t on_right_button_up(int32_t, int32_t, uint32_t)`.
	pub fn on_right_button_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		in_frame: u32,
	) -> u32 {
		crate::engine::form::Window::route_right_up(cx, id, x as u32, y as u32, in_frame);
		0
	}
	/// `int32_t on_nc_hit_test(int32_t, int32_t)`.
	pub fn on_nc_hit_test(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
		crate::engine::form::Window::on_nc_hit_test(cx, id, x, y)
	}
	/// `void on_button_passover(int32_t, uint32_t)`.
	pub fn on_button_passover() {}
	/// `uint32_t on_button_pressed(int32_t)`.
	pub fn on_button_pressed() -> u32 {
		0
	}
	/// `void on_button_up(int32_t)`.
	pub fn on_button_up() {}
	/// `void on_button_down(int32_t)`.
	pub fn on_button_down() {}
	/// `void on_button_toggled(int32_t, int32_t)`.
	pub fn on_button_toggled() {}
	/// `uint32_t on_button_text_draw(Window*, const char*, int32_t)`.
	pub fn on_button_text_draw() -> u32 {
		0
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen() {
		civ3_base::diagnostics::vtable_dropped_trap(
			"dialogs_form_vtable",
			0x180,
			"past the class's vtable",
		)
	}
	/// `void on_advisor_init()`, slot 0x184.
	pub fn on_advisor_init() {
		civ3_base::diagnostics::vtable_dropped_trap(
			"dialogs_form_vtable",
			0x184,
			"past the class's vtable",
		)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked() -> u32 {
		0
	}
	/// `void pass_dialog_focus()`.
	pub fn pass_dialog_focus(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::popup_choices_dispatch::popup_choices_form_advance_focus(cx, id);
	}
	/// `uint32_t on_spot_move(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_move() -> u32 {
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_form_mouse_move(
			cx, id, x as i32, y as i32,
		);
	}
	/// `void on_nc_mouse_move(uint32_t, uint32_t)`.
	pub fn on_nc_mouse_move() {}
	/// `uint32_t on_number_link_clicked(uint32_t, int32_t)`, slot 0x160.
	pub fn on_number_link_clicked() -> u32 {
		1
	}
	/// `uint32_t on_name_link_clicked(uint32_t, const char*)`, slot 0x164.
	pub fn on_name_link_clicked() -> u32 {
		1
	}
	/// `uint32_t on_key_up(uint32_t)`.
	pub fn on_key_up() -> u32 {
		0
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_form_press_key(cx, id, key)
	}
	/// `ScrollBar* on_listbox_scroll_create()`.
	pub fn on_listbox_scroll_create() -> Option<WindowId> {
		None
	}
	/// `Window* on_listbox_scroll_delete(Window*)`.
	pub fn on_listbox_scroll_delete(scroll_bar: Option<WindowId>) -> Option<WindowId> {
		scroll_bar
	}
	/// `uint32_t on_dialog_back_draw(Window*)`.
	pub fn on_dialog_back_draw() -> u32 {
		0
	}
	/// `uint32_t on_dialog_item_back_draw(Window*, int32_t, uint32_t, UiRect*)`.
	pub fn on_dialog_item_back_draw() -> u32 {
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_form_left_button_up(cx, id, x, y)
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_form_left_button_down(cx, id, x, y)
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_form_left_double_click(cx, id, x, y)
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_form_scroll_tracked(
			cx, id, bar, position,
		)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_form_scroll_tracked(
			cx, id, bar, position,
		)
	}
	/// `void on_selected_with_id(int32_t, uint32_t)`.
	pub fn on_selected_with_id() {}
	/// `void on_selected(int32_t)`.
	pub fn on_selected() {}
	/// `void on_double_clicked_with_id(int32_t, uint32_t)`.
	pub fn on_double_clicked_with_id() {}
	/// `void on_double_clicked(int32_t)`.
	pub fn on_double_clicked() {}
	/// `void on_check_size(int32_t*, int32_t*, uint32_t*)`.
	pub fn on_check_size() {}
	/// `void on_resize(uint32_t, uint32_t)`.
	pub fn on_resize() {}
	/// `bool is_graphic_window()`.
	pub fn is_graphic_window() -> bool {
		true
	}
	/// `void set_rects()`.
	pub fn set_rects(cx: &mut UiCx<'_>, id: WindowId) {
		crate::engine::form::GraphicWindow::set_rects(cx, id);
	}
	/// `void on_redraw_nc(int32_t)`.
	pub fn on_redraw_nc(cx: &mut UiCx<'_>, id: WindowId, frame_part: i32) {
		crate::engine::form::GraphicWindow::draw_frame_parts(cx, id, frame_part);
	}
	/// `void on_post_redraw_nc_buffer(Surface*, int32_t)`.
	pub fn on_post_redraw_nc_buffer() {}
	/// `void on_paint(UiRect*)`.
	pub fn on_paint(cx: &mut UiCx<'_>, id: WindowId, _rect: Option<&mut UiRect>) {
		crate::engine::form::GraphicWindow::on_paint(cx, id);
	}
	/// `void on_nc_paint(UiRect*, int32_t)`.
	pub fn on_nc_paint(
		cx: &mut UiCx<'_>,
		id: WindowId,
		rect: Option<&mut UiRect>,
		frame_part: i32,
	) {
		crate::engine::form::Window::on_nc_paint(cx, id, rect, frame_part);
	}
	/// `uint32_t hide()`, slot 0x8.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_hide(cx, id);
		0
	}
	/// `void on_hide()`, slot 0xf8.
	pub fn on_hide() {}
	/// `uint32_t release_modal()`, slot 0x114.
	pub fn release_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_release_modal(cx, id);
		0
	}
	/// `void set_dialog_focus(Window*)`, slot 0x130.
	pub fn set_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, target: Option<WindowId>) {
		crate::controls::window::window_set_dialog_focus(cx, id, target);
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click() -> u32 {
		0
	}
	/// `uint32_t show(uint32_t)`, slot 0x4.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, flags: u32) -> u32 {
		crate::controls::window::window_show(cx, id, flags);
		0
	}
	/// `void on_show()`, slot 0xfc.
	pub fn on_show() {}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::popup_choices_dispatch::popup_choices_form_paint(cx, id);
	}
	/// `uint32_t update()`, slot 0x128.
	pub fn update(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::game::folded_methods::form_slot_present(cx, id);
		0
	}
	/// `uint32_t redraw()`, slot 0x124.
	pub fn redraw(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_redraw(cx, id);
		0
	}
	/// `void on_lose_mouse_capture()`, slot 0x10.
	pub fn on_lose_mouse_capture() {}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		civ3_base::diagnostics::vtable_dropped_trap(
			"dialogs_form_vtable",
			0x170,
			"past the class's vtable",
		)
	}
	/// `uint32_t resize(int32_t, int32_t, uint32_t, uint32_t)`, slot 0xc.
	pub fn resize(
		cx: &mut UiCx<'_>,
		id: WindowId,
		width: i32,
		height: i32,
		client: u32,
		bits: u32,
	) -> u32 {
		crate::engine::form::GraphicWindow::resize(cx, id, width, height, client, bits)
	}
	/// `int32_t set_modal(uint32_t, uint32_t (*)(), Window*)`, slot 0x110.
	pub fn set_modal(
		cx: &mut UiCx<'_>,
		id: WindowId,
		flags: u32,
		poll: Option<ModalPoll>,
		other: Option<WindowId>,
	) -> i32 {
		crate::engine::form::Window::run_modal(cx, id, flags, poll, other) as i32
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0.
	pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, has_focus: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_form_set_focus(cx, id, has_focus);
	}
	/// `void on_caption_draw(const char*, Surface*)`.
	pub fn on_caption_draw() {}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent() -> u32 {
		civ3_base::diagnostics::vtable_dropped_trap(
			"dialogs_form_vtable",
			0x174,
			"past the class's vtable",
		)
	}
	/// `uint32_t on_spot_left_double_click(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_left_double_click() -> u32 {
		0
	}
	/// `void on_nc_left_double_click(uint32_t, uint32_t)`.
	pub fn on_nc_left_double_click() {}
	/// `uint32_t on_spot_right_double_click(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_right_double_click() -> u32 {
		0
	}
	/// `void on_right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn on_right_double_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_form_right_double_click(
			cx, id, x as i32, y as i32,
		);
	}
	/// `void on_nc_right_double_click(uint32_t, uint32_t)`.
	pub fn on_nc_right_double_click() {}
	/// `uint32_t on_spot_left_click(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_left_click() -> u32 {
		0
	}
	/// `void on_nc_left_click(uint32_t, uint32_t)`.
	pub fn on_nc_left_click() {}
	/// `uint32_t on_spot_left_down(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_left_down() -> u32 {
		0
	}
	/// `void on_nc_left_down(uint32_t, uint32_t)`.
	pub fn on_nc_left_down() {}
	/// `uint32_t on_spot_left_up(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_left_up() -> u32 {
		0
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		crate::popup::popup_choices_dispatch::popup_choices_form_left_released(cx, id, x, y)
	}
	/// `void on_nc_left_up(uint32_t, uint32_t)`.
	pub fn on_nc_left_up() {}
	/// `uint32_t on_spot_right_click(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_right_click() -> u32 {
		0
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_form_right_up(
			cx, id, x as i32, y as i32,
		);
	}
	/// `void on_nc_right_click(uint32_t, uint32_t)`.
	pub fn on_nc_right_click() {}
	/// `uint32_t on_spot_right_down(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_right_down() -> u32 {
		0
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_form_right_down(
			cx, id, x as i32, y as i32,
		);
	}
	/// `void on_nc_right_down(uint32_t, uint32_t)`.
	pub fn on_nc_right_down() {}
	/// `uint32_t on_spot_right_up(uint32_t, uint32_t, UiRect*)`.
	pub fn on_spot_right_up() -> u32 {
		0
	}
	/// `void on_right_up(uint32_t, uint32_t)`.
	pub fn on_right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		crate::popup::popup_choices_dispatch::popup_choices_form_right_released(
			cx, id, x as i32, y as i32,
		);
	}
	/// `void on_nc_right_up(uint32_t, uint32_t)`.
	pub fn on_nc_right_up() {}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		crate::popup::popup_choices_parts::popup_choices_surface_delete(cx, id, free);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> i32 {
		crate::popup::popup_choices_dispatch::popup_choices_part_attach(cx, id, parent, x, y, flags)
			as i32
	}
	/// `uint32_t make(int32_t, int32_t, int32_t, uint32_t)`.
	pub fn make(
		cx: &mut UiCx<'_>,
		id: WindowId,
		width: i32,
		height: i32,
		bits: i32,
		flags: u32,
	) -> u32 {
		cx.with_surface(
			crate::engine::form::SurfaceAt::Form(id),
			|calls, surface| {
				civ3_engine::pcx::Buffer::make(surface, calls, width, height, bits, flags)
			},
		)
	}
	/// `uint32_t release()`.
	pub fn release(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let es = &mut *cx.es;
		cx.ui
			.windows
			.part_mut::<crate::engine::form::GraphicWindow>(id)
			.surface
			.close_buffer(es)
	}
}

impl ClickOnlyListBox {
	/// `Window* on_scroll_create()`, slot 0x18.
	pub fn on_scroll_create(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
		city_form_life::tagged_list_box_inherited_scroll_bar(cx, id)
	}
	/// `Window* on_scroll_delete(Window*)`, slot 0x1c.
	pub fn on_scroll_delete(
		cx: &mut UiCx<'_>,
		id: WindowId,
		scroll_bar: Option<WindowId>,
	) -> Option<WindowId> {
		city_form_life::tagged_list_box_detach_scroll_bar(cx, id, scroll_bar)
	}
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_tagged_list_box(cx, id, free);
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		city_form_life::tagged_list_box_input_wheel(cx, id, delta, x as u32, y as u32);
		0
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		city_form_life::tagged_list_box_input_leave(cx, id, x as u32, y as u32);
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		city_form_life::tagged_list_box_mouse_move(cx, id, x, y);
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		city_form_life::tagged_list_box_key_down(cx, id, key)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		city_form_life::tagged_list_box_left_button_up(cx, id, x as u32, y as u32);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		city_form_life::tagged_list_box_left_button_down(cx, id, x as u32, y as u32);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		city_form_life::tagged_list_box_left_double_click(cx, id, x as u32, y as u32);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		city_form_life::tagged_list_box_scroll_tracked(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		city_form_life::tagged_list_box_scroll_moved(cx, id, bar, position);
		0
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		city_form_life::tagged_list_box_paint(cx, id);
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0.
	pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, has_focus: u32) {
		city_form_life::tagged_list_box_set_focus(cx, id, has_focus);
	}
	/// `void on_right_double_click(uint32_t, uint32_t)`, slot 0x9c.
	pub fn on_right_double_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		city_form_life::tagged_list_box_right_double_click(cx, id, x, y);
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		list_box_notify_left_button_down(cx, id, x, y);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_tagged_list_box(cx, id, free);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> i32 {
		city_form_life::tagged_list_box_part_attach(cx, id, parent, x, y, flags) as i32
	}
}

impl ComboBoxTopBar {
	/// `uint32_t on_mouse_move_with_flags(int32_t, int32_t, uint32_t)`: the move's answer
	/// as the original leaves it in eax, the picker's address where it does
	/// not set the cursor. Nothing reads it (jgl's window procedure drops
	/// the sink's answer), so the picker's handle's slot stands for it.
	pub fn on_mouse_move_with_flags(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		match ComboBoxTopBar::move_over(cx, id) {
			civ3_engine::timer::Word::Integer(value) => value,
			civ3_engine::timer::Word::Object(object) => object.index() + 1,
			civ3_engine::timer::Word::Window(window) => window.index() + 1,
		}
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, _button: i32) -> u32 {
		ComboBoxTopBar::toggle(cx, id)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		ComboBoxTopBar::press(cx, id, x, y)
	}
}

impl BasePopup {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		civ3_base::diagnostics::vtable_short_call_trap("Popup::load_script", 2, 7)
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, _id: WindowId) -> u32 {
		crate::popup::BasePopup::none_shown(cx)
	}
	/// `int32_t on_nc_hit_test(int32_t, int32_t)`.
	pub fn on_nc_hit_test(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
		crate::popup::BasePopup::hit_test(cx, id, x, y) as i32
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId, x: &mut i32) {
		crate::popup::BasePopup::set_choice_chosen_color(cx, id, *x as u32);
	}
	/// `void on_advisor_init()`, slot 0x184.
	pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::BasePopup::prepare(cx, id);
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		crate::popup::BasePopup::answer(cx, id, button)
	}
	/// `uint32_t on_key_up(uint32_t)`.
	pub fn on_key_up(cx: &mut UiCx<'_>, id: WindowId, _key: u32) -> u32 {
		crate::popup::BasePopup::movable1(cx, id)
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, _key: u32) -> u32 {
		crate::popup::BasePopup::take_answer(cx, id)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click() -> u32 {
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		crate::popup::BasePopup::click_region(cx, id, x, y)
	}
	/// `void on_redraw_nc(int32_t)`.
	pub fn on_redraw_nc(cx: &mut UiCx<'_>, id: WindowId, frame_part: i32) {
		crate::popup::BasePopup::draw_picture(cx, id, frame_part);
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		crate::popup::BasePopup::movable2(cx, id, character, key as u32)
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::BasePopup::draw_text(cx, id);
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		civ3_base::diagnostics::vtable_short_call_trap("Popup::load_script", 1, 7)
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent() -> u32 {
		0
	}
	/// `void on_release_modal()`.
	pub fn on_release_modal() {}
	/// `uint32_t calculate_dimensions()`.
	pub fn calculate_dimensions(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::BasePopup::prepare(cx, id)
	}
	/// `void on_pre_window_init()`.
	pub fn on_pre_window_init() {}
	/// `void on_post_window_init()`.
	pub fn on_post_window_init() {}
	/// `void on_adjust_button_placement(int32_t*, int32_t*, uint32_t*)`.
	pub fn on_adjust_button_placement() {}
	/// `uint32_t on_exec()`.
	pub fn on_exec() -> u32 {
		1
	}
	/// `uint32_t on_draw_background()`.
	pub fn on_draw_background() -> u32 {
		0
	}
	/// `void on_adjust_button_width()`.
	pub fn on_adjust_button_width() {}
	/// `void on_post_calculate_dimensions()`.
	pub fn on_post_calculate_dimensions() {}
	/// `void on_close()`.
	pub fn on_close() {}
	/// `void on_init()`.
	pub fn on_init() {}
	/// Base popups leave script directives to the caller (slot 0x1ac).
	pub fn handle_game_specific_control_lines() -> u32 {
		0
	}
	/// `int32_t start_popup(const char*, const char*, int32_t, const char*, uint32_t, Window*)`.
	#[expect(clippy::too_many_arguments)]
	pub fn start_popup(
		cx: &mut UiCx<'_>,
		id: WindowId,
		script: &[u8],
		key: &[u8],
		choice: i32,
		text: Option<&[u8]>,
		flags: u32,
		owner_frame: Option<WindowId>,
	) -> i32 {
		crate::popup::BasePopup::load_script(
			cx,
			id,
			Some(script),
			Some(key),
			choice,
			text,
			flags,
			owner_frame,
		) as i32
	}
}

impl GamePopup {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		civ3_base::diagnostics::vtable_short_call_trap("GamePopup::load_game_script", 2, 7)
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::GamePopup::poll(cx, id)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		crate::popup::GamePopup::game_answer(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		crate::popup::GamePopup::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_number_link_clicked(uint32_t, int32_t)`, slot 0x160.
	pub fn on_number_link_clicked(
		cx: &mut UiCx<'_>,
		id: WindowId,
		_link_index: u32,
		target: i32,
	) -> u32 {
		crate::popup::GamePopup::show_civilopedia_entry(cx, id, target);
		0
	}
	/// `uint32_t on_name_link_clicked(uint32_t, const char*)`, slot 0x164.
	pub fn on_name_link_clicked(
		cx: &mut UiCx<'_>,
		id: WindowId,
		_link_index: u32,
		name: &[u8],
	) -> u32 {
		crate::popup::GamePopup::open_civilopedia(cx, id, name);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		crate::popup::GamePopup::close_with_head(cx, id, x as u32, y as u32);
		0
	}
	/// `void on_hide()`, slot 0xf8.
	pub fn on_hide(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::close_head(cx, id);
	}
	/// `void on_show()`, slot 0xfc.
	pub fn on_show(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::show_head(cx, id);
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		civ3_base::diagnostics::vtable_short_call_trap("GamePopup::load_game_script", 1, 7)
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::GamePopup::hide_head(cx, id);
		0
	}
	/// `void on_release_modal()`.
	pub fn on_release_modal(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::hide_head(cx, id);
	}
	/// `void on_adjust_button_placement(int32_t*, int32_t*, uint32_t*)`.
	pub fn on_adjust_button_placement(cx: &mut UiCx<'_>, id: WindowId, button_x: &mut i32) {
		crate::popup::GamePopup::text_limit(cx, id, button_x, 0, 0);
	}
	/// `uint32_t on_exec()`.
	pub fn on_exec(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::popup::GamePopup::begin_showing(cx, id) as u32
	}
	/// `void on_post_calculate_dimensions()`.
	pub fn on_post_calculate_dimensions(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::place_beside_head(cx, id);
	}
	/// `void on_close()`.
	pub fn on_close(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::hide_head(cx, id);
	}
	/// `void on_init()`.
	pub fn on_init(cx: &mut UiCx<'_>, id: WindowId) {
		crate::popup::GamePopup::reset_style(cx, id);
	}
	/// `uint32_t handle_game_specific_control_lines(char*)`.
	pub fn handle_game_specific_control_lines(cx: &mut UiCx<'_>, id: WindowId, line: &[u8]) -> u32 {
		crate::popup::GamePopup::game_directive(cx, id, line)
	}
	/// `int32_t start_popup(const char*, const char*, int32_t, const char*, uint32_t, Window*)`.
	#[expect(clippy::too_many_arguments)]
	pub fn start_popup(
		cx: &mut UiCx<'_>,
		id: WindowId,
		script: &[u8],
		key: &[u8],
		choice: i32,
		text: Option<&[u8]>,
		flags: u32,
		owner_frame: Option<WindowId>,
	) -> i32 {
		crate::popup::GamePopup::load_game_script(
			cx,
			id,
			Some(script),
			Some(key),
			choice,
			text,
			flags,
			owner_frame,
		) as i32
	}
}

impl AdvisorMessagePopup {
	/// `void on_hide()`, slot 0xf8.
	pub fn on_hide(cx: &mut UiCx<'_>, id: WindowId) {
		crate::game_popup::AdvisorMessagePopup::close_notice_head(cx, id);
	}
	/// `void on_close()`.
	pub fn on_close(cx: &mut UiCx<'_>, id: WindowId) {
		crate::game_popup::AdvisorMessagePopup::on_closed(cx, id);
	}
}

impl ComboBoxListPopup {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		crate::controls::picker::picker_popup_delete(cx, id, free);
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave() {}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move() {}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::picker::picker_popup_chosen(cx, id)
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		crate::controls::picker::picker_popup_delete(cx, id, free);
	}
}

impl RadioButton {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_radio_list(cx, id, free);
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, _x: i32, _y: i32) {
		radio_list_forget_hover(cx, id);
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		radio_list_mouse_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		radio_list_key_down(cx, id, key)
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		radio_list_mouse_down(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, _x: i32, _y: i32) -> u32 {
		radio_list_chosen(cx, id)
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		radio_list_paint(cx, id);
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0.
	pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, _has_focus: u32) {
		radio_list_refresh(cx, id);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		delete_radio_list(cx, id, free);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> i32 {
		radio_list_attach(cx, id, parent, x, y, flags) as i32
	}
}

impl ScrollBar {
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId) {
		ScrollBar::leave(cx, id);
	}
	/// `uint32_t on_button_pressed(int32_t)`.
	pub fn on_button_pressed(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		ScrollBar::arrow_repeat(cx, id, button as u32)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		ScrollBar::arrow_click(cx, id, button as u32);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		ScrollBar::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		ScrollBar::drop(cx, id);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		ScrollBar::press(cx, id, x, y);
		0
	}
	/// `void on_resize(uint32_t, uint32_t)`.
	pub fn on_resize(cx: &mut UiCx<'_>, id: WindowId, width: u32, height: u32) {
		ScrollBar::resize_bar(cx, id, width as i32, height as i32);
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		ScrollBar::on_key(cx, id, key as u32)
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		ScrollBar::release_drag(cx, id);
		0
	}
}

impl EditBox {
	/// `void pass_dialog_focus()`.
	pub fn pass_dialog_focus(cx: &mut UiCx<'_>, id: WindowId) {
		EditBox::focus_next(cx, id);
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		EditBox::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		EditBox::on_key(cx, id, key) as u32
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		EditBox::press_at(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::dispatch::redraw(cx, id)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		crate::advisors::advisor_espionage::window_scroll_notice(
			cx,
			id,
			bar as u32,
			position as u32,
		)
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		EditBox::on_char(cx, id, character as i32, key as u32) as u32
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		EditBox::release_at(cx, id, x, y);
		0
	}
}

impl EditGroup {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		crate::engine::text::text_field_thunks::text_field_delete(cx, id, free);
	}
	/// `void pass_dialog_focus()`.
	pub fn pass_dialog_focus(cx: &mut UiCx<'_>, id: WindowId) {
		crate::engine::text::text_field_thunks::text_field_focus_next_thunk(cx, id);
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		crate::engine::text::text_field_thunks::text_field_paint_thunk(cx, id);
	}
	/// `void on_dialog_focus(uint32_t)`, slot 0xf0.
	pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, has_focus: u32) {
		crate::engine::text::text_field_thunks::text_field_set_focus_thunk(cx, id, has_focus);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		crate::engine::text::text_field_thunks::text_field_delete(cx, id, free);
	}
	/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)`.
	pub fn attach_to(
		cx: &mut UiCx<'_>,
		id: WindowId,
		parent: Option<WindowId>,
		x: i32,
		y: i32,
		flags: u32,
	) -> i32 {
		crate::engine::text::text_field_thunks::text_field_make_thunk(cx, id, parent, x, y, flags)
			as i32
	}
}
