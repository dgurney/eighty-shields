//! The players' scan for an enemy near a tile, which the path search's
//! movement cost calls for every tile it explores, and the memo of its work
//! that one path search keeps.

use std::sync::OnceLock;

use civ3_core::log::{Level, log};

use crate::enemy_scan::{
	Block, BlockIndex, EnemyScanMemo, Entry, Key, MemoMode, Offset, Scope, TABLED_OFFSETS, verdict,
};
use crate::map::map::neighbor_offset;
use crate::map::occupancy::{
	building_owner_at, city_owner_at, combat_occupier_at, count_units_at, occupier_at,
};
use crate::map::{Civ3World, TileRef, wrap_coord};
use crate::player::Leader;
use crate::state::GameState;

const ANY: i32 = -1;
const BARBARIANS: u32 = 0;

/// The tile at (x, y), as tile_at computes its index: the original inlines
/// it.
fn tile(gs: &GameState, x: u32, y: u32) -> TileRef {
	let map = &gs.scenario.map;
	let index = ((map.width >> 1) as u32 * y + ((x & 0xFFFF) >> 1)) & 0xFFFF;
	map.tile(gs, index as i32)
}

fn landmass(gs: &GameState, tile: TileRef) -> i16 {
	gs.tiles[tile].continent()
}

fn has_camp(gs: &GameState, tile: TileRef, player: u32) -> bool {
	gs.tiles[tile].has_barbarian_camp(player)
}

/// What a scan holds still: its arguments but the centre, and what it reads
/// of the map, the player and the game. The original reads the map's size
/// and the player's id, bit and humanity each round; nothing in its loop
/// writes them.
struct Scan {
	player: i32,
	by_sight: bool,
	at_war_only: bool,
	at_peace_only: bool,
	with_barbarians: bool,
	camps_need_units: bool,
	width: i32,
	height: i32,
	wraps_x: bool,
	wraps_y: bool,
	id: u32,
	bit: u32,
	human: bool,
}

fn scan_of(
	gs: &GameState,
	player: i32,
	by_sight: bool,
	at_war_only: bool,
	at_peace_only: bool,
	with_barbarians: bool,
	camps_need_units: bool,
) -> Scan {
	let map = &gs.scenario.map;
	let id = gs.players[player as usize].id as u32;
	let bit = 1u32 << (id & 31);
	let human = gs.game.human_players & bit != 0;
	Scan {
		player,
		by_sight,
		at_war_only,
		at_peace_only,
		with_barbarians,
		camps_need_units,
		width: map.width,
		height: map.height,
		wraps_x: map.wrap_flags & Civ3World::WRAPS_X != 0,
		wraps_y: map.wrap_flags & Civ3World::WRAPS_Y != 0,
		id,
		bit,
		human,
	}
}

/// Whether the tile at (nx, ny), on the map and on the centre's landmass,
/// holds an enemy the scan takes: the loop's body after its landmass test,
/// which depends on nothing of the centre.
fn verdict_of(gs: &mut GameState, scan: &Scan, nx: u32, ny: u32, tile_ref: TileRef) -> bool {
	let (id, bit) = (scan.id, scan.bit);
	let tile = &gs.tiles[tile_ref];
	if scan.human && tile.explored & bit == 0 {
		return false;
	}
	let mut in_sight = !scan.human;
	let (x_at, y_at) = (nx as i32, ny as i32);
	if scan.human {
		in_sight = (tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon)
			& bit
			!= 0;
	}
	let mut owner;
	if in_sight {
		let player = id as i32;
		owner = if scan.by_sight {
			combat_occupier_at(gs, x_at, y_at, player, true)
		} else {
			occupier_at(gs, x_at, y_at, player, true)
		} as u32;
		if owner == 0xFFFFFFFF {
			return false;
		}
	} else {
		owner = city_owner_at(gs, x_at, y_at) as u32;
		if owner == 0xFFFFFFFF {
			owner = building_owner_at(gs, x_at, y_at) as u32;
		}
		if owner == 0xFFFFFFFF {
			if !has_camp(gs, tile_ref, id) {
				return false;
			}
			owner = BARBARIANS;
		}
	}
	if owner == id {
		return false;
	}
	let at_war = &gs.players[scan.player as usize].at_war;
	if scan.at_war_only && at_war[owner as i32 as usize] == 0 {
		return false;
	}
	if scan.at_peace_only && at_war[owner as i32 as usize] != 0 {
		return false;
	}
	if !scan.with_barbarians && owner == BARBARIANS {
		return false;
	}
	if scan.camps_need_units
		&& owner == BARBARIANS
		&& has_camp(gs, tile_ref, BARBARIANS)
		&& count_units_at(gs, x_at, y_at, BARBARIANS, ANY, ANY, ANY) <= 1
	{
		return false;
	}
	true
}

