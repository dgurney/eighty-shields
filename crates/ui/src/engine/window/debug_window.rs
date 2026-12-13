//! The debug window (0x00cccbd8): a form, which typing "mdebug" opens and
//! closes, that shows the engine's network figures. These are its static
//! object's lifetime: a form, a font and a timer, constructed at the
//! process's start and destroyed at its exit.

use civ3_engine::drawing::Font;
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::EngineTimer;

use crate::engine::form::GraphicWindow;
use crate::engine::window::MultiDebug;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::state::UiCx;

impl MultiDebug {
	/// The constructor: its form, its font and its timer, and nothing
	/// pending.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(MULTI_DEBUG_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = civ3_base::vtable!(MULTI_DEBUG_SURFACE_VTABLE);
		let window = cx.ui.windows.part_mut::<MultiDebug>(id);
		window.font = Font::new();
		window.timer = EngineTimer::new();
		window.pending = 0;
	}

	/// The destructor: its reset, then its timer's, its font's and its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(MULTI_DEBUG_VTABLE);
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.buffer_vtable
			.vtable = civ3_base::vtable!(MULTI_DEBUG_SURFACE_VTABLE);
		MultiDebug::reset_debug(cx, id);
		cx.engine(|calls, ui| {
			let graphics = calls.es().jgl;
			ui.windows
				.part_mut::<MultiDebug>(id)
				.timer
				.destruct(graphics, calls);
		});
		// The font's destructor, of a font the engine's arena holds while it
		// runs (it releases a jgl font, which keeps its holder's identity).
		let font = std::mem::take(&mut cx.ui.windows.part_mut::<MultiDebug>(id).font);
		let held = cx.es.fonts.insert(font);
		Font::destruct(cx.es, held);
		let font = cx.es.fonts.remove(held).expect("the font just held");
		cx.ui.windows.part_mut::<MultiDebug>(id).font = font;
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		MultiDebug::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the surface's deleting destructor,
	/// which jumps to the window's with the same flag.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		MultiDebug::delete_instance(cx, id, free);
	}
}

impl MultiDebug {
	pub fn reset_debug(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.part_mut::<MultiDebug>(id).pending = 0;
	}
}

pub fn debug_window_initialize(cx: &mut UiCx<'_>) {
	debug_window_construct_static(cx);
	debug_window_register(cx);
}

pub fn debug_window_construct_static(cx: &mut UiCx<'_>) {
	let id = cx.ui.multi_debug.id;
	MultiDebug::construct(cx, id);
}

pub fn debug_window_register(cx: &mut UiCx<'_>) {
	at_exit(cx, ExitDestroyer::MultiDebugDestroy);
}

pub fn debug_window_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.multi_debug.id;
	MultiDebug::destruct(cx, id);
}
