//! The list box that keeps a value of each row (the city screen's lists
//! and the Civilopedia's sections derive from it): its life, its rows'
//! values and its slots that are not its list box's own.

use civ3_engine::pcx::SurfaceClass;
use civ3_engine::regions::{UiRect, WindowId};

use crate::controls::list_box_form::list_box_notice_78;
use crate::controls::list_part::list_part_set_bounds_rect;
use crate::list_box::{ListBox, ListBoxBase, TaggedListBox};
use crate::state::UiCx;

/// Its vtables: its own, its form's, its surface's and its list part's.
fn write_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	let (window, tagged) = cx.ui.windows.window_and_part_mut::<TaggedListBox>(id);
	window.vtable = civ3_base::vtable!(tagged_list_box_form_vtable);
	let list_box = &mut tagged.list_box;
	list_box.form.surface.surface_vtable = SurfaceClass {
		vtable: civ3_base::vtable!(tagged_list_box_surface_vtable),
		owner_window: Some(id),
	};
	list_box.part.vtable = civ3_base::vtable!(tagged_list_box_part_vtable);
	list_box.vtable = civ3_base::vtable!(tagged_list_box_vtable);
}

impl TaggedListBox {
	/// Its constructor (0x00423500): its virtual bases (its form and its
	/// list part) where it is the most derived class, the list box's own
	/// fields, its vtables, and no rows' values or parent.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		ListBox::construct(cx, id);
		write_vtables(cx, id);
		let tagged = cx.ui.windows.part_mut::<TaggedListBox>(id);
		tagged.parent = None;
		tagged.values = None;
		tagged.count = 0;
		tagged.capacity = 0;
	}

	/// Its destructor (0x004235e0), entered at its form: its vtables put
	/// back, its rows' values freed, then the list box's destructor.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		write_vtables(cx, id);
		TaggedListBox::clear_values(cx, id);
		ListBox::destruct(cx, id);
	}

	/// Its rows' values freed (0x00427570).
	pub fn clear_values(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.part_mut::<TaggedListBox>(id).values = None;
	}

	/// Set up for `capacity` rows in `parent` (0x00423660): its values'
	/// array made where it has none, the box emptied and placed at `rect`.
	pub fn set_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		rect: Option<&UiRect>,
		capacity: i32,
		parent: Option<WindowId>,
	) {
		let tagged = cx.ui.windows.part_mut::<TaggedListBox>(id);
		tagged.parent = parent;
		tagged.capacity = capacity;
		if tagged.values.is_none() {
			// operator new of `capacity` dwords, whose contents nothing
			// reads before the adds write them.
			tagged.values = Some(vec![0; (capacity as u32).wrapping_mul(4) as usize / 4]);
		}
		tagged.count = 0;
		ListBox::clear(cx, id);
		list_part_set_bounds_rect(cx, id, rect, 0);
	}

	/// A row of `text` and `row_id` added, of one line (0x00423750), where
	/// there is room: `value` kept for it, and `tag` given to its item.
	pub fn add(
		cx: &mut UiCx<'_>,
		id: WindowId,
		text: Option<&[u8]>,
		row_id: i32,
		value: u32,
		tag: u32,
	) {
		let tagged = cx.ui.windows.part_mut::<TaggedListBox>(id);
		if tagged.capacity <= tagged.count {
			return;
		}
		let at = tagged.count as usize;
		let values = tagged.values.as_mut().expect("a tagged list box set up");
		values[at] = value;
		tagged.count += 1;
		ListBox::add(cx, id, text, row_id, 1);
		// The row added, which the rows' cursor is on.
		let rows = &cx.ui.windows.part::<ListBoxBase>(id).rows;
		let item = rows.list.current(&cx.es.name_nodes).expect("the row added");
		cx.es.name_items[item].unknown_8 = tag;
	}
}

/// Its deleting destructor (0x00427270, which nothing calls but its
/// thunks), entered at its form: destroyed with its list part and its
/// form, and freed where `flags` has 1.
fn delete_from(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	TaggedListBox::destruct(cx, form);
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, form);
	}
}

/// From its form's vtable (0x00427260).
pub fn tagged_list_box_form_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_from(cx, form, flags);
}

/// From its surface's (0x004272c0).
pub fn tagged_list_box_surface_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_from(cx, form, flags);
}

/// From its list part's (0x004272e0).
pub fn tagged_list_box_part_delete(cx: &mut UiCx<'_>, form: WindowId, flags: u32) {
	delete_from(cx, form, flags);
}

/// Its form's slot 0x84 (0x004272b0), the list box's notice of a press.
pub fn tagged_list_box_slot_84(cx: &mut UiCx<'_>, form: WindowId, x: u32, y: u32) -> u32 {
	list_box_notice_78(cx, form, x, y)
}
