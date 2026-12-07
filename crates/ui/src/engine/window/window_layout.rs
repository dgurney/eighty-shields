//! A form's resize and its caption buttons' places.

use civ3_engine::debug_trace::debug_trace;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::Graphsy;

use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window, WindowCallback};
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::state::UiCx;

fn area_width(w: &Window) -> u32 {
	w.area_right as u32 - w.area_left as u32
}

fn area_height(w: &Window) -> u32 {
	w.area_bottom as u32 - w.area_top as u32
}

/// A scroll bar's or caption button's width and height: its form's
/// surface's.
fn bar_width(cx: &mut UiCx<'_>, bar: WindowId) -> u32 {
	surface_width(cx, SurfaceAt::Form(bar))
}

fn bar_height(cx: &mut UiCx<'_>, bar: WindowId) -> u32 {
	surface_height(cx, SurfaceAt::Form(bar))
}

impl Window {
	/// `uint32_t resize(int32_t, int32_t, uint32_t, uint32_t)`, slot 0xc:
	/// the window's geometry made for (width, height) after a resize: the
	/// window's slot 0x54 may change them first (a plain window's; a form's
	/// surface was made at them already). A frameless window's client size
	/// changes alone; otherwise the frame does, the client area follows
	/// inside it, and the frame is drawn (slot 0x134). Then the clip, the
	/// drawing owner's resize (slot 0x0c) where it is another window, the
	/// fit, jgl's invalidation and the paint (slot 0x58).
	pub fn resize(
		cx: &mut UiCx<'_>,
		id: WindowId,
		width: i32,
		height: i32,
		client: u32,
		unused: u32,
	) -> u32 {
		let (mut width, mut height, mut client) = (width, height, client);
		if !dispatch::has_drawing_surface(cx, id) {
			dispatch::adjust_resize(cx, id, &mut width, &mut height, &mut client);
		}
		let mut frame = true;
		if client != 0 {
			let window = cx.ui.windows.window_mut(id);
			if window.style & Window::CHILD == 0 {
				window.area_right = (window.area_left as u32 + width as u32) as i32;
				window.area_bottom = (window.area_top as u32 + height as u32) as i32;
				frame = false;
			} else {
				Window::outer_size(cx, id, &mut width, &mut height);
			}
		}
		if frame {
			let window = cx.ui.windows.window_mut(id);
			window.right = (window.left as u32 + width as u32) as i32;
			window.bottom = (window.top as u32 + height as u32) as i32;
			window.area_left = 0;
			window.area_top = 0;
			window.area_right = (window.right as u32 - window.left as u32) as i32;
			window.area_bottom = (window.bottom as u32 - window.top as u32) as i32;
			let mut area = UiRect {
				left: window.area_left,
				top: window.area_top,
				right: window.area_right,
				bottom: window.area_bottom,
			};
			Window::inner_rect(cx, id, &mut area);
			let window = cx.ui.windows.window_mut(id);
			window.area_left = area.left;
			window.area_top = area.top;
			window.area_right = area.right;
			window.area_bottom = area.bottom;
		}
		dispatch::draw_frame(cx, id);
		debug_trace();
		let mut clip = cx.ui.windows.window(id).clip_area;
		Window::update_clip(cx, id, &mut clip);
		if let Some(root) = cx.ui.windows.window(id).routing_root
			&& root != id
		{
			dispatch::resize(cx, root, width, height, 0, 0);
		}
		let window = cx.ui.windows.window(id);
		let (w, h) = (area_width(window), area_height(window));
		Window::fit(cx, id, w, h);
		if cx.es.window_graphics().is_some() {
			Graphsy::invalidate_window(None);
		}
		dispatch::paint(cx, id);
		0
	}
}

