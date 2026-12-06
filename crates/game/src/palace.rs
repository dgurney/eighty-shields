//! The players' palaces (PALV records).

use civ3_base::layout::SavedRange;
use civ3_base::{Fields, saved};

use crate::engine::dataio::DataIOBase;

/// A palace's PALV record by its index in the game's palaces, as the key
/// of its `DataIO` slots.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PalaceAt(pub i32);

#[derive(Clone, Default, Fields)]
pub struct Palace {
	/// 0x00, "PALV"
	pub io: DataIOBase,
	/// 0x1c, bit per achievement earned (0x0057ccd0)
	#[save(at = 0x1c)]
	pub achievements: u32,
	/// 0x20, built style per slot, -1 if empty
	#[save(at = 0x20)]
	pub parts: [i32; 32],
	/// 0xa0, total levels offered at last prompt (0x0057cd10)
	#[save(at = 0xa0)]
	pub levels_offered: i32,
	/// 0xa4
	#[save(at = 0xa4)]
	pub levels_built: i32,
	/// 0xa8, bit per built slot
	#[save(at = 0xa8)]
	pub built: u32,
	/// 0xac, earned but unbuilt (max 32 total)
	#[save(at = 0xac)]
	pub levels_to_build: i32,
}

impl Palace {
	pub const count: u32 = 32;
}

pub const palace_block: SavedRange = saved!(Palace, "achievements", "levels_to_build");
