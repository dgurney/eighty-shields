//! A form's construction and destruction, its reset and the measure of
//! its frame's sprites.

use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::WindowId;

use crate::engine::form::{Form, Window};
use crate::engine::window::window_lifecycle::delete_engine_surface;
use crate::state::UiCx;

fn clear_frame(cx: &mut UiCx<'_>, id: WindowId) {
	let hook = cx.ui.popup_background_hook;
	let (window, form) = cx.ui.windows.window_and_part_mut::<Form>(id);
	form.draw_hook = None;
	window.minimum_frame_width = 0;
	window.minimum_frame_height = 0;
	form.frame_sprites = [None; 15];
	form.background_hook = hook;
}

impl Form {
	/// The constructor (0x00601e20): its window and its surface, the
	/// surface of the form's class, whose owner window is the form, then its
	/// frame.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Window::construct(cx, id);
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(FORM_VTABLE);
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<Form>(id).surface = Surface::new(calls);
		});
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(FORM_SURFACE_VTABLE),
			owner_window: Some(id),
		};
		clear_frame(cx, id);
		cx.ui.windows.part_mut::<Form>(id).background_surface = None;
	}

	/// The destructor: no draw hook, then its surface's destructor and its
	/// window's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(FORM_VTABLE);
		let form = cx.ui.windows.part_mut::<Form>(id);
		form.surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(FORM_SURFACE_VTABLE),
			owner_window: Some(id),
		};
		form.draw_hook = None;
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<Form>(id).surface.destruct(calls);
		});
		Window::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Form::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the surface's slot 3 (0x00603310),
	/// reached with the form's surface, which jumps to the form's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Form::delete_instance(cx, id, flags);
	}
}

impl Form {
	/// The form's reset: its window's, its surface released, its frame
	/// cleared and its background surface deleted.
	pub fn reset_form(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		Window::reset_window(cx, id);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.release_surface(cx.es);
		clear_frame(cx, id);
		if let Some(background) = cx.ui.windows.part::<Form>(id).background_surface {
			delete_engine_surface(cx, background, 1);
			cx.ui.windows.part_mut::<Form>(id).background_surface = None;
		}
		0
	}

	/// The frame's minimum size from its corner sprites: the wider of the
	/// top's two and the bottom's two, the taller of the left's two and the
	/// right's two (the title's corners for a window of a title, the top's
	/// otherwise); nothing where one is missing.
	pub fn measure_frame(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let (window, form) = cx.ui.windows.window_and_part_mut::<Form>(id);
		let first = if window.flags & 0x10 != 0 { 0 } else { 8 };
		let second = if first != 0 { 9 } else { 2 };
		let (Some(tl), Some(tr), Some(bl), Some(br)) = (
			form.frame_sprites[first],
			form.frame_sprites[second],
			form.frame_sprites[1],
			form.frame_sprites[3],
		) else {
			return 0;
		};
		let sprites = &cx.es.sprites;
		let (tl, tr, bl, br) = (&sprites[tl], &sprites[tr], &sprites[bl], &sprites[br]);
		let sum = |a: i32, b: i32| (a as u32 + b as u32) as i32;
		let width = sum(tl.width, tr.width).max(sum(bl.width, br.width));
		let height = sum(tl.height, bl.height).max(sum(tr.height, br.height));
		let window = cx.ui.windows.window_mut(id);
		window.minimum_frame_width = width;
		window.minimum_frame_height = height;
		0
	}
}
