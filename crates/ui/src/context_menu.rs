//! The modal right-click and drop-down menu, its items and its colours.

use civ3_base::Fields;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::{Form, ModalPoll};
use crate::windows::{ClassId, WindowClass, Windows};

/// The menus' colours (`the_context_menu_colors`, the interface's
/// `menu_look`).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ContextMenuColors {
	pub background: i32,
	pub chosen_text: i32,
	pub disabled_text: i32,
	pub shadow: i32,
	/// 0x10
	pub chosen_shadow: i32,
	pub disabled_shadow: i32,
	pub frame_light: i32,
	/// 0x1c
	pub frame_dark: i32,
}

impl ContextMenuColors {
	/// Its initial value in the image.
	pub const initial: Self = Self {
		background: 247,
		chosen_text: 255,
		disabled_text: 7,
		shadow: -1,
		chosen_shadow: -1,
		disabled_shadow: -1,
		frame_light: 7,
		frame_dark: 248,
	};
}

/// The chosen item's background and the items' text
/// (`the_context_menu_selection_colors`, the interface's `menu_colors`),
/// zero in the image.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ContextMenuSelectionColors {
	pub background: i32,
	/// 4
	pub text: i32,
}

/// A marked item's text and shadow (`the_context_menu_marked_colors`, the
/// interface's `menu_item_colors`).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ContextMenuMarkedColors {
	pub text: i32,
	/// 4
	pub shadow: i32,
}

impl ContextMenuMarkedColors {
	/// Its initial value in the image.
	pub const initial: Self = Self {
		text: 249,
		shadow: 248,
	};
}

/// The place of an item's mnemonic letter: its offset in the item's text,
/// where the original keeps a pointer into it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct KeyAt(pub u32);
civ3_base::pointer_layout!(KeyAt);

/// A menu item (0x1c bytes): its text cut at '|', with the '&' of its
/// mnemonic taken out.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MenuItem {
	/// 0x00, a string of the heap, or null for a free slot
	#[hash(skip)]
	pub text: Option<Vec<u8>>,
	/// 0x04, the text after '|' (its shortcut), a string of the heap, or
	/// null
	#[hash(skip)]
	pub after_bar: Option<Vec<u8>>,
	/// 0x08, -1 for none
	pub id: i32,
	/// 0x0c, MenuItem's flags
	pub flags: u32,
	/// 0x10, its mnemonic letter in its text, after the '&', or null
	#[hash(skip)]
	pub key: Option<KeyAt>,
	/// 0x14
	#[hash(skip)]
	pub icon: Option<SpriteRef>,
	/// 0x18, 1 draws it in menu_item_colors
	pub marked: i32,
}

impl MenuItem {
	// MenuItem::Flag
	/// shown (counted by 0x0061a220 and 0x0061a280)
	pub const used: u32 = 0x1;
	/// disabled, or a submenu (set by 0x0061a2e0)
	pub const submenu: u32 = 0x2;
	pub const separator: u32 = 0x4;
	pub const checked: u32 = 0x8;
	pub const has_icon: u32 = 0x10;
}

/// An item as its constructor (0x00619be0) and clear (0x00619bf0) leave
/// it.
impl Default for MenuItem {
	fn default() -> Self {
		Self {
			text: None,
			after_bar: None,
			id: -1,
			flags: 0,
			key: None,
			icon: None,
			marked: 0,
		}
	}
}

/// A menu's item drawing hook ((menu, chosen, rect), 0x21ac) and its
/// drawing hook ((menu), 0x21b0), which it copies from `menu_hooks`: nothing
/// sets those, so no hook can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ContextMenuItemDrawHook {}
civ3_base::pointer_layout!(ContextMenuItemDrawHook);
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ContextMenuDrawHook {}
civ3_base::pointer_layout!(ContextMenuDrawHook);

/// The menus' drawing hooks (`context_menu_draw_hooks`, the interface's
/// `menu_hooks`), which nothing sets.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ContextMenuDrawHooks {
	#[hash(skip)]
	pub item: Option<ContextMenuItemDrawHook>,
	#[hash(skip)]
	pub menu: Option<ContextMenuDrawHook>,
}

/// A menu's hook of a chosen item (0x2180, cdecl (item, menu)), by its
/// original function: the right-click menu's "More" item, which pages it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ContextMenuHook {
	context_menu_more,
}
civ3_base::pointer_layout!(ContextMenuHook);

impl ContextMenuHook {
	pub const fn address(self) -> u32 {
		match self {
			ContextMenuHook::context_menu_more => civ3_base::symbols::functions::context_menu_more,
		}
	}
}

/// The menu bar whose title opens a menu (0x2198): no caller gives one, so
/// no menu has one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ContextMenuOwner {}
civ3_base::pointer_layout!(ContextMenuOwner);

