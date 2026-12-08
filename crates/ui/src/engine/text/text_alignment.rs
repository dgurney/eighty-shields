//! Text boundaries, metrics and alignment on the engine's surfaces, which
//! the interface defines (`SurfaceTextAlignment`, on the surface as the
//! window system passes one).

use civ3_base::text::cstr;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::UiRect;

use crate::engine::form::SurfaceAt;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::text::text_run::SurfaceTextRun;
use crate::state::UiCx;

/// The byte at `at`, or the NUL past the text's end.
pub(crate) fn byte(text: &[u8], at: usize) -> u8 {
	text.get(at).copied().unwrap_or(0)
}

/// The first of `delimiters` in the first `count` bytes from `at` (a NUL is
/// none), `count` lowered by the bytes passed: its offset, or where the
/// count ran out.
fn scan(text: &[u8], at: usize, count: &mut u32, delimiters: &[u8]) -> usize {
	let passed = (0..*count)
		.position(|k| {
			let ch = byte(text, at + k as usize);
			ch != 0 && delimiters.contains(&ch)
		})
		.map_or(*count, |k| k as u32);
	*count -= passed;
	at + passed as usize
}

/// (0x005fde90) Where a plain run ends: a style's bracket, a mark or a
/// drop-down's end.
pub fn text_scan_draw_boundary(text: &[u8], at: usize, left: &mut u32) -> usize {
	scan(text, at, left, b"{}[]$~")
}

/// Where a link's text ends: its target's `=` too.
pub fn text_scan_link_boundary(text: &[u8], at: usize, left: &mut u32) -> usize {
	scan(text, at, left, b"{}[]$=")
}

/// Where a drop-down's label ends.
pub fn text_scan_dropdown_boundary(text: &[u8], at: usize, left: &mut u32) -> usize {
	scan(text, at, left, b"{}[]$=~")
}

/// The surface's first font, the engine's default where it has none.
pub(crate) fn primary_font(cx: &mut UiCx<'_>, surface: SurfaceAt) -> DrawingFontRef {
	let default = cx.es.default_font;
	let fonts = &mut surface.get(cx).fonts;
	if fonts[0].is_none() {
		fonts[0] = default;
	}
	fonts[0].expect("the engine's default font is made before any text is drawn")
}

/// Whether the surface's first font has its jgl font.
pub(crate) fn valid_font(cx: &mut UiCx<'_>, surface: SurfaceAt) -> bool {
	let font = surface.get(cx).fonts[0];
	font.is_some_and(|font| cx.es.fonts[font].jgl_font.is_some())
}

/// The count of bytes drawn: the text's to its NUL, at most `requested`.
pub(crate) fn text_count(text: &[u8], requested: i32) -> i32 {
	(cstr::len(text) as i32).min(requested)
}

