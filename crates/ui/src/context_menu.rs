//! The modal right-click and drop-down menu, its items and its colours.

use civ3_base::Fields;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::{GraphicWindow, ModalPoll};
use crate::windows::{ClassId, WindowClass, Windows};

/// The menus' colours (`the_context_menu_colors`, the interface's
/// `menu_look`).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PullDownColors {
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

impl PullDownColors {
	/// Its initial value in the image.
	pub const INITIAL: Self = Self {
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
pub struct PullDownSelectionColors {
	pub background: i32,
	/// 4
	pub text: i32,
}

/// A marked item's text and shadow (`the_context_menu_marked_colors`, the
/// interface's `menu_item_colors`).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PullDownMarkedColors {
	pub text: i32,
	/// 4
	pub shadow: i32,
}

impl PullDownMarkedColors {
	/// Its initial value in the image.
	pub const INITIAL: Self = Self {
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
	pub const USED: u32 = 0x1;
	/// disabled, or a submenu (set by 0x0061a2e0)
	pub const SUBMENU: u32 = 0x2;
	pub const SEPARATOR: u32 = 0x4;
	pub const CHECKED: u32 = 0x8;
	pub const HAS_ICON: u32 = 0x10;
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
pub enum PullDownItemDrawHook {}
civ3_base::pointer_layout!(PullDownItemDrawHook);
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PullDownDrawHook {}
civ3_base::pointer_layout!(PullDownDrawHook);

/// The menus' drawing hooks (`context_menu_draw_hooks`, the interface's
/// `menu_hooks`), which nothing sets.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PullDownDrawHooks {
	#[hash(skip)]
	pub item: Option<PullDownItemDrawHook>,
	#[hash(skip)]
	pub menu: Option<PullDownDrawHook>,
}

/// A menu's hook of a chosen item (0x2180, cdecl (item, menu)), by its
/// original function: the right-click menu's "More" item, which pages it.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PullDownHook {
	PullDownMore,
}
civ3_base::pointer_layout!(PullDownHook);

impl PullDownHook {
	pub const fn address(self) -> u32 {
		match self {
			PullDownHook::PullDownMore => civ3_base::symbols::functions::PULLDOWN_SPECIAL_CALLBACK,
		}
	}
}

/// The menu bar whose title opens a menu (0x2198): no caller gives one, so
/// no menu has one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PullDownOwner {}
civ3_base::pointer_layout!(PullDownOwner);

/// `PullDown` (vtable pull_down_vtable, 0x00671ac0; its
/// surface's pull_down_surface_vtable, 0x00671aac): the modal right-click
/// or drop-down menu (constructor 0x00619c10).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct PullDown {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574, `FROM_RIGHT`
	pub style: u32,
	/// 0x0578, 0x100 of them
	#[hash(skip)]
	pub items: Vec<MenuItem>,
	/// 0x2178, just past the 256 items. PullDown::delete_all and close
	/// clear this word separately from the item and row counts.
	#[layout(offset = 0x2178)]
	pub reserved: i32,
	/// 0x217c, the modal loop's poll, which show passes on
	#[hash(skip)]
	pub poll: Option<ModalPoll>,
	/// 0x2180, cdecl (item, menu)
	#[hash(skip)]
	pub hook: Option<PullDownHook>,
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
	pub owner: Option<PullDownOwner>,
	/// 0x219c, needs its layout
	pub dirty: u8,
	pub pad3: [u8; 3],
	/// 0x21a0
	pub icon_scale_x: i32,
	pub icon_scale_y: i32,
	pub icon_scale: i32,
	/// 0x21ac, cdecl, from menu_hooks
	#[hash(skip)]
	pub item_hook: Option<PullDownItemDrawHook>,
	/// 0x21b0
	#[hash(skip)]
	pub draw_hook: Option<PullDownDrawHook>,
}

impl PullDown {
	pub const SIZE: u32 = 0x21b4;
	pub const CAPACITY: i32 = 0x100;
	pub const FROM_RIGHT: u32 = 0x2;

	// PullDown::Error
	pub const OK: i32 = 0;
	pub const FULL: i32 = 1;
	pub const BAD_ARGUMENT: i32 = 3;
	pub const OUT_OF_MEMORY: i32 = 4;
	pub const NO_ITEM: i32 = 0xb;
	pub const SLOT_TAKEN: i32 = 0xc;
	pub const OUT_OF_RANGE: i32 = 0x1b;
}

impl WindowClass for PullDown {
	const CLASS: ClassId = ClassId::PullDown;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
			// The zero-filled items, which the constructor clears.
			items: (0..PullDown::CAPACITY)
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
		*self = Self {
			direction: 1,
			arrow_shown: 1,
			..Self::default()
		};
	}
}
