//! The list box's measure and its row's draw. The row's draw is the box's
//! own vtable's slot 0, which the paint, the mouse and the keys call with
//! the row, its place among those shown in `list_box_shown_row`.

use civ3_base::x86::{checked_div, checked_rem};
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;
use civ3_jgl::surface::Surface as JglSurface;

use crate::controls::list_box::{list_box_id_at, set_part_font};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::window_helpers::{jgl_surface_of, surface_bounds};
use crate::list_box::{ListBox, ListBoxBase};
use crate::state::UiCx;

/// The window's flag that keeps the scroll bar's room out of the box's
/// size (`ListBox::flag_40`).
const bar_inside: u32 = ListBox::flag_40;
/// The window's flag under which the box's background is its parent's
/// surface (as its paint's).
pub(crate) const parent_background: u32 = 0x80000;

/// The text styles from the part's, but for their text colours, which
/// `color` replaces where it is given.
pub(crate) fn set_styles(cx: &mut UiCx<'_>, id: WindowId, color: Option<i32>) {
	let part = cx.ui.windows.part::<ListBoxBase>(id);
	let style = |k: usize| {
		(
			color.unwrap_or(part.text_colors[k]) as u32,
			part.shadow_colors[k] as u32,
			part.shadow_dx[k] as u32,
			part.shadow_dy[k] as u32,
		)
	};
	let (s0, s1, s2) = (style(0), style(1), style(2));
	let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
	surface.set_style0(s0.0, s0.1, s0.2, s0.3);
	surface.set_style_braces(s1.0, s1.1, s1.2, s1.3);
	surface.set_style_brackets(s2.0, s2.1, s2.2, s2.3);
}

/// The cursor's row's text, none where the cursor is past the last.
pub(crate) fn cursor_name(es: &EngineState, rows: &NameList) -> Option<Vec<u8>> {
	let node = rows.list.cursor?;
	let item = es.name_nodes[node].item.expect("a row's item");
	es.name_items[item].name.clone()
}

/// The cursor's row's lines (its item's tag), 0 where the cursor is past
/// the last.
fn cursor_lines(es: &EngineState, rows: &NameList) -> i32 {
	match rows.list.cursor {
		Some(node) => {
			let item = es.name_nodes[node].item.expect("a row's item");
			es.name_items[item].tag as i32
		}
		None => 0,
	}
}

/// The cursor's row's item's tag set.
fn set_cursor_lines(es: &mut EngineState, rows: &NameList, lines: u32) {
	let item = rows.list.current(&es.name_nodes).expect("a row's item");
	es.name_items[item].tag = lines;
}

/// The box's surface's clip set to `rect`.
pub(crate) fn set_clip(cx: &mut UiCx<'_>, id: WindowId, rect: &UiRect) {
	let rect = *rect;
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		s.set_clip(calls.es(), Some(&rect))
	});
}

/// The frame's lines, `count` of them, inside `rect` (each a pixel in).
pub(crate) fn draw_frame_lines(
	cx: &mut UiCx<'_>,
	id: WindowId,
	rect: &mut UiRect,
	count: i32,
	light: u32,
	dark: u32,
) {
	for _ in 0..count {
		let r = *rect;
		cx.with_surface(SurfaceAt::Form(id), |calls, s| {
			s.draw_frame_rect(calls.es(), Some(&r), light, dark)
		});
		rect.left += 1;
		rect.top += 1;
		rect.right -= 1;
		rect.bottom -= 1;
	}
}

