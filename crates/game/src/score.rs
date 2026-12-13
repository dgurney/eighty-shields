//! The histograph's turns and the history record.

use civ3_base::{Fields, Handle, Vtable};

use crate::engine::dataio::DataIOBase;
use crate::list_classes::NodeStore;

pub type HistographItemRef = Handle<HistographItem>;

/// One turn entry in the histograph list (vtable 0x0066d4fc). Its history
/// keeps it (`Histograph::turns`), and the links are handles into them.
#[derive(Clone, Default, Fields)]
#[save(none)]
pub struct HistographItem {
	pub vtable: Vtable,
	/// 0x04
	#[hash(skip)]
	pub next: Option<HistographItemRef>,
	/// 0x08
	pub turn: i32,
	/// 0x0c, 1 for year 0
	pub year: i32,
	/// 0x10
	pub count: i32,
	/// 0x14
	#[hash(skip)]
	pub players: Option<Vec<i32>>,
	/// 0x18
	#[hash(skip)]
	pub power: Option<Vec<i32>>,
	/// 0x1c
	#[hash(skip)]
	pub scores: Option<Vec<i32>>,
	/// 0x20
	#[hash(skip)]
	pub cultures: Option<Vec<i32>>,
	/// 0x24, none unless victory points are enabled (Game::flags & 0x26000)
	#[hash(skip)]
	pub victory_points: Option<Vec<i32>>,
}

/// The game's history (its HIST record), as the key of its `DataIO`
/// slots.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheHistory;

/// The histograph and the top-5 cities' record ("HIST", 0x00b38c60).
#[derive(Default, Fields)]
pub struct Histograph {
	/// 0x00, "HIST"
	pub io: DataIOBase,
	/// 0x1c
	pub turn_count: i32,
	/// 0x20, bit per recorded player
	pub players: u32,
	/// 0x24
	#[hash(skip)]
	pub first: Option<HistographItemRef>,
	/// 0x28
	#[hash(skip)]
	pub last: Option<HistographItemRef>,
	/// 0x2c, top 5 city ids by culture, -1 for none
	pub top_cities: [i32; 5],
	/// The turns, which only the history and each other point to.
	#[hash(skip)]
	pub turns: NodeStore<HistographItem>,
}