/// A font's line: its baseline and extra height, or its own line height
/// where its extra height is negative.
pub(crate) fn font_line_height(cx: &UiCx<'_>, font: DrawingFontRef) -> i32 {
	let font = &cx.es.fonts[font];
	if font.extra_height >= 0 {
		(font.baseline_height as u32).wrapping_add(font.extra_height as u32) as i32
	} else {
		font.line_height
	}
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Align {
	Left,
	Centered,
	CenteredInWidth,
	Right,
	RightInWidth,
}

fn aligned(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	text: &[u8],
	mut x: u32,
	y: u32,
	width: u32,
	requested: i32,
	alignment: Align,
) -> u32 {
	if !valid_font(cx, surface) {
		return 3;
	}
	let count = text_count(text, requested);
	if count <= 0 {
		return x;
	}
	if alignment != Align::Left {
		let measured = Surface::text_width_n(cx, surface, text, count as u32) as i32;
		match alignment {
			Align::Centered => x = x.wrapping_sub((measured >> 1) as u32),
			Align::CenteredInWidth => {
				x = x.wrapping_add(((width.wrapping_sub(measured as u32) as i32) / 2) as u32)
			}
			Align::Right => x = x.wrapping_sub(measured as u32),
			Align::RightInWidth => x = x.wrapping_add(width.wrapping_sub(measured as u32)),
			Align::Left => {}
		}
	}
	Surface::render_text_run(cx, surface, text, x as i32, y as i32, count)
}

fn aligned_in_rect(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	text: &[u8],
	rect: &UiRect,
	requested: i32,
	right: bool,
) -> u32 {
	// The right variant reports a missing font (0x005ff530).
	if !valid_font(cx, surface) {
		return if right { 3 } else { 0 };
	}
	let count = text_count(text, requested);
	if count <= 0 {
		return 0;
	}
	let x = if right {
		(rect.right as u32).wrapping_sub(Surface::text_width_n(cx, surface, text, count as u32))
	} else {
		rect.left as u32
	};
	let height = Surface::baseline_height(cx, surface) as i32;
	let y = (rect.top as u32).wrapping_add(
		((rect.bottom as u32)
			.wrapping_sub(rect.top as u32)
			.wrapping_sub(height as u32) as i32
			/ 2) as u32,
	);
	Surface::render_text_run(cx, surface, text, x as i32, y as i32, count)
}

/// The surface's first three fonts set to `font` alone (where it has a jgl
/// font) for `draw`, then put back.
fn with_font<T>(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	font: Option<DrawingFontRef>,
	draw: impl FnOnce(&mut UiCx<'_>) -> T,
) -> T {
	let previous: [Option<DrawingFontRef>; 3] = {
		let fonts = &surface.get(cx).fonts;
		[fonts[0], fonts[1], fonts[2]]
	};
	if let Some(font) = font.filter(|&f| cx.es.fonts[f].jgl_font.is_some()) {
		let fonts = &mut surface.get(cx).fonts;
		fonts[0] = Some(font);
		fonts[1] = None;
		fonts[2] = None;
	}
	let result = draw(cx);
	surface.get(cx).fonts[..3].copy_from_slice(&previous);
	result
}

/// The engine surface's aligned text, as associated functions of its type
/// that take the surface's place.
pub trait SurfaceTextAlignment {
	/// Its primary font's baseline height.
	fn baseline_height(cx: &mut UiCx<'_>, surface: SurfaceAt) -> u32;
	/// Its primary font's line height.
	fn line_height(cx: &mut UiCx<'_>, surface: SurfaceAt) -> u32;
	/// `text` drawn from (x, y); the x after it, 3 without a font.
	fn draw_text(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32;
	/// `text` drawn centred in `width` from (x, y).
	fn draw_text_centered(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		length: i32,
	) -> u32;
	/// `text` drawn centred on x.
	fn draw_text_centered_at(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32;
	/// `text` drawn ending at the right of `width` from x.
	fn draw_text_right_in_width(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		length: i32,
	) -> u32;
	/// `text` drawn ending at x.
	fn draw_text_right(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32;
	/// `text` drawn at the left of `rect`.
	fn draw_text_left_in_rect(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32;
	/// `text` drawn at the right of `rect`.
	fn draw_text_right_in_rect(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32;
	/// `draw_text` in `font` alone, where it has a jgl font.
	fn draw_text_at(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32;
	fn draw_text_left_rect_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32;
	fn draw_text_centered_in(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		length: i32,
	) -> u32;
	fn draw_text_rect_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32;
	#[allow(clippy::too_many_arguments)]
	fn draw_text_area_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		length: i32,
	) -> u32;
	fn draw_text_centered_at_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32;
	fn draw_text_right_width_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		length: i32,
	) -> u32;
	fn draw_text_right_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32;
	fn draw_text_right_rect_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32;
	fn draw_wrapped_text_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
	) -> u32;
	fn draw_text_lines(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: i32,
		y: i32,
		width: i32,
	) -> u32;
	fn draw_text_fit_rect_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
	) -> u32;
}

impl SurfaceTextAlignment for Surface {
	fn baseline_height(cx: &mut UiCx<'_>, surface: SurfaceAt) -> u32 {
		let font = primary_font(cx, surface);
		cx.es.fonts[font].baseline_height as u32
	}
	fn line_height(cx: &mut UiCx<'_>, surface: SurfaceAt) -> u32 {
		let font = primary_font(cx, surface);
		font_line_height(cx, font) as u32
	}
	fn draw_text(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32 {
		aligned(cx, surface, text, x, y, 0, length, Align::Left)
	}
	fn draw_text_centered(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		length: i32,
	) -> u32 {
		aligned(
			cx,
			surface,
			text,
			x,
			y,
			width,
			length,
			Align::CenteredInWidth,
		)
	}
	fn draw_text_centered_at(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32 {
		aligned(cx, surface, text, x, y, 0, length, Align::Centered)
	}
	fn draw_text_right_in_width(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		length: i32,
	) -> u32 {
		aligned(cx, surface, text, x, y, width, length, Align::RightInWidth)
	}
	fn draw_text_right(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32 {
		aligned(cx, surface, text, x, y, 0, length, Align::Right)
	}
	fn draw_text_left_in_rect(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32 {
		aligned_in_rect(cx, surface, text, rect, length, false)
	}
	fn draw_text_right_in_rect(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32 {
		aligned_in_rect(cx, surface, text, rect, length, true)
	}
	fn draw_text_at(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text(cx, surface, text, x, y, length)
		})
	}
	fn draw_text_left_rect_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_left_in_rect(cx, surface, text, rect, length)
		})
	}
	fn draw_text_centered_in(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_centered(cx, surface, text, x, y, width, length)
		})
	}
	fn draw_text_rect_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_in_rect(cx, surface, text, rect, length)
		})
	}
	fn draw_text_area_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_in(cx, surface, text, x, y, width, height, length)
		})
	}
	fn draw_text_centered_at_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_centered_at(cx, surface, text, x, y, length)
		})
	}
	fn draw_text_right_width_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_right_in_width(cx, surface, text, x, y, width, length)
		})
	}
	fn draw_text_right_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: u32,
		y: u32,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_right(cx, surface, text, x, y, length)
		})
	}
	fn draw_text_right_rect_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
		length: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_right_in_rect(cx, surface, text, rect, length)
		})
	}
	fn draw_wrapped_text_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_wrapped_text(cx, surface, Some(text), rect, None, None)
		})
	}
	fn draw_text_lines(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		x: i32,
		y: i32,
		width: i32,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_fit(cx, surface, Some(text), x, y, width)
		})
	}
	fn draw_text_fit_rect_with_font(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		font: Option<DrawingFontRef>,
		text: &[u8],
		rect: &mut UiRect,
	) -> u32 {
		with_font(cx, surface, font, |cx| {
			Surface::draw_text_fit_in_rect(cx, surface, Some(text), rect)
		})
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn scans_stop_at_their_marks() {
		let text = b"ab{c$d=e~f";
		let mut left = 10;
		assert_eq!(text_scan_draw_boundary(text, 0, &mut left), 2);
		assert_eq!(left, 8);
		let mut left = 10;
		assert_eq!(text_scan_link_boundary(text, 3, &mut left), 4);
		let mut left = 10;
		assert_eq!(text_scan_dropdown_boundary(text, 5, &mut left), 6);
		let mut left = 10;
		assert_eq!(text_scan_draw_boundary(text, 5, &mut left), 8);
		// A NUL is no mark, and the count ends the scan.
		let mut left = 3;
		assert_eq!(text_scan_draw_boundary(b"a\0b{", 0, &mut left), 3);
		assert_eq!(left, 0);
	}
}