/// The box's background where no one else draws it: its frame's sprites,
/// its parent's surface under a box with the window flag 0x80000, or its
/// colour.
pub(crate) fn draw_background(cx: &mut UiCx<'_>, id: WindowId) {
	let b = cx.ui.windows.part::<ListBox>(id);
	let (frame, x, y, background) = (b.frame, b.part.x, b.part.y, b.part.background);
	let w = cx.ui.windows.window(id);
	let (flags, parent) = (w.flags, w.parent);
	let surface = SurfaceAt::Form(id);
	if let Some(frame) = frame {
		let area = surface_bounds(cx, surface);
		Surface::draw_sprite_frame(cx, surface, area.as_ref(), Some(frame));
	} else if flags & parent_background != 0
		&& let Some(parent) = parent
	{
		let jgl = jgl_surface_of(cx, surface);
		let height = jgl.map_or(0, |j| cx.es.jgl_state.surfaces[j].get_height());
		let width = jgl.map_or(0, |j| cx.es.jgl_state.surfaces[j].get_width());
		cx.with_surfaces(SurfaceAt::Form(parent), surface, |calls, parent, s| {
			parent.copy_area(calls.es(), Some(s), x as u32, y as u32, 0, 0, width, height)
		});
	} else {
		Form::clear(cx, id, background);
	}
}

/// The cursor's row's text in `rect`: wrapped where it takes more than a
/// line, else on one line at the left; what follows a '|' at the right,
/// the '|' cut for the while.
fn draw_text(cx: &mut UiCx<'_>, id: WindowId, rect: &mut UiRect) {
	let surface = SurfaceAt::Form(id);
	let rows = &cx.ui.windows.part::<ListBoxBase>(id).rows;
	let has_first = rows.list.first.is_some();
	let name = if has_first {
		cursor_name(cx.es, rows)
	} else {
		None
	};
	let lines = if has_first {
		let item = rows.list.current(&cx.es.name_nodes).expect("a row's item");
		cx.es.name_items[item].tag as i32
	} else {
		0
	};
	let text = |cx: &mut UiCx<'_>, rect: &mut UiRect, name: Option<&[u8]>| {
		if !has_first {
			return;
		}
		if lines > 1 {
			Surface::draw_wrapped_text(cx, surface, name, rect, None, None);
		} else if let Some(name) = name {
			Surface::draw_text_left_in_rect(cx, surface, name, rect, name.len() as i32);
		}
	};
	let bar = name
		.as_ref()
		.and_then(|n| n.iter().position(|&c| c == b'|'));
	let Some(split) = bar else {
		text(cx, rect, name.as_deref());
		return;
	};
	let name = name.expect("a name with its '|'");
	text(cx, rect, Some(&name[..split]));
	let after = &name[split + 1..];
	Surface::draw_text_right_in_rect(cx, surface, after, rect, after.len() as i32);
}

