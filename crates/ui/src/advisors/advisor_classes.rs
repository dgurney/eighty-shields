//! The advisors' and their screens' slots, each the function its original
//! vtable's slot holds.

use civ3_base::diagnostics::vtable_purecall_trap;
use civ3_engine::audio_helpers::biq_record_destruct;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::advisor_base::Advisor;
use crate::advisor_demographics::Demographics;
use crate::advisor_espionage::EspionageState;
use crate::advisor_spaceship::Spaceship;
use crate::advisor_tree::TechTree;
use crate::advisor_wonders::WondersScreen;
use crate::advisors::advisor_base::advisor_may_close;
use crate::advisors::advisor_base::slot_answers_no;
use crate::advisors::advisor_espionage::window_scroll_notice;
use crate::advisors_form::AdvisorsForm;
use crate::controls::choice_grid_input::engine_noop_2;
use crate::game::folded_methods::form_poll_network;
use crate::state::UiCx;

// Advisor: advisor_vtable, 0x0066bd60, advisor_part_vtable, 0x0066bd4c
impl Advisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		vtable_purecall_trap("advisor_vtable", 0x170, "_purecall")
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		Advisor::poll_words(cx, id) as u32
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId, a0: &mut i32, a1: &mut i32) {
		biq_record_destruct();
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		Advisor::word_box_move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		Advisor::word_box_click(cx, id, a0, a1);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		vtable_purecall_trap("advisor_vtable", 0x170, "_purecall")
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		u32::from(slot_answers_no(cx, id))
	}
	/// `void free_art()`.
	pub fn free_art(cx: &mut UiCx<'_>, id: WindowId) {
		biq_record_destruct();
	}
	/// `void load_art()`.
	pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) {
		biq_record_destruct();
	}
	/// `int32_t kind()`.
	pub fn kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		vtable_purecall_trap("advisor_vtable", 0x170, "_purecall")
	}
	/// `uint8_t may_close()`.
	pub fn may_close(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(advisor_may_close(cx, id))
	}
}

// TechTree: tech_tree_vtable, 0x0066f420, tech_tree_part_vtable, 0x0066f408
impl TechTree {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		TechTree::advisor_index(cx, id) as u32
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		Advisor::poll_jump(cx, id) as u32
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId, a0: &mut i32, a1: &mut i32) {
		TechTree::free_tree_art(cx, id);
	}
	/// `void advisor_screen_made()`, slot 0x184.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		TechTree::reset_tree(cx, id);
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		TechTree::button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		TechTree::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TechTree::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		TechTree::on_key(cx, id, a0 as i32, a1) as u32
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		TechTree::advisor_index(cx, id);
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		TechTree::right_click(cx, id, a0 as i32, a1 as i32);
	}
	/// `void free_art()`.
	pub fn free_art(cx: &mut UiCx<'_>, id: WindowId) {
		TechTree::free_tree_art(cx, id);
	}
	/// `int32_t kind()`.
	pub fn kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		TechTree::advisor_index(cx, id)
	}
	/// `uint8_t may_close()`.
	pub fn may_close(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(TechTree::can_close(cx, id))
	}
	/// `uint8_t show_self()`.
	pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(TechTree::show(cx, id))
	}
	/// `void load_art()`.
	pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) {
		TechTree::build(cx, id);
	}
}

// AdvisorsForm: advisors_vtable, 0x006688b8, advisors_part_vtable, 0x006688a0
impl AdvisorsForm {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorsForm::poll_shown(cx, id) as u32
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		AdvisorsForm::pass_on(cx, id, a0 as u32, a1 as u32, a2 as u32);
		0
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		AdvisorsForm::button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		AdvisorsForm::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		AdvisorsForm::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t close()`, slot 0x8.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorsForm::close_form(cx, id);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		AdvisorsForm::on_key(cx, id, a0 as i32, a1) as u32
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		AdvisorsForm::right_click(cx, id, a0 as i32, a1 as i32);
	}
}

// Demographics: demographics_vtable, 0x0066bf10, demographics_part_vtable, 0x0066bef8
impl Demographics {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		Demographics::button(cx, id, a0);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		engine_noop_2(Word::Window(id), a0 as u32, a1 as u32)
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		Demographics::on_key(cx, id, a0 as i32, a1) as u32
	}
}

// EspionageState: espionage_screen_vtable, 0x0066c5e0, espionage_screen_part_vtable, 0x0066c5cc
impl EspionageState {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		EspionageState::on_wheel(cx, id, a0, a1, a2);
		0
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		EspionageState::on_button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		EspionageState::on_move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		EspionageState::on_left(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		EspionageState::scrolled(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		window_scroll_notice(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t close()`, slot 0x8.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		EspionageState::close_screen(cx, id);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		EspionageState::on_key(cx, id, a0 as i32, a1) as u32
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		EspionageState::on_right(cx, id, a0 as i32, a1 as i32);
	}
}

// Spaceship: spaceship_screen_vtable, 0x0066ee48, spaceship_screen_part_vtable, 0x0066ee34
impl Spaceship {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		Spaceship::button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		Spaceship::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t follow_number_link(uint32_t, int32_t)`, slot 0x160.
	pub fn follow_number_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		Spaceship::show_entry(cx, id, a0, a1 as u32) as u32
	}
	/// `uint32_t follow_name_link(uint32_t, const char*)`, slot 0x164.
	pub fn follow_name_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: &[u8]) -> u32 {
		Spaceship::open_page(cx, id, a0, a1) as u32
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		Spaceship::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		Spaceship::on_key(cx, id, a0, a1) as u32
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		Spaceship::right_click(cx, id, a0 as i32, a1 as i32);
	}
}

// WondersScreen: wonders_screen_vtable, 0x0066ff98, wonders_screen_part_vtable, 0x0066ff80
impl WondersScreen {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		WondersScreen::wheel(cx, id, a0, a1 as u32, a2 as u32);
		0
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		WondersScreen::button(cx, id, a0);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		WondersScreen::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		WondersScreen::scrolled(cx, id, a0 as u32, a1);
		0
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		WondersScreen::scrolled(cx, id, a0 as u32, a1);
		0
	}
}
