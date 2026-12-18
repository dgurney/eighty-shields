//! The text field's text, a window's list of controls (the control its
//! cursor is on, and whether a control is in it), the surface's markup
//! switch, and the text field group's state: its life, its fields' adds, its
//! layout, its making and its paint. A function of the group's state takes
//! the window that holds it (the group itself, or the popup's choices),
//! whose form and list part it uses.

use civ3_base::text::cstr;
use civ3_base::x86::checked_div;
use civ3_engine::pcx::{Buffer, BufferClass, BufferOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::timer::Word;
use civ3_engine::ui::name_list::NameList;

use crate::controls::list_part::{list_part_construct, list_part_destruct, list_part_reset};
use crate::dispatch;
use crate::edit_group::{EditGroup, EditGroupState};
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::list_box::ListBoxBase;
use crate::state::UiCx;
use crate::text_field::EditBox;

/// A field's length where the group's caller gives none.
const DEFAULT_LIMIT: u32 = 10;

/// The surface's styles and fonts from the list part's.
fn style(cx: &mut UiCx<'_>, surface: WindowId, part: WindowId) {
	let list = cx.ui.windows.part::<ListBoxBase>(part);
	let (colors, shadows, dx, dy, fonts) = (
		list.text_colors,
		list.shadow_colors,
		list.shadow_dx,
		list.shadow_dy,
		list.fonts,
	);
	cx.with_surface(SurfaceAt::Form(surface), |calls, s| {
		s.set_text_color(
			colors[0] as u32,
			shadows[0] as u32,
			dx[0] as u32,
			dy[0] as u32,
		);
		s.set_text_color2(
			colors[1] as u32,
			shadows[1] as u32,
			dx[1] as u32,
			dy[1] as u32,
		);
		s.set_text_color3(
			colors[2] as u32,
			shadows[2] as u32,
			dx[2] as u32,
			dy[2] as u32,
		);
		s.set_font(calls.es(), fonts[0], fonts[1], fonts[2], None);
	});
}

/// The rows' cursor on their last row, as the original's inlined seek.
fn seek_last(es: &EngineState, list: &mut NameList) {
	let n = list.list.count;
	if n < 0 {
		return;
	}
	list.list.cursor = list.list.first;
	if n < 1 {
		return;
	}
	let at = list.list.cursor.expect("a list with rows has its first");
	list.list.cursor = es.name_nodes[at].prev;
	list.list.index = n - 1;
}

/// The rows' cursor on their next row (back to the first past the last),
/// and that row's name; none for a list without rows. The original reads
/// the name of a null item where the list has a cursor but no first row,
/// which no caller reaches: it reads none of an empty list.
fn next_name(es: &EngineState, list: &mut NameList) -> Option<Vec<u8>> {
	let first = list.list.first;
	list.list.advance(&es.name_nodes);
	list.list.cursor?;
	first?;
	let item = list.list.current(&es.name_nodes)?;
	es.name_items[item].name.clone()
}

/// The caller's string cut in place to `length` characters, a character at
/// a time from its end, as the original's: what C-string readers see of it
/// ends there.
fn cut(s: &mut Vec<u8>, length: u32) {
	let mut n = cstr::len(s);
	while n != 0 && n as u32 > length {
		s.truncate(n - 1);
		n = cstr::len(s);
	}
}

impl EditBox {
	/// The field's text (0x006239d0): a field without a buffer is left
	/// alone; otherwise `text`, cut in place (a character at a time from
	/// its end) to the field's length, is copied into it, the caret put at
	/// its end and the field redrawn.
	pub fn set_text(cx: &mut UiCx<'_>, id: WindowId, text: Option<&mut Vec<u8>>) {
		let field = cx.ui.windows.part_mut::<EditBox>(id);
		if field.text.is_none() {
			return;
		}
		field.first_shown = 0;
		let length = field.length;
		let buffer = field.text.as_mut().expect("the field has its buffer");
		buffer[0] = 0;
		if let Some(s) = text {
			cut(s, length);
			cstr::copy(buffer, s);
		}
		EditBox::caret_to_end(cx, id);
	}

	/// The caret at the text's end and the field redrawn.
	pub fn caret_to_end(cx: &mut UiCx<'_>, id: WindowId) {
		let field = cx.ui.windows.part_mut::<EditBox>(id);
		field.selection = 0;
		field.caret = field.text_len() as i32;
		dispatch::redraw(cx, id);
	}

	/// The field's own buffer (its text up to its first NUL), lent, or none
	/// for a field without one: the original returns the buffer, which its
	/// caller trims in place.
	pub fn text_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> Option<&'a mut Vec<u8>> {
		cx.ui.windows.part_mut::<EditBox>(id).text.as_mut()
	}
}

