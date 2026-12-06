//! The tutorial, a static object whose DataIO record (TUTR) a saved game
//! holds after the history's, and four texts of text\tutorial.txt that it
//! loads while it runs (tutorial_load, 0x005b0b50). The original object
//! also holds, from 0x78 to 0x2784, its lessons' popup and what the city
//! screen's lessons point at, which neither the save nor the value hash
//! reads: the interface keeps them.

use civ3_base::layout::SavedRange;
use civ3_base::{Fields, saved};

use crate::engine::dataio::DataIOBase;

/// The game's tutorial (its TUTR record), as the key of its `DataIO`
/// slots.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheTutorial;

#[derive(Clone, Default, Fields)]
pub struct Tutorial {
	/// 0x0000, "TUTR"
	pub io: DataIOBase,
	/// 0x001c, it runs, its texts loaded (the global tutorial_on)
	#[save(at = 0x1c)]
	pub on: u8,
	/// 0x001d, set by the city screen's lessons
	#[save(at = 0x1d)]
	pub city_lessons_given: u8,
	/// 0x0020, the times each lesson was given, by its index in
	/// tutorial_keys (Tutorial's lessons)
	#[save(at = 0x20)]
	pub given: [i32; 22],
	/// 0x2784, operator new's blocks of the four texts, or none
	#[layout(offset = 0x2784)]
	#[hash(skip)]
	pub texts: [Option<Vec<u8>>; 4],
}

impl Tutorial {
	// The lessons, by their keys' order in tutorial_keys (text\tutorial.txt's
	// TUT_ entries): the first message, the five of a good city site, the
	// first move, irrigation, mines, roads, a strategic resource, a
	// strategic luxury, connecting cities, the first military unit, one
	// city, civil disorder, ships, air units, and the city screen's four.
	pub const first_message: i32 = 0;
	pub const good_city_site: i32 = 1;
	pub const first_move: i32 = 6;
	pub const irrigate: i32 = 7;
	pub const mine: i32 = 8;
	pub const road: i32 = 9;
	pub const strategic_resource: i32 = 10;
	pub const strategic_luxury: i32 = 11;
	pub const connect_cities: i32 = 12;
	pub const first_military_unit: i32 = 13;
	pub const one_city: i32 = 14;
	pub const civil_disorder: i32 = 15;
	pub const ship: i32 = 16;
	pub const air_unit: i32 = 17;
	pub const first_city_management: i32 = 18;
	pub const production_button: i32 = 19;
	pub const shields: i32 = 20;
	pub const citizens: i32 = 21;
}

pub const tutorial_block: SavedRange = saved!(Tutorial, "on", "given");
