//! The players' scan for an enemy near a tile (Leader::ai_check_for_enemy,
//! 0x00449810, `combat::enemy_scan`), and the memo of its work that one path
//! search keeps.

/// How the path search's memos run (CIV3R_SCAN_MEMO=off|check|on): off runs
/// the full computations directly, check runs both and traps on any
/// disagreement (default in deterministic mode), and on trusts the memos
/// (default in real time).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MemoMode {
	Off,
	Check,
	On,
}

/// What the scans of one path search have learnt, by tile index: host
/// state, never part of the game, hashed or saved. Each entry is valid only
/// under the generation it was written in, so a new search starts in O(1).
///
/// A scan is a pure function of the game, and a path search changes nothing
/// it reads, so a search may answer a scan it has made before from memory
/// and look at each tile only once:
/// - The scan reads the tiles' explored, visible, recon, landmass, unit,
///   city, building and overlay (camp) fields, the tile units' list, the unit
///   list and the units' type, owner, container, position and charmed
///   (through attack_strength, defence_strength, has_ability, is_visible_to
///   and count_units_at), the scenario's unit types, the game setup's
///   alliances, the player's id, at_war and contact, the game's
///   human_players, and the map's size and wrap flags.
/// - Between the guard's start and end, compute_path (0x00580540) writes
///   only its steps and frontier (the trade net's arrays, which the scan
///   never reads), the trade net's count, and with roads_only the tiles'
///   connected_city (where no scan runs: movement_cost returns before it);
///   the unit's path, which it writes after its loop, is outside the guard.
///   movement_cost (0x0057f360) and all it calls only read, and draw no
///   random numbers; the scans themselves write only their `found`.
/// - The game runs on one thread, so one memo is installed at a time.
///
/// In deterministic mode the memo is checked, not trusted: every scan is
/// also made in full and the two must agree. CIV3R_SCAN_MEMO=off, check or
/// on overrides that.
pub struct EnemyScanMemo {
	pub key: Key,
	pub generation: u32,
	/// `tiles` of them.
	pub entries: Box<[Entry]>,
	/// The summary of its blocks of tiles that the scans keep beside it
	/// (`crate::combat::enemy_scan`'s BlockIndex, one for each memo).
	pub blocks: BlockIndex,
	/// neighbor_offset's offsets of the tiles a scan looks at, below the
	/// widest reach any scan asks for, filled by the function itself on the
	/// memo's first scan (`crate::combat::enemy_scan`'s table).
	pub offsets: Option<Box<[Offset; TABLED_OFFSETS as usize]>>,
}

/// What the remembered answers depend on: the centre's on all of it, a
/// tile's verdict on the player and the flags, a landmass on none. A scan
/// under another key starts a new generation.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Key {
	/// The scanning player, by index, where the original kept its address.
	pub player: Option<i32>,
	pub flags: u32,
	pub neighbours: i32,
}

/// A tile's verdict (EnemyScanMemo::Verdict).
pub mod verdict {
	pub const NO: u8 = 0;
	pub const YES: u8 = 1;
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Entry {
	// As a centre: the scan's return word and its `found`.
	pub centre_generation: u32,
	pub centre_place: u32,
	pub word: u32,
	pub found: i32,
	// As a neighbour: whether its enemy is one the scan takes.
	pub verdict_generation: u32,
	pub verdict_place: u32,
	/// Its landmass, as landmass gives it.
	pub landmass_generation: u32,
	pub landmass: i16,
	pub verdict: u8,
}

impl EnemyScanMemo {
	pub const TILES: u32 = 0x10000;

	/// A memo of generation 0, which knows nothing, under no player.
	pub fn new() -> Self {
		EnemyScanMemo {
			key: Key::default(),
			generation: 0,
			entries: vec![Entry::default(); EnemyScanMemo::TILES as usize].into_boxed_slice(),
			blocks: BlockIndex::default(),
			offsets: None,
		}
	}
}

impl Default for EnemyScanMemo {
	fn default() -> Self {
		EnemyScanMemo::new()
	}
}

/// The widest reach a scan asks for (0x51), below which the memo keeps
/// neighbor_offset's offsets.
pub const TABLED_OFFSETS: i32 = 0x51;

/// An offset of neighbor_offset's.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Offset {
	pub dx: i32,
	pub dy: i32,
}

/// A summary of an 8x8 block of tiles, in the staggered grid's
/// (x >> 1, y) coordinates: whether any of its tiles' verdicts is yes, and
/// if so on which landmass.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Block {
	pub generation: u32,
	pub enemy_landmass: i16,
	/// 0: no enemy, 1: enemies on enemy_landmass only, 2: on several
	/// landmasses.
	pub state: u8,
}

/// The lazy summary of the memo's blocks (`crate::combat::enemy_scan`'s
/// BlockIndex): made only once a search misses several centres, so a short
/// search pays nothing while a wide one skips the walk of a centre's 48
/// neighbours where no block around it holds an enemy the scan takes on the
/// centre's landmass.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct BlockIndex {
	pub centre_misses: u32,
	pub half_width: i32,
	pub height: i32,
	pub columns: i32,
	pub rows: i32,
	pub blocks: Vec<Block>,
}

/// A memo installed for a search, which keeps the one before it and puts
/// it back at its end, so that a search inside another has its own; none
/// where the memo is off (EnemyScanMemo::Scope).
pub struct Scope {
	pub previous: Option<Box<EnemyScanMemo>>,
}
