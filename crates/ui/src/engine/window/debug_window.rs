//! The debug window (0x00cccbd8): a form, which typing "mdebug" opens and
//! closes, that shows the engine's network figures. These are its static
//! object's lifetime: a form, a font and a timer, constructed at the
//! process's start and destroyed at its exit.

use civ3_engine::drawing::DrawingFont;
use civ3_engine::pcx::SurfaceOwner;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::EngineTimer;

use crate::engine::form::Form;
use crate::engine::window::DebugWindow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::state::UiCx;

impl DebugWindow {
	/// The constructor: its form, its font and its timer, and nothing
	/// pending.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(debug_window_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = civ3_base::vtable!(debug_window_surface_vtable);
		let window = cx.ui.windows.part_mut::<DebugWindow>(id);
		window.font = DrawingFont::new();
		window.timer = EngineTimer::new();
		window.pending = 0;
	}

	/// The destructor: its reset, then its timer's, its font's and its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(debug_window_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = civ3_base::vtable!(debug_window_surface_vtable);
		DebugWindow::reset_debug(cx, id);
		cx.engine(|calls, ui| {
			let graphics = calls.es().jgl;
			ui.windows
				.part_mut::<DebugWindow>(id)
				.timer
				.destruct(graphics, calls);
		});
		// The font's destructor, of a font the engine's arena holds while it
		// runs (it releases a jgl font, which keeps its holder's identity).
		let font = std::mem::take(&mut cx.ui.windows.part_mut::<DebugWindow>(id).font);
		let held = cx.es.fonts.insert(font);
		DrawingFont::destruct(cx.es, held);
		let font = cx.es.fonts.remove(held).expect("the font just held");
		cx.ui.windows.part_mut::<DebugWindow>(id).font = font;
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		DebugWindow::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the surface's deleting destructor,
	/// which jumps to the window's with the same flag.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		DebugWindow::delete_instance(cx, id, flags);
	}
}

impl DebugWindow {
	pub fn reset_debug(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.part_mut::<DebugWindow>(id).pending = 0;
	}
}

pub fn debug_window_initialize(cx: &mut UiCx<'_>) -> u32 {
	debug_window_construct_static(cx);
	debug_window_register(cx)
}

pub fn debug_window_construct_static(cx: &mut UiCx<'_>) -> WindowId {
	let id = cx.ui.debug_window.id;
	DebugWindow::construct(cx, id);
	id
}

pub fn debug_window_register(cx: &mut UiCx<'_>) -> u32 {
	at_exit(cx, ExitDestroyer::debug_window_destroy)
}

pub fn debug_window_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.debug_window.id;
	DebugWindow::destruct(cx, id);
}