/// The control that window `window`'s list's cursor is on, or none for an
/// empty list.
pub fn control_list_current(cx: &mut UiCx<'_>, window: WindowId) -> Option<WindowId> {
	let list = &cx.ui.windows.window(window).controls;
	list.first?;
	let cursor = list
		.cursor
		.expect("a list with nodes has its cursor on one");
	cx.ui.control_nodes[cursor].control
}

/// Whether `control` is in window `window`'s list, the cursor on it (past
/// the end without it).
pub fn control_list_has(cx: &mut UiCx<'_>, window: WindowId, control: Option<WindowId>) -> bool {
	let ui = &mut *cx.ui;
	let list = &mut ui.windows.window_mut(window).controls;
	if list.first.is_none() {
		return false;
	}
	list.index = 0;
	list.cursor = list.first;
	for _ in 0..list.count {
		let node = &ui.control_nodes[list.cursor.expect("a node of the list")];
		if node.control == control {
			return true;
		}
		list.index += 1;
		list.cursor = node.next;
	}
	false
}

/// The surface's markup: whether its text is read with it.
pub fn surface_set_markup(cx: &mut UiCx<'_>, surface: SurfaceAt, markup: u32) {
	surface.get(cx).markup = markup;
}

impl EditGroupState {
	/// The constructor (0x0061f460), after its virtual bases: no fields and
	/// no defaults, each field's length the default.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		let selected_color = cx.ui.edit_group_default_selected_color;
		let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
		for k in 0..EditGroupState::COUNT as usize {
			state.fields[k] = None;
			state.default_text[k] = None;
			state.limits[k] = DEFAULT_LIMIT;
		}
		state.selected_color = selected_color;
	}

	/// The destructor: its fields reset.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		EditGroupState::close(cx, id);
	}

	/// Its fields deleted and their lengths the default, its defaults freed,
	/// and its list part reset.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) {
		for k in 0..EditGroupState::COUNT as usize {
			if let Some(field) = EditGroupState::of(&cx.ui.windows, id).fields[k] {
				dispatch::delete_instance(cx, field, true);
				let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
				state.fields[k] = None;
				state.limits[k] = DEFAULT_LIMIT;
			}
			let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
			if state.default_text[k].is_some() {
				state.default_text[k] = None;
			}
		}
		let selected_color = cx.ui.edit_group_default_selected_color;
		EditGroupState::of_mut(&mut cx.ui.windows, id).selected_color = selected_color;
		list_part_reset(cx, id);
	}

	/// A field of `name` added, with its `default_text` (a copy, the field's text
	/// to start with) and its `limit`: 1 where the group has its ten, 4
	/// where the row cannot be added, else 0. The original asks only whether
	/// the rows are ten, and writes a default and a length past its ten where
	/// they are more (rows another list's add gave the part); here a group
	/// of more is full too.
	pub fn add_edit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		name: Option<&[u8]>,
		default_text: Option<&[u8]>,
		limit: u32,
	) -> u32 {
		let list_box = cx.ui.windows.part::<ListBoxBase>(id).rows.list.count as u32;
		if list_box >= EditGroupState::COUNT {
			return 1;
		}
		let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
		if let Some(default_text) = default_text {
			// The original's malloc of the copy, which fails with 4.
			state.default_text[list_box as usize] = Some(cstr::view(default_text).to_vec());
		}
		let list = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		list.name = name.map(|name| cstr::view(name).to_vec());
		list.pending_metadata = Word::Integer(0);
		list.tag = 0;
		list.add(cx.es, list_box as i32);
		EditGroupState::of_mut(&mut cx.ui.windows, id).limits[list_box as usize] = limit;
		0
	}

	/// The layout (0x0061fc60): 7 for a group of no rows. Otherwise the
	/// surface's styles and fonts from the part's; a column's rows (its most
	/// at most); the widest name and the widest default text (with the margins, but
	/// at least 10); a column's width and a row's height; the columns and
	/// the window's width (the part's own width where its look keeps it,
	/// else its columns' at least) and its height (likewise). 0.
	pub fn calculate_dimensions(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		const FUNCTION: &str = "EditGroup::layout";
		if cx.ui.windows.part::<ListBoxBase>(id).rows.list.count == 0 {
			return 7;
		}
		style(cx, id, id);
		let surface = SurfaceAt::Form(id);
		let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
		let count = part.rows.list.count;
		part.column_rows = if count < part.most_column_rows {
			count
		} else {
			part.most_column_rows
		};
		seek_last(cx.es, &mut part.rows);
		let margin = part.margin;
		let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
		state.widest_name = 0;
		state.widest_default_text = 0;
		for k in 0..count {
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
			let name = next_name(cx.es, rows);
			let width = Buffer::text_width(cx, surface, name.as_deref()) as i32;
			let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
			if width > state.widest_name {
				state.widest_name = width;
			}
			// A group's rows past its ten have no default text. The original reads
			// on past its defaults there.
			let default_text = state.default_text.get(k as usize).cloned().flatten();
			let lw = Buffer::text_width(cx, surface, default_text.as_deref()) as i32;
			let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
			if lw > state.widest_default_text {
				state.widest_default_text = lw + 2 * margin;
			}
		}
		let state = EditGroupState::of_mut(&mut cx.ui.windows, id);
		let widest = state.widest_default_text;
		state.widest_default_text = if widest > 10 { widest } else { 10 };
		let (widest_default_text, widest_name) = (state.widest_default_text, state.widest_name);
		let line_height = Buffer::line_height(cx, surface) as i32;
		let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
		part.column_width =
			part.text_indent + 2 * (part.gap + part.margin) + widest_default_text + widest_name;
		part.row_height = line_height + part.gap;
		if part.flags & 2 != 0 && part.width != 0 {
			part.window_width = part.width;
			part.columns = checked_div(part.width, part.column_width, FUNCTION);
		} else {
			let cells = part.column_width * part.column_count;
			part.window_width = if part.width > cells {
				part.width
			} else {
				cells
			};
			part.column_width = checked_div(part.window_width, part.column_count, FUNCTION);
			part.columns = part.column_count;
		}
		if part.flags & 1 != 0 && part.height != 0 {
			part.window_height = part.height;
			part.column_rows = checked_div(part.height, part.row_height, FUNCTION);
			return 0;
		}
		part.window_height = part.row_height * part.column_rows + part.gap;
		0
	}
}

