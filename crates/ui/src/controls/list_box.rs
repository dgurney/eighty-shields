//! The list box's life, its rows' adds, finds and selection, its attach,
//! and its part's setters; with the name list's search by id and its next
//! name, which only the interface uses.

use crate::engine::auto_sound::event;
use civ3_base::crt::strings::compare_ignoring_case;
use civ3_base::x86::checked_div;
use civ3_engine::audio::SoundProxy;
use civ3_engine::drawing::FontRef;
use civ3_engine::pcx::{BufferClass, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;

use crate::controls::list_part::{list_part_construct, list_part_destruct, list_part_reset};
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::list_box::{ListBox, ListBoxBase};
use crate::state::UiCx;

/// The name list's search by id and its next name, which the list box's
/// file defines.
pub trait NameListFind {
	/// The cursor on its next node, and that node's name, or none for no
	/// node.
	fn next_name(&mut self, es: &EngineState) -> Option<Vec<u8>>;
	/// The cursor on the node of `id`: whether one has it, the cursor past
	/// the last where none does.
	fn find_id(&mut self, es: &EngineState, id: i32) -> bool;
}

impl NameListFind for NameList {
	fn next_name(&mut self, es: &EngineState) -> Option<Vec<u8>> {
		self.next(es);
		self.list.cursor?;
		self.cursor_name(es).map(<[u8]>::to_vec)
	}

	fn find_id(&mut self, es: &EngineState, id: i32) -> bool {
		if self.list.first.is_none() {
			return false;
		}
		let count = self.list.count;
		self.list.index = 0;
		self.list.cursor = self.list.first;
		for _ in 0..count {
			let node = &es.name_nodes[self.list.cursor.expect("a list's node")];
			if node.id == id {
				return true;
			}
			self.list.index += 1;
			self.list.cursor = node.next;
		}
		false
	}
}

/// The cursor on the node of `id`, or past the last: its index.
fn seek_id(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) -> i32 {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
	if rows.list.first.is_some() {
		rows.list.rewind();
		for _ in 0..rows.list.count {
			let node = &cx.es.name_nodes[rows.list.cursor.expect("a list's node")];
			if node.id == row_id {
				break;
			}
			rows.list.index += 1;
			rows.list.cursor = node.next;
		}
	}
	rows.list.index
}

/// The parent's sound of a selection (its event hook 32), played.
pub(crate) fn update_holder(cx: &mut UiCx<'_>, parent: WindowId) {
	if let Some(hook) = cx.ui.windows.window(parent).event_hooks[event::SELECTED] {
		SoundProxy::play(cx.es, hook);
	}
}

/// The box scrolled to show from row `top`: across for a box of columns.
pub(crate) fn scroll_to(cx: &mut UiCx<'_>, id: WindowId, top: i32) {
	if cx.ui.windows.part::<ListBoxBase>(id).columns > 1 {
		Window::scroll_h_to(cx, id, top);
	} else {
		Window::scroll_v_to(cx, id, top);
	}
}

/// The box's scroll bar's range and page, by the window's flags.
pub(crate) fn scroll_ranges(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
	let part = cx.ui.windows.part::<ListBoxBase>(id);
	let (count, column_rows, columns) = (part.rows.list.count, part.column_rows, part.columns);
	if flags & ListBox::SCROLLS_DOWN != 0 {
		Window::scroll_v_range(cx, id, 0, count - 1);
		Window::scroll_v_page(cx, id, column_rows - 1);
	} else if flags & ListBox::SCROLLS_ACROSS != 0 {
		Window::scroll_h_range(
			cx,
			id,
			0,
			checked_div(count, column_rows, "list_box_scroll_ranges") - 1,
		);
		Window::scroll_h_page(cx, id, columns);
	}
}

/// The part's fonts given to the box's surface.
pub(crate) fn set_part_font(cx: &mut UiCx<'_>, id: WindowId) {
	let fonts = cx.ui.windows.part::<ListBoxBase>(id).fonts;
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		s.set_font(calls.es(), fonts[0], fonts[1], fonts[2], None)
	});
}