fn verdict_at(gs: &mut GameState, scan: &Scan, nx: u32, ny: u32) -> bool {
	let t = tile(gs, nx, ny);
	verdict_of(gs, scan, nx, ny, t)
}

/// The scan as the original makes it: the first `neighbours` tiles around
/// (x, y) on its landmass, in neighbor_offset's order, up to the first whose
/// verdict is yes. 1 if it finds one (its number in `found`), else the
/// loop's counter with its low byte cleared (1 if the loop never ran, so
/// 0).
fn scan_in_full(
	gs: &mut GameState,
	scan: &Scan,
	x: u32,
	y: u32,
	neighbours: i32,
	mut found: Option<&mut i32>,
) -> u32 {
	if let Some(f) = found.as_deref_mut() {
		*f = 0;
	}
	let home = landmass(gs, tile(gs, x, y));
	let mut i = 1;
	while i < neighbours {
		let (dx, dy) = neighbor_offset(i);
		let map = &gs.scenario.map;
		let nx = map.wrap_x(x.wrapping_add(dx as u32) as i32) as u32;
		let ny = map.wrap_y(y.wrapping_add(dy as u32) as i32) as u32;
		let on_map = (nx as i32) >= 0
			&& (nx as i32) < map.width
			&& (ny as i32) >= 0
			&& (ny as i32) < map.height;
		if on_map && landmass(gs, tile(gs, nx, ny)) == home && verdict_at(gs, scan, nx, ny) {
			if let Some(f) = found {
				*f = i;
			}
			return 1;
		}
		i += 1;
	}
	i as u32 & 0xFFFFFF00
}

fn key_flags(scan: &Scan) -> u32 {
	u32::from(scan.by_sight)
		| u32::from(scan.at_war_only) << 1
		| u32::from(scan.at_peace_only) << 2
		| u32::from(scan.with_barbarians) << 3
		| u32::from(scan.camps_need_units) << 4
}

impl BlockIndex {
	fn on_restart(&mut self, generation: u32) {
		self.centre_misses = 0;
		if generation == 1 {
			for b in &mut self.blocks {
				b.generation = 0;
			}
		}
	}

	fn ensure_size(&mut self, half_width: i32, height: i32) {
		if self.half_width != half_width || self.height != height {
			self.half_width = half_width;
			self.height = height;
			self.columns = (half_width + 7) >> 3;
			self.rows = (height + 7) >> 3;
			self.blocks = vec![Block::default(); self.columns as usize * self.rows as usize];
		}
	}
}

fn restart_memo(memo: &mut EnemyScanMemo, k: Key) {
	memo.restart(k);
	let generation = memo.generation;
	memo.blocks.on_restart(generation);
}

/// The blocks a span of one axis covers: one run, or two where it wraps
/// round the map's edge.
#[derive(Clone, Copy, Default)]
struct Span {
	lo: [i32; 2],
	hi: [i32; 2],
	count: usize,
}