impl EditGroup {
	/// The group's constructor (0x0061f4a0): its virtual bases (its form and
	/// its list part), its state's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		list_part_construct(cx, id);
		EditGroupState::construct(cx, id);
		set_vtables(cx, id);
	}

	/// Its destructor: its vtables, its state's, then its list part's and its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		EditGroupState::destruct(cx, id);
		list_part_destruct(cx, id);
		GraphicWindow::destruct(cx, id);
	}
}

/// The group's vtables: its form's, its surface's and its list part's.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(EDIT_GROUP_FORM_VTABLE);
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable = BufferClass {
		vtable: civ3_base::vtable!(EDIT_GROUP_SURFACE_VTABLE),
		owner_window: Some(id),
	};
	cx.ui.windows.part_mut::<ListBoxBase>(id).vtable = civ3_base::vtable!(EDIT_GROUP_PART_VTABLE);
}

/// The group made in `parent` at (x, y) (0x0061f610): laid out, its window
/// made, its styles, then a text field made for each place of its columns
/// (an old one deleted first), of its length and with its default text, in
/// the part's colours, frame and margin, opened. 3 without a parent, 4
/// where a field is not made, or the window's or a field's error. Where its
/// columns have more places than its ten fields, the original writes the
/// fields on past them, over its defaults; here those places get none.
pub fn edit_group_attach(
	cx: &mut UiCx<'_>,
	id: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	mut flags: u32,
) -> u32 {
	let Some(parent) = parent else {
		return 3;
	};
	EditGroupState::calculate_dimensions(cx, id);
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.x = x;
	part.y = y;
	let (width, height) = (part.window_width, part.window_height);
	if cx.ui.windows.window(parent).flags & 0x1000 == 0 {
		flags |= 0x100000;
	}
	let error = GraphicWindow::init(
		cx,
		id,
		x,
		y,
		width,
		height,
		None,
		flags,
		Some(parent),
		None,
		None,
	);
	if error != 0 {
		return error;
	}
	style(cx, id, id);
	let name_width = EditGroupState::of(&cx.ui.windows, id).widest_name;
	let part = layout_of(cx.ui.windows.part::<ListBoxBase>(id));
	let gap = part.gap;
	let (left0, right0) = (
		part.text_indent + 2 * gap + name_width,
		part.text_indent + part.column_width,
	);
	let (top0, bottom0) = (gap >> 1, part.row_height - gap + (gap >> 1));
	let mut k: u32 = 0;
	for r in 0..part.columns {
		let across = part.column_width * r;
		let (left, right) = (left0 + across, right0 + across);
		let (mut top, mut bottom) = (top0, bottom0);
		for _ in 0..part.column_rows {
			if k < EditGroupState::COUNT {
				let error = make_field(cx, id, k as usize, left, top, right, bottom, &part);
				if error != 0 {
					return error;
				}
			}
			top += part.row_height;
			bottom += part.row_height;
			k += 1;
		}
	}
	0
}

