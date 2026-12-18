//! The windows' classes' methods that their original vtables hold, each
//! the function its slot holds. The classes' identities are their vtable
//! fields (`Window::vtable`, a form's surface's `buffer_vtable`), which
//! their constructors and destructors write; the standalone surface's slot
//! 0 is the engine's (`civ3_engine::window_classes`).

use civ3_base::diagnostics::vtable_dropped_trap;

use civ3_engine::regions::WindowId;

use crate::advisors::advisor_base::screen_no_advisor;
use crate::engine::form::GraphicWindow;
use crate::engine::window::{MultiDebug, ProgressBar};
use crate::screen_statics::FinancesAdvisor;
use crate::state::UiCx;

impl GraphicWindow {
	/// `uint32_t on_number_link_clicked(uint32_t, int32_t)`, slot 0x160: 1, the
	/// click going on.
	pub fn on_number_link_clicked(_link_index: u32, _target: i32) -> u32 {
		1
	}
	/// `uint32_t on_name_link_clicked(uint32_t, const char*)`, slot 0x164: 1,
	/// the click going on.
	pub fn on_name_link_clicked(_link_index: u32) -> u32 {
		1
	}
	/// `bool is_graphic_window()`.
	pub fn is_graphic_window() -> bool {
		true
	}
	/// `void on_redraw_nc(int32_t)`: its frame drawn from its
	/// sprites.
	pub fn on_redraw_nc(cx: &mut UiCx<'_>, id: WindowId, frame_part: i32) {
		GraphicWindow::draw_frame_parts(cx, id, frame_part);
	}
	/// `uint32_t update()`, slot 0x128 (`game::form_slot_present`): the
	/// whole form drawn again, 0.
	pub fn update(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::game::folded_methods::form_slot_present(cx, id);
		0
	}
	/// `uint32_t redraw()`, slot 0x124: `window_redraw`, 0.
	pub fn redraw(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		crate::controls::window::window_redraw(cx, id);
		0
	}
	/// `void on_caption_draw(const char*, Surface*)`: nothing.
	pub fn on_caption_draw() {}
}

impl MultiDebug {
	/// `void on_redraw()`, slot 0x58: unimplemented trap, as the window is never
	/// shown.
	pub fn on_redraw() {
		vtable_dropped_trap("multi_debug_vtable", 0x58, "unused_debug_window")
	}
}

impl ProgressBar {
	/// `void on_redraw_nc(int32_t)`.
	pub fn on_redraw_nc(cx: &mut UiCx<'_>, id: WindowId, frame_part: i32) {
		ProgressBar::draw_progress_frame(cx, id, frame_part);
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		ProgressBar::paint_progress(cx, id);
	}
}

// FinancesAdvisor: finances_advisor_vtable, 0x0066c768, finances_advisor_part_vtable,
// 0x0066c754. Its slots that hold the advisors' functions would run them on
// a form that is not an advisor; the form is only constructed and destroyed,
// never shown, so those slots trap.
impl FinancesAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		screen_no_advisor() as u32
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal() -> u32 {
		vtable_dropped_trap("finances_advisor_vtable", 0x118, "AdvisorChild::poll_words")
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen() {}
	/// `void on_advisor_init()`, slot 0x184.
	pub fn on_advisor_init() {
		vtable_dropped_trap(
			"finances_advisor_vtable",
			0x184,
			"AdvisorChild::on_advisor_init",
		)
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move() {
		vtable_dropped_trap(
			"finances_advisor_vtable",
			0x6c,
			"AdvisorChild::word_box_move",
		)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click() -> u32 {
		vtable_dropped_trap(
			"finances_advisor_vtable",
			0x74,
			"AdvisorChild::word_box_click",
		)
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		screen_no_advisor();
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent() -> u32 {
		0
	}
}
