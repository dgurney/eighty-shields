//! The edit field's wrap, its caret's place and its paint. Its lines'
//! starts are offsets into the text it shows (its text, or its asterisks,
//! one for each of its characters), where the original keeps pointers.

use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};

use crate::dispatch;
use crate::edit_field::{self as ef};
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{reset_clip, surface_bounds};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::EditBox;

fn field<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a EditBox {
	cx.ui.windows.part::<EditBox>(id)
}

/// The buffer of the text the field shows: its asterisks where it is
/// masked, else its text's buffer (empty without one).
fn shown_text(cx: &UiCx<'_>, id: WindowId) -> Vec<u8> {
	if ef::masked(cx, id) {
		ef::mask(cx, id)
	} else {
		ef::raw_text(cx, id)
	}
}

fn scroll(cx: &UiCx<'_>, id: WindowId) -> WindowId {
	field(cx, id).scroll_bar.id
}

fn first_line(cx: &UiCx<'_>, id: WindowId) -> i32 {
	cx.ui.windows.part::<ScrollBar>(scroll(cx, id)).position
}

fn scroll_shown(cx: &mut UiCx<'_>, id: WindowId) -> bool {
	let bar = scroll(cx, id);
	Window::shown(cx, bar) != 0
}

fn scroll_width(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	let bar = scroll(cx, id);
	ef::surface_width(cx, SurfaceAt::Form(bar))
}

fn baseline_height(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	<Buffer as SurfaceTextAlignment>::baseline_height(cx, ef::surface(id)) as i32
}

/// The width of the first `n` characters of `text`.
fn width(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], n: i32) -> i32 {
	<Buffer as SurfaceTextMarkup>::text_width_n(cx, ef::surface(id), text, n as u32) as i32
}

/// The starts of `text`'s lines, wrapped in `width`, and their count.
fn wrap_into(
	cx: &mut UiCx<'_>,
	id: WindowId,
	text: &[u8],
	width: i32,
	lines: &mut Vec<usize>,
	count: &mut i32,
) {
	lines.clear();
	let mut written = *count as u32;
	<Buffer as SurfaceTextMarkup>::wrap(
		cx,
		ef::surface(id),
		Some(text),
		width,
		Some(lines),
		Some(&mut written),
	);
	*count = written as i32;
}

fn replace_colour(
	cx: &mut UiCx<'_>,
	id: WindowId,
	(x, y): (i32, i32),
	(w, h): (i32, i32),
	from: i32,
	to: i32,
) {
	let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
	surface.change_color_area(
		cx.es,
		x as u32,
		y as u32,
		w as u32,
		h as u32,
		from as u32,
		to as u32,
	);
}

impl EditBox {
	/// The starts of its lines (0x00623ad0), as many as its rectangle less
	/// its padding (and its scroll bar's width where that is shown) wraps
	/// its text (or its asterisks) into, to `lines`, and their count to
	/// `count`: 1 and no wrap for a field of one line.
	pub fn calc_line_breaks(
		cx: &mut UiCx<'_>,
		id: WindowId,
		lines: &mut Vec<usize>,
		count: &mut i32,
	) {
		let rows = ef::rows(cx, id, "edit_field_wrap");
		let text = shown_text(cx, id);
		let mut rect = surface_bounds(cx, ef::surface(id)).unwrap_or_default();
		let padding = field(cx, id).padding;
		rect.left += padding;
		rect.right -= padding;
		*count = 1;
		if rows <= 1 {
			return;
		}
		if scroll_shown(cx, id) {
			rect.right -= scroll_width(cx, id);
		}
		wrap_into(
			cx,
			id,
			ef::c_string(&text, 0),
			rect.right - rect.left,
			lines,
			count,
		);
	}

