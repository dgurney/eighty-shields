//! jgl.dll's state shared across files and layers.

use civ3_base::Arena;

use crate::font::JglFont;
use crate::graphsy::{GrowingArray, JglSystem, JglSystemRef, Mode};
use crate::object::{ObjectList, ObjectNode};
use crate::palette::{JglPalette, PaletteHolderId};
use crate::sprite::JglSprite;
use crate::surface::JglBuffer;

/// jgl.dll's globals, each named after its original symbol, and the arenas
/// of its objects (the original's jgl heap). Zero but for the original's
/// initialized.data, as it is before the game starts; the start-up
/// constructs its members where the original does.
///
/// The exe's event sink is not kept: the pumps take it as an argument, as
/// it is the interface, which owns everything above the rules.
#[derive(Debug)]
pub struct JglState {
	/// Whether JGLFont::dummy_hdc is open (graphsy slots 0xb8 to
	/// 0xbc), where the original keeps that context, a memory DC.
	pub font_dc_open: bool,
	/// graphsy (0x10070d30)
	pub graphsy: Option<JglSystemRef>,
	pub display_modes: GrowingArray<Mode>,
	/// The engine's palette that graphsy's global palette is made of
	/// (0x10070f48), used through `PaletteHolder`.
	pub global_palette_holder: Option<PaletteHolderId>,
	/// Whether graphsy's global palette is made (0x1003d220, released by
	/// 0x1003d350), where the original keeps the Windows palette it makes
	/// of the system colours. Windows palettes change no pixel of the
	/// game's 16-bit display, so the platform makes none.
	pub global_palette_made: bool,
	/// JGLSprite::num_x, num_y, and den share a denominator for both axes.
	pub sprite_scale_numerator_x: i32,
	pub sprite_scale_numerator_y: i32,
	pub sprite_scale_denominator: i32,

	// `crate::graphsy`'s.
	/// graphsy_owned (0x10070f30)
	pub graphsy_owned: Option<JglSystemRef>,
	/// global_palette_second_holder (0x10070f4c)
	pub global_palette_second_holder: Option<PaletteHolderId>,
	// `crate::object`'s.
	/// object_list (0x10070d34)
	pub object_list: ObjectList,
	// `crate::sprite`'s.
	/// JGLSprite::footprint (0x10070d98), counted in pixels, including transparent ones.
	pub sprite_footprint: u32,

	/// The objects jgl allocates and points to.
	pub graphsy_objects: Arena<JglSystem>,
	pub surfaces: Arena<JglBuffer>,
	pub sprites: Arena<JglSprite>,
	pub palettes: Arena<JglPalette>,
	pub fonts: Arena<JglFont>,
	pub object_nodes: Arena<ObjectNode>,
}

impl Default for JglState {
	fn default() -> Self {
		Self {
			font_dc_open: false,
			graphsy: None,
			display_modes: GrowingArray::default(),
			global_palette_holder: None,
			global_palette_made: false,
			sprite_scale_numerator_x: 1,
			sprite_scale_numerator_y: 1,
			sprite_scale_denominator: 1,
			graphsy_owned: None,
			global_palette_second_holder: None,
			object_list: ObjectList::default(),
			sprite_footprint: 0,
			graphsy_objects: Arena::new(),
			surfaces: Arena::new(),
			sprites: Arena::new(),
			palettes: Arena::new(),
			fonts: Arena::new(),
			object_nodes: Arena::new(),
		}
	}
}
