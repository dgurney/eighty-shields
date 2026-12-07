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