impl ListBox {
	/// The measure (0x00616160): 7 for a box of no rows. Otherwise the
	/// surface's styles and fonts from the part's; a column's rows (its
	/// most at most), a column's width from the widest text (the part's
	/// width where none has any), a row's height (the surface's line's and
	/// the gap, where the part has none of its own), the columns and the
	/// window's size, the part's own width and height where its look keeps
	/// them (the scroll bar's room taken from them where the rows do not all
	/// fit), the box's rows shown, and its layout's bits where they do not
	/// fit (1 a box of columns, 2 of one). The rows of more than a line
	/// wrapped to the column's width, each row's lines what the wrap left.
	/// The window's width made even. 0.
	pub fn draw_list(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		const function: &str = "list_box_draw";
		let surface = SurfaceAt::Form(id);
		let bar_outside = |cx: &UiCx<'_>| cx.ui.windows.window(id).flags & bar_inside == 0;
		if cx.ui.windows.part::<ListBoxBase>(id).rows.list.count == 0 {
			return 7;
		}
		cx.ui.windows.part_mut::<ListBox>(id).layout = 0;
		set_styles(cx, id, None);
		set_part_font(cx, id);
		let p = cx.ui.windows.part_mut::<ListBoxBase>(id);
		p.column_rows = p.rows.list.count.min(p.most_column_rows);
		let count = p.rows.list.count;
		let mut widest = 0;
		for _ in 0..count {
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
			rows.list.advance(&cx.es.name_nodes);
			let name = cursor_name(cx.es, rows);
			let width = Surface::text_width(cx, surface, name.as_deref()) as i32;
			if width > widest {
				widest = width;
			}
		}
		let line_height = if cx.ui.windows.part::<ListBoxBase>(id).unknown_4c == -1 {
			Surface::line_height(cx, surface) as i32
		} else {
			0
		};
		let scroll_bar_width = cx.es.scroll_bar_width;
		let b = cx.ui.windows.part_mut::<ListBox>(id);
		let box_unknown_40 = b.unknown_40;
		let lines = b.lines;
		let p = &mut b.part;
		if widest == 0 {
			widest = p.width;
		}
		p.column_width = p.gap + box_unknown_40 * 2 + 2 + p.text_indent + widest;
		if p.unknown_4c == -1 {
			p.row_height = line_height + p.gap;
		} else {
			p.row_height = p.unknown_4c;
		}
		let margins = p.margin * 2;
		if p.flags & ListBoxBase::fixed_width != 0 && p.width != 0 {
			p.window_width = p.width;
			p.columns = p.column_count;
			if p.columns == 1 {
				p.column_width = p.window_width - margins;
			} else {
				p.column_width -= p.gap;
			}
		} else {
			let columns = p.column_count;
			if columns == 1 {
				let natural = p.column_width + margins;
				p.window_width = p.width.max(natural);
				p.column_width = p.window_width - margins;
			} else {
				// From the window's width the box had, not the widest
				// text's.
				let gap = p.gap;
				p.column_width =
					checked_div(p.window_width - margins + gap, columns, function) - gap;
				let natural = (p.column_width + gap) * columns + margins - gap;
				p.window_width = p.width.max(natural);
			}
			p.columns = p.column_count;
		}
		let fixed_height = p.flags & ListBoxBase::fixed_height != 0 && p.height != 0;
		if fixed_height {
			p.window_height = p.height;
			p.column_rows = checked_div(
				p.window_height - p.unknown_40 - p.top_margin + p.gap,
				p.row_height,
				function,
			);
		} else {
			p.window_height = p.row_height * p.column_rows - p.gap + p.unknown_40 + p.top_margin;
		}
		if fixed_height && bar_outside(cx) {
			let p = &mut cx.ui.windows.part_mut::<ListBox>(id).part;
			if p.column_rows * p.columns < lines {
				let bar = scroll_bar_width;
				if p.columns > 1 {
					p.window_height = p.height - bar;
					p.column_rows = checked_div(p.window_height, p.row_height, function);
				} else {
					p.window_width = p.width - bar;
					p.columns = 1;
				}
			}
		}
		let p = &mut cx.ui.windows.part_mut::<ListBox>(id).part;
		p.row_height -= p.gap;
		let fit = checked_div(
			p.window_height - p.unknown_40 - p.top_margin + p.gap,
			p.row_height + p.gap,
			function,
		);
		if p.rows.list.count <= fit {
			if p.flags & ListBoxBase::fixed_width != 0 {
				p.column_width =
					checked_div(p.window_width - margins + p.gap, p.columns, function) - p.gap;
			} else {
				p.column_width = p.window_width - margins;
			}
		}
		let outside = bar_outside(cx);
		let b = cx.ui.windows.part_mut::<ListBox>(id);
		b.shown = b.part.column_rows * b.part.columns;
		if b.lines > b.shown {
			if b.part.columns > 1 {
				if outside {
					b.part.window_height += scroll_bar_width;
				}
				b.layout |= 1;
			} else {
				if outside {
					b.part.window_width += scroll_bar_width;
				}
				if b.part.flags & ListBoxBase::fixed_width != 0 {
					b.part.column_width -= checked_div(scroll_bar_width, b.part.columns, function);
				}
				b.layout |= 2;
			}
		}
		b.part.rows.list.rewind();
		for _ in 0..count {
			let p = cx.ui.windows.part::<ListBoxBase>(id);
			let rows = &p.rows;
			let wrapped = rows.list.first.is_some() && {
				let item = rows.list.current(&cx.es.name_nodes).expect("a row's item");
				cx.es.name_items[item].tag as i32 > 1
			};
			if wrapped {
				let name = cursor_name(cx.es, rows);
				let width = p.column_width - p.text_indent;
				Surface::wrap(cx, surface, name.as_deref(), width, None, None);
				let lines = surface.get(cx).lines;
				set_cursor_lines(cx.es, &cx.ui.windows.part::<ListBoxBase>(id).rows, lines);
			}
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
			rows.list.advance(&cx.es.name_nodes);
		}
		let p = cx.ui.windows.part_mut::<ListBoxBase>(id);
		if p.window_width > 1 && p.window_width & 1 != 0 {
			p.window_width -= 1;
		}
		0
	}

