//! The list part's defaults. The image provides the initial values for
//! one block, and the start-up sets the other.

use civ3_base::Fields;
use civ3_engine::drawing::DrawingFontRef;

/// `civ3::ListPartImageDefaults` (list_image_defaults), 0x48 bytes of the
/// image's data.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ListPartImageDefaults {
	/// 0x00
	pub width: i32,
	pub gap: u32,
	pub column_count: u32,
	pub most_column_rows: u32,
	/// 0x10
	pub background: u32,
	/// 0x14
	pub colors: [i32; 3],
	pub shadows: [i32; 3],
	pub dx: [i32; 3],
	/// 0x38
	pub dy: [i32; 3],
	/// 0x44
	pub flags: u32,
}

impl Default for ListPartImageDefaults {
	/// The image's initial values.
	fn default() -> Self {
		Self {
			width: 320,
			gap: 6,
			column_count: 1,
			most_column_rows: 18,
			background: 255,
			colors: [0, -1, -1],
			shadows: [-1, -1, -1],
			dx: [1, 1, 1],
			dy: [1, 1, 1],
			flags: 3,
		}
	}
}

/// `civ3::ListPartLiveDefaults` (list_live_defaults), 0x28 bytes of the
/// uninitialised data: the fonts among them are list_font_defaults.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ListPartLiveDefaults {
	/// 0x00
	pub height: i32,
	pub text_indent: i32,
	/// 0x08
	pub margin: u32,
	/// 0x0c, list_font_defaults
	#[hash(skip)]
	pub fonts: [Option<DrawingFontRef>; 3],
	pub frame_colors: [u32; 2],
	pub unknown_b8: u32,
	pub focus_color: i32,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(ListPartImageDefaults::LAYOUT.size, 0x48);
		assert_eq!(original_offset!(ListPartImageDefaults, "background"), 0x10);
		assert_eq!(original_offset!(ListPartImageDefaults, "colors"), 0x14);
		assert_eq!(original_offset!(ListPartImageDefaults, "dy"), 0x38);
		assert_eq!(original_offset!(ListPartImageDefaults, "flags"), 0x44);
		assert_eq!(ListPartLiveDefaults::LAYOUT.size, 0x28);
		assert_eq!(original_offset!(ListPartLiveDefaults, "fonts"), 0x0c);
	}
}
