//! The art and texts the interface loads at the start, and again after a
//! scenario loads (0x0059a760 calls interface_load_art and
//! MainGui::load_art for both).

use civ3_engine::flc::Sprite;
use civ3_engine::state::EngineState;

use crate::windows::Held;

/// A building's art (0x40 bytes, by its index in improvement_art), as its
/// entry #ICON_<key> of Text\PediaIcons.txt gives it: its kind, a number
/// [what for: not known; the entry's own, or the building's index where it
/// has none], the sprite the city screen loads into, and the paths of its
/// large and small pictures, one of each for a single one, by era for one
/// per era and by culture group for one per culture group. A record no entry
/// has, or whose entry is of none of the kinds, keeps the constructor's -1s
/// and no names.
#[derive(Clone, Debug)]
pub struct ImprovementArt {
	/// 0x00, single, by_era or by_culture; -1 none
	pub kind: i32,
	/// 0x04
	pub number: i32,
	/// 0x08, -1; 0 for a single picture [what: not known]
	pub unknown_08: i32,
	/// 0x0c, which `load_icon` cuts and gives out
	pub sprite: Held<Sprite>,
	/// 0x38, the small pictures' paths, each operator new's or null
	pub small: Option<Vec<Option<Vec<u8>>>>,
	/// 0x3c, the large ones'
	pub large: Option<Vec<Option<Vec<u8>>>>,
}

impl ImprovementArt {
	pub const size: u32 = 0x40;
	pub const single: i32 = 0;
	pub const by_era: i32 = 1;
	pub const by_culture: i32 = 2;
	/// The pictures of each by_culture record: one per culture group.
	pub const cultures: u32 = 5;

	/// The constructor (0x0054c820): its sprite, no kind, number or names.
	pub fn new(es: &mut EngineState) -> Self {
		Self {
			kind: -1,
			number: -1,
			unknown_08: -1,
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
