//! Wrapped text, text in a rectangle and the incremental paragraph cursor,
//! on the engine's surface (`SurfaceTextFlow`, on the surface as the
//! window system passes one).

use civ3_base::literals::source::str_space;
use civ3_base::text::cstr;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::UiRect;
use civ3_engine::ui::map::regions::region_map_add;
use civ3_engine::ui::name_list::NameList;
use civ3_window::dialog::{Buttons, Icon};

use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_alignment::{SurfaceTextAlignment, text_count};
use crate::engine::text::text_markup::{SurfaceTextMarkup, tail};
use crate::engine::text::text_run::SurfaceTextRun;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_dropdown_limit = b"Maximum drop down spots exceeded!");
}

/// The styles and tag that the flows leave cleared as they end.
fn reset_styles(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	let s = surface.get(cx);
	s.draw_style = 0;
	s.measure_style = 0;
	s.wrap_style = 0;
	s.tag = 0;
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Alignment {
	Left,
	Centred,
	Right,
}

/// The text wrapped to `width` from (x, y), a line at a time, each drawn
/// aligned; the y after the last line. Left and right alignment take the
/// surface's indent for the lines after the first (left moves x by it too);
/// left alignment keeps each line's start in `lines` where it is given, its
/// count in `count_out`, and the last draw's result in last_text_x.
#[allow(clippy::too_many_arguments)]
fn wrapped(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	text: &[u8],
	mut x: i32,
	mut y: i32,
	mut width: i32,
	alignment: Alignment,
	mut lines: Option<&mut Vec<usize>>,
	count_out: Option<&mut u32>,
) -> u32 {
	cx.ui.text_flow.used = 0;
	{
		let s = surface.get(cx);
		s.lines = 0;
		if alignment != Alignment::Centred {
			s.pending_indent = s.indent;
		}
	}
	let mut written = 0u32;
	let mut at = 0usize;
	loop {
		if let Some(lines) = lines.as_deref_mut() {
			lines.push(at);
			written += 1;
		}
		let mut available = width;
		cx.ui.text_flow.used = 0;
		let line = tail(text, at);
		let length = cstr::len(line) as u32;
		let next = Surface::wrap_text(cx, surface, line, &mut available, length);
		let count = next.map_or(length, |n| n as u32);
		let (ux, uy) = (x as u32, y as u32);
		match alignment {
			Alignment::Left => {
				cx.es.last_text_x = Surface::draw_text(cx, surface, line, ux, uy, count as i32);
			}
			Alignment::Centred => {
				Surface::draw_text_centered(cx, surface, line, ux, uy, width as u32, count as i32);
			}
			Alignment::Right => {
				Surface::draw_text_right(cx, surface, line, ux, uy, count as i32);
			}
		}
		{
			let s = surface.get(cx);
			s.lines = s.lines.wrapping_add(1);
		}
		y = y.wrapping_add(Surface::line_height(cx, surface) as i32);
		let pending = surface.get(cx).pending_indent;
		if alignment != Alignment::Centred && pending != 0 {
			width -= pending;
			if alignment == Alignment::Left {
				x += pending;
			}
			surface.get(cx).pending_indent = 0;
		}
		match next {
			Some(n) => at += n,
			None => break,
		}
	}
	if let Some(count_out) = count_out {
		*count_out = written;
	}
	y as u32
}

/// The engine surface's flowed text, as associated functions of its type
/// that take the surface's place.
pub trait SurfaceTextFlow {
	/// `draw_text_in_rect` of the area from (x, y) of `width` and `height`.
	#[allow(clippy::too_many_arguments)]
	fn draw_text_in(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		length: i32,
	) -> u32;
	/// The first `requested` bytes of `text` centred in `rect`, by the whole
	/// text's width; 0, or 3 without a font.
	fn draw_text_in_rect(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		rect: &mut UiRect,
		requested: i32,
	) -> u32;
	/// `text` left-aligned in the rectangle's width from its corner; the y
	/// after it, or the top without text.
	fn draw_wrapped_text(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		rect: &mut UiRect,
		lines: Option<&mut Vec<usize>>,
		count_out: Option<&mut u32>,
	) -> u32;
	/// Left-aligned from (x, y) in `width`; y without text or width.
	fn draw_wrapped_at(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
		width: i32,
	) -> u32;
	/// Each line centred in the width.
	fn draw_text_fit(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
		width: i32,
	) -> u32;
	/// Each line centred in the rectangle's width.
	fn draw_text_fit_in_rect(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		rect: &mut UiRect,
	) -> u32;
	/// Each line right-aligned at x.
	fn draw_wrapped_right(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
		width: i32,
	) -> u32;
	/// The paragraph cursor's measure started, the text appended.
	fn begin_text_measure(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		width: i32,
	) -> u32;
	/// The text measured on from where the last ended; the height so far,
	/// or 0 without a measure.
	fn append_text_measure(cx: &mut UiCx<'_>, surface: SurfaceAt, text: Option<&[u8]>) -> u32;
	/// A line more for what was left on the last one; the height.
	fn end_text_measure(cx: &mut UiCx<'_>, surface: SurfaceAt) -> u32;
	/// The paragraph cursor's drawing started at (x, y), the text appended.
	fn begin_text_flow(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
		width: i32,
	) -> u32;
	/// The text added to the line being built (after a space where it has
	/// some), each full line drawn as it fills; the y so far, or 0 without
	/// a flow.
	fn append_text_flow(cx: &mut UiCx<'_>, surface: SurfaceAt, text: Option<&[u8]>) -> u32;
	/// The last line drawn where it has text; the y after it.
	fn end_text_flow(cx: &mut UiCx<'_>, surface: SurfaceAt) -> u32;
	/// The paragraphs of a name list flowed from (x, y) in `width`; the y
	/// after them.
	fn draw_paragraphs(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		list: &mut NameList,
		x: u32,
		y: i32,
		width: u32,
		flags: u32,
	) -> u32;
	/// A drop-down's area added to the surface's hit regions.
	#[allow(clippy::too_many_arguments)]
	fn add_dropdown_spot(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		id: i32,
		detail: i32,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
	) -> u32;
}

impl SurfaceTextFlow for Surface {
	fn draw_text_in(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		length: i32,
	) -> u32 {
		// The rectangle, where the original's frame has it.
		let mut rect = UiRect {
			left: x as i32,
			top: y as i32,
			right: x.wrapping_add(width) as i32,
			bottom: y.wrapping_add(height) as i32,
		};
		Surface::draw_text_in_rect(cx, surface, text, &mut rect, length)
	}

	fn draw_text_in_rect(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: &[u8],
		rect: &mut UiRect,
		requested: i32,
	) -> u32 {
		let font = surface.get(cx).fonts[0];
		if !font.is_some_and(|f| cx.es.fonts[f].jgl_font.is_some()) {
			return 3;
		}
		let count = text_count(text, requested);
		if count <= 0 {
			return 0;
		}
		let UiRect {
			left,
			top,
			right,
			bottom,
		} = *rect;
		let width = Surface::text_width(cx, surface, Some(text)) as i32;
		let x = left + (right - left - width) / 2;
		let height = Surface::baseline_height(cx, surface) as i32;
		let y = top + (bottom - top - height) / 2;
		Surface::render_text_run(cx, surface, text, x, y, count)
	}

	fn draw_wrapped_text(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		rect: &mut UiRect,
		lines: Option<&mut Vec<usize>>,
		count_out: Option<&mut u32>,
	) -> u32 {
		let Some(text) = text else {
			return rect.top as u32;
		};
		let r = *rect;
		wrapped(
			cx,
			surface,
			text,
			r.left,
			r.top,
			r.right - r.left,
			Alignment::Left,
			lines,
			count_out,
		)
	}

	fn draw_wrapped_at(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
		width: i32,
	) -> u32 {
		match text {
			Some(text) if width != 0 => {
				wrapped(cx, surface, text, x, y, width, Alignment::Left, None, None)
			}
			_ => y as u32,
		}
	}

	fn draw_text_fit(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
		width: i32,
	) -> u32 {
		let Some(text) = text else {
			return y as u32;
		};
		wrapped(
			cx,
			surface,
			text,
			x,
			y,
			width,
			Alignment::Centred,
			None,
			None,
		)
	}

	fn draw_text_fit_in_rect(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		rect: &mut UiRect,
	) -> u32 {
		let Some(text) = text else {
			return rect.top as u32;
		};
		let r = *rect;
		wrapped(
			cx,
			surface,
			text,
			r.left,
			r.top,
			r.right - r.left,
			Alignment::Centred,
			None,
			None,
		)
	}

	fn draw_wrapped_right(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
		width: i32,
	) -> u32 {
		let Some(text) = text else {
			return y as u32;
		};
		wrapped(cx, surface, text, x, y, width, Alignment::Right, None, None)
	}

	// The paragraph cursor (text_flow, 0x00cab2b4): a measure of how tall
	// paragraphs wrapped to a width are, or their drawing, appended a piece
	// at a time; its `used` is the wrap's cumulative width
	// (text_flow_used).

	fn begin_text_measure(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		width: i32,
	) -> u32 {
		{
			let s = surface.get(cx);
			s.lines = 0;
			s.pending_indent = s.indent;
			s.tag = 0;
		}
		let flow = &mut cx.ui.text_flow;
		flow.y = 0;
		flow.used = 0;
		flow.width = width;
		Surface::append_text_measure(cx, surface, text)
	}

	fn append_text_measure(cx: &mut UiCx<'_>, surface: SurfaceAt, text: Option<&[u8]>) -> u32 {
		if cx.ui.text_flow.width == 0 {
			return 0;
		}
		let Some(text) = text else {
			return cx.ui.text_flow.y as u32;
		};
		let default = cx.es.default_font;
		{
			let fonts = &mut surface.get(cx).fonts;
			if fonts[0].is_none() {
				fonts[0] = default;
			}
		}
		let mut at = 0usize;
		while crate::engine::text::text_alignment::byte(text, at) != 0 {
			let mut available = cx.ui.text_flow.width - cx.ui.text_flow.used;
			let line = tail(text, at);
			let length = cstr::len(line) as u32;
			match Surface::wrap_text(cx, surface, line, &mut available, length) {
				None => {
					let space = Surface::text_width(cx, surface, Some(str_space.get())) as i32;
					cx.ui.text_flow.used += space;
					break;
				}
				Some(n) => at += n,
			}
			{
				let s = surface.get(cx);
				s.lines = s.lines.wrapping_add(1);
			}
			let height = Surface::line_height(cx, surface) as i32;
			cx.ui.text_flow.used = 0;
			cx.ui.text_flow.y += height;
			let pending = surface.get(cx).pending_indent;
			if pending != 0 {
				cx.ui.text_flow.width -= pending;
				surface.get(cx).pending_indent = 0;
			}
		}
		cx.ui.text_flow.y as u32
	}

	fn end_text_measure(cx: &mut UiCx<'_>, surface: SurfaceAt) -> u32 {
		if cx.ui.text_flow.used != 0 {
			let height = Surface::line_height(cx, surface) as i32;
			cx.ui.text_flow.y += height;
			let s = surface.get(cx);
			s.lines = s.lines.wrapping_add(1);
		}
		cx.ui.text_flow.width = 0;
		reset_styles(cx, surface);
		cx.ui.text_flow.y as u32
	}

	fn begin_text_flow(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		text: Option<&[u8]>,
		x: i32,
		y: i32,
		width: i32,
	) -> u32 {
		{
			let s = surface.get(cx);
			s.pending_indent = s.indent;
			s.lines = 0;
		}
		let flow = &mut cx.ui.text_flow;
		flow.x = x;
		flow.used = 0;
		flow.y = y;
		flow.width = width;
		surface.get(cx).tag = 0;
		cx.ui.text_flow_buffer.assign(b"");
		Surface::append_text_flow(cx, surface, text)
	}

	fn append_text_flow(cx: &mut UiCx<'_>, surface: SurfaceAt, text: Option<&[u8]>) -> u32 {
		if cx.ui.text_flow.width == 0 {
			return 0;
		}
		let text = match text {
			Some(text) if crate::engine::text::text_alignment::byte(text, 0) != 0 => text,
			_ => return cx.ui.text_flow.y as u32,
		};
		let mut at = 0usize;
		loop {
			if !cx.ui.text_flow_buffer.is_empty() {
				cx.ui.text_flow_buffer.append(str_space.get());
				let space = Surface::text_width(cx, surface, Some(str_space.get())) as i32;
				cx.ui.text_flow.used += space;
			}
			let line = tail(text, at);
			let mut next = Some(0usize);
			if cx.ui.text_flow.used < cx.ui.text_flow.width {
				let mut available = cx.ui.text_flow.width - cx.ui.text_flow.used;
				let length = cstr::len(line) as u32;
				next = Surface::wrap_text(cx, surface, line, &mut available, length);
			}
			// What one line holds, which the buffer's 1024 bytes always fit.
			let Some(n) = next else {
				cx.ui.text_flow_buffer.append(cstr::view(line));
				break;
			};
			cx.ui.text_flow_buffer.append(&line[..n]);
			let buffer = cx.ui.text_flow_buffer.view().to_vec();
			let (fx, fy) = (cx.ui.text_flow.x as u32, cx.ui.text_flow.y as u32);
			Surface::draw_text(cx, surface, &buffer, fx, fy, buffer.len() as i32);
			cx.ui.text_flow_buffer.assign(b"");
			cx.ui.text_flow.used = 0;
			{
				let s = surface.get(cx);
				s.lines = s.lines.wrapping_add(1);
			}
			let height = Surface::line_height(cx, surface) as i32;
			cx.ui.text_flow.y += height;
			let pending = surface.get(cx).pending_indent;
			if pending != 0 {
				cx.ui.text_flow.width -= pending;
				cx.ui.text_flow.x += pending;
				surface.get(cx).pending_indent = 0;
			}
			at += n;
		}
		cx.ui.text_flow.y as u32
	}

	fn end_text_flow(cx: &mut UiCx<'_>, surface: SurfaceAt) -> u32 {
		if !cx.ui.text_flow_buffer.is_empty() {
			let buffer = cx.ui.text_flow_buffer.view().to_vec();
			let (fx, fy) = (cx.ui.text_flow.x as u32, cx.ui.text_flow.y as u32);
			Surface::draw_text(cx, surface, &buffer, fx, fy, buffer.len() as i32);
			let height = Surface::line_height(cx, surface) as i32;
			cx.ui.text_flow.y += height;
			let s = surface.get(cx);
			s.lines = s.lines.wrapping_add(1);
		}
		cx.ui.text_flow_buffer.assign(b"");
		cx.ui.text_flow.width = 0;
		reset_styles(cx, surface);
		cx.ui.text_flow.y as u32
	}

	// From the list's first or, with flags bit 1, from its cursor, until the
	// y passes the surface's height. A paragraph of kind 0 goes on the line
	// before; one of another kind ends the flow and starts another: kind 3
	// a line lower, kind 2 after its own text centred, the others with its
	// own text. The surface's paragraph hook, where it has one, would be
	// called with each node's id and kind first.
	fn draw_paragraphs(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		list: &mut NameList,
		x: u32,
		y: i32,
		width: u32,
		flags: u32,
	) -> u32 {
		if list.list.count == 0 {
			return y as u32;
		}
		if flags & 2 == 0 && list.list.count - 1 >= 0 {
			list.list.index = 0;
			list.list.cursor = list.list.first;
		}
		let kind_now = |cx: &UiCx<'_>, list: &NameList| -> u32 {
			if list.list.first.is_none() {
				return 0;
			}
			list.list
				.current(&cx.es.name_nodes)
				.map_or(0, |item| cx.es.name_items[item].unknown_8)
		};
		let text_now = |cx: &UiCx<'_>, list: &NameList| -> Option<Vec<u8>> {
			list.cursor_name(cx.es).map(<[u8]>::to_vec)
		};
		let notify = |cx: &mut UiCx<'_>| {
			if let Some(hook) = surface.get(cx).paragraph_hook {
				match hook {}
			}
		};
		let begin = |cx: &mut UiCx<'_>, list: &NameList, kind: u32, y: &mut i32| {
			let mut text = None;
			if kind == 3 {
				*y += Surface::line_height(cx, surface) as i32;
			} else if kind == 2 {
				let own = text_now(cx, list);
				*y = Surface::draw_text_fit(cx, surface, own.as_deref(), x as i32, *y, width as i32)
					as i32;
			} else {
				text = text_now(cx, list);
			}
			Surface::begin_text_flow(cx, surface, text.as_deref(), x as i32, *y, width as i32);
		};
		let mut y = y;
		let first_kind = kind_now(cx, list);
		notify(cx);
		begin(cx, list, first_kind, &mut y);
		while list.list.index < list.list.count - 1 {
			let height = match surface.get(cx).jgl_surface {
				Some(jgl) => cx.es.jgl_state.surfaces[jgl].get_height() as i32,
				None => 0,
			};
			if y > height {
				break;
			}
			list.next(cx.es);
			let kind = kind_now(cx, list);
			if list.list.first.is_some() && kind != 0 {
				let ended = Surface::end_text_flow(cx, surface) as i32;
				notify(cx);
				if ended >= y {
					y = ended;
				}
				begin(cx, list, kind, &mut y);
			} else {
				notify(cx);
				let text = text_now(cx, list);
				Surface::append_text_flow(cx, surface, text.as_deref());
			}
		}
		let ended = Surface::end_text_flow(cx, surface) as i32;
		(if ended >= y { ended } else { y }) as u32
	}

	fn add_dropdown_spot(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		id: i32,
		detail: i32,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
	) -> u32 {
		let count = {
			let s = surface.get(cx);
			s.dropdown_count = s.dropdown_count.wrapping_add(1);
			s.dropdown_count
		};
		if count as i32 > 20 {
			return civ3_window::dialog::message(
				source_literals::str_dropdown_limit.get(),
				civ3_engine::source_literals::str_warning.get(),
				Buttons::Ok,
				Icon::Information,
			) as u32;
		}
		let (es, ui) = (&mut *cx.es, &mut *cx.ui);
		let s = match surface {
			SurfaceAt::Engine(s) => &mut es.surfaces[s],
			SurfaceAt::Form(form) => &mut ui.windows.part_mut::<Form>(form).surface,
		};
		let mut spots = std::mem::take(&mut s.dropdown_spots);
		let result = region_map_add(es, &mut spots, id, detail, x, y, width, height, None);
		let s = match surface {
			SurfaceAt::Engine(s) => &mut es.surfaces[s],
			SurfaceAt::Form(form) => &mut ui.windows.part_mut::<Form>(form).surface,
		};
		s.dropdown_spots = spots;
		result as u32
	}
}
