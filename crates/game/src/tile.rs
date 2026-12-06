//! The objects of the lists of the colonies, airbases, radar towers and
//! outposts (and the victory locations), by the tile's `building`, as far as
//! the tile reads them. Tile queries for player 0 read the map directly;
//! other players may see remembered overlays.

use civ3_base::hash::{Hasher, Visit};
use civ3_base::layout::SavedRange;
use civ3_base::{Fields, Handle, Vtable, saved};

use crate::engine::dataio::DataIOBase;

/// A colony, airbase, radar tower, outpost or victory location: its record
/// (DataIO, 0x00) and its list item (0x1c, whose address its list holds).
/// The five classes differ only in their vtables, `io.vtable` and
/// `item_vtable`. The original's unions are their words here, which the
/// placements write whole; their narrower members are the accessors.
#[derive(Fields, Clone, Default)]
#[hash(custom)]
pub struct MapBuilding {
	/// 0x00, the DataIO base, its record
	pub io: DataIOBase,
	/// 0x1c, the list-item base, whose address its list holds
	pub item_vtable: Vtable,
	/// 0x20, its slot in its list
	#[save(at = 0x20)]
	pub id: i32,
	/// 0x24, `x` its low word
	#[save(at = 0x24)]
	pub x_word: i32,
	/// 0x28, `y` its low word
	#[save(at = 0x28)]
	pub y_word: i32,
	/// 0x2c, `owner` (a player) its low byte, a victory location's `holder`
	/// its low word (0x00538668 reads its low word, 0x0053866c sign-extends
	/// it)
	#[save(at = 0x2c)]
	pub owner_word: i32,
	/// 0x30, an airbase's: it has airlifted a unit this turn; its owner's
	/// turn clears it
	#[save(at = 0x30)]
	pub airlifted: u8,
}

pub type MapBuildingRef = Handle<MapBuilding>;

/// The record's block of a colony, an outpost, a radar tower and a victory
/// location: from its id to the owner's dword (a victory location's last
/// field, which its place sets -1).
pub const map_building_block: SavedRange = saved!(MapBuilding, "id", "owner_word");
/// An airbase's runs to the dword of `airlifted`.
pub const airbase_block: SavedRange = saved!(MapBuilding, "id", "airlifted", 4);

/// The fields in declared order, the unions' by their declared members.
impl Visit for MapBuilding {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.field("io", &self.io);
		h.field("item_vtable", &self.item_vtable);
		h.field("id", &self.id);
		h.field("x", &self.x());
		h.field("y", &self.y());
		h.field("owner", &self.owner());
		h.field("holder", &self.holder());
		h.field("airlifted", &self.airlifted);
	}
}

impl MapBuilding {
	pub fn x(&self) -> i16 {
		self.x_word as i16
	}
	pub fn set_x(&mut self, x: i16) {
		self.x_word = (self.x_word as u32 & 0xffff_0000 | u32::from(x as u16)) as i32;
	}
	pub fn y(&self) -> i16 {
		self.y_word as i16
	}
	pub fn set_y(&mut self, y: i16) {
		self.y_word = (self.y_word as u32 & 0xffff_0000 | u32::from(y as u16)) as i32;
	}
	pub fn owner(&self) -> u8 {
		self.owner_word as u8
	}
	pub fn set_owner(&mut self, owner: u8) {
		self.owner_word = (self.owner_word as u32 & 0xffff_ff00 | u32::from(owner)) as i32;
	}
	pub fn holder(&self) -> i16 {
		self.owner_word as i16
	}
	pub fn set_holder(&mut self, holder: i16) {
		self.owner_word = (self.owner_word as u32 & 0xffff_0000 | u32::from(holder as u16)) as i32;
	}
}

/// The improvements by the index has_improvement, add_improvement and
/// remove_improvement take: what is on the tile, each one's has_ method (a
/// colony is a building that is none of the other three), and the field the
/// last two are. add_improvement adds none of the river, the colony, the
/// airfield, the radar tower, the outpost and victory_location
/// (tile::Improvement).
pub mod improvement {
	pub const river: i32 = 0;
	pub const goody_hut: i32 = 1;
	pub const camp: i32 = 2;
	pub const fortress: i32 = 3;
	pub const irrigation: i32 = 4;
	pub const mine: i32 = 5;
	pub const railroad: i32 = 6;
	pub const road: i32 = 7;
	pub const pollution: i32 = 8;
	pub const feature_19: i32 = 9;
	pub const colony: i32 = 10;
	pub const airfield: i32 = 11;
	pub const radar: i32 = 12;
	pub const outpost: i32 = 13;
	pub const barricade: i32 = 14;
	pub const victory_location: i32 = 15;
	pub const unknown_24: i32 = 16;
	pub const craters: i32 = 17;
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<MapBuilding>(
			0x34,
			&[
				("io", 0x0),
				("item_vtable", 0x1c),
				("id", 0x20),
				("x_word", 0x24),
				("y_word", 0x28),
				("owner_word", 0x2c),
				("airlifted", 0x30),
			],
		);
		// The original saves x, y, owner and holder as union members; these
		// words hold them at the same offsets.
		crate::engine::check_saves::<MapBuilding>(&[
			("id", 0x20, 4),
			("x_word", 0x24, 4),
			("y_word", 0x28, 4),
			("owner_word", 0x2c, 4),
			("airlifted", 0x30, 1),
		]);
		assert_eq!(
			(map_building_block.file_first, map_building_block.size()),
			(0x20, 0x10)
		);
		assert_eq!(
			(airbase_block.file_first, airbase_block.size()),
			(0x20, 0x14)
		);
		let mut b = MapBuilding {
			owner_word: -1,
			..MapBuilding::default()
		};
		b.set_owner(3);
		assert_eq!((b.owner(), b.holder(), b.owner_word), (3, -253, -253));
	}
}
