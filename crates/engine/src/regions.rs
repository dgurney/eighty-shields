//! The engine's rectangles and hit regions, and the window handle the
//! engine keeps where the original keeps a `Window*`.

use civ3_base::{Fields, Handle, Vtable};

use crate::drawing::DrawingFontRef;
use crate::timer::EngineTimer;

pub type UiRect = civ3_jgl::rect::Rect;

/// The interface's windows, which the engine cannot name: a window of the
/// interface's window arena, whose handles the interface issues (casting
/// its own) and the engine keeps.
pub enum WindowObject {}
pub type WindowId = Handle<WindowObject>;

#[derive(Fields, Clone, Debug, Default)]
pub struct RegionEntry {
	pub vtable: Vtable,
	/// 0x04, right and bottom excluded
	pub rect: UiRect,
	/// 0x14
	pub detail: i32,
	/// 0x18
	pub id: i32,
	/// 0x1c, owned; null when none
	#[hash(skip)]
	pub tooltip: Option<Vec<u8>>,
}

#[derive(Fields, Clone, Debug, Default)]
pub struct RegionMap {
	pub vtable: Vtable,
	/// 0x04
	pub hover_id: i32,
	pub hover_detail: i32,
	/// 0x0c, the window whose tooltips it shows, set by hover
	#[hash(skip)]
	pub owner: Option<WindowId>,
	/// 0x10, the tooltips', or 0 for the default
	#[hash(skip)]
	pub font: Option<DrawingFontRef>,
	/// 0x14
	pub unused_14: u32,
	/// 0x18
	pub color: i32,
	/// 0x1c
	pub background: u32,
	/// 0x20
	#[hash(skip)]
	pub timer: EngineTimer,
	/// 0x50
	#[hash(skip)]
	pub entries: Option<Vec<RegionEntry>>,
	/// 0x54, grows by ten
	pub capacity: i32,
	/// 0x58
	pub count: i32,
	/// 0x5c, milliseconds
	pub hover_delay: u32,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(civ3_base::original_offset!(RegionEntry, "rect"), 4);
		assert_eq!(RegionEntry::LAYOUT.size, 0x20);
		assert_eq!(civ3_base::original_offset!(RegionMap, "hover_id"), 4);
		assert_eq!(civ3_base::original_offset!(RegionMap, "timer"), 0x20);
		assert_eq!(civ3_base::original_offset!(RegionMap, "entries"), 0x50);
		assert_eq!(civ3_base::original_offset!(RegionMap, "hover_delay"), 0x5c);
		assert_eq!(RegionMap::LAYOUT.size, 0x60);
	}
}
