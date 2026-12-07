//! The tooltip and the presentation of a rectangle of the screen: the
//! tooltip drawn into the screen's surface over the windows, the software
//! cursor drawn over everything, then jgl's present. A tooltip's text
//! breaks its lines at '^', and "^^" is a '^' of the text.
//!
//! The window system keeps the tooltip's text (`window_tooltip_text`) as a
//! copy of what the window it shows for gives it, where the original keeps
//! a pointer to that window's string.

use civ3_base::literals::source::STR_SPACE;
use civ3_engine::drawing::{DrawingFont, DrawingFontRef};
use civ3_engine::graphics::drawing::{as_holder, jgl_and_global};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::Graphsy;

use crate::engine::form::{SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::reset_clip;
use crate::engine::window::window_redraw::windows_redraw;
use crate::state::UiCx;

/// The callback that a present calls first (0x00cad32c), which nothing
/// sets: no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PresentHook {}

fn font(cx: &UiCx<'_>) -> Option<DrawingFontRef> {
	cx.ui.ui_defaults.tooltip_font
}

fn line_height(font: &DrawingFont) -> i32 {
	if font.extra_height >= 0 {
		font.baseline_height + font.extra_height
	} else {
		font.line_height
	}
}

/// Where this line ends: its first single caret (a doubled caret is drawn
/// as text), or none for the last line.
fn line_end(text: &[u8]) -> Option<usize> {
	let mut at = 0;
	while at < text.len() {
		if text[at] == b'^' {
			if at + 1 < text.len() && text[at + 1] == b'^' {
				at += 2;
				continue;
			}
			return Some(at);
		}
		at += 1;
	}
	None
}

fn grow(r: &mut UiRect, by: i32) {
	r.left -= by;
	r.top -= by;
	r.right += by;
	r.bottom += by;
}

/// The rectangle of the screen (none: all of it) presented: first the
/// callback at 0x00cad32c where one is set, then the tooltip drawn in its
/// rectangle where one is shown (its frame, fill and text, each line
/// centred), the software cursor drawn, and jgl's present (slot 0xa4) of
/// the rectangle.
pub fn window_present_rectangle(cx: &mut UiCx<'_>, rect: Option<&mut UiRect>) {
	if let Some(before) = cx.ui.window_present_hook {
		match before {}
	}
	let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
	if let Some(text) = cx.ui.window_tooltip_text.clone() {
		if let Some(rect) = rect.as_deref() {
			let clip = *rect;
			cx.with_surface(screen, |calls, s| {
				s.set_clip(civ3_engine::pcx::SurfaceOwner::es(calls), Some(&clip));
			});
		}
		let frame = cx.es.text_back_color;
		let background = cx.ui.ui_defaults.tooltip_background;
		let mut box_ = cx.ui.window_pending_rectangle;
		let tip_font = font(cx);
		let color = cx.ui.window_tooltip_color;
		cx.with_surface(screen, |calls, s| {
			let es = civ3_engine::pcx::SurfaceOwner::es(calls);
			s.draw_frame_rect(es, Some(&box_), frame, frame);
			grow(&mut box_, -1);
			s.fill_rect(es, Some(&box_), background);
			s.set_font(es, tip_font, None, None, None);
			s.set_style0(color, 0xffffffff, 2, 2);
		});
		cx.ui.window_pending_rectangle = box_;
		if text.contains(&b'^') {
			let mut y = box_.top + 1;
			let mut line = &text[..];
			loop {
				let end = line_end(line);
				let bytes = &line[..end.unwrap_or(line.len())];
				let length = bytes.len() as u32;
				let box_ = cx.ui.window_pending_rectangle;
				civ3_engine::pcx::Surface::draw_text_centered(
					cx,
					screen,
					bytes,
					box_.left as u32,
					y as u32,
					(box_.right - box_.left) as u32,
					length as i32,
				);
				let tip_font = font(cx).expect("a shown tooltip has its font");
				y += line_height(&cx.es.fonts[tip_font]);
				let Some(end) = end else {
					break;
				};
				line = &line[end + 1..];
			}
		} else {
			let mut box_ = cx.ui.window_pending_rectangle;
			let length = text.len() as i32;
			civ3_engine::pcx::Surface::draw_text_in_rect(cx, screen, &text, &mut box_, length);
			cx.ui.window_pending_rectangle = box_;
		}
		grow(&mut cx.ui.window_pending_rectangle, 1);
		if rect.is_some() {
			reset_clip(cx, screen);
		}
	}
	if let Some(cursor) = cx.ui.window_cursor_sprite {
		if cx.es.jgl.is_some() {
			Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
		}
		let (x, y) = (cx.ui.window_cursor_x as u32, cx.ui.window_cursor_y as u32);
		cx.engine(|calls, _| {
			calls.with_sprite(cursor, |calls, sprite| {
				calls.with_surface(screen_ref(screen), |calls, s| {
					sprite.draw(calls, Some(s), x, y, None);
				});
			});
		});
	}
	present(cx, rect.as_deref());
}

/// jgl's present (graphsy slot 0xa4) of the rectangle (none: all) of the
/// screen, where there is a graphics object.
fn present(cx: &mut UiCx<'_>, rect: Option<&UiRect>) {
	if cx.es.window_graphics().is_none() {
		return;
	}
	let screen = cx.ui.window_screen_surface;
	let mut lent = std::mem::take(&mut cx.es.surfaces[screen]);
	{
		let (jgl, mut global) = jgl_and_global(cx.es);
		Graphsy::present(jgl, rect, &mut lent, as_holder(&mut global));
	}
	cx.es.surfaces[screen] = lent;
}

fn screen_ref(at: SurfaceAt) -> civ3_engine::pcx::SurfaceRef {
	match at {
		SurfaceAt::Engine(surface) => surface,
		SurfaceAt::Form(_) => unreachable!("the screen is an engine surface"),
	}
}

/// The software cursor's rectangle copied back from the screen into its
/// background and joined to the area to present; presented now (with no
/// cursor drawn) where `present` asks for it.
pub fn window_cursor_erase(cx: &mut UiCx<'_>, present: u32) {
	if cx.ui.window_cursor_sprite.is_none() {
		return;
	}
	let (x, y) = (cx.ui.window_cursor_x, cx.ui.window_cursor_y);
	let (w, h) = (cx.ui.window_cursor_width, cx.ui.window_cursor_height);
	let pending = SurfaceAt::Engine(cx.ui.window_pending_surface);
	let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
	cx.with_surfaces(pending, screen, |calls, pending, screen| {
		pending.copy_area(
			civ3_engine::pcx::SurfaceOwner::es(calls),
			Some(screen),
			0,
			0,
			x as u32,
			y as u32,
			w,
			h,
		);
	});
	let rect = UiRect {
		left: x,
		top: y,
		right: (x as u32 + w) as i32,
		bottom: (y as u32 + h) as i32,
	};
	cx.ui.window_cursor_dirty = cx.ui.window_cursor_dirty.united(rect);
	if present == 0 {
		return;
	}
	let cursor = cx.ui.window_cursor_sprite.take();
	let mut dirty = cx.ui.window_cursor_dirty;
	window_present_rectangle(cx, Some(&mut dirty));
	cx.ui.window_cursor_dirty = dirty;
	cx.ui.window_cursor_sprite = cursor;
	cx.ui.window_cursor_dirty.left = 0;
	cx.ui.window_cursor_dirty.right = 0;
}

impl Window {
	/// The window's tooltip shown above `anchor` (below it where there is
	/// no room above), centred on it and kept on the screen, as wide as its
	/// widest line and a space at each side.
	pub fn show_tip(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>, anchor: Option<&UiRect>) {
		let (Some(text), Some(at), Some(tip_font)) = (text, anchor, font(cx)) else {
			return;
		};
		let text = civ3_base::text::cstr::view(text).to_vec();
		let at = *at;
		tooltip_hide(cx);
		cx.ui.tooltip_owner = Some(id);
		let mut lines = 0;
		let mut width = 0i32;
		let mut line = &text[..];
		loop {
			let end = line_end(line);
			let bytes = &line[..end.unwrap_or(line.len())];
			let space = DrawingFont::text_width(cx.es, tip_font, STR_SPACE.get()) as i32;
			let w = DrawingFont::text_width(cx.es, tip_font, bytes) as i32;
			width = width.max((w as u32 + 2 * space as u32) as i32);
			lines += 1;
			let Some(end) = end else {
				break;
			};
			line = &line[end + 1..];
		}
		let height = (line_height(&cx.es.fonts[tip_font]) as u32 * lines as u32) as i32;
		let mut top = (at.top as u32 - height as u32) as i32;
		if top < 0 {
			top = at.bottom;
		}
		let mut left = (at.right as u32 - width as u32 + at.left as u32) as i32 / 2;
		if left < 0 {
			left = 0;
		} else {
			let screen_width = crate::controls::window::screen_width(cx);
			if ((left as u32 + width as u32) as i32) > screen_width {
				left = (crate::controls::window::screen_width(cx) as u32 - width as u32) as i32;
			}
		}
		cx.ui.window_pending_rectangle = UiRect {
			left,
			top,
			right: (left as u32 + width as u32) as i32,
			bottom: (top as u32 + height as u32) as i32,
		};
		cx.ui.window_tooltip_text = Some(text);
		let mut box_ = cx.ui.window_pending_rectangle;
		window_present_rectangle(cx, Some(&mut box_));
	}
}

/// The tooltip shown taken away: the windows under it drawn again and its
/// rectangle presented.
pub fn tooltip_hide(cx: &mut UiCx<'_>) -> u32 {
	if cx.ui.window_tooltip_text.is_none() {
		return 0;
	}
	cx.ui.tooltip_owner = None;
	cx.ui.window_tooltip_text = None;
	let mut box_ = cx.ui.window_pending_rectangle;
	windows_redraw(cx, Some(&mut box_), None);
	window_present_rectangle(cx, Some(&mut box_));
	0
}
