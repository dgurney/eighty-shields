//! The progress form that map generation shows, with a label and a bar.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::image_strings::ansi_empty;
use civ3_base::x86::ftol;
use civ3_base::{F64, FixedString};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::{UiRect, WindowId};

use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::ProgressWindow;
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::message_pump;
use crate::engine::window::window_helpers::{
	reset_clip, surface_bounds, surface_height, surface_width,
};
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_percent_format = b"%d%%");
}

fn width_at(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	surface_width(cx, SurfaceAt::Form(id))
}

fn height_at(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	surface_height(cx, SurfaceAt::Form(id))
}

impl ProgressWindow {
	/// The constructor: its form, no frame, no progress, an empty area.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(progress_window_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = civ3_base::vtable!(progress_window_surface_vtable);
		cx.ui.windows.part_mut::<ProgressWindow>(id).frame = None;
		ProgressWindow::reset_progress(cx, id);
		cx.ui.windows.part_mut::<ProgressWindow>(id).area = UiRect::default();
	}

	/// The destructor: its class's, then its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(progress_window_vtable);
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.surface_vtable
			.vtable = civ3_base::vtable!(progress_window_surface_vtable);
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ProgressWindow::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the surface's, which jumps to the
	/// window's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ProgressWindow::delete_instance(cx, id, flags);
	}
}

impl ProgressWindow {
	/// No steps done of none, and the default label.
	pub fn reset_progress(cx: &mut UiCx<'_>, id: WindowId) {
		let window = cx.ui.windows.part_mut::<ProgressWindow>(id);
		window.label.assign(ansi_empty.get());
		window.scale = F64::new(0.0);
		window.steps_done = 0;
		window.bar_colour = 0;
		window.bar_end = 0;
		window.text_colour = 0;
		window.steps = 0;
	}

	/// The form made at `rect` of `parent` with `steps` steps and the
	/// label's font: the bar's area is the surface's, less two pixels on
	/// each side.
	pub fn open_progress(
		cx: &mut UiCx<'_>,
		id: WindowId,
		rect: Option<&mut UiRect>,
		parent: Option<WindowId>,
		steps: i32,
		font: Option<DrawingFontRef>,
	) -> u32 {
		ProgressWindow::reset_progress(cx, id);
		Form::set_rect(cx, id, rect, None, 0x20, parent, None, None);
		let bounds = surface_bounds(cx, SurfaceAt::Form(id)).unwrap_or_default();
		let area = bounds.inflated(!1u32, !1u32);
		let window = cx.ui.windows.part_mut::<ProgressWindow>(id);
		window.area = area;
		let width = area.right - area.left;
		window.steps = steps;
		window.scale = F64::new(f64::from(width) / f64::from(steps));
		let es = &*cx.es;
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_font(es, font, None, None, None);
		0
	}

	pub fn draw_progress_frame(cx: &mut UiCx<'_>, id: WindowId, part: i32) -> u32 {
		Window::draw_frame_surfaces(cx, id, part);
		0
	}

	/// Steps done, and the label replaced where one is given (at most 0x7f
	/// bytes, the rest of the field NUL): the form refreshed, its frame
	/// drawn and the paint messages pumped where the bar reaches past its
	/// start or the label changed.
	pub fn step(cx: &mut UiCx<'_>, id: WindowId, steps: i32, label: Option<&[u8]>) -> u32 {
		let window = cx.ui.windows.part_mut::<ProgressWindow>(id);
		let done = (window.steps_done + steps).min(window.steps);
		window.steps_done = done;
		let end = ftol(f64::from(done) * window.scale.get());
		window.bar_end = end;
		if let Some(text) = label {
			let destination = &mut window.label;
			let mut n = 0;
			while n < 0x80 - 1 && text.get(n).is_some_and(|&c| c != 0) {
				n += 1;
			}
			destination.assign_n(&text[..n], 0x80);
		}
		if end == 0 && label.is_none() {
			return 0;
		}
		dispatch::refresh(cx, id);
		Window::frame_surface(cx, id, !0u32);
		message_pump::pump_paint_step(cx)
	}

	/// The label drawn twice with different clips and colours: over the bar
	/// in the text's colour, and past it in the bar's.
	pub fn paint_progress(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let surface = SurfaceAt::Form(id);
		if let Some(art) = cx.ui.windows.part::<ProgressWindow>(id).frame {
			let rect = surface_bounds(cx, surface);
			Surface::draw_sprite_frame(cx, surface, rect.as_ref(), Some(art));
		} else {
			let colour = cx.ui.windows.part::<ProgressWindow>(id).background_colour;
			Form::clear(cx, id, colour);
		}
		let window = cx.ui.windows.part::<ProgressWindow>(id);
		let mut bar = window.area;
		bar.right = window.bar_end;
		let bar_colour = window.bar_colour;
		Form::fill_area(cx, id, &mut bar, bar_colour);
		let window = cx.ui.windows.part::<ProgressWindow>(id);
		let mut percent = FixedString::<16>::new();
		let text = if window.label.is_empty() {
			let steps = window.steps;
			let share = window.steps_done * 100;
			// The x86 trap: a zero divisor, or the one overflowing
			// quotient, ends the game.
			let text = sprintf(
				source_literals::str_percent_format.get(),
				&[Arg::Int((share / steps) as u32)],
			);
			percent.assign(&text);
			percent.view().to_vec()
		} else {
			window.label.view().to_vec()
		};
		let label = |cx: &mut UiCx<'_>, width: u32, height: u32| {
			let line = Surface::baseline_height(cx, surface);
			let y = (height - line) as i32 / 2;
			Surface::draw_text_centered(cx, surface, &text, 0, y as u32, width, text.len() as i32);
		};
		let text_colour = cx.ui.windows.part::<ProgressWindow>(id).text_colour;
		cx.with_surface(surface, |calls, s| {
			s.set_clip(calls.es(), Some(&bar));
			s.set_style0(text_colour, !0u32, 2, 2);
		});
		let (width, height) = (width_at(cx, id), height_at(cx, id));
		label(cx, width, height);
		let height = height_at(cx, id);
		let width = width_at(cx, id);
		let rest = UiRect {
			left: bar.right,
			top: bar.top,
			right: width as i32,
			bottom: (height + bar.top as u32) as i32,
		};
		cx.with_surface(surface, |calls, s| {
			s.set_clip(calls.es(), Some(&rest));
			s.set_style0(bar_colour, !0u32, 2, 2);
		});
		let (width, height) = (width_at(cx, id), height_at(cx, id));
		label(cx, width, height);
		reset_clip(cx, surface);
		0
	}
}