fn axis_blocks(lo: i32, hi: i32, limit: i32, wraps: bool) -> Span {
	let mut out = Span::default();
	if lo < 0 {
		if wraps {
			out.lo[0] = (lo + limit) >> 3;
			out.hi[0] = (limit - 1) >> 3;
			out.lo[1] = 0;
			out.hi[1] = hi >> 3;
			out.count = 2;
		} else {
			out.lo[0] = 0;
			out.hi[0] = hi.min(limit - 1) >> 3;
			out.count = 1;
		}
	} else if hi >= limit {
		if wraps {
			out.lo[0] = lo >> 3;
			out.hi[0] = (limit - 1) >> 3;
			out.lo[1] = 0;
			out.hi[1] = (hi - limit) >> 3;
			out.count = 2;
		} else {
			out.lo[0] = lo >> 3;
			out.hi[0] = (limit - 1) >> 3;
			out.count = 1;
		}
	} else {
		out.lo[0] = lo >> 3;
		out.hi[0] = hi >> 3;
		out.count = 1;
	}
	out
}

/// A place on the map, told apart from the other place a tile index can
/// stand for.
fn place(x: u32, y: u32) -> u32 {
	(y << 16) | (x & 0xFFFF)
}

/// A tile's landmass, asked once per generation.
fn landmass_of(gs: &GameState, memo: &mut EnemyScanMemo, i: u32) -> i16 {
	let generation = memo.generation;
	let e = &mut memo.entries[i as usize];
	if e.landmass_generation != generation {
		e.landmass = landmass(gs, gs.scenario.map.tile(gs, i as i32));
		e.landmass_generation = generation;
	}
	e.landmass
}

/// A tile's verdict, asked once per generation.
fn verdict_remembered(
	gs: &mut GameState,
	memo: &mut EnemyScanMemo,
	scan: &Scan,
	x: u32,
	y: u32,
	n: u32,
) -> u8 {
	let generation = memo.generation;
	let np = place(x, y);
	let e = &mut memo.entries[n as usize];
	if e.verdict_generation != generation || e.verdict_place != np {
		let t = gs.scenario.map.tile(gs, n as i32);
		e.verdict = if verdict_of(gs, scan, x, y, t) {
			verdict::YES
		} else {
			verdict::NO
		};
		e.verdict_generation = generation;
		e.verdict_place = np;
	}
	e.verdict
}

/// The entry of the memo of a place on the map: its tile index.
fn index(gs: &GameState, x: u32, y: u32) -> u32 {
	gs.scenario.map.tile_index(x as i32, y as i32) as u32
}

