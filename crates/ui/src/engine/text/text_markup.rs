//! The engine's inline text styles, links and drop-down markers, as
//! measuring and wrapping read them (`SurfaceTextMarkup`).

use civ3_base::text::cstr;
use civ3_engine::drawing::{DrawingFont, DrawingFontRef};
use civ3_engine::graphics::drawing_helpers::find_character_back;
use civ3_engine::pcx::Surface;

use crate::engine::form::SurfaceAt;
use crate::engine::text::text_alignment::{
	SurfaceTextAlignment, byte, text_scan_draw_boundary, text_scan_dropdown_boundary,
	text_scan_link_boundary,
};
use crate::state::UiCx;

/// Which of the surface's markup states a reader keeps: measuring's or
/// wrapping's style and drop-down.
#[derive(Clone, Copy)]
enum Reader {
	Measure,
	Wrap,
}

struct Markup {
	surface: SurfaceAt,
	reader: Reader,
}

impl Markup {
	fn style(&self, cx: &mut UiCx<'_>) -> u32 {
		let s = self.surface.get(cx);
		match self.reader {
			Reader::Measure => s.measure_style,
			Reader::Wrap => s.wrap_style,
		}
	}
	fn set_style(&self, cx: &mut UiCx<'_>, style: u32) {
		let s = self.surface.get(cx);
		match self.reader {
			Reader::Measure => s.measure_style = style,
			Reader::Wrap => s.wrap_style = style,
		}
	}
	fn dropdown(&self, cx: &mut UiCx<'_>) -> u32 {
		let s = self.surface.get(cx);
		match self.reader {
			Reader::Measure => s.measure_dropdown,
			Reader::Wrap => s.wrap_dropdown,
		}
	}
	fn set_dropdown(&self, cx: &mut UiCx<'_>, dropdown: u32) {
		let s = self.surface.get(cx);
		match self.reader {
			Reader::Measure => s.measure_dropdown = dropdown,
			Reader::Wrap => s.wrap_dropdown = dropdown,
		}
	}

	fn boundary(&self, cx: &mut UiCx<'_>, text: &[u8], at: usize, count: &mut u32) -> usize {
		if self.dropdown(cx) == 1 {
			return text_scan_dropdown_boundary(text, at, count);
		}
		if self.style(cx) == 3 {
			return text_scan_link_boundary(text, at, count);
		}
		text_scan_draw_boundary(text, at, count)
	}

	/// The style after the mark at `at`, the tag or drop-down it opens set;
	/// a doubled mark passed over by one.
	fn token(&self, cx: &mut UiCx<'_>, text: &[u8], at: &mut usize, remaining: &mut u32) -> u32 {
		let ch = byte(text, *at);
		let doubled = byte(text, *at + 1) == ch;
		let previous = self.style(cx);
		match ch {
			b'$' => {
				let rest = &text[(*at).min(text.len())..];
				if rest.starts_with(b"$LINK<") {
					self.surface.get(cx).tag = 1;
					return 3;
				}
				if rest.starts_with(b"$DROPDOWN") {
					self.set_dropdown(cx, 1);
					return previous;
				}
				if rest.starts_with(b"$DROPLINK") {
					self.set_dropdown(cx, 1);
					return 3;
				}
			}
			b'=' => {
				self.surface.get(cx).tag = 2;
				return previous;
			}
			b'[' if !doubled => return 2,
			b'{' if !doubled => return 1,
			b']' | b'}' if !doubled => return 0,
			b'[' | b'{' | b']' | b'}' => {}
			b'~' => {
				if self.dropdown(cx) == 1 {
					self.set_dropdown(cx, 2);
					return 0;
				}
			}
			_ => return previous,
		}
		if doubled {
			*at += 1;
			*remaining = remaining.wrapping_sub(1);
		}
		previous
	}