/// The box's own vtables and its parts', as its constructors and
/// destructor write them.
fn write_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	let (window, list_box) = cx.ui.windows.window_and_part_mut::<ListBox>(id);
	window.vtable = civ3_base::vtable!(LIST_BOX_FORM_VTABLE);
	list_box.form.surface.buffer_vtable = BufferClass {
		vtable: civ3_base::vtable!(LIST_BOX_SURFACE_VTABLE),
		owner_window: Some(id),
	};
	list_box.part.vtable = civ3_base::vtable!(LIST_BOX_PART_VTABLE);
	list_box.vtable = civ3_base::vtable!(LIST_BOX_VTABLE);
}

/// The box's own fields from the looks, as its constructor and its clear
/// set them.
fn set_looks(cx: &mut UiCx<'_>, id: WindowId) {
	let look = cx.ui.list_box_look.clone();
	let settings = cx.ui.list_box_settings.clone();
	let list = cx.ui.windows.part_mut::<ListBox>(id);
	list.selected_frame_light = look.frame_light;
	list.selected_frame_dark = settings.frame_dark;
	list.selected_frame_width = look.frame_width;
	list.selected_text = look.selected_text;
	list.row_color = look.selected_fill;
	list.selected_tint_percent = settings.selected_tint_percent;
	list.hover_sound = settings.hover_sound;
}