/// The scan with the memo: a centre seen before in this search answers as
/// it did; a new one checks the lazy 8x8 tile blocks when the search is
/// wide and walks its neighbours in the original's order otherwise, each
/// tile's landmass and verdict asked once per search. `found` is always
/// written.
fn scan_remembered(
	gs: &mut GameState,
	memo: &mut EnemyScanMemo,
	scan: &Scan,
	x: u32,
	y: u32,
	neighbours: i32,
	found: &mut i32,
) -> u32 {
	let key = Key {
		player: Some(scan.player),
		flags: key_flags(scan),
		neighbours,
	};
	if memo.key != key {
		restart_memo(memo, key);
	}
	let on_map = |px: u32, py: u32| {
		(px as i32) >= 0
			&& (px as i32) < scan.width
			&& (py as i32) >= 0
			&& (py as i32) < scan.height
	};
	if !on_map(x, y) {
		let mut full_found = 0;
		let word = scan_in_full(gs, scan, x, y, neighbours, Some(&mut full_found));
		*found = full_found;
		return word;
	}
	let generation = memo.generation;
	let ci = index(gs, x, y);
	let cp = place(x, y);
	{
		let centre = &memo.entries[ci as usize];
		if centre.centre_generation == generation && centre.centre_place == cp {
			*found = centre.found;
			return centre.word;
		}
	}
	let home = landmass_of(gs, memo, ci);
	memo.blocks.centre_misses += 1;

	let block_threshold = if neighbours > 9 { 4u32 } else { 12u32 };
	let half_width = scan.width >> 1;
	let expected_tiles = if half_width > 0 && scan.height > 0 {
		half_width as u64 * scan.height as u64
	} else {
		0
	};
	if memo.blocks.centre_misses >= block_threshold
		&& (2..=TABLED_OFFSETS).contains(&neighbours)
		&& scan.width & 1 == 0
		&& (x.wrapping_add(y)) & 1 == 0
		&& expected_tiles == u64::from(gs.scenario.map.tile_count)
		&& expected_tiles <= u64::from(EnemyScanMemo::TILES)
	{
		let radius = if neighbours <= 9 {
			1
		} else if neighbours <= 25 {
			2
		} else if neighbours <= 49 {
			3
		} else {
			4
		};
		if half_width > 2 * radius && scan.height > 4 * radius {
			memo.blocks.ensure_size(half_width, scan.height);
			let ctx = (x >> 1) as i32;
			let cy = y as i32;
			let xs = axis_blocks(ctx - radius, ctx + radius, half_width, scan.wraps_x);
			let ys = axis_blocks(cy - 2 * radius, cy + 2 * radius, scan.height, scan.wraps_y);
			let mut may_have_enemy = false;
			'rows: for yi in 0..ys.count {
				for by in ys.lo[yi]..=ys.hi[yi] {
					for xi in 0..xs.count {
						for bx in xs.lo[xi]..=xs.hi[xi] {
							let b = by as usize * memo.blocks.columns as usize + bx as usize;
							if memo.blocks.blocks[b].generation != generation {
								let ty0 = by << 3;
								let ty1 = (ty0 + 8).min(scan.height);
								let tx0 = bx << 3;
								let tx1 = (tx0 + 8).min(half_width);
								let mut state = 0u8;
								let mut enemy_landmass = 0i16;
								for ty in ty0..ty1 {
									let row_base = (half_width * ty) as u32;
									let parity = (ty & 1) as u32;
									for tx in tx0..tx1 {
										let px = ((tx as u32) << 1) | parity;
										let n = row_base + tx as u32;
										if verdict_remembered(gs, memo, scan, px, ty as u32, n)
											== verdict::YES
										{
											let lm = landmass_of(gs, memo, n);
											if state == 0 {
												state = 1;
												enemy_landmass = lm;
											} else if state == 1 && enemy_landmass != lm {
												state = 2;
											}
										}
									}
								}
								memo.blocks.blocks[b] = Block {
									generation,
									enemy_landmass,
									state,
								};
							}
							let block = memo.blocks.blocks[b];
							if block.state == 2
								|| (block.state == 1 && block.enemy_landmass == home)
							{
								may_have_enemy = true;
								break 'rows;
							}
						}
					}
				}
			}
			if !may_have_enemy {
				let word = neighbours as u32 & 0xFFFFFF00;
				*found = 0;
				let centre = &mut memo.entries[ci as usize];
				centre.centre_generation = generation;
				centre.centre_place = cp;
				centre.word = word;
				centre.found = 0;
				return word;
			}
		}
	}

	let table = memo.offsets.take().unwrap_or_else(|| {
		let mut t = Box::new([Offset::default(); TABLED_OFFSETS as usize]);
		for n in 1..TABLED_OFFSETS {
			let (dx, dy) = neighbor_offset(n);
			t[n as usize] = Offset { dx, dy };
		}
		t
	});
	// Past the table, the function, from where the table leaves off.
	let mut word = 0;
	*found = 0;
	let mut i = 1;
	while i < neighbours {
		let (dx, dy);
		if i < TABLED_OFFSETS {
			dx = table[i as usize].dx;
			dy = table[i as usize].dy;
		} else {
			let (far_dx, far_dy) = neighbor_offset(i);
			dx = far_dx;
			dy = far_dy;
		}
		let nx = wrap_coord(x.wrapping_add(dx as u32) as i32, scan.width, scan.wraps_x) as u32;
		let ny = wrap_coord(y.wrapping_add(dy as u32) as i32, scan.height, scan.wraps_y) as u32;
		if on_map(nx, ny) {
			let n = index(gs, nx, ny);
			if landmass_of(gs, memo, n) == home
				&& verdict_remembered(gs, memo, scan, nx, ny, n) == verdict::YES
			{
				*found = i;
				word = 1;
				break;
			}
		}
		i += 1;
	}
	memo.offsets = Some(table);
	if word == 0 {
		word = i as u32 & 0xFFFFFF00;
	}
	let centre = &mut memo.entries[ci as usize];
	centre.centre_generation = generation;
	centre.centre_place = cp;
	centre.word = word;
	centre.found = *found;
	word
}

