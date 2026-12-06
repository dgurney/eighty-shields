//! The menu's construction and destruction, its making and reset, its
//! items' clear, hiding, disabling, checks and icons, their measure, and
//! a window's dismissal.

use civ3_engine::drawing::{DrawingFont, DrawingFontRef};
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;

use crate::context_menu::{ContextMenu, ContextMenuOwner, MenuItem};
use crate::controls::button_input::set_class;
use crate::controls::window::window_close;
use crate::dispatch;
use crate::engine::form::Form;
use crate::state::UiCx;

civ3_base::string!(str_menu_gap = b"  ");

/// `size` scaled by `by` over `over`, the product unsigned as the
/// original's.
pub(crate) fn scale(size: i32, by: i32, over: i32) -> i32 {
	(size as u32).wrapping_mul(by as u32) as i32 / over
}

/// The menus' font, the default font where none is set.
fn menu_font(cx: &mut UiCx<'_>) -> Option<DrawingFontRef> {
	if cx.ui.font_14.is_none() {
		cx.ui.font_14 = cx.es.default_font;
	}
	cx.ui.font_14
}

/// The width of `text` in the menus' font.
fn text_width(cx: &mut UiCx<'_>, text: &[u8]) -> i32 {
	let font = cx
		.ui
		.font_14
		.expect("the menus' font, which measuring a menu sets");
	DrawingFont::text_width(cx.es, font, text) as i32
}

fn gap_width(cx: &mut UiCx<'_>) -> i32 {
	text_width(cx, str_menu_gap.get())
}

/// Its drawing hooks from the menus'.
fn reset_hooks(cx: &mut UiCx<'_>, id: WindowId) {
	let hooks = cx.ui.menu_hooks.clone();
	let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
	menu.item_hook = hooks.item;
	menu.draw_hook = hooks.menu;
}

/// Every item's texts freed, and (`forget`) its id and flags cleared.
fn free_texts(cx: &mut UiCx<'_>, id: WindowId, forget: bool) {
	for item in &mut cx.ui.windows.part_mut::<ContextMenu>(id).items {
		item.text = None;
		item.after_bar = None;
		if forget {
			item.id = -1;
			item.flags = 0;
		}
	}
}

impl MenuItem {
	/// The item cleared (0x00619bf0), as its constructor leaves it.
	pub fn clear(&mut self) {
		*self = MenuItem::default();
	}
}