	/// A row's draw (0x00617540), nothing for a negative one or one past
	/// the last. Its rectangle: in a box of one column below the rows shown
	/// above it by their lines, its own lines high; in one of columns at its
	/// place in its column. It is chosen where it is marked (a box of
	/// marks) or selected. The box's hook may draw the row's background;
	/// else the parent, given the row as chosen (2), hovered (1) or
	/// neither, may draw it; else the frame's sprites, the parent's surface
	/// or the background colour do, and the part's frame lines. The box's
	/// other hook may draw the whole row instead. A chosen row of a focused
	/// window is filled or tinted with the box's colour (and loses the
	/// hover); then the box's row callback, the text (in the background
	/// colour or the box's own where it is chosen), and the chosen row's
	/// frame lines, where no one else drew its background.
	pub fn draw_list_row(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
		const function: &str = "list_box_draw_row";
		if row < 0 {
			return;
		}
		let b = cx.ui.windows.part_mut::<ListBox>(id);
		let top = b.top;
		let p = &mut b.part;
		let (pad, margin) = (p.top_margin, p.margin);
		let mut rect = UiRect {
			left: margin,
			top: pad,
			right: p.column_width - margin,
			bottom: pad + p.row_height,
		};
		if p.column_count == 1 {
			p.rows.seek(cx.es, top - 1);
			let mut above = 0;
			let mut k = row - top;
			while k > 0 {
				p.rows.list.advance(&cx.es.name_nodes);
				above += cursor_lines(cx.es, &p.rows);
				k -= 1;
			}
			let down = (p.row_height + p.gap) * above;
			rect.bottom += down;
			rect.top += down;
			p.rows.list.advance(&cx.es.name_nodes);
			let lines = cursor_lines(cx.es, &p.rows);
			rect.bottom = (p.row_height + p.gap) * lines - p.gap + rect.top;
		} else {
			let at = row - top;
			let across = (p.column_width + p.gap) * checked_div(at, p.column_rows, function);
			rect.right += across;
			rect.left = margin + across;
			let down = (p.row_height + p.gap) * checked_rem(at, p.column_rows, function);
			rect.top = down + pad;
			rect.bottom += down;
		}
		if row >= p.rows.list.count {
			return;
		}
		let chosen = if b.unknown_0c == 0 {
			b.part.selected == row
		} else {
			let rows = &mut b.part.rows;
			rows.seek(cx.es, row);
			let item = rows.list.current(&cx.es.name_nodes).expect("a row's item");
			cx.es.name_items[item].unknown_8 != 0
		};
		set_clip(cx, id, &rect);
		let mut drawn = 0;
		if let Some(hook) = cx.ui.windows.part::<ListBox>(id).draw_row_background {
			let row_id = list_box_id_at(cx, id, row);
			let at = cx.ui.windows.part::<ListBox>(id).top + cx.ui.list_box_shown_row;
			drawn = hook.call(cx, id, row_id, at, Some(&mut rect));
		}
		set_styles(cx, id, None);
		set_part_font(cx, id);
		if !chosen {
			set_styles(cx, id, None);
		} else {
			set_clip(cx, id, &rect);
			let b = cx.ui.windows.part::<ListBox>(id);
			let color = if b.unknown_18 != -1 {
				b.unknown_18
			} else {
				b.part.background as i32
			};
			set_styles(cx, id, Some(color));
		}
		let row_id = list_box_id_at(cx, id, row);
		if drawn == 0 {
			if let Some(parent) = cx.ui.windows.window(id).parent {
				let p = cx.ui.windows.part::<ListBoxBase>(id);
				let how = if chosen {
					2
				} else if p.hovered_row == row {
					1
				} else {
					0
				};
				drawn = dispatch::draw_control_row(cx, parent, Some(id), row_id, how, &mut rect);
				if drawn == 0 {
					draw_background(cx, id);
				}
			}
			if drawn == 0 {
				let mut frame = surface_bounds(cx, SurfaceAt::Form(id)).unwrap_or_default();
				let p = cx.ui.windows.part::<ListBoxBase>(id);
				let (count, light, dark) = (p.unknown_b8, p.frame_colors[0], p.frame_colors[1]);
				draw_frame_lines(cx, id, &mut frame, count, light, dark);
			}
		}
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		rows.seek(cx.es, row);
		if let Some(whole) = cx.ui.windows.part::<ListBox>(id).draw_entire_row {
			let rows = &cx.ui.windows.part::<ListBoxBase>(id).rows;
			let name = if rows.list.first.is_some() {
				cursor_name(cx.es, rows)
			} else {
				None
			};
			let at = list_box_id_at(cx, id, row);
			if whole.call(cx, id, at, row, &mut rect, name.as_deref()) != 0 {
				return;
			}
		}
		if chosen && drawn == 0 && Window::is_focused(cx, id) != 0 {
			set_clip(cx, id, &rect);
			let b = cx.ui.windows.part::<ListBox>(id);
			let (row_color, tint) = (b.row_color, b.unknown_20);
			if row_color != u32::MAX {
				if tint > 0 {
					if let Some(jgl) = jgl_surface_of(cx, SurfaceAt::Form(id)) {
						let (state, mut global) =
							civ3_engine::graphics::drawing::jgl_and_global(cx.es);
						JglSurface::tint(
							state,
							jgl,
							Some(&rect),
							row_color as i32,
							tint,
							civ3_engine::graphics::drawing::as_holder(&mut global),
						);
					}
				} else {
					Form::fill_area(cx, id, &mut rect, row_color);
				}
				cx.ui.windows.part_mut::<ListBoxBase>(id).hovered_row = -1;
			}
		}
		if let Some(draw) = cx.ui.windows.part::<ListBox>(id).row_draw {
			cx.ui.list_box_drawing = Some(id);
			let at = cx.ui.windows.part::<ListBox>(id).top + cx.ui.list_box_shown_row;
			draw.call(
				cx,
				id,
				row_id,
				at,
				rect.left,
				rect.top,
				rect.bottom - rect.top,
			);
		}
		// The text inside the chosen row's frame and after the indent.
		let b = cx.ui.windows.part::<ListBox>(id);
		let inset = b.unknown_40 + 1;
		let indent = b.part.text_indent;
		rect.right -= inset;
		rect.left += indent + inset;
		set_clip(cx, id, &rect);
		draw_text(cx, id, &mut rect);
		rect.left = rect.left - inset - indent;
		rect.right += inset;
		set_clip(cx, id, &rect);
		if !chosen || drawn != 0 {
			return;
		}
		let b = cx.ui.windows.part::<ListBox>(id);
		let (count, light, dark) = (b.unknown_40, b.unknown_38 as u32, b.unknown_3c as u32);
		draw_frame_lines(cx, id, &mut rect, count, light, dark);
	}
}