	/// Past the mark: the rest of `$LINK<` or a drop-down's command, a
	/// drop-down's end (its arrow's width), and a link's target, which ends
	/// the link; the style after it set.
	fn after(
		&self,
		cx: &mut UiCx<'_>,
		text: &[u8],
		mut at: usize,
		remaining: &mut u32,
		mut next_style: u32,
		arrow_width: &mut u32,
	) -> usize {
		let tag = self.surface.get(cx).tag;
		if tag == 1 {
			at += 5;
			*remaining = remaining.wrapping_sub(5);
		} else if self.dropdown(cx) == 1 {
			at += 9;
			*remaining = remaining.wrapping_sub(9);
		} else if self.dropdown(cx) == 2 {
			self.set_dropdown(cx, 0);
			*arrow_width = if self.surface.get(cx).dropdown_arrow.is_some() {
				25
			} else {
				30
			};
		}
		at += 1;
		if self.surface.get(cx).tag == 2 {
			next_style = 0;
			let target = &text[at.min(text.len())..];
			if let Some(found) = cstr::view(target).iter().position(|&b| b == b'>') {
				let close = at + found;
				*remaining = (at as i64 + i64::from(*remaining as i32) - 1 - close as i64) as u32;
				at = close + 1;
			}
			self.surface.get(cx).tag = 0;
		}
		self.set_style(cx, next_style);
		*remaining = remaining.wrapping_sub(1);
		at
	}
}

/// A style's font, or the first style's where it has none.
fn font_at(cx: &mut UiCx<'_>, surface: SurfaceAt, style: u32) -> DrawingFontRef {
	let fonts = &surface.get(cx).fonts;
	fonts[style as usize]
		.or(fonts[0])
		.expect("measuring sets the surface's first font")
}

fn first_font(cx: &mut UiCx<'_>, surface: SurfaceAt) -> DrawingFontRef {
	let default = cx.es.default_font;
	let fonts = &mut surface.get(cx).fonts;
	if fonts[0].is_none() {
		fonts[0] = default;
	}
	fonts[0].expect("the engine's default font is made before any text is measured")
}

