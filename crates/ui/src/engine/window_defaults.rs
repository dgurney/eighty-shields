//! The drawing defaults copied when a window is constructed or reset.

use civ3_base::Fields;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::SpriteRef;

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct WindowResourceDefaults {
	#[hash(skip)]
	pub background_sprite: Option<SpriteRef>,
	#[hash(skip)]
	pub title_font: Option<DrawingFontRef>,
	pub title_color: u32,
	pub frame_dark: u32,
}

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct WindowFrameDefaults {
	pub background_color: u32,
	/// 0x04
	pub title_height: i32,
	/// 0x08
	pub title_colors: [i32; 3],
	/// 0x14
	pub border: i32,
	/// 0x18
	pub bottom_border: i32,
	/// 0x1c
	pub frame_light: u32,
	/// 0x20
	pub margin: i32,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(original_offset!(WindowResourceDefaults, "title_font"), 4);
		assert_eq!(original_offset!(WindowResourceDefaults, "frame_dark"), 12);
		assert_eq!(WindowResourceDefaults::LAYOUT.size, 16);
		assert_eq!(original_offset!(WindowFrameDefaults, "title_height"), 4);
		assert_eq!(original_offset!(WindowFrameDefaults, "title_colors"), 8);
		assert_eq!(original_offset!(WindowFrameDefaults, "border"), 0x14);
		assert_eq!(original_offset!(WindowFrameDefaults, "bottom_border"), 0x18);
		assert_eq!(original_offset!(WindowFrameDefaults, "frame_light"), 0x1c);
		assert_eq!(original_offset!(WindowFrameDefaults, "margin"), 0x20);
		assert_eq!(WindowFrameDefaults::LAYOUT.size, 0x24);
	}
}
