//! The list part, the list box's and the popups' choices' second virtual
//! base, which holds the rows (a name list) and the box's place and look.
//! Its defaults come from the image and from what the start-up's setters
//! left.
//!
//! The original inlines the name list's clear in each of its functions: its
//! rows' items and nodes are deleted through their virtual bases' deleting
//! destructors, after the list's slot 4 frees an item's name.

use civ3_engine::arena::{Arena, ArenaRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;

use crate::list_box::ListBoxBase;
use crate::state::UiCx;

/// The name list's clear as the original inlines it: each node's item given
/// to the list's slot 4, then deleted, and the node deleted; the list then
/// empty, its cursor's index 0.
pub trait NameListClear {
	fn clear_inline(&mut self, es: &mut EngineState);
}

impl NameListClear for NameList {
	fn clear_inline(&mut self, es: &mut EngineState) {
		self.clear_names(es);
		self.list.index = 0;
	}
}

/// A name list's constructor, in its holder's zero-filled storage: the
/// template's (its vtable, no nodes) and its virtual base's, which takes the
/// arena of the object being made (`object_arena`, then cleared).
pub fn name_list_construct(es: &mut EngineState, rows: &mut NameList) {
	rows.list.base_arena = es.object_arena.take();
	rows.list.vtable = NameList::list_class;
	rows.list.first = None;
	rows.list.cursor = None;
	rows.list.count = 0;
	rows.list.index = 0;
	rows.list.arena = None;
}

/// The part's arena's handle.
fn arena_of(cx: &UiCx<'_>, id: WindowId) -> ArenaRef {
	cx.ui.windows.part::<ListBoxBase>(id).arena.0
}

/// The rows emptied and made in `arena` (none for the heap).
fn reset_rows(cx: &mut UiCx<'_>, id: WindowId, arena: Option<ArenaRef>) {
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
	rows.clear_inline(cx.es);
	rows.list.arena = arena;
	rows.list.index = 0;
}

/// The arena of `bytes` (0 for none, the heap), resized: whether it failed,
/// and the arena the rows are then made in.
fn resize(cx: &mut UiCx<'_>, id: WindowId, bytes: i32) -> (bool, Option<ArenaRef>) {
	if bytes == 0 {
		return (false, None);
	}
	let arena = arena_of(cx, id);
	let failed = cx.es.arenas[arena].resize(bytes as u32) != 0;
	(failed, Some(arena))
}

/// The defaults that the constructor and the reset set.
fn set_defaults(cx: &mut UiCx<'_>, id: WindowId) {
	let image = cx.ui.list_part_image_defaults.clone();
	let live = cx.ui.list_part_live_defaults.clone();
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.flags = image.flags;
	part.x = 0;
	part.y = 0;
	part.width = image.width;
	part.height = live.height;
	part.selected = 0;
	part.hovered_row = -1;
	part.top_margin = 0;
	part.unknown_40 = 0;
	part.margin = live.margin as i32;
	part.gap = image.gap as i32;
	part.unknown_4c = -1;
	part.text_indent = live.text_indent;
	part.column_count = image.column_count as i32;
	part.most_column_rows = image.most_column_rows as i32;
	part.columns = 0;
	part.column_rows = 0;
	part.window_width = 0;
	part.window_height = 0;
	part.column_width = 0;
	part.row_height = 0;
	part.background = image.background;
	part.frame_colors[0] = live.frame_colors[0];
	part.frame_colors[1] = live.frame_colors[1];
	part.unknown_b8 = live.unknown_b8 as i32;
	part.focus_color = live.focus_color;
	for i in 0..3 {
		part.fonts[i] = live.fonts[i];
		part.text_colors[i] = image.colors[i];
		part.shadow_colors[i] = image.shadows[i];
		part.shadow_dx[i] = image.dx[i];
		part.shadow_dy[i] = image.dy[i];
	}
	part.allocation_bytes = -1;
}

/// The part's constructor: its vtable, its arena, its rows (a complete name
/// list, whose virtual base takes the arena of the object being made) and
/// the defaults.
pub fn list_part_construct(cx: &mut UiCx<'_>, id: WindowId) {
	let arena = arena_of(cx, id);
	cx.es.arenas[arena] = Arena::new();
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.vtable = civ3_base::vtable!(list_part_vtable);
	name_list_construct(cx.es, &mut part.rows);
	set_defaults(cx, id);
}

/// The destructor: its vtable back, the reset, then the rows' destructors
/// (the list's, which clears them, then its base's, which clears them
/// again; the virtual base gives the arena it held back as the one being
/// deleted) and the arena's.
pub fn list_part_destruct(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.part_mut::<ListBoxBase>(id).vtable = civ3_base::vtable!(list_part_vtable);
	list_part_reset(cx, id);
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.rows.destruct(cx.es);
	let arena = part.arena.0;
	cx.es.arenas[arena].destruct();
}

/// The part's deleting destructor: its destructor, its storage its
/// holder's.
pub fn list_part_delete(cx: &mut UiCx<'_>, id: WindowId, flags: u8) {
	list_part_destruct(cx, id);
	if flags & 1 != 0 {
		cx.ui.windows.end(id);
		cx.ui.windows.free(cx.es, id);
	}
}

/// The reset: the rows emptied, the arena's buffer freed and the defaults.
pub fn list_part_reset(cx: &mut UiCx<'_>, id: WindowId) {
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.rows.clear_inline(cx.es);
	let arena = part.arena.0;
	part.external_arena = None;
	cx.es.arenas[arena].reset();
	set_defaults(cx, id);
}

/// The rows made ready for adding to: emptied, in the arena of the size set
/// (the heap for 0). 1 if none is set, 4 if the arena cannot have it.
pub fn list_part_prepare(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	if part.allocation_bytes < 0 {
		return 1;
	}
	part.rows.clear_inline(cx.es);
	let bytes = part.allocation_bytes;
	let (failed, arena) = resize(cx, id, bytes);
	if failed {
		return 4;
	}
	reset_rows(cx, id, arena);
	0
}

/// The bounds in the parent and the rows' arena's size, after a reset: 0, or
/// 4 if the arena cannot have them.
pub fn list_part_set_bounds(
	cx: &mut UiCx<'_>,
	id: WindowId,
	x: i32,
	y: i32,
	width: i32,
	height: i32,
	bytes: i32,
) -> u32 {
	list_part_reset(cx, id);
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.x = x;
	part.y = y;
	part.width = width;
	part.height = height;
	part.flags |= 3;
	part.allocation_bytes = bytes;
	let (failed, arena) = resize(cx, id, bytes);
	if failed {
		return 4;
	}
	reset_rows(cx, id, arena);
	0
}

/// The same from a rectangle: 3 for none.
pub fn list_part_set_bounds_rect(
	cx: &mut UiCx<'_>,
	id: WindowId,
	rect: Option<&UiRect>,
	bytes: i32,
) -> u32 {
	let Some(rect) = rect else {
		return 3;
	};
	let r = *rect;
	list_part_set_bounds(
		cx,
		id,
		r.left,
		r.top,
		r.right - r.left,
		r.bottom - r.top,
		bytes,
	)
}

/// The rows' arena's size alone, after a reset.
pub fn list_part_set_allocation(cx: &mut UiCx<'_>, id: WindowId, bytes: i32) -> u32 {
	list_part_reset(cx, id);
	cx.ui.windows.part_mut::<ListBoxBase>(id).allocation_bytes = bytes;
	let (failed, arena) = resize(cx, id, bytes);
	if failed {
		return 4;
	}
	reset_rows(cx, id, arena);
	0
}

/// The rows made in an arena of the owner's, after a reset.
pub fn list_part_set_arena(cx: &mut UiCx<'_>, id: WindowId, arena: Option<ArenaRef>) -> u32 {
	list_part_reset(cx, id);
	let part = cx.ui.windows.part_mut::<ListBoxBase>(id);
	part.allocation_bytes = -1;
	part.external_arena = arena;
	reset_rows(cx, id, arena);
	0
}

/// A row of `text` and `row_id` added, one line high: the name list's add's
/// result, or 3 for no text.
pub fn choice_list_add(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>, row_id: i32) -> u32 {
	let Some(text) = text else {
		return 3;
	};
	let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
	rows.name = Some(text.to_vec());
	rows.unknown_20 = civ3_engine::timer::Word::Integer(0);
	rows.tag = 1;
	rows.add(cx.es, row_id)
}

/// The scroll bars' width (0x00cad4e0), the system's horizontal scroll
/// bar's height (GetSystemMetrics(3)), at start-up.
pub fn scroll_bar_width_init(cx: &mut UiCx<'_>) -> u32 {
	let width = civ3_window::input::SCROLL_BAR_HEIGHT;
	cx.es.scroll_bar_width = width as i32;
	width
}