impl ContextMenu {
	/// The constructor: its form, its items cleared (their constructors',
	/// then again), then its state and its drawing hooks. (The original's
	/// constructor, destructor and deleting destructors: 0x00619c10,
	/// 0x00619d30, 0x00619d10, 0x0061b780.)
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(context_menu_vtable),
			civ3_base::vtable!(context_menu_surface_vtable),
		);
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		for item in &mut menu.items {
			item.clear();
		}
		menu.unknown_2178 = 0;
		menu.hook = None;
		menu.poll = None;
		menu.count = 0;
		menu.text_width = 0;
		menu.row_height = 0;
		menu.chosen = -1;
		menu.owner = None;
		menu.rows = 0;
		menu.dirty = 1;
		menu.style = 0;
		menu.icon_scale_x = 1;
		menu.icon_scale_y = 1;
		menu.icon_scale = 1;
		reset_hooks(cx, id);
	}

	/// The destructor: its items' texts freed, its layout
	/// asked for and its hooks reset, then its form's destructor.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(context_menu_vtable),
			civ3_base::vtable!(context_menu_surface_vtable),
		);
		free_texts(cx, id, false);
		cx.ui.windows.part_mut::<ContextMenu>(id).dirty = 1;
		reset_hooks(cx, id);
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the
	/// destructor, and the storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ContextMenu::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: its surface's slot 3,
	/// which reaches the menu's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		ContextMenu::delete_instance(cx, id, flags);
	}

	/// The menu made (0x00619db0), with no place and no size yet, its
	/// surface's markup off and its items cleared: the window's making's
	/// error.
	pub fn create_menu(cx: &mut UiCx<'_>, id: WindowId, owner: Option<ContextMenuOwner>) -> i32 {
		menu_font(cx);
		cx.ui.windows.part_mut::<ContextMenu>(id).owner = owner;
		let error = Form::create(cx, id, 0, 0, 0, 0, None, 0, None, None, None) as i32;
		cx.ui.windows.part_mut::<Form>(id).surface.markup = 0;
		ContextMenu::clear_items(cx, id);
		cx.ui.windows.part_mut::<ContextMenu>(id).row_height = 0;
		error
	}

	/// The menu reset (0x00619e10): its items cleared, its form reset and
	/// its state the constructor's.
	pub fn reset_menu(cx: &mut UiCx<'_>, id: WindowId) {
		ContextMenu::clear_items(cx, id);
		Form::reset_form(cx, id);
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		menu.chosen = -1;
		menu.unknown_2178 = 0;
		menu.poll = None;
		menu.count = 0;
		menu.text_width = 0;
		menu.row_height = 0;
		menu.owner = None;
		menu.rows = 0;
		reset_hooks(cx, id);
	}

	/// Its items cleared (0x0061a410): their texts freed, ids and flags
	/// cleared, none counted, its layout asked for.
	pub fn clear_items(cx: &mut UiCx<'_>, id: WindowId) {
		free_texts(cx, id, true);
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		menu.unknown_2178 = 0;
		menu.count = 0;
		menu.rows = 0;
		menu.dirty = 1;
	}

	/// An item added (0x0061a110), drawn in the marked colours where `mark`
	/// is 1: ok, or no_item where it was not added.
	pub fn add_item_and_set_color(
		cx: &mut UiCx<'_>,
		id: WindowId,
		item_id: i32,
		text: Option<&[u8]>,
		mark: i32,
	) -> i32 {
		ContextMenu::add_item(cx, id, item_id, text, false, None);
		let k = ContextMenu::find(cx, id, item_id);
		if k == -1 {
			return ContextMenu::no_item;
		}
		cx.ui.windows.part_mut::<ContextMenu>(id).items[k as usize].marked = mark;
		ContextMenu::ok
	}

	/// The item at `index` hidden (0x0061a220).
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId, index: i32) -> i32 {
		if index == -1 {
			return ContextMenu::no_item;
		}
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		if index >= menu.count {
			return ContextMenu::out_of_range;
		}
		let item = &mut menu.items[index as usize];
		if item.flags & MenuItem::used != 0 {
			item.flags &= !MenuItem::used;
			menu.rows -= 1;
		}
		menu.dirty = 1;
		ContextMenu::ok
	}

	/// The item at `index` shown (0x0061a280).
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, index: i32) -> i32 {
		if index == -1 {
			return ContextMenu::no_item;
		}
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		if index >= menu.count {
			return ContextMenu::out_of_range;
		}
		let item = &mut menu.items[index as usize];
		if item.flags & MenuItem::used == 0 {
			item.flags |= MenuItem::used;
			menu.rows += 1;
		}
		menu.dirty = 1;
		ContextMenu::ok
	}

	/// The item of `item_id` disabled (0x0061a2e0).
	pub fn disable_item(cx: &mut UiCx<'_>, id: WindowId, item_id: i32) -> i32 {
		let k = ContextMenu::find(cx, id, item_id);
		if k == -1 {
			return ContextMenu::no_item;
		}
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		menu.items[k as usize].flags |= MenuItem::submenu;
		menu.dirty = 1;
		ContextMenu::ok
	}

	/// The item of `item_id` checked (0x0061a330), and measured again.
	pub fn check(cx: &mut UiCx<'_>, id: WindowId, item_id: i32) -> i32 {
		let k = ContextMenu::find(cx, id, item_id);
		if k == -1 {
			return ContextMenu::no_item;
		}
		cx.ui.windows.part_mut::<ContextMenu>(id).items[k as usize].flags |= MenuItem::checked;
		ContextMenu::measure_item(cx, id, k);
		cx.ui.windows.part_mut::<ContextMenu>(id).dirty = 1;
		ContextMenu::ok
	}

	/// The item of `item_id` given its icon (0x0061a380), measured again,
	/// the rows at least the icon's scaled height.
	pub fn set_state(
		cx: &mut UiCx<'_>,
		id: WindowId,
		item_id: i32,
		icon: Option<SpriteRef>,
	) -> i32 {
		let k = ContextMenu::find(cx, id, item_id);
		if k == -1 {
			return ContextMenu::no_item;
		}
		let Some(icon) = icon else {
			return ContextMenu::bad_argument;
		};
		let item = &mut cx.ui.windows.part_mut::<ContextMenu>(id).items[k as usize];
		item.icon = Some(icon);
		item.flags |= MenuItem::has_icon;
		ContextMenu::measure_item(cx, id, k);
		let trimmed = cx.es.sprites[icon].trimmed_height;
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		let height = scale(trimmed, menu.icon_scale_y, menu.icon_scale);
		if menu.row_height <= height {
			menu.row_height = height;
		}
		menu.dirty = 1;
		ContextMenu::ok
	}

	/// The index of the item of `item_id` (0x0061af00), or -1: the items
	/// up to the first free one.
	pub fn find(cx: &mut UiCx<'_>, id: WindowId, item_id: i32) -> i32 {
		let menu = cx.ui.windows.part::<ContextMenu>(id);
		for (k, item) in menu.items.iter().enumerate() {
			if item.id == -1 {
				break;
			}
			if item.id == item_id {
				return k as i32;
			}
		}
		-1
	}

	/// The item at `index` measured (0x0061af30): the widest text kept,
	/// with its check mark's and icon's widths before it, and its shortcut
	/// two gaps after it.
	pub fn measure_item(cx: &mut UiCx<'_>, id: WindowId, index: i32) {
		let item = cx.ui.windows.part::<ContextMenu>(id).items[index as usize].clone();
		let Some(text) = item.text else {
			return;
		};
		let mut before = 0;
		if item.flags & MenuItem::checked != 0 {
			let mark = cx.ui.check_box_images[2].expect("the check box's mark");
			before = cx.es.sprites[mark].width;
		}
		if item.flags & MenuItem::has_icon != 0 {
			let menu = cx.ui.windows.part::<ContextMenu>(id);
			let (by, over) = (menu.icon_scale_x, menu.icon_scale);
			let icon = item.icon.expect("an item with an icon has one");
			before += scale(cx.es.sprites[icon].trimmed_width, by, over);
		}
		let old = cx.ui.windows.part::<ContextMenu>(id).text_width;
		if let Some(after) = item.after_bar {
			// Measured twice where it is the widest, as the original does.
			let gap = gap_width(cx);
			let after_width = text_width(cx, &after) + before;
			let width = text_width(cx, &text) + after_width + 2 * gap;
			if old > width {
				return;
			}
			let gap = gap_width(cx);
			let text_with = text_width(cx, &text) + before;
			let width = text_width(cx, &after) + text_with + 2 * gap;
			cx.ui.windows.part_mut::<ContextMenu>(id).text_width = width;
			return;
		}
		if old > text_width(cx, &text) + before {
			return;
		}
		let width = text_width(cx, &text) + before;
		cx.ui.windows.part_mut::<ContextMenu>(id).text_width = width;
	}

	/// The text's width kept where it is the widest (0x0061b0c0): its part
	/// before '|' and after it two gaps apart; without a text, every item
	/// measured again from 0.
	pub fn measure(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) {
		menu_font(cx);
		let Some(text) = text else {
			cx.ui.windows.part_mut::<ContextMenu>(id).text_width = 0;
			for k in 0..ContextMenu::capacity {
				ContextMenu::measure_item(cx, id, k);
			}
			return;
		};
		let text = civ3_base::text::cstr::view(text);
		let width = |cx: &mut UiCx<'_>| match text.iter().position(|&b| b == b'|') {
			Some(bar) => {
				let font = cx.ui.font_14.expect("the menus' font");
				let head = DrawingFont::text_width_n(cx.es, font, text, bar as i32) as i32;
				let gap = gap_width(cx);
				head + 2 * gap + text_width(cx, &text[bar + 1..])
			}
			None => text_width(cx, text),
		};
		let old = cx.ui.windows.part::<ContextMenu>(id).text_width;
		if old > width(cx) {
			return;
		}
		let width = width(cx);
		cx.ui.windows.part_mut::<ContextMenu>(id).text_width = width;
	}

	/// The chosen item's index (0x0061b200), or -1 for none or a disabled
	/// one.
	pub fn get_chosen(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		let menu = cx.ui.windows.part::<ContextMenu>(id);
		let k = menu.chosen;
		if k == -1 || menu.items[k as usize].flags & MenuItem::submenu != 0 {
			return -1;
		}
		k
	}
}

/// (0x0061a880) The window taken off the modal windows and closed.
pub fn window_dismiss(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::end_modal(cx, id);
	window_close(cx, id);
}
