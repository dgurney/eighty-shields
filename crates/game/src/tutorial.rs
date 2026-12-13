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
pub struct Civ3Tutorial {
	/// 0x0000, "TUTR"
	pub io: DataIOBase,
	/// 0x001c, it runs, its texts loaded (the global tutorial_on)
	#[save(at = 0x1c)]
	pub active: u8,
	/// 0x001d, set by the city screen's lessons
	#[save(at = 0x1d)]
	pub city_lessons_given: u8,
	/// 0x0020, the times each lesson was given, by its index in
	/// tutorial_keys (Civ3Tutorial's lessons)
	#[save(at = 0x20)]
	pub given: [i32; 22],
	/// 0x2784, operator new's blocks of the four texts, or none
	#[layout(offset = 0x2784)]
	#[hash(skip)]
	pub texts: [Option<Vec<u8>>; 4],
}

impl Civ3Tutorial {
	// The lessons, by their keys' order in tutorial_keys (text\tutorial.txt's
	// TUT_ entries): the first message, the five of a good city site, the
	// first move, irrigation, mines, roads, a strategic resource, a
	// strategic luxury, connecting cities, the first military unit, one
	// city, civil disorder, ships, air units, and the city screen's four.
	pub const FIRST_MESSAGE: i32 = 0;
	pub const GOOD_CITY_SITE: i32 = 1;
	pub const FIRST_MOVE: i32 = 6;
	pub const IRRIGATE: i32 = 7;
	pub const MINE: i32 = 8;
	pub const ROAD: i32 = 9;
	pub const STRATEGIC_RESOURCE: i32 = 10;
	pub const STRATEGIC_LUXURY: i32 = 11;
	pub const CONNECT_CITIES: i32 = 12;
	pub const FIRST_MILITARY_UNIT: i32 = 13;
	pub const ONE_CITY: i32 = 14;
	pub const CIVIL_DISORDER: i32 = 15;
	pub const SHIP: i32 = 16;
	pub const AIR_UNIT: i32 = 17;
	pub const FIRST_CITY_MANAGEMENT: i32 = 18;
	pub const PRODUCTION_BUTTON: i32 = 19;
	pub const SHIELDS: i32 = 20;
	pub const CITIZENS: i32 = 21;
}

pub const TUTORIAL_BLOCK: SavedRange = saved!(Civ3Tutorial, "active", "given");