/// `civ3::ContextMenu` (vtable context_menu_vtable, 0x00671ac0; its
/// surface's context_menu_surface_vtable, 0x00671aac): the modal right-click
/// or drop-down menu (constructor 0x00619c10).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ContextMenu {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574, `from_right`
	pub style: u32,
	/// 0x0578, 0x100 of them
	#[hash(skip)]
	pub items: Vec<MenuItem>,
	/// 0x2178
	#[layout(offset = 0x2178)]
	pub unknown_2178: i32,
	/// 0x217c, the modal loop's poll, which run_at passes on
	#[hash(skip)]
	pub poll: Option<ModalPoll>,
	/// 0x2180, cdecl (item, menu)
	#[hash(skip)]
	pub hook: Option<ContextMenuHook>,
	/// 0x2184, the slots in use (separators among them)
	pub count: i32,
	/// 0x2188
	pub text_width: i32,
	/// 0x218c
	pub row_height: i32,
	/// 0x2190, the chosen item's index, or -1
	pub chosen: i32,
	/// 0x2194
	pub rows: i32,
	/// 0x2198, the menu bar whose title opened it, or null (no caller gives
	/// one)
	#[hash(skip)]
	pub owner: Option<ContextMenuOwner>,
	/// 0x219c, needs its layout
	pub dirty: u8,
	pub pad3: [u8; 3],
	/// 0x21a0
	pub icon_scale_x: i32,
	pub icon_scale_y: i32,
	pub icon_scale: i32,
	/// 0x21ac, cdecl, from menu_hooks
	#[hash(skip)]
	pub item_hook: Option<ContextMenuItemDrawHook>,
	/// 0x21b0
	#[hash(skip)]
	pub draw_hook: Option<ContextMenuDrawHook>,
}

impl ContextMenu {
	pub const size: u32 = 0x21b4;
	pub const capacity: i32 = 0x100;
	pub const from_right: u32 = 0x2;

	// ContextMenu::Error
	pub const ok: i32 = 0;
	pub const full: i32 = 1;
	pub const bad_argument: i32 = 3;
	pub const out_of_memory: i32 = 4;
	pub const no_item: i32 = 0xb;
	pub const slot_taken: i32 = 0xc;
	pub const out_of_range: i32 = 0x1b;
}

impl WindowClass for ContextMenu {
	const CLASS: ClassId = ClassId::ContextMenu;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			// The zero-filled items, which the constructor clears.
			items: (0..ContextMenu::capacity)
				.map(|_| MenuItem {
					id: 0,
					..MenuItem::default()
				})
				.collect(),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

/// The right-click menu's paging state, at the end of the right-click menu
/// and named globally at right_click_menu_scroll.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct RightClickScroll {
	pub top: i32,
	pub direction: i32,
	pub split: u8,
	pub padding: [u8; 3],
	/// 0xc
	pub last: i32,
	pub first: i32,
	pub page: i32,
	/// 0x18
	pub arrow_shown: u8,
}

impl RightClickScroll {
	pub fn reset(&mut self) {
		self.top = 0;
		self.direction = 1;
		self.split = 0;
		self.last = 0;
		self.first = 0;
		self.page = 0;
		self.arrow_shown = 1;
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(original_offset!(ContextMenuColors, "chosen_shadow"), 0x10);
		assert_eq!(original_offset!(ContextMenuColors, "frame_dark"), 0x1c);
		assert_eq!(ContextMenuColors::LAYOUT.size, 0x20);
		assert_eq!(ContextMenuSelectionColors::LAYOUT.size, 8);
		assert_eq!(ContextMenuMarkedColors::LAYOUT.size, 8);
		assert_eq!(MenuItem::LAYOUT.size, 0x1c);
		assert_eq!(original_offset!(MenuItem, "key"), 0x10);
		assert_eq!(original_offset!(ContextMenu, "style"), 0x574);
		assert_eq!(original_offset!(ContextMenu, "items"), 0x578);
		assert_eq!(original_offset!(ContextMenu, "count"), 0x2184);
		assert_eq!(original_offset!(ContextMenu, "owner"), 0x2198);
		assert_eq!(original_offset!(ContextMenu, "dirty"), 0x219c);
		assert_eq!(original_offset!(ContextMenu, "icon_scale_x"), 0x21a0);
		assert_eq!(original_offset!(ContextMenu, "item_hook"), 0x21ac);
		assert_eq!(original_offset!(ContextMenu, "draw_hook"), 0x21b0);
		assert_eq!(ContextMenu::LAYOUT.size, ContextMenu::size);
		assert_eq!(original_offset!(RightClickScroll, "last"), 0xc);
		assert_eq!(original_offset!(RightClickScroll, "arrow_shown"), 0x18);
		assert_eq!(RightClickScroll::LAYOUT.size, 0x1c);
	}
}