impl ListBox {
	/// The constructor (0x00615ce0), after its virtual bases (its form and
	/// its list part) where it is the most derived class.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		list_part_construct(cx, id);
		write_vtables(cx, id);
		let look = cx.ui.list_box_look.clone();
		let settings = cx.ui.list_box_settings.clone();
		let list = cx.ui.windows.part_mut::<ListBox>(id);
		list.mouse_x = -1;
		list.mouse_y = -1;
		list.frame = None;
		list.multi_select = 0;
		list.selecting = 0;
		list.selected_text = look.selected_text;
		list.row_color = look.selected_fill;
		list.selected_tint_percent = settings.selected_tint_percent;
		list.hover_sound = settings.hover_sound;
		list.top = 0;
		list.shown = 0;
		list.lines = 0;
		list.selected_frame_light = look.frame_light;
		list.selected_frame_dark = settings.frame_dark;
		list.row_draw = None;
		list.selected_frame_width = look.frame_width;
		list.draw_entire_row = None;
		list.draw_row_background = None;
		list.on_select = None;
		list.on_chosen = None;
		list.part.frame_width = 1;
		list.layout = 0;
		list.look = 0;
	}

	/// The destructor: its vtables back and its clear, then its virtual
	/// bases' destructors (its list part's, then its form's) where it is
	/// the most derived class.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_vtables(cx, id);
		ListBox::close(cx, id);
		list_part_destruct(cx, id);
		GraphicWindow::destruct(cx, id);
	}

	/// A row of `text` and `row_id` added (0x00618a10): its height the
	/// lines its text wraps to in the box's width, but 1 for a `single` one
	/// (a byte's worth) and where nothing is left of the width, added to
	/// the box's lines either way. The rows' add's result, or 3 without a
	/// text.
	pub fn add_item(
		cx: &mut UiCx<'_>,
		id: WindowId,
		text: Option<&[u8]>,
		row_id: i32,
		single: u32,
	) -> i32 {
		use crate::engine::text::text_markup::SurfaceTextMarkup;
		let Some(text) = text else {
			return 3;
		};
		set_part_font(cx, id);
		let part = cx.ui.windows.part::<ListBoxBase>(id);
		let width = (part.width as u32)
			.wrapping_sub(cx.es.scroll_bar_width as u32)
			.wrapping_sub(part.text_indent as u32) as i32;
		let surface = SurfaceAt::Form(id);
		if width > 0 {
			civ3_engine::pcx::Buffer::wrap(cx, surface, Some(text), width, None, None);
		}
		let lines = if width != 0 {
			surface.get(cx).lines as i32
		} else {
			1
		};
		let list = cx.ui.windows.part_mut::<ListBox>(id);
		list.lines += lines;
		let row_lines = if single & 0xff != 0 { 1 } else { lines };
		list.part
			.rows
			.add_named(cx.es, text, row_id, 0, row_lines as u32);
		0
	}

	/// The row whose text is `text` but for its case (0x006188c0), or -1
	/// (also for no text or no rows); the rows' cursor back where it was.
	pub fn find_entry(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> i32 {
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		let Some(text) = text else {
			return -1;
		};
		if rows.list.count == 0 {
			return -1;
		}
		let at = rows.list.index;
		let found = (0..rows.list.count).find_map(|_| {
			// The host's strcasecmp, which folds ASCII only; every row has
			// its text.
			let name = rows.next_name(cx.es);
			name.is_some_and(|name| compare_ignoring_case(&name, text) == 0)
				.then_some(rows.list.index)
		});
		rows.seek(cx.es, at);
		found.unwrap_or(-1)
	}

	/// The box emptied (0x00615e80): the cursor's refresh, the list's part
	/// reset and the box's fields from their defaults.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::close(cx, id);
		list_part_reset(cx, id);
		let list = cx.ui.windows.part_mut::<ListBox>(id);
		list.mouse_x = -1;
		list.mouse_y = -1;
		list.multi_select = 0;
		list.selecting = 0;
		list.top = 0;
		list.shown = 0;
		list.lines = 0;
		set_looks(cx, id);
		let list = cx.ui.windows.part_mut::<ListBox>(id);
		list.part.frame_width = 1;
		list.row_draw = None;
		list.draw_entire_row = None;
		list.draw_row_background = None;
		list.on_select = None;
		list.on_chosen = None;
		list.layout = 0;
	}

	/// The row of `row_id` selected (0x00615f20), or none where no row has
	/// it, the parent told.
	pub fn set_selected_id(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) {
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		let row = if rows.find_id(cx.es, row_id) {
			rows.list.index
		} else {
			-1
		};
		ListBox::set_selected_pos(cx, id, row, 1);
	}

	/// Row `row` selected, or none for a negative one (0x00615fa0): unless
	/// it is selected already (and the box is not `selecting`), the box
	/// scrolled to show it, its callback called with its id, the parent
	/// told where `notify` asks (its slots 0x104 with the id and 0x100 with
	/// the id and `list_box_notice`, and its selection's sound), and the box
	/// redrawn.
	pub fn set_selected_pos(cx: &mut UiCx<'_>, id: WindowId, row: i32, notify: i32) {
		let list = cx.ui.windows.part_mut::<ListBox>(id);
		if row == list.part.selected && list.selecting == 0 {
			return;
		}
		list.part.selected = row;
		if row >= 0 {
			let mut moved = false;
			while list.part.selected < list.top {
				list.top = (list.top - list.part.step()).max(0);
				moved = true;
			}
			if list.part.rows.list.count <= list.shown {
				list.top = 0;
			} else {
				while list.part.selected >= list.top + list.shown {
					list.top += list.part.step();
					moved = true;
				}
			}
			let (count, shown, top) = (list.part.rows.list.count, list.shown, list.top);
			if moved && count > shown {
				scroll_to(cx, id, top);
			}
			if let Some(on_select) = cx.ui.windows.part::<ListBox>(id).on_select {
				let selected = list_box_selected_id(cx, id);
				on_select.call(cx, selected);
			}
			if notify != 0 && cx.ui.windows.window(id).parent.is_some() {
				let row_id = list_box_id_at(cx, id, row);
				let parent = cx.ui.windows.window(id).parent.expect("the box's parent");
				dispatch::on_selected(cx, parent, row_id);
				list_box_id_at(cx, id, row);
				let parent = cx.ui.windows.window(id).parent.expect("the box's parent");
				dispatch::on_selected_with_id(cx, parent);
				let parent = cx.ui.windows.window(id).parent.expect("the box's parent");
				update_holder(cx, parent);
			}
		}
		dispatch::redraw(cx, id);
	}

	/// The box drawn anew (0x00618af0): where its rows no longer fit as they
	/// did, attached again (whose error it returns), its first row selected
	/// (or none, where none was) and the input let go; otherwise the
	/// selected row selected again. Then its scroll bars' ranges, its
	/// callback and its parent told of the selected row. 0.
	pub fn update_changes(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let shown = Window::shown(cx, id);
		// Its side effect: the rows' cursor on the selected row.
		list_box_selected_id(cx, id);
		let list = cx.ui.windows.part::<ListBox>(id);
		let (layout, selected) = (list.layout, list.part.selected);
		ListBox::calculate_dimensions(cx, id);
		if layout != cx.ui.windows.part::<ListBox>(id).layout {
			let window = cx.ui.windows.window(id);
			let (parent, flags) = (window.parent, window.flags);
			let error = ListBox::set_up(cx, id, parent, flags);
			if error != 0 {
				return error;
			}
			ListBox::set_selected_pos(cx, id, if selected == -1 { -1 } else { 0 }, 1);
			// The original lets go of the mouse capture (ReleaseCapture)
			// here, which the game never takes.
			if shown != 0 {
				window_show(cx, id, 0);
			}
		} else {
			ListBox::set_selected_pos(cx, id, selected, 1);
		}
		let flags = cx.ui.windows.window(id).flags;
		scroll_ranges(cx, id, flags);
		if let Some(on_select) = cx.ui.windows.part::<ListBox>(id).on_select {
			let selected = list_box_selected_id(cx, id);
			on_select.call(cx, selected);
		}
		if let Some(parent) = cx.ui.windows.window(id).parent {
			let selected = list_box_selected_id(cx, id);
			dispatch::on_selected(cx, parent, selected);
		}
		if let Some(parent) = cx.ui.windows.window(id).parent {
			update_holder(cx, parent);
		}
		if shown != 0 {
			dispatch::redraw(cx, id);
		}
		0
	}

	/// The attach at the list's place, inlined in the original.
	pub fn set_up(cx: &mut UiCx<'_>, id: WindowId, parent: Option<WindowId>, flags: u32) -> i32 {
		let part = cx.ui.windows.part::<ListBoxBase>(id);
		let (x, y) = (part.x, part.y);
		list_box_attach(cx, id, parent, x, y, flags)
	}
}

