//! The art and texts the interface loads at the start, and again after a
//! scenario loads (0x0059a760 calls load_misc_sprites and
//! GameInterface::load_resources for both).

use civ3_engine::flc::Sprite;
use civ3_engine::state::EngineState;

use crate::windows::Held;

/// A `BuildingIcon` (0x40 bytes) holds both the row in the city's sprite
/// sheets and the Civilopedia image paths for each era or culture group.
/// The `#ICON_` entry in `PediaIcons.txt` can specify a row. If the entry
/// omits it, the building index supplies the row.
#[derive(Clone, Debug)]
pub struct BuildingIcon {
	/// 0x00, single, by_era or by_culture; -1 none
	pub kind: i32,
	/// 0x04, `BuildingIcon::getSpriteIndex`, shared by both city sprite sheets
	pub sprite_index: i32,
	/// 0x08, 0 for a single picture, -1 when the era or culture determines the index
	pub fixed_picture_index: i32,
	/// 0x0c, which `get_sprite` cuts and gives out
	pub sprite: Held<Sprite>,
	/// 0x38, the small pictures' paths, each operator new's or null
	pub small: Option<Vec<Option<Vec<u8>>>>,
	/// 0x3c, the large ones'
	pub large: Option<Vec<Option<Vec<u8>>>>,
}

impl BuildingIcon {
	pub const SIZE: u32 = 0x40;
	pub const SINGLE: i32 = 0;
	pub const BY_ERA: i32 = 1;
	pub const BY_CULTURE: i32 = 2;
	/// The pictures of each by_culture record: one per culture group.
	pub const CULTURES: u32 = 5;

	/// The constructor (0x0054c820): its sprite, no kind, number or names.
	pub fn new(es: &mut EngineState) -> Self {
		Self {
			kind: -1,
			sprite_index: -1,
			fixed_picture_index: -1,
			sprite: Held(es.sprites.insert(Sprite::new())),
			small: None,
			large: None,
		}
	}

	/// Its destructor (0x0054bac0): its names and their arrays freed, then
	/// its sprite. The original frees as many names as the scenario has
	/// eras now for a record by era, which may be more than it made; this
	/// frees those it made.
	pub fn destruct(self, es: &mut EngineState) {
		let sprite = self.sprite.0;
		let mut lent = std::mem::take(&mut es.sprites[sprite]);
		lent.destruct(es);
		es.sprites.remove(sprite);
	}
}