impl Form {
	/// `uint32_t resize(int32_t, int32_t, uint32_t, uint32_t)`, slot 0xc:
	/// the form resized to (width, height), its frame's outer size unless
	/// `client`: the window's slot 0x54 may change all three first; a
	/// client size is at least 1 by 1, an outer one at least its frame's
	/// and is made the client's. The surface is made anew at that size (of
	/// 16 bits where the window's flag bit 31 asks, with `bits`), then the
	/// window's geometry follows. The surface's result.
	pub fn resize(
		cx: &mut UiCx<'_>,
		id: WindowId,
		width: i32,
		height: i32,
		client: u32,
		bits: u32,
	) -> u32 {
		let (mut width, mut height, mut client) = (width, height, client);
		dispatch::adjust_resize(cx, id, &mut width, &mut height, &mut client);
		if client != 0 {
			if width < 1 {
				width = 1;
			}
			if height < 1 {
				height = 1;
			}
		} else {
			let (mut min_width, mut min_height) = (1, 1);
			Window::outer_size(cx, id, &mut min_width, &mut min_height);
			if width < min_width {
				width = min_width;
			}
			if height < min_height {
				height = min_height;
			}
			Window::inner_size(cx, id, &mut width, &mut height);
		}
		cx.es.surface_creating = 1;
		let depth = cx.ui.windows.window(id).flags >> 28 & 8;
		let (w, h) = (width, height);
		let result = cx.engine(|calls, ui| {
			let surface = &mut ui.windows.part_mut::<Form>(id).surface;
			surface.init(calls, w as u32, h as u32, bits, 0, depth, 0)
		});
		cx.es.surface_creating = 0;
		if result != 0 {
			return result;
		}
		Window::resize(cx, id, w, h, 1, 0)
	}
}

impl Window {
	/// The window's parts fitted to its client area: its vertical scroll
	/// bar down its right side and its horizontal one along its bottom
	/// (unless flag 0x40), short of each other; then its resize callback
	/// (+0x230) and its slot 0x5c with the size it was given, and the
	/// caption buttons' places.
	pub fn fit(cx: &mut UiCx<'_>, id: WindowId, width: u32, height: u32) {
		cx.ui.ui_defaults.handling = Some(id);
		if cx.ui.windows.window(id).flags & 0x40 == 0 {
			if let Some(v) = cx.ui.windows.window(id).scroll_v {
				let x = area_width(cx.ui.windows.window(id));
				Window::r#move(cx, v, x, 0);
				let mut bar_h = area_height(cx.ui.windows.window(id));
				if let Some(hbar) = cx.ui.windows.window(id).scroll_h {
					bar_h -= bar_height(cx, hbar);
				}
				let v = cx.ui.windows.window(id).scroll_v.expect("the vertical bar");
				let bar_w = bar_width(cx, v);
				dispatch::resize(cx, v, bar_w as i32, bar_h as i32, 0, 0);
			}
			if let Some(hbar) = cx.ui.windows.window(id).scroll_h {
				let y = area_height(cx.ui.windows.window(id));
				Window::r#move(cx, hbar, 0, y);
				let hbar = cx
					.ui
					.windows
					.window(id)
					.scroll_h
					.expect("the horizontal bar");
				let bar_h = bar_height(cx, hbar);
				let mut bar_w = area_width(cx.ui.windows.window(id));
				if let Some(v) = cx.ui.windows.window(id).scroll_v {
					bar_w -= bar_width(cx, v);
				}
				let hbar = cx
					.ui
					.windows
					.window(id)
					.scroll_h
					.expect("the horizontal bar");
				dispatch::resize(cx, hbar, bar_w as i32, bar_h as i32, 0, 0);
			}
		}
		if let Some(resized) = cx.ui.windows.window(id).resize_callback {
			let callback: WindowCallback = resized;
			match callback {}
		}
		dispatch::resized(cx, id, width, height);
		Window::place_caption_buttons(cx, id);
	}
}

impl Window {
	/// The caption's buttons moved to the frame's top right, the third
	/// first and the others left of it (both at the same place, as the
	/// original).
	pub fn place_caption_buttons(cx: &mut UiCx<'_>, id: WindowId) {
		let window = cx.ui.windows.window(id);
		let margin = window.frame_margin as u32;
		let mut x = window.right as u32
			- 2 * margin
			- window.left as u32
			- window.frame_top as u32
			- window.frame_width as u32
			- 2;
		if let Some(button) = window.caption_buttons[2] {
			Window::r#move(cx, button, x, margin);
			let button = cx.ui.windows.window(id).caption_buttons[2].expect("the third button");
			x += 0xfffffffdu32 - bar_width(cx, button);
		}
		if let Some(button) = cx.ui.windows.window(id).caption_buttons[1] {
			Window::r#move(cx, button, x, margin);
		}
		if let Some(button) = cx.ui.windows.window(id).caption_buttons[0] {
			Window::r#move(cx, button, x, margin);
		}
	}
}