/// The engine surface's text measured and wrapped with its markup, as
/// associated functions of its type that take the surface's place.
pub trait SurfaceTextMarkup {
	/// The width of `text` to its NUL; 0 for none.
	fn text_width(cx: &mut UiCx<'_>, surface: SurfaceAt, text: Option<&[u8]>) -> u32;
	/// The width of `length` bytes of `text`, read with the surface's
	/// markup where it has it.
	fn text_width_n(cx: &mut UiCx<'_>, surface: SurfaceAt, text: &[u8], length: u32) -> u32;
	/// Where the line of `text` that fits `available` wraps, of its first
	/// `length` bytes: the next line's offset in `text`, or none where the
	/// rest fits.
	fn wrap_text(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		available: &mut i32,
		length: u32,
	) -> Option<usize>;
	/// The height of `text` wrapped to `width`: the start of each line
	/// pushed to `lines` where it is given, and their count to `count_out`.
	fn wrap(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		width: i32,
		lines: Option<&mut Vec<usize>>,
		count_out: Option<&mut u32>,
	) -> u32;
}

impl SurfaceTextMarkup for Surface {
	fn text_width(cx: &mut UiCx<'_>, surface: SurfaceAt, text: Option<&[u8]>) -> u32 {
		let Some(text) = text else {
			return 0;
		};
		Surface::text_width_n(cx, surface, text, cstr::len(text) as u32)
	}

	fn text_width_n(cx: &mut UiCx<'_>, surface: SurfaceAt, text: &[u8], length: u32) -> u32 {
		let mut remaining = length;
		let first = first_font(cx, surface);
		if surface.get(cx).markup == 0 {
			return DrawingFont::text_width_n(cx.es, first, text, remaining as i32);
		}
		let markup = Markup {
			surface,
			reader: Reader::Measure,
		};
		let end = cstr::len(text);
		let mut total = 0u32;
		let mut at = 0usize;
		loop {
			let mut count = remaining;
			let mut delimiter = markup.boundary(cx, text, at, &mut count);
			remaining = count;
			if (remaining as i32) < 1 {
				let style = markup.style(cx);
				let font = font_at(cx, surface, style);
				total = total.wrapping_add(DrawingFont::text_width_n(
					cx.es,
					font,
					tail(text, at),
					(delimiter - at) as i32,
				));
				// This final-state case always reserves 30, a custom
				// arrow's too.
				if markup.dropdown(cx) == 2 {
					total = total.wrapping_add(30);
				}
				markup.set_dropdown(cx, 0);
				surface.get(cx).tag = 0;
				return total;
			}
			let next_style = markup.token(cx, text, &mut delimiter, &mut remaining);
			let style = markup.style(cx);
			let font = font_at(cx, surface, style);
			total = total.wrapping_add(DrawingFont::text_width_n(
				cx.es,
				font,
				tail(text, at),
				(delimiter - at) as i32,
			));
			let mut arrow_width = 0;
			at = markup.after(
				cx,
				text,
				delimiter,
				&mut remaining,
				next_style,
				&mut arrow_width,
			);
			total = total.wrapping_add(arrow_width);
			// A delimiter inside a drop-down's label can repeat its
			// nine-byte skip past the terminating NUL; the original then
			// measures unset bytes.
			if at > end {
				markup.set_dropdown(cx, 0);
				surface.get(cx).tag = 0;
				return total;
			}
		}
	}

	fn wrap_text(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		available: &mut i32,
		length: u32,
	) -> Option<usize> {
		let mut remaining = length;
		let first = first_font(cx, surface);
		{
			let s = surface.get(cx);
			if s.wrap_dropdown == 2 {
				s.wrap_dropdown = 1;
			}
		}
		if surface.get(cx).markup == 0 {
			return DrawingFont::wrap_text(
				cx.es,
				first,
				text,
				available,
				remaining,
				&mut cx.ui.text_flow.used,
			);
		}
		let markup = Markup {
			surface,
			reader: Reader::Wrap,
		};
		let end = cstr::len(text);
		let mut at = 0usize;
		loop {
			let mut count = remaining;
			let mut delimiter = markup.boundary(cx, text, at, &mut count);
			remaining = count;
			let last = (remaining as i32) < 1;
			let next_style = if last {
				markup.style(cx)
			} else {
				markup.token(cx, text, &mut delimiter, &mut remaining)
			};
			let style = markup.style(cx);
			let font = font_at(cx, surface, style);
			let next_line = DrawingFont::wrap_text(
				cx.es,
				font,
				tail(text, at),
				available,
				(delimiter - at) as u32,
				&mut cx.ui.text_flow.used,
			)
			.map(|n| at + n);
			if let Some(next_line) = next_line {
				surface.get(cx).tag = 0;
				// The original tests the byte before `at` first; where
				// next_line is `at` both ways give `at`, so that byte need
				// not be read.
				if next_line == at || byte(text, next_line - 1) == b' ' {
					return Some(next_line);
				}
				return find_character_back(text, next_line, b' ');
			}
			if last {
				surface.get(cx).tag = 0;
				markup.set_dropdown(cx, 0);
				return None;
			}
			let mut arrow_width = 0;
			at = markup.after(
				cx,
				text,
				delimiter,
				&mut remaining,
				next_style,
				&mut arrow_width,
			);
			if at > end {
				surface.get(cx).tag = 0;
				markup.set_dropdown(cx, 0);
				return None;
			}
			// Wrapping does not reserve the arrow's width that measuring
			// adds.
		}
	}

	fn wrap(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		width: i32,
		mut lines: Option<&mut Vec<usize>>,
		count_out: Option<&mut u32>,
	) -> u32 {
		let Some(text) = text else {
			return 0;
		};
		let mut width = width;
		{
			let s = surface.get(cx);
			s.lines = 0;
			s.pending_indent = s.indent;
		}
		cx.ui.text_flow.used = 0;
		let mut written = 0u32;
		let mut height = 0u32;
		let mut at = 0usize;
		loop {
			if let Some(lines) = lines.as_deref_mut() {
				lines.push(at);
				written += 1;
			}
			let mut available = width;
			let count = cstr::len(tail(text, at)) as u32;
			let next = Surface::wrap_text(cx, surface, tail(text, at), &mut available, count);
			cx.ui.text_flow.used = 0;
			height = height.wrapping_add(Surface::line_height(cx, surface));
			let s = surface.get(cx);
			s.lines = s.lines.wrapping_add(1);
			if s.pending_indent != 0 {
				width = (width as u32).wrapping_sub(s.pending_indent as u32) as i32;
				s.pending_indent = 0;
			}
			match next {
				Some(n) => at += n,
				None => break,
			}
		}
		// The count is advanced only where the caller gives the lines.
		if let Some(count_out) = count_out {
			*count_out = written;
		}
		height
	}
}

/// The text from `at`, or none past its end.
pub(crate) fn tail(text: &[u8], at: usize) -> &[u8] {
	&text[at.min(text.len())..]
}