	/// Where its text's `offset` is drawn (0x00623c60), from the starts of
	/// its lines and their count: across, the width of its line up to it and
	/// the padding; down, the line's top, its index from the first shown.
	pub fn pos_to_pixel(
		cx: &mut UiCx<'_>,
		id: WindowId,
		lines: &[usize],
		count: i32,
		offset: i32,
	) -> (i32, i32) {
		let line = EditBox::line_at(cx, id, offset, lines, count);
		let start = lines[(first_line(cx, id) + line) as usize];
		let text = shown_text(cx, id);
		let x =
			width(cx, id, ef::rest(&text, start), offset - start as i32) + field(cx, id).padding;
		(x, ef::line_height(cx, id) * line)
	}

	/// `void on_redraw()`, slot 0x58 (0x00623cd0): its background and frame,
	/// its lines (its scroll bar shown where they are more than it shows,
	/// and the caret's line scrolled into view after a change), its text,
	/// its caret where it blinks on or the field holds the mouse, and its
	/// selection's colours swapped where it has the focus.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let (input, input2) = (
			cx.ui.window_system.mouse_capture,
			cx.ui.window_system.nc_mouse_capture,
		);
		// The caret is drawn while it blinks on and while the field holds
		// the mouse.
		let caret_drawn = field(cx, id).blink != 0
			|| input == Some(id)
			|| (input2 == Some(id) && input.is_some());
		let line_height = ef::line_height(cx, id);
		let descent = line_height - baseline_height(cx, id);
		let rows = ef::rows(cx, id, "edit_field_paint");
		let masked = ef::masked(cx, id);
		let buffer = if masked { ef::mask(cx, id) } else { Vec::new() };
		let surface = ef::surface(id);
		reset_clip(cx, surface);
		let background = field(cx, id).background;
		GraphicWindow::fill(cx, id, background as u32);
		let mut rect = surface_bounds(cx, surface).unwrap_or_default();
		let f = field(cx, id);
		let (frame_width, light, dark) = (f.frame_width, f.frame_light, f.frame_dark);
		for _ in 0..frame_width {
			let form = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			form.draw_box_rect(cx.es, Some(&rect), light as u32, dark as u32);
			rect.left += 1;
			rect.top += 1;
			rect.right -= 1;
			rect.bottom -= 1;
		}
		// Back out to the frame's edge, less the padding across.
		let padding = field(cx, id).padding;
		let (frame, inset) = (frame_width, frame_width - padding);
		rect.left -= inset;
		rect.right += inset;
		rect.top -= frame;
		rect.bottom += frame;
		let mut line_count = 1;
		let mut lines: Vec<usize> = Vec::new();
		let shown = shown_text(cx, id);
		let text = ef::raw_text(cx, id);
		let wrap = |cx: &mut UiCx<'_>, rect: &UiRect, lines: &mut Vec<usize>, count: &mut i32| {
			wrap_into(
				cx,
				id,
				ef::c_string(&shown, 0),
				rect.right - rect.left,
				lines,
				count,
			);
		};
		let bar = scroll(cx, id);

		// Its lines, with the scroll bar shown where they are more than it
		// shows, and its range their count past its rows.
		if rows > 1 {
			if scroll_shown(cx, id) {
				rect.right -= scroll_width(cx, id);
			}
			wrap(cx, &rect, &mut lines, &mut line_count);
		}
		if line_count > rows {
			if !scroll_shown(cx, id) {
				rect.right -= scroll_width(cx, id);
				wrap(cx, &rect, &mut lines, &mut line_count);
			}
			let last = line_count - rows + 1;
			if !scroll_shown(cx, id) || cx.ui.windows.part::<ScrollBar>(bar).maximum != last {
				ScrollBar::set_range(cx, bar, 0, last);
				dispatch::show(cx, bar, 0);
			}
			rect.right -= scroll_width(cx, id);
			line_count = 1;
			if rows > 1 {
				wrap(cx, &rect, &mut lines, &mut line_count);
			}
		} else if scroll_shown(cx, id) {
			ScrollBar::set_range(cx, bar, 0, 0);
			dispatch::hide(cx, bar);
		} else {
			wrap(cx, &rect, &mut lines, &mut line_count);
		}

		// A change scrolls the caret's line into view.
		let caret_at = i64::from(field(cx, id).caret);
		let line = |k: i32| lines[k as usize] as i64;
		if rows > 1 && field(cx, id).changed != 0 && line_count > rows {
			while caret_at < line(first_line(cx, id)) {
				let first = first_line(cx, id);
				ScrollBar::set_position(cx, bar, first - 1);
			}
			let first = first_line(cx, id);
			if (first + 1) * rows < line_count && line(first + rows - 1) < caret_at {
				loop {
					if first_line(cx, id) + rows > line_count {
						break;
					}
					let first = first_line(cx, id);
					ScrollBar::set_position(cx, bar, first + 1);
					if first_line(cx, id) == cx.ui.windows.part::<ScrollBar>(bar).maximum {
						break;
					}
					if line(first_line(cx, id) + rows - 1) >= caret_at {
						break;
					}
				}
			}
		}

		// Its text, and its caret.
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_clip(cx.es, Some(&rect));
		let first_shown = field(cx, id).first_shown;
		if rows == 1 {
			let mut clip = rect;
			if masked {
				<Buffer as SurfaceTextAlignment>::draw_text_left_in_rect(
					cx,
					surface,
					&buffer,
					&mut clip,
					buffer.len() as i32,
				);
			} else if field(cx, id).text.is_some() {
				let from = ef::c_string(&text, first_shown as usize);
				<Buffer as SurfaceTextAlignment>::draw_text_left_in_rect(
					cx,
					surface,
					from,
					&mut clip,
					from.len() as i32,
				);
			}
		} else {
			let mut clip = rect;
			let start = lines[first_line(cx, id) as usize];
			<Buffer as SurfaceTextFlow>::draw_wrapped_text(
				cx,
				surface,
				Some(ef::c_string(&shown, start)),
				&mut clip,
				None,
				None,
			);
		}
		let half = descent / 2;
		// The caret's top, which a field of several lines has only where
		// its caret's line is shown (below).
		let mut caret_top = 0;
		let mut caret_shown = true;
		let mut caret_x = 0;
		let caret = field(cx, id).caret;
		if rows == 1 {
			let height = ef::surface_height(cx, surface);
			caret_top = (height - ef::line_height(cx, id)) >> 1;
			caret_x = if masked {
				width(cx, id, &buffer, caret - first_shown)
			} else {
				width(
					cx,
					id,
					ef::rest(&text, first_shown as usize),
					caret - first_shown,
				)
			};
			caret_x += padding;
		} else {
			let caret_line = EditBox::line_at(cx, id, caret, &lines, line_count);
			caret_shown = caret_line >= 0 && first_line(cx, id) + caret_line < line_count;
			if caret_shown {
				caret_top = ef::line_height(cx, id) * caret_line - half;
				let start = lines[(first_line(cx, id) + caret_line) as usize];
				caret_x = width(cx, id, ef::rest(&shown, start), caret - start as i32) + padding;
			}
		}
		if caret_shown && caret_drawn {
			let color = cx.ui.windows.part::<GraphicWindow>(id).surface.text_colors[0];
			let bottom = ef::line_height(cx, id) + caret_top;
			let form = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			form.vline(
				cx.es,
				caret_x as u32,
				caret_top as u32,
				bottom as u32,
				color as u32,
			);
		}

		// The selection, where there is one and the field has the focus:
		// its background's and its text's colours swapped for the
		// selection's (the text's colour for its background without one,
		// the field's background for its text), through the selection's
		// colour and one more.
		let finish = |cx: &mut UiCx<'_>| {
			cx.ui.windows.part_mut::<EditBox>(id).changed = 0;
		};
		let anchor = field(cx, id).selection;
		if anchor == caret {
			return finish(cx);
		}
		if !EditBox::focused(cx, id) {
			return finish(cx);
		}
		let text_color = cx.ui.windows.part::<GraphicWindow>(id).surface.text_colors[0];
		let swap =
			|cx: &mut UiCx<'_>, x: i32, y: i32, w: i32, height: &dyn Fn(&mut UiCx<'_>) -> i32| {
				let f = field(cx, id);
				let (selected_background, selected_text, background) =
					(f.selected_background, f.selected_text, f.background);
				let marked = if selected_background != -1 {
					selected_background
				} else {
					text_color
				};
				let marked_text = if selected_text != -1 {
					selected_text
				} else {
					background
				};
				let h = height(cx);
				replace_colour(cx, id, (x, y), (w, h), background, marked + 1);
				let h = height(cx);
				let text_colour = cx.ui.windows.part::<GraphicWindow>(id).surface.text_colors[0];
				replace_colour(cx, id, (x, y), (w, h), text_colour, marked_text);
				let h = height(cx);
				replace_colour(cx, id, (x, y), (w, h), marked + 1, marked);
			};
		if rows <= 1 {
			let from_shown = |start: i32| -> Vec<u8> {
				if masked {
					buffer.clone()
				} else {
					ef::rest(&text, start as usize).to_vec()
				}
			};
			let (x, w);
			if anchor > caret {
				x = width(cx, id, &from_shown(first_shown), caret - first_shown) + padding;
				w = width(cx, id, &from_shown(caret), anchor - caret);
			} else {
				let start = if anchor > first_shown {
					anchor
				} else {
					first_shown
				};
				x = width(cx, id, &from_shown(first_shown), start - first_shown) + padding;
				w = width(cx, id, &from_shown(start), caret - anchor);
			}
			swap(cx, x, caret_top, w, &|cx| ef::line_height(cx, id));
			return finish(cx);
		}
		let caret_line = EditBox::line_at(cx, id, caret, &lines, line_count);
		let anchor_line = EditBox::line_at(cx, id, anchor, &lines, line_count);
		let start_of = |cx: &UiCx<'_>, k: i32| lines[(first_line(cx, id) + k) as usize];
		if caret_line == anchor_line {
			// The original reads the caret's top from a local set only
			// when the caret's line is visible; it is computed directly
			// otherwise.
			let top = if caret_shown {
				caret_top
			} else {
				line_height * caret_line - half
			};
			let (from, to) = if anchor > caret {
				(caret, anchor)
			} else {
				(anchor, caret)
			};
			let start = start_of(cx, caret_line);
			let x = width(cx, id, ef::rest(&shown, start), from - start as i32) + padding;
			let w = width(cx, id, ef::rest(&shown, from as usize), to - from);
			swap(cx, x, top, w, &|cx| baseline_height(cx, id) + descent);
			return finish(cx);
		}
		// Across lines: the rest of the first line from the selection's
		// start, the lines between whole, and the last line up to its end.
		let (first, last) = if caret_line < anchor_line {
			(caret_line, anchor_line)
		} else {
			(anchor_line, caret_line)
		};
		let (from, to) = if caret_line < anchor_line {
			(caret, anchor)
		} else {
			(anchor, caret)
		};
		let start = start_of(cx, first);
		let x = width(cx, id, ef::rest(&shown, start), from - start as i32) + padding;
		let w = rect.right - rect.left - padding - x;
		let mut y = ef::line_height(cx, id) * first - half;
		swap(cx, x, y, w, &|cx| ef::line_height(cx, id));
		let between = last - first - 1;
		if between <= 0 {
			y += ef::line_height(cx, id);
		} else {
			y += ef::line_height(cx, id);
			let full = rect.right - 2 * padding - rect.left;
			let part = ef::line_height(cx, id) * (between - 1);
			let height = part + ef::line_height(cx, id);
			swap(cx, padding, y, full, &|_| height);
			y += height;
		}
		let end = start_of(cx, last);
		let end_width = width(cx, id, ef::rest(&shown, end), to - end as i32);
		let below = ef::line_height(cx, id) * last - y;
		let height = baseline_height(cx, id) + half + below;
		swap(cx, padding, y, end_width, &|_| height);
		finish(cx)
	}
}