/// Cached enemy-scan memos: host-only per-game state, excluded from value-hash
/// walks and saves. The installed memo is taken out of its depth slot while a
/// search runs, and out of `installed` while a scan fills it.
#[derive(Default)]
pub struct EnemyScans {
	installed: Option<Box<EnemyScanMemo>>,
	/// One memo for each depth of searches inside searches, made on first
	/// use.
	memos: [Option<Box<EnemyScanMemo>>; DEPTHS as usize],
	depth: u32,
}

const DEPTHS: u32 = 4;

/// Off, checked against the full scan, or trusted.
pub fn scan_memo_mode() -> MemoMode {
	// The environment's choice, read once, as the original's static: the
	// process's configuration, not the game's state.
	static MODE: OnceLock<MemoMode> = OnceLock::new();
	*MODE.get_or_init(|| {
		let usual = if civ3_core::clock::deterministic() {
			MemoMode::Check
		} else {
			MemoMode::On
		};
		let Some(v) = std::env::var_os("CIV3R_SCAN_MEMO") else {
			return usual;
		};
		match v.to_str() {
			Some("off") => {
				log(
					Level::Info,
					format_args!("CIV3R_SCAN_MEMO=off: the path search's memos are off"),
				);
				MemoMode::Off
			}
			Some("check") => {
				log(
					Level::Info,
					format_args!(
						"CIV3R_SCAN_MEMO=check: the path search's memos are checked against full computations"
					),
				);
				MemoMode::Check
			}
			Some("on") => {
				log(
					Level::Info,
					format_args!("CIV3R_SCAN_MEMO=on: the path search's memos are trusted"),
				);
				MemoMode::On
			}
			_ => {
				log(
					Level::Warn,
					format_args!(
						"CIV3R_SCAN_MEMO={} is not off, check or on; ignored",
						v.to_string_lossy()
					),
				);
				usual
			}
		}
	})
}

impl EnemyScanMemo {
	/// A new generation, forgetting everything.
	pub fn restart(&mut self, k: Key) {
		self.key = k;
		self.generation = self.generation.wrapping_add(1);
		if self.generation == 0 {
			self.entries.fill(Entry::default());
			self.generation = 1;
		}
	}
}

impl Scope {
	/// A memo installed for a search, the one before it kept; none where the
	/// memo is off or the searches nest too deep.
	pub fn new(gs: &mut GameState) -> Self {
		let scans = &mut gs.enemy_scans;
		let previous = scans.installed.take();
		let mut memo = None;
		let m = scan_memo_mode();
		if scans.depth < DEPTHS && m != MemoMode::Off {
			let mut slot = scans.memos[scans.depth as usize]
				.take()
				.unwrap_or_else(|| Box::new(EnemyScanMemo::new()));
			let key = slot.key;
			restart_memo(&mut slot, key);
			memo = Some(slot);
		}
		scans.depth += 1;
		scans.installed = memo;
		Scope { previous }
	}

	/// The memo before it put back, its own back in its depth's slot.
	pub fn end(self, gs: &mut GameState) {
		let scans = &mut gs.enemy_scans;
		scans.depth -= 1;
		if let Some(memo) = scans.installed.take() {
			scans.memos[scans.depth as usize] = Some(memo);
		}
		scans.installed = self.previous;
	}
}

