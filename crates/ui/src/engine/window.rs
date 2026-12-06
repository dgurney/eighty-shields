//! The window system's own windows (the debug window and the progress
//! window), the frame metrics a window is made with, and the modules that
//! define the window system's functions.

pub mod button_reset;
pub mod debug_window;
pub mod event_sink;
pub mod file_dialog;
pub mod form;
pub mod form_drawing;
pub mod form_fill;
pub mod frame_draw;
pub mod hierarchy;
pub mod message_pump;
pub mod progress_window;
pub mod window_capture;
pub mod window_create;
pub mod window_drawing;
pub mod window_geometry;
pub mod window_helpers;
pub mod window_host;
pub mod window_input;
pub mod window_layout;
pub mod window_lifecycle;
pub mod window_manager;
pub mod window_pointer;
pub mod window_redraw;
pub mod window_routing;
pub mod window_scroll;
pub mod window_skin;
pub mod window_statics;
pub mod window_title;
pub mod window_tooltip;

#[cfg(test)]
mod system_tests;

use civ3_base::{F64, Fields, FixedString};
use civ3_engine::drawing::DrawingFont;
use civ3_engine::frame::SurfaceFrameRef;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::timer::EngineTimer;

use crate::engine::form::Form;
use crate::windows::{ClassId, WindowClass, Windows};

/// The debug window (vtables debug_window_vtable, 0x00672780, and its
/// surface's debug_window_surface_vtable, 0x0067276c), which the game makes
/// and ends but never shows.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct DebugWindow {
	#[hash(skip)]
	pub form: Form,
	/// 0x574
	pub font: DrawingFont,
	pub pending: u32,
	#[hash(skip)]
	pub timer: EngineTimer,
}

impl WindowClass for DebugWindow {
	const CLASS: ClassId = ClassId::DebugWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

/// The progress window (vtables progress_window_vtable, 0x006724f8, and its
/// surface's progress_window_surface_vtable, 0x006724e0), which the main
/// GUI holds at its 0x138f0; packed to 4 bytes, which puts `scale` at
/// 0x5f8.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
#[layout(pack = 4)]
pub struct ProgressWindow {
	#[hash(skip)]
	pub form: Form,
	/// 0x574
	#[hash(skip)]
	pub frame: Option<SurfaceFrameRef>,
	/// 0x578
	pub label: FixedString<0x80>,
	/// 0x5f8
	pub scale: F64,
	pub steps_done: i32,
	pub bar_colour: u32,
	pub bar_end: i32,
	pub text_colour: u32,
	pub background_colour: u32,
	pub steps: i32,
	/// 0x618
	pub area: UiRect,
}

impl WindowClass for ProgressWindow {
	const CLASS: ClassId = ClassId::ProgressWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

/// The optional three dimensions that Window::create_base (0x00603e20)
/// reads.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct WindowFrameMetrics {
	pub title_height: i32,
	pub border: i32,
	pub bottom_border: i32,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(WindowFrameMetrics::LAYOUT.size, 0xc);
		assert_eq!(original_offset!(DebugWindow, "font"), 0x574);
		assert_eq!(original_offset!(ProgressWindow, "frame"), 0x574);
		assert_eq!(original_offset!(ProgressWindow, "label"), 0x578);
		assert_eq!(original_offset!(ProgressWindow, "scale"), 0x5f8);
		assert_eq!(original_offset!(ProgressWindow, "steps_done"), 0x600);
		assert_eq!(original_offset!(ProgressWindow, "steps"), 0x614);
		assert_eq!(original_offset!(ProgressWindow, "area"), 0x618);
		assert_eq!(ProgressWindow::LAYOUT.size, 0x628);
		// The timer that the event sink finds by its offset.
		assert_eq!(original_offset!(DebugWindow, "timer"), 0x598);
	}
}
