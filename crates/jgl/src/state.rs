//! jgl.dll's state shared across files and layers.

use civ3_base::Arena;

use crate::font::Font;
use crate::graphsy::{Graphsy, GraphsyRef, GrowingArray, Mode};
use crate::object::{ObjectList, ObjectNode};
use crate::palette::{Palette, PaletteHolderId};
use crate::sprite::Sprite;
use crate::surface::Surface;

/// The callback a WM_COPYDATA would have been given to, which graphsy's
/// destructor clears and nothing sets: no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CopyDataCallback {}

/// jgl.dll's globals, each named after its original symbol, and the arenas
/// of its objects (the original's jgl heap). Zero but for the original's
/// initialized.data, as it is before the game starts; the start-up
/// constructs its members where the original does.
///
/// The exe's event sink is not kept: the pumps take it as an argument, as
/// it is the interface, which owns everything above the rules.
#[derive(Debug)]
pub struct JglState {
	/// 1 while the fonts' measuring context is open (graphsy slots 0xb8 to
	/// 0xbc), where the original keeps that context, a memory DC.
	pub fonts_measuring: u32,
	/// graphsy (0x10070d30)
	pub graphsy: Option<GraphsyRef>,
	pub display_modes: GrowingArray<Mode>,
	/// The engine's palette that graphsy's global palette is made of
	/// (0x10070f48), used through `PaletteHolder`.
	pub global_palette_holder: Option<PaletteHolderId>,
	/// 1 while graphsy's global palette is made (0x1003d220, released by
	/// 0x1003d350), where the original keeps the Windows palette it makes
	/// of the system colours. Windows palettes change no pixel of the
	/// game's 16-bit display, so the platform makes none.
	pub global_palette_made: u32,
	pub sprite_scale_x: i32,
	pub sprite_scale_y: i32,
	pub sprite_scale_unit: i32,

	// `crate::graphsy`'s.
	/// graphsy_owned (0x10070f30)
	pub graphsy_owned: Option<GraphsyRef>,
	/// global_palette_second_holder (0x10070f4c)
	pub global_palette_second_holder: Option<PaletteHolderId>,
	/// copy_data_callback (0x10070f38)
	pub copy_data_callback: Option<CopyDataCallback>,
	// `crate::object`'s.
	/// object_list (0x10070d34)
	pub object_list: ObjectList,
	// `crate::sprite`'s.
	/// sprite_pixels (0x10070d98)
	pub sprite_pixels: u32,
	// `crate::palette`'s.
	/// entry_rgb (0x10070f40): the triple palette slot 0x20 returns.
	pub entry_rgb: [u8; 3],

	/// The objects jgl allocates and points to.
	pub graphsy_objects: Arena<Graphsy>,
	pub surfaces: Arena<Surface>,
	pub sprites: Arena<Sprite>,
	pub palettes: Arena<Palette>,
	pub fonts: Arena<Font>,
	pub object_nodes: Arena<ObjectNode>,
}

impl Default for JglState {
	fn default() -> Self {
		Self {
			fonts_measuring: 0,
			graphsy: None,
			display_modes: GrowingArray::default(),
			global_palette_holder: None,
			global_palette_made: 0,
			sprite_scale_x: 1,
			sprite_scale_y: 1,
			sprite_scale_unit: 1,
			graphsy_owned: None,
			global_palette_second_holder: None,
			copy_data_callback: None,
			object_list: ObjectList::default(),
			sprite_pixels: 0,
			entry_rgb: [0; 3],
			graphsy_objects: Arena::new(),
			surfaces: Arena::new(),
			sprites: Arena::new(),
			palettes: Arena::new(),
			fonts: Arena::new(),
			object_nodes: Arena::new(),
		}
	}
}

#[cfg(test)]
mod tests {
	#[test]
	fn initial_scale() {
		let jgl = super::JglState::default();
		assert_eq!(
			(
				jgl.sprite_scale_x,
				jgl.sprite_scale_y,
				jgl.sprite_scale_unit
			),
			(1, 1, 1)
		);
	}
}
