//! The native file dialog that the Save and Load screens use where
//! conquests.ini sets WindowsFileBox. Its methods are
//! `engine::window::file_dialog`'s.

use civ3_base::{Fields, FixedString, Vtable};

/// The dialog (vtable file_dialog_vtable).
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct FileDialog {
	pub vtable: Vtable,
	/// 0x004, the file chosen, its whole path, or the one to start at
	pub file: FixedString<0x104>,
	/// 0x108, the file's name and extension, or the one to start at
	pub title: FixedString<0x104>,
	/// 0x20c, cleared by the constructor, read by nothing else
	pub unknown_20c: [u8; 0x104],
	/// 0x310, pairs of a description and its patterns, an empty string
	/// after them
	pub filter: FixedString<0x104>,
	/// 0x414, where the next pair goes, the empty string after the last: its
	/// offset in `filter`, where the original keeps a pointer into it
	pub filter_end: u32,
	/// 0x418, given to a name without one, or none
	pub extension: FixedString<4>,
	/// 0x41c, the folder to start in, or none for the current one
	pub folder: FixedString<0x104>,
}

impl Default for FileDialog {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			file: FixedString::new(),
			title: FixedString::new(),
			unknown_20c: [0; 0x104],
			filter: FixedString::new(),
			filter_end: 0,
			extension: FixedString::new(),
			folder: FixedString::new(),
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layout() {
		assert_eq!(original_offset!(FileDialog, "file"), 0x004);
		assert_eq!(original_offset!(FileDialog, "title"), 0x108);
		assert_eq!(original_offset!(FileDialog, "unknown_20c"), 0x20c);
		assert_eq!(original_offset!(FileDialog, "filter"), 0x310);
		assert_eq!(original_offset!(FileDialog, "filter_end"), 0x414);
		assert_eq!(original_offset!(FileDialog, "extension"), 0x418);
		assert_eq!(original_offset!(FileDialog, "folder"), 0x41c);
		assert_eq!(FileDialog::LAYOUT.size, 0x520);
	}
}