/// The box made in `parent` at (`x`, `y`) with `flags` (`ListBox`'s
/// flags), a method of the list's part (its slot 4; 0x00616720): its
/// window's flags, the draw (whose result 7 asks for the box's own size, and
/// other errors end it), the window made, its scroll bars set up and
/// scrolled to show the selected row, and its surface's fonts and styles. 3
/// without a parent, else 0 or an error.
pub fn list_box_attach(
	cx: &mut UiCx<'_>,
	id: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> i32 {
	let Some(parent) = parent else {
		return 3;
	};
	let mut flags = (flags & !(ListBox::SCROLLS_ACROSS | ListBox::SCROLLS_DOWN)) | ListBox::ALWAYS;
	cx.ui.windows.window_mut(id).flags = flags;
	let drawn = ListBox::calculate_dimensions(cx, id) as i32;
	if drawn != 0 {
		if drawn != 7 {
			return drawn;
		}
		let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
		part.window_width = part.width;
		part.window_height = part.height;
		part.columns = 1;
		part.column_rows = 1;
	}
	let list = cx.ui.windows.part_mut::<ListBox>(id);
	list.part.x = x;
	list.part.y = y;
	if list.lines > list.shown {
		flags |= if list.part.columns > 1 {
			ListBox::SCROLLS_ACROSS
		} else {
			ListBox::SCROLLS_DOWN
		};
	}
	let (width, height) = (list.part.window_width, list.part.window_height);
	if cx.ui.windows.window(parent).flags & ListBox::PARENT_FLAG == 0 {
		flags |= ListBox::REGISTER_CONTROL;
	}
	if flags & ListBox::CUSTOM_SCROLL_BARS != 0 {
		flags |= ListBox::USE_CLIENT_SIZE;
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
		return error as i32;
	}
	scroll_ranges(cx, id, flags);
	let list = cx.ui.windows.part_mut::<ListBox>(id);
	if list.part.rows.list.count == 0 {
		list.top = 0;
	} else {
		while list.part.selected >= list.top + list.shown {
			list.top += list.part.step();
		}
	}
	let (lines, shown, top) = (list.lines, list.shown, list.top);
	if lines > shown {
		scroll_to(cx, id, top);
	}
	let list = cx.ui.windows.part_mut::<ListBox>(id);
	let surface = &mut list.form.surface;
	surface.text_colors[..3].copy_from_slice(&list.part.text_colors);
	surface.shadow_colors[..3].copy_from_slice(&list.part.shadow_colors);
	surface.shadow_dx[..3].copy_from_slice(&list.part.shadow_dx);
	surface.shadow_dy[..3].copy_from_slice(&list.part.shadow_dy);
	set_part_font(cx, id);
	let list = cx.ui.windows.part::<ListBox>(id);
	let (top, columns) = (list.top, list.part.columns);
	Window::scroll_v_to(cx, id, top);
	Window::scroll_h_to(cx, id, checked_div(top, columns, "list_box_attach"));
	0
}

/// The selected row (0x0060c900).
pub fn list_box_selected(cx: &UiCx<'_>, id: WindowId) -> i32 {
	cx.ui.windows.part::<ListBoxBase>(id).selected
}

/// The selected row's id, or 0 for no rows; the rows' cursor on it.
pub fn list_box_selected_id(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	let selected = cx.ui.windows.part::<ListBoxBase>(id).selected;
	list_box_id_at(cx, id, selected)
}

/// Row `row`'s id (0x0060c9e0), or 0 for no rows; the rows' cursor on it.
pub fn list_box_id_at(cx: &mut UiCx<'_>, id: WindowId, row: i32) -> i32 {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
	rows.seek(cx.es, row);
	rows.cursor_id(cx.es)
}

/// The row of `row_id` selected in the part (past the last where none has
/// it).
pub fn list_part_select_id(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) {
	let row = seek_id(cx, id, row_id);
	cx.ui.windows.part_mut::<ListBoxBase>(id).selected = row;
}

/// The row of `row_id` (past the last where none has it).
pub fn list_part_find_id(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) -> i32 {
	seek_id(cx, id, row_id)
}

/// The part's fonts: the main one kept only where it has its jgl font;
/// nothing without one.
pub fn list_part_set_fonts(
	cx: &mut UiCx<'_>,
	id: WindowId,
	main: Option<FontRef>,
	selected: Option<FontRef>,
	alternate: Option<FontRef>,
) {
	let Some(font) = main else {
		return;
	};
	let has_jgl = cx.es.fonts[font].jgl_font.is_some();
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	if has_jgl {
		part.fonts[0] = main;
	}
	part.fonts[1] = selected;
	part.fonts[2] = alternate;
}

/// The part's style `k`.
fn set_text_style(
	cx: &mut UiCx<'_>,
	id: WindowId,
	k: usize,
	color: i32,
	shadow: i32,
	dx: i32,
	dy: i32,
) {
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.text_colors[k] = color;
	part.shadow_colors[k] = shadow;
	part.shadow_dx[k] = dx;
	part.shadow_dy[k] = dy;
}

pub fn list_set_normal_text_style(
	cx: &mut UiCx<'_>,
	id: WindowId,
	color: i32,
	shadow: i32,
	dx: i32,
	dy: i32,
) {
	set_text_style(cx, id, 0, color, shadow, dx, dy);
}

pub fn list_set_selected_text_style(
	cx: &mut UiCx<'_>,
	id: WindowId,
	color: i32,
	shadow: i32,
	dx: i32,
	dy: i32,
) {
	set_text_style(cx, id, 1, color, shadow, dx, dy);
}

pub fn list_set_alternate_text_style(
	cx: &mut UiCx<'_>,
	id: WindowId,
	color: i32,
	shadow: i32,
	dx: i32,
	dy: i32,
) {
	set_text_style(cx, id, 2, color, shadow, dx, dy);
}

/// Every list part's default fonts (list_font_defaults): the main one
/// kept only where it has its jgl font; nothing without one.
pub fn control_set_default_fonts(
	cx: &mut UiCx<'_>,
	main: Option<FontRef>,
	selected: Option<FontRef>,
	alternate: Option<FontRef>,
) {
	let Some(font) = main else {
		return;
	};
	let fonts = &mut cx.ui.list_part_live_defaults.fonts;
	if cx.es.fonts[font].jgl_font.is_some() {
		fonts[0] = main;
	}
	fonts[1] = selected;
	fonts[2] = alternate;
}

/// Every list part's default style `style` (0 for one out of 0 to 3).
pub fn list_set_default_text_style(
	cx: &mut UiCx<'_>,
	color: i32,
	shadow: i32,
	dx: i32,
	dy: i32,
	style: i32,
) {
	let style = if (0..=3).contains(&style) { style } else { 0 };
	let image = &mut cx.ui.list_part_image_defaults;
	if style < 3 {
		let k = style as usize;
		image.colors[k] = color;
		image.shadows[k] = shadow;
		image.dx[k] = dx;
		image.dy[k] = dy;
		return;
	}
	// Style 3 is one past each three-entry array: the original writes the
	// next array's first entry, and past dy the flags.
	image.shadows[0] = color;
	image.dx[0] = shadow;
	image.dy[0] = dx;
	image.flags = dy as u32;
}

#[cfg(test)]
mod tests;
