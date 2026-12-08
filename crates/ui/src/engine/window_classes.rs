//! The windows' classes' methods that their original vtables hold, each
//! the function its slot holds. The classes' identities are their vtable
//! fields (`Window::vtable`, a form's surface's `surface_vtable`), which
//! their constructors and destructors write; the standalone surface's slot
//! 0 is the engine's (`civ3_engine::window_classes`).

use civ3_base::diagnostics::vtable_dropped_trap;
use civ3_engine::game::folded_methods::{method_noop_2, method_one_2};
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::advisors::advisor_base::{screen_no_advisor, slot_answers_no};
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::window::{DebugWindow, ProgressWindow};
use crate::screen_statics::UnusedForm;
use crate::state::UiCx;

impl Form {
	/// `uint32_t follow_number_link(uint32_t, int32_t)`, slot 0x160: 1, the
	/// click going on.
	pub fn follow_number_link(_cx: &mut UiCx<'_>, _id: WindowId, a0: u32, a1: i32) -> u32 {
		method_one_2(Word::Integer(a0), Word::Integer(a1 as u32))
	}
	/// `uint32_t follow_name_link(uint32_t, const char*)`, slot 0x164: 1,
	/// the click going on.
	pub fn follow_name_link(_cx: &mut UiCx<'_>, _id: WindowId, a0: u32, _a1: &[u8]) -> u32 {
		method_one_2(Word::Integer(a0), Word::Integer(0))
	}
	/// `bool has_drawing_surface()`.
	pub fn has_drawing_surface(_cx: &mut UiCx<'_>, _id: WindowId) -> bool {
		true
	}
	/// `void draw_frame_surfaces(int32_t)`: its frame drawn from its
	/// sprites.
	pub fn draw_frame_surfaces(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		Form::draw_frame_parts(cx, id, a0);
	}
	/// `uint32_t present()`, slot 0x128 (`game::form_slot_present`): the
	/// whole form drawn again, 0.
	pub fn present(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::game::folded_methods::form_slot_present(cx, id)
	}
	/// `uint32_t refresh()`, slot 0x124: `window_refresh`, 0.
	pub fn refresh(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_refresh(cx, id);
		0
	}
	/// `void draw_caption(const char*, Surface*)`: nothing.
	pub fn draw_caption(_cx: &mut UiCx<'_>, _id: WindowId, _a0: &[u8], _a1: SurfaceAt) {
		method_noop_2(Word::Integer(0), Word::Integer(0));
	}
}

impl DebugWindow {
	/// `void paint()`, slot 0x58: unimplemented trap, as the window is never
	/// shown.
	pub fn paint(_cx: &mut UiCx<'_>, _id: WindowId) {
		vtable_dropped_trap("debug_window_vtable", 0x58, "unused_debug_window")
	}
}

impl ProgressWindow {
	/// `void draw_frame_surfaces(int32_t)`.
	pub fn draw_frame_surfaces(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		ProgressWindow::draw_progress_frame(cx, id, a0);
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		ProgressWindow::paint_progress(cx, id);
	}
}

// UnusedForm: unused_form_vtable, 0x0066c768, unused_form_part_vtable,
// 0x0066c754. Its slots that hold the advisors' functions would run them on
// a form that is not an advisor; the form is only constructed and destroyed,
// never shown, so those slots trap.
impl UnusedForm {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, _a0: Option<WindowId>) -> u32 {
		screen_no_advisor(cx, id) as u32
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(_cx: &mut UiCx<'_>, _id: WindowId) -> u32 {
		vtable_dropped_trap("unused_form_vtable", 0x118, "Advisor::poll_words")
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen(_cx: &mut UiCx<'_>, _id: WindowId, _a0: &mut i32, _a1: &mut i32) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}
	/// `void advisor_screen_made()`, slot 0x184.
	pub fn advisor_screen_made(_cx: &mut UiCx<'_>, _id: WindowId) {
		vtable_dropped_trap("unused_form_vtable", 0x184, "Advisor::advisor_screen_made")
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(_cx: &mut UiCx<'_>, _id: WindowId, _a0: u32, _a1: u32) {
		vtable_dropped_trap("unused_form_vtable", 0x6c, "Advisor::word_box_move")
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(_cx: &mut UiCx<'_>, _id: WindowId, _a0: i32, _a1: i32) -> u32 {
		vtable_dropped_trap("unused_form_vtable", 0x74, "Advisor::word_box_click")
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		screen_no_advisor(cx, id);
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		u32::from(slot_answers_no(cx, id))
	}
}