/// The list part's measures and look that the group's making reads.
struct PartLayout {
	text_indent: i32,
	gap: i32,
	margin: i32,
	column_width: i32,
	row_height: i32,
	columns: i32,
	column_rows: i32,
	flags: u32,
	background: u32,
	frame_colors: [u32; 2],
	frame_width: i32,
	text_color: i32,
	shadow_color: i32,
	shadow_dx: i32,
	shadow_dy: i32,
	fonts: [Option<civ3_engine::drawing::FontRef>; 3],
}

fn layout_of(part: &ListBoxBase) -> PartLayout {
	PartLayout {
		text_indent: part.text_indent,
		gap: part.gap,
		margin: part.margin,
		column_width: part.column_width,
		row_height: part.row_height,
		columns: part.columns,
		column_rows: part.column_rows,
		flags: part.flags,
		background: part.background,
		frame_colors: part.frame_colors,
		frame_width: part.frame_width,
		text_color: part.text_colors[0],
		shadow_color: part.shadow_colors[0],
		shadow_dx: part.shadow_dx[0],
		shadow_dy: part.shadow_dy[0],
		fonts: part.fonts,
	}
}

/// The group's `k`th field made at its place: an old one deleted first.
#[allow(clippy::too_many_arguments)]
fn make_field(
	cx: &mut UiCx<'_>,
	id: WindowId,
	k: usize,
	left: i32,
	top: i32,
	right: i32,
	bottom: i32,
	part: &PartLayout,
) -> u32 {
	if let Some(old) = EditGroupState::of(&cx.ui.windows, id).fields[k] {
		dispatch::delete_instance(cx, old, true);
	}
	// The original's operator new of the field, which fails with 4.
	let field = cx.ui.windows.make::<EditBox>(cx.es).id;
	EditBox::construct(cx, field);
	EditGroupState::of_mut(&mut cx.ui.windows, id).fields[k] = Some(field);
	let error = EditBox::init(
		cx,
		field,
		left as u32,
		top as u32,
		right - left,
		(bottom - top) as u32,
		Some(id),
		1,
	);
	if error != 0 {
		return error;
	}
	if part.flags & ListBoxBase::MASK_INPUT != 0 {
		cx.ui.windows.part_mut::<EditBox>(field).flags |= EditBox::MASKED;
	}
	let (color, shadow, dx, dy, fonts) = (
		part.text_color as u32,
		part.shadow_color as u32,
		part.shadow_dx as u32,
		part.shadow_dy as u32,
		part.fonts,
	);
	cx.with_surface(SurfaceAt::Form(field), |calls, s| {
		s.set_text_color(color, shadow, dx, dy);
		s.set_font(calls.es(), fonts[0], fonts[1], fonts[2], None);
	});
	let limit = EditGroupState::of(&cx.ui.windows, id).limits[k];
	EditBox::set_text_limit(cx, field, limit);
	// The setter truncates the default text in place.
	let mut default_text = EditGroupState::of_mut(&mut cx.ui.windows, id).default_text[k].take();
	EditBox::set_text(cx, field, default_text.as_mut());
	EditGroupState::of_mut(&mut cx.ui.windows, id).default_text[k] = default_text;
	let edit = cx.ui.windows.part_mut::<EditBox>(field);
	edit.background = part.background as i32;
	edit.frame_light = part.frame_colors[0] as i32;
	edit.frame_dark = part.frame_colors[1] as i32;
	edit.frame_width = part.frame_width;
	edit.padding = part.margin;
	edit.selection = 0;
	edit.caret = edit.text_len() as i32;
	dispatch::redraw(cx, field);
	dispatch::show(cx, field, 0);
	0
}