impl Leader {
	/// ai_check_for_enemy, through the installed memo where there is one.
	pub fn find_enemy_near_memo(
		gs: &mut GameState,
		player: i32,
		x: u32,
		y: u32,
		by_sight: bool,
		at_war_only: bool,
		at_peace_only: bool,
		with_barbarians: bool,
		camps_need_units: bool,
		neighbours: i32,
		found: &mut i32,
	) -> u32 {
		let s = scan_of(
			gs,
			player,
			by_sight,
			at_war_only,
			at_peace_only,
			with_barbarians,
			camps_need_units,
		);
		let Some(mut memo) = gs.enemy_scans.installed.take() else {
			return scan_in_full(gs, &s, x, y, neighbours, Some(found));
		};
		let mut remembered_found = 0;
		let word = scan_remembered(gs, &mut memo, &s, x, y, neighbours, &mut remembered_found);
		gs.enemy_scans.installed = Some(memo);
		if scan_memo_mode() == MemoMode::Check {
			let mut full_found = 0;
			let full = scan_in_full(gs, &s, x, y, neighbours, Some(&mut full_found));
			if word != full || remembered_found != full_found {
				civ3_core::log::fatal(format_args!(
					"enemy scan memo: at ({}, {}) for player {} (flags {:#x}, {} neighbours) remembered {:#x} found {}, the full scan {:#x} found {}",
					x as i32,
					y as i32,
					s.id,
					key_flags(&s),
					neighbours,
					word,
					remembered_found,
					full,
					full_found
				));
			}
		}
		*found = remembered_found;
		word
	}

	/// Scans the first `neighbours` tiles around (x, y) on the same
	/// landmass for a qualifying enemy (0x00449810). Returns 1 if found
	/// (writing its index to `found`), else 0 in the low byte (the high
	/// bytes keep the loop's counter).
	pub fn ai_check_for_enemy(
		gs: &mut GameState,
		player: i32,
		x: u32,
		y: u32,
		by_sight: bool,
		at_war_only: bool,
		at_peace_only: bool,
		with_barbarians: bool,
		camps_need_units: bool,
		neighbours: i32,
		found: &mut i32,
	) -> u32 {
		let s = scan_of(
			gs,
			player,
			by_sight,
			at_war_only,
			at_peace_only,
			with_barbarians,
			camps_need_units,
		);
		scan_in_full(gs, &s, x, y, neighbours, Some(found))
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn a_span_inside_the_map_is_one_run() {
		let s = axis_blocks(3, 20, 40, true);
		assert_eq!((s.count, s.lo[0], s.hi[0]), (1, 0, 2));
	}

	#[test]
	fn a_span_past_a_wrapping_edge_is_two_runs() {
		let s = axis_blocks(-2, 5, 40, true);
		assert_eq!(s.count, 2);
		assert_eq!((s.lo[0], s.hi[0], s.lo[1], s.hi[1]), (4, 4, 0, 0));
		let s = axis_blocks(36, 42, 40, true);
		assert_eq!(s.count, 2);
		assert_eq!((s.lo[0], s.hi[0], s.lo[1], s.hi[1]), (4, 4, 0, 0));
	}

	#[test]
	fn a_span_past_an_edge_that_does_not_wrap_is_cut() {
		let s = axis_blocks(-2, 5, 40, false);
		assert_eq!((s.count, s.lo[0], s.hi[0]), (1, 0, 0));
		let s = axis_blocks(36, 42, 40, false);
		assert_eq!((s.count, s.lo[0], s.hi[0]), (1, 4, 4));
	}

	#[test]
	fn a_restart_past_the_last_generation_forgets_everything() {
		let mut m = EnemyScanMemo::new();
		m.entries[5].found = 9;
		m.generation = u32::MAX;
		let k = Key {
			player: Some(3),
			flags: 1,
			neighbours: 9,
		};
		m.restart(k);
		assert_eq!(m.generation, 1);
		assert_eq!(m.key, k);
		assert_eq!(m.entries[5], Entry::default());
	}

	#[test]
	fn scopes_install_and_put_back_their_memos() {
		let mut es = Box::new(civ3_engine::state::EngineState::new());
		let mut gs = GameState::new(&mut es);
		if scan_memo_mode() == MemoMode::Off {
			return;
		}
		let outer = Scope::new(&mut gs);
		assert!(gs.enemy_scans.installed.is_some());
		let inner = Scope::new(&mut gs);
		assert_eq!(gs.enemy_scans.depth, 2);
		inner.end(&mut gs);
		assert!(gs.enemy_scans.memos[1].is_some());
		assert!(gs.enemy_scans.installed.is_some());
		outer.end(&mut gs);
		assert_eq!(gs.enemy_scans.depth, 0);
		assert!(gs.enemy_scans.memos[0].is_some());
		assert!(gs.enemy_scans.installed.is_none());
	}
}
