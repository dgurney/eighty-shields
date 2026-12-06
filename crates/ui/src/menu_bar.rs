//! The menu bar, whose titles open context menus that pass their choice
//! back, as far as its methods read it.
//!
//! No menu bar is ever made (no context menu is given one as its owner), but
//! its methods are the original's: a bar is an entry of the interface's
//! arena of menu bars (`InterfaceState::menu_bars`), which stays empty, and
//! a pointer to one is its handle.

use civ3_base::Handle;
use civ3_engine::regions::{RegionMap, WindowId};

use crate::engine::form::Form;
use crate::windows::Embedded;

/// A menu bar's callback of its choice (cdecl (id)): no bar is made, so no
/// callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MenuBarChosen {}
civ3_base::pointer_layout!(MenuBarChosen);

/// `civ3::ui::MenuBarEntry`: a title's menu.
#[derive(Clone, Debug, Default)]
pub struct MenuBarEntry {
	pub menu: Option<WindowId>,
	pub other: [u8; 0x10],
}

/// `civ3::ui::MenuBar`, as far as its methods read it.
#[derive(Clone, Debug)]
pub struct MenuBar {
	pub form: Embedded<Form>,
	pub chosen: Option<MenuBarChosen>,
	pub before_open: [u8; 0xc],
	pub open_menu: i32,
	/// `MenuBar` flags
	pub flags: u8,
	pub before_titles: [u8; 3],
	pub titles: RegionMap,
	pub before_entries: [u8; 0x10],
	/// Its titles' menus, by the titles' ids.
	pub entries: Vec<MenuBarEntry>,
}

impl MenuBar {
	pub const holds_menu: u8 = 0x1;
	pub const stays_open: u8 = 0x4;
}

/// A menu bar: its handle in the interface's arena of them.
pub type MenuBarRef = Handle<MenuBar>;