/// The group's paint (0x0061ff50), where it has a parent: its parent's
/// surface copied under it, then each row's name at the left of its place
/// in its column, the rows' cursor going round from the last.
pub fn edit_group_paint(cx: &mut UiCx<'_>, id: WindowId) {
	let Some(parent) = cx.ui.windows.window(id).parent else {
		return;
	};
	cx.ui.window_system.event_window = Some(parent);
	let surface = SurfaceAt::Form(id);
	let h = surface_height(cx, surface);
	let w = surface_width(cx, surface);
	let part = cx.ui.windows.part::<ListBoxBase>(id);
	let (x, y) = (part.x as u32, part.y as u32);
	cx.with_surfaces(SurfaceAt::Form(parent), surface, |calls, p, s| {
		p.copy_area(calls.es(), Some(s), x, y, 0, 0, w, h);
	});
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	let left0 = part.text_indent + part.margin;
	let right0 = part.column_width + left0;
	let top0 = part.gap >> 1;
	let bottom0 = part.row_height - part.gap + top0;
	let (columns, column_rows, column_width, row_height) = (
		part.columns,
		part.column_rows,
		part.column_width,
		part.row_height,
	);
	seek_last(cx.es, &mut part.rows);
	let mut rect = UiRect::default();
	for r in 0..columns {
		let across = column_width * r;
		rect.left = left0 + across;
		rect.top = top0;
		rect.right = right0 + across;
		rect.bottom = bottom0;
		for _ in 0..column_rows {
			let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
			if let Some(name) = next_name(cx.es, rows) {
				let length = cstr::len(&name) as i32;
				Buffer::draw_text_left_in_rect(cx, surface, &name, &mut rect, length);
			}
			rect.top += row_height;
			rect.bottom += row_height;
		}
	}
}

#[cfg(test)]
mod tests;
