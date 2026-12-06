//! The game's records of its players' best games (`save::hall_of_fame`):
//! the campaigns' record,.\CampaignRecord.hof, the best win of each of
//! Conquests!' nine campaigns, which the Campaigns screen shows; and the
//! high scores, HighScores.cv3, a line per game ended, which the Hall of
//! Fame shows.
//!
//! The record is an object at a fixed place of the game's state
//! (`campaign_record`), a DataIO whose records are "CMRC" and its entries'
//! "GMRC": its file is the mapped file of its records, written whole each
//! time, made at 1.1 times their size. Its entries are a std::vector of
//! 0x348-byte objects, ten or more of them, the first `count` in use.

use civ3_base::layout::SavedRange;
use civ3_base::{Fields, FixedString, saved};

use crate::engine::dataio::DataIOBase;

/// A campaign's entry, a DataIO of three blocks, "GMRC" each: +0x1c, +0x20
/// to +0x13f and +0x140 to +0x347.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct CampaignEntry {
	/// 0x000, the DataIO base, "GMRC", campaign_entry_vtable
	pub io: DataIOBase,
	/// 0x01c, its format: 1 or more where its record holds the names; 1
	/// from clear
	#[save(at = 0x1c)]
	pub version: i32,
	/// 0x020, the scenario's file name without its folder and extension
	#[save(at = 0x20)]
	pub name: FixedString<0x104>,
	/// 0x124, the scenario's GAME unknown_1b94 when it was won; 1 as create
	/// makes it
	#[save(at = 0x124)]
	pub campaign: i32,
	/// 0x128, the score won with; -1 as create makes it, for none
	#[save(at = 0x128)]
	pub score: i32,
	/// 0x12c, 0 from clear; nothing else writes it
	#[save(at = 0x12c)]
	pub unknown_12c: i32,
	/// 0x130, a RACE record's index
	#[save(at = 0x130)]
	pub civilization: i32,
	/// 0x134, a DIFF record's index
	#[save(at = 0x134)]
	pub difficulty: i32,
	/// 0x138, the kind of the win (Game+0x48)
	#[save(at = 0x138)]
	pub victory: i32,
	/// 0x13c, the RACE record's index again
	#[save(at = 0x13c)]
	pub race: i32,
	/// 0x140, its noun
	#[save(at = 0x140)]
	pub civilization_name: FixedString<0x104>,
	/// 0x244
	#[save(at = 0x244)]
	pub difficulty_name: FixedString<0x104>,
}

impl CampaignEntry {
	pub const size: u32 = 0x348;
	/// The score of an entry not won yet.
	pub const no_score: i32 = -1;
}

/// An entry's three blocks: its version, its fields from its name to its
/// race, and its two names.
pub const campaign_entry_version: SavedRange = saved!(CampaignEntry, "version", "version");
pub const campaign_entry_fields: SavedRange = saved!(CampaignEntry, "name", "race");
pub const campaign_entry_names: SavedRange =
	saved!(CampaignEntry, "civilization_name", "difficulty_name");

/// The record's std::vector<CampaignEntry>: its allocator, an empty class's
/// byte, and the block of entries: those built, whose length is the
/// original's `last`, and the entries its block has room for, the
/// original's `end` (0 without a block), which decides whether an insert
/// builds its entries in place or in a new block.
#[derive(Fields, Clone, Default, PartialEq)]
#[layout(size = 0x10)]
pub struct CampaignEntries {
	/// 0x00
	pub allocator: u8,
	/// 0x04 and 0x08
	#[hash(skip)]
	pub first: Vec<CampaignEntry>,
	/// 0x0c
	#[layout(offset = 0xc)]
	#[hash(skip)]
	pub end: u32,
}

impl CampaignEntries {
	/// The entries a record keeps at least.
	pub const least: u32 = 10;
}

/// The record, 0x34 bytes: a DataIO of two blocks, "CMRC" each, +0x1c and
/// +0x20, then its entries' records.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct CampaignRecord {
	/// 0x00, the DataIO base, "CMRC", campaign_record_vtable
	pub io: DataIOBase,
	/// 0x1c, 0 from clear
	#[save(at = 0x1c)]
	pub unknown_1c: i32,
	/// 0x20, the entries in use
	#[save(at = 0x20)]
	pub count: i32,
	/// 0x24
	pub entries: CampaignEntries,
}

impl CampaignRecord {
	/// The number of the entries' vector, as the originals inline the
	/// vector's size().
	pub fn size(&self) -> i32 {
		self.entries.first.len() as i32
	}

	pub fn entry(&self, i: i32) -> &CampaignEntry {
		&self.entries.first[i as usize]
	}
}

/// The record's two blocks, of a dword each.
pub const campaign_record_first: SavedRange = saved!(CampaignRecord, "unknown_1c", "unknown_1c");
pub const campaign_record_count: SavedRange = saved!(CampaignRecord, "count", "count");

/// The game's campaign record as a record (its CMRC records' DataIO), at
/// its place in the game's state.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheCampaignRecord;

/// An entry of the game's campaign record as a record (its GMRC records'
/// DataIO), by its place in the record's entries.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CampaignEntryAt(pub usize);

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<CampaignEntry>(
			0x348,
			&[
				("io", 0x000),
				("version", 0x01c),
				("name", 0x020),
				("campaign", 0x124),
				("score", 0x128),
				("unknown_12c", 0x12c),
				("civilization", 0x130),
				("difficulty", 0x134),
				("victory", 0x138),
				("race", 0x13c),
				("civilization_name", 0x140),
				("difficulty_name", 0x244),
			],
		);
		crate::engine::check_saves::<CampaignEntry>(&[
			("version", 0x1c, 0x4),
			("name", 0x20, 0x104),
			("campaign", 0x124, 0x4),
			("score", 0x128, 0x4),
			("unknown_12c", 0x12c, 0x4),
			("civilization", 0x130, 0x4),
			("difficulty", 0x134, 0x4),
			("victory", 0x138, 0x4),
			("race", 0x13c, 0x4),
			("civilization_name", 0x140, 0x104),
			("difficulty_name", 0x244, 0x104),
		]);
		assert_eq!(
			(
				campaign_entry_fields.file_first,
				campaign_entry_fields.size()
			),
			(0x20, 0x120)
		);
		assert_eq!(
			(campaign_entry_names.file_first, campaign_entry_names.size()),
			(0x140, 0x208)
		);
		crate::engine::check_layout::<CampaignEntries>(
			0x10,
			&[("allocator", 0x0), ("first", 0x4), ("end", 0xc)],
		);
		crate::engine::check_layout::<CampaignRecord>(
			0x34,
			&[
				("io", 0x00),
				("unknown_1c", 0x1c),
				("count", 0x20),
				("entries", 0x24),
			],
		);
		crate::engine::check_saves::<CampaignRecord>(&[
			("unknown_1c", 0x1c, 0x4),
			("count", 0x20, 0x4),
		]);
	}
}
