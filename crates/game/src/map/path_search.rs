//! The path search (`path_manager`), the search of a unit's path, and the
//! cost of a step between two neighbouring tiles, which it asks of every
//! tile it explores.
//!
//! The original reads the players' fields at addresses of their own (the
//! players_ globals), which the tester keeps apart from `players`, and
//! inlines tile_at's index of a tile and the ring of a neighbour's index.
//! The enemy scan's results and neighbor_offset's offsets stay in the
//! original's frames, where they are written, and the calls below them; what
//! else the originals keep in their frames and argument slots, which their
//! `ret`s pop, nothing reads.

use std::sync::Arc;

use crate::biq::tech::Tech;
use civ3_core::log::fatal;

use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::city_queries::{building_defence_bonus_at, building_defence_bonus_on};
use crate::combat::enemy_scan::scan_memo_mode;
use crate::enemy_scan::{MemoMode, Scope};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::occupancy::{
	building_owner_at, city_owner_at, combat_occupier_at, count_units_at, has_defender, holder_at,
	holder_of,
};
use crate::map::{Civ3World, Tile, TileRef, wrap_coord};
use crate::path_manager::{PathFlag, PathManager, PathStep};
use crate::player::Leader;
use crate::state::{Cx, GameState, map, scenario};
use crate::unit::{Unit, UnitRef};

/// The AI strategies of the workers and the settlers (PRTO ai_strategies).
const TERRAFORM: u32 = 1 << 12;
const SETTLE: u32 = 1 << 13;
/// The treaty bit of a right of passage (Leader::treaties).
const PASSAGE: u32 = 2;
/// count_units_at's filter of the defenders (a defence above 0) of a class
/// that a player (-1 for any) sees: the cost asks for those of the land on
/// land and of the sea on water.
const DEFENDERS: u32 = 6;
/// The enemy scan's reach: the 8 neighbours, or for a worker the 48 within
/// 3.
const NEIGHBOURS: i32 = 9;
const WORKER_NEIGHBOURS: i32 = 0x31;
/// The moves left are clamped to this.
const MOST_MOVES: i32 = 9999;

// The search's neighbor_offset's offsets, in its frame, and the calls below
// them; the order it explores the neighbours in, diagonal steps first; each
// direction's opposite (neighbor_offset's numbering, 0 for none); and how
// many steps of the unit's path it walks back at most.
const PATH_EXPLORE_ORDER: [i32; 8] = [1, 3, 5, 7, 2, 4, 6, 8];
const OPPOSITE: [i32; 9] = [0, 5, 6, 7, 8, 1, 2, 3, 4];
const MOST_STEPS: i32 = 0x100;
/// The unit types' AI strategy of offence (PRTO ai_strategies bit 0), whose
/// units the search keeps apart, and count_units_at's filter of a unit type.
const OFFENCE: u32 = 1;
const OF_TYPE: u32 = 1;

fn id_bit(gs: &GameState, player: i32) -> u32 {
	1u32 << (gs.players[player as usize].id as u32 & 31)
}
fn is_human(gs: &GameState, player: i32) -> bool {
	gs.game.human_players & id_bit(gs, player) != 0
}
fn at_war(gs: &GameState, player: i32, other: i32) -> bool {
	gs.players[player as usize].is_at_war_with(other as u32)
}
fn has_passage(gs: &GameState, player: i32, other: i32) -> bool {
	gs.players[player as usize].treaties[other as usize] & PASSAGE != 0
}
fn border_threats_from(gs: &GameState, player: i32, other: i32) -> i32 {
	gs.players[player as usize].relations[other as usize][Leader::BORDER_THREATS as usize]
}

// The tile's index, as the original inlines tile_at's: unchecked.

/// Whether the player has explored (x, y).
fn explored(gs: &GameState, player: i32, x: i32, y: i32) -> bool {
	gs.tiles[gs.scenario.map.tile_at(gs, x, y)].explored & id_bit(gs, player) != 0
}
/// Whether it sees it now.
fn in_sight(gs: &GameState, player: i32, x: i32, y: i32) -> bool {
	let tile = &gs.tiles[gs.scenario.map.tile_at(gs, x, y)];
	let at = &gs.tiles[map::tile_at(gs, x, y)];
	let seen = tile.visible[0] | tile.visible[1] | at.visible[2] | at.visible_by_recon;
	seen & id_bit(gs, player) != 0
}

fn ability(gs: &GameState, unit: UnitRef, which: u32) -> bool {
	Unit::has_ability(gs, unit, which as i32)
}
fn knows(gs: &GameState, player: i32, flags: u32) -> bool {
	Leader::has_tech_flag(gs, player, flags)
}
fn safe_at_sea(gs: &GameState, player: i32) -> bool {
	Leader::count_wonders_with_flag(gs, player, Building::SAFE_SEA_TRAVEL, None) != 0
}
/// Whether the unit may enter the territory of a player it meets there (the
/// unit's virtual ai_attack_whom).
fn enemy_of(gs: &mut GameState, unit: UnitRef, other: i32, entering: bool) -> bool {
	Unit::ai_attack_whom(gs, unit, other, entering)
}

/// Its moves left this turn, as clamp_int(max_move_points - moves_used, 0,
/// 9999) gives them.
fn inlined_moves_left(gs: &GameState, unit: UnitRef) -> i32 {
	let used = gs.units[unit].moves_used;
	let v = (Unit::max_move_points(gs, unit) as u32).wrapping_sub(used as u32) as i32;
	v.clamp(0, MOST_MOVES)
}

/// How far apart two coordinates are, the short way round where the map
/// wraps that way.
fn span(a: i32, b: i32, size: i32, wraps: bool) -> i32 {
	let d = (a as u32).wrapping_sub(b as u32) as i32;
	let far = if d < 0 {
		0u32.wrapping_sub(d as u32)
	} else {
		d as u32
	} as i32;
	if wraps && far > size / 2 {
		size - far
	} else {
		far
	}
}

/// The ring of neighbor_offset's n-th tile, as the original's helper
/// (0x005e6e30) counts it: its loop runs only below 1, so it gives every
/// neighbour ring 0.
fn ring(n: i32) -> i32 {
	let mut r = 0;
	if n < 1 {
		let mut k: u32 = 1;
		loop {
			k += 2;
			r += 1;
			if (k * k) as i32 <= n {
				break;
			}
		}
	}
	r
}

/// Whether an enemy the unit would fear is near (x, y), and its index among
/// the tiles around it in `found`: through the memo of the scans that
/// compute_path installs, where it does (`enemy_scan`). From below the
/// found slots, which movement_cost reads after both searches.
fn enemy_near(
	gs: &mut GameState,
	unit: UnitRef,
	player: i32,
	x: i32,
	y: i32,
	reach: i32,
	found: &mut i32,
) -> bool {
	let at_war_only = !Unit::has_ability(gs, unit, UnitPrototype::HIDDEN_NATIONALITY as i32)
		&& scenario::unit_type(gs, gs.units[unit].r#type).ai_strategies & SETTLE == 0;
	Leader::find_enemy_near_memo(
		gs,
		player,
		x as u32,
		y as u32,
		true,
		at_war_only,
		false,
		true,
		false,
		reach,
		found,
	) as u8
		!= 0
}

/// The moves left of a search's step, of its kept arrays' or its scratch
/// ones'.
fn moves_left_at(gs: &GameState, steps_kept: bool, i: i32) -> i32 {
	i32::from(steps_of(&gs.path_manager, steps_kept)[i as usize].moves_left())
}

fn steps_of(net: &PathManager, kept: bool) -> &[PathStep] {
	let steps = if kept { &net.kept_steps } else { &net.steps };
	steps
		.as_deref()
		.expect("the trade net's arrays, which its set-up makes")
}

/// A search's arrays: its steps and frontier, and the frontier's free count,
/// the kept search's or the scratch ones.
struct Arrays<'a> {
	steps: &'a mut [PathStep],
	frontier: &'a mut [PathStep],
	free: &'a mut i32,
}

fn arrays(net: &mut PathManager, kept: bool) -> Arrays<'_> {
	let (steps, frontier, free) = if kept {
		(
			&mut net.kept_steps,
			&mut net.kept_frontier,
			&mut net.kept_count,
		)
	} else {
		(&mut net.steps, &mut net.frontier, &mut net.count)
	};
	Arrays {
		steps: steps
			.as_deref_mut()
			.expect("the trade net's arrays, which its set-up makes"),
		frontier: frontier
			.as_deref_mut()
			.expect("the trade net's arrays, which its set-up makes"),
		free,
	}
}

/// Search-invariant properties of the map, player, unit, and flags for one
/// PathManager::compute_path search. Between the loop's start and end nothing
/// writes the map's dimensions/wrap flags, the road movement rate, the
/// scenario's unit types or terrains, any player's humanity/techs/wonders/
/// diplomacy/treaties/relations, or any unit's owner/type/automated/state/
/// moves_used/charmed/container/position. Checked against the full
/// step_cost in deterministic mode (CIV3R_SCAN_MEMO=check).
struct SearchContext {
	goal: i32,
	rate: i32,
	player: i32,
	player_bit: u32,
	player_is_human: bool,
	ai: bool,
	flags: u32,
	rules: bool,
	roads: bool,
	knows_bridges: Option<bool>,
	player_sea_trade: Option<bool>,
	player_ocean_trade: Option<bool>,

	u: Option<UnitRef>,
	u_owner: i32,
	by_sight: bool,
	u_type: i32,
	u_class: i32,
	u_attack: i32,
	u_max_moves: i32,
	u_moves_left: i32,
	u_all_terrain_as_roads: bool,
	u_wheeled: bool,
	u_sinks_at_sea: bool,
	u_sinks_in_ocean: bool,
	u_checks_enemies: bool,
	u_enemy_reach: i32,
	u_enemy_at_war_only: bool,
	u_is_offence: bool,
	u_safe_at_sea: Option<bool>,
	u_safe_in_ocean: Option<bool>,
	u_ignores_terrain: u16,
	u_impassable_terrain: u16,
	enemy_of_leaving: [u8; 32],
	enemy_of_entering: [u8; 32],
}

impl SearchContext {
	fn new(
		gs: &mut GameState,
		unit: Option<UnitRef>,
		player: i32,
		flags: u32,
		goal: i32,
	) -> SearchContext {
		let player_bit = id_bit(gs, player);
		let player_is_human = gs.game.human_players & player_bit != 0;
		let rules = flags & PathFlag::TERRAIN_ONLY == 0;
		let mut ctx = SearchContext {
			goal,
			rate: gs.scenario.rules.road_movement_rate,
			player,
			player_bit,
			player_is_human,
			ai: !player_is_human,
			flags,
			rules,
			roads: flags & PathFlag::ROADS_ONLY != 0,
			knows_bridges: None,
			player_sea_trade: None,
			player_ocean_trade: None,
			u: unit,
			u_owner: 0,
			by_sight: false,
			u_type: -1,
			u_class: 0,
			u_attack: 0,
			u_max_moves: 0,
			u_moves_left: 0,
			u_all_terrain_as_roads: false,
			u_wheeled: false,
			u_sinks_at_sea: false,
			u_sinks_in_ocean: false,
			u_checks_enemies: false,
			u_enemy_reach: 0,
			u_enemy_at_war_only: false,
			u_is_offence: false,
			u_safe_at_sea: None,
			u_safe_in_ocean: None,
			u_ignores_terrain: 0,
			u_impassable_terrain: 0,
			enemy_of_leaving: [0; 32],
			enemy_of_entering: [0; 32],
		};
		let Some(unit_ref) = unit else {
			return ctx;
		};
		ctx.u_owner = gs.units[unit_ref].owner;
		let human = is_human(gs, ctx.u_owner);
		ctx.by_sight = human && gs.units[unit_ref].automated == 0;
		ctx.u_type = gs.units[unit_ref].r#type;
		ctx.u_class = scenario::unit_type(gs, ctx.u_type).unit_class;
		let of_army = Unit::army_type(gs, unit_ref);
		let has_ab = |gs: &GameState, ab: u32| {
			scenario::unit_type(gs, ctx.u_type).has_ability(ab as i32)
				|| (of_army != -1 && scenario::unit_type(gs, of_army).has_ability(ab as i32))
		};
		ctx.u_attack = Unit::attack_strength(gs, unit_ref);
		let defence = Unit::defence_strength(gs, unit_ref);
		ctx.u_max_moves = Unit::max_move_points(gs, unit_ref);
		let v = (ctx.u_max_moves as u32).wrapping_sub(gs.units[unit_ref].moves_used as u32) as i32;
		ctx.u_moves_left = v.clamp(0, MOST_MOVES);
		ctx.u_all_terrain_as_roads = has_ab(gs, UnitPrototype::ALL_TERRAIN_AS_ROADS);
		ctx.u_wheeled = has_ab(gs, UnitPrototype::WHEELED);
		let hidden = has_ab(gs, UnitPrototype::HIDDEN_NATIONALITY);
		ctx.u_sinks_at_sea = has_ab(gs, UnitPrototype::SINKS_AT_SEA);
		ctx.u_sinks_in_ocean = has_ab(gs, UnitPrototype::SINKS_IN_OCEAN);
		let unit = &gs.units[unit_ref];
		ctx.u_checks_enemies = rules
			&& flags & PathFlag::NEAR_ENEMIES == 0
			&& defence == 0
			&& (!human || unit.automated != 0 || unit.orders == Unit::EXPLORE);
		let strategies = scenario::unit_type(gs, ctx.u_type).ai_strategies;
		ctx.u_enemy_reach = if strategies & TERRAFORM != 0 {
			WORKER_NEIGHBOURS
		} else {
			NEIGHBOURS
		};
		ctx.u_enemy_at_war_only = !hidden && strategies & SETTLE == 0;
		ctx.u_is_offence = ctx.ai && strategies & OFFENCE != 0;
		let terrains = gs.scenario.terrain_count.min(14);
		for t in 0..terrains {
			let ignores = scenario::unit_type(gs, ctx.u_type).ignore_movement_cost[t as usize] != 0
				|| (of_army != -1
					&& scenario::unit_type(gs, of_army).ignore_movement_cost[t as usize] != 0);
			if ignores {
				ctx.u_ignores_terrain |= (1u32 << t) as u16;
			}
			let tr = scenario::terrain(gs, t);
			if tr.impassable != 0 || (ctx.u_wheeled && tr.impassable_by_wheeled != 0) {
				ctx.u_impassable_terrain |= (1u32 << t) as u16;
			}
		}
		ctx
	}

	fn player_knows_bridges(&mut self, gs: &GameState) -> bool {
		*self
			.knows_bridges
			.get_or_insert_with(|| knows(gs, self.player, Tech::BRIDGES))
	}
	fn player_can_sea_trade(&mut self, gs: &GameState) -> bool {
		let player = self.player;
		*self
			.player_sea_trade
			.get_or_insert_with(|| knows(gs, player, Tech::SEA_TRADE) || safe_at_sea(gs, player))
	}
	fn player_can_ocean_trade(&mut self, gs: &GameState) -> bool {
		*self
			.player_ocean_trade
			.get_or_insert_with(|| knows(gs, self.player, Tech::OCEAN_TRADE))
	}
	fn unit_safe_at_sea(&mut self, gs: &GameState) -> bool {
		if !self.u_sinks_at_sea {
			return true;
		}
		let owner = self.u_owner;
		*self
			.u_safe_at_sea
			.get_or_insert_with(|| knows(gs, owner, Tech::SEA_TRADE) || safe_at_sea(gs, owner))
	}
	fn unit_safe_in_ocean(&mut self, gs: &GameState) -> bool {
		if !self.u_sinks_in_ocean {
			return true;
		}
		*self
			.u_safe_in_ocean
			.get_or_insert_with(|| knows(gs, self.u_owner, Tech::OCEAN_TRADE))
	}
	fn unit_enemy_of(&mut self, gs: &mut GameState, other: i32, entering: bool) -> bool {
		let u = self.u.expect("a unit's search");
		if other as u32 >= 32 {
			return enemy_of(gs, u, other, entering);
		}
		let slot = if entering {
			&mut self.enemy_of_entering[other as usize]
		} else {
			&mut self.enemy_of_leaving[other as usize]
		};
		if *slot == 0 {
			*slot = if enemy_of(gs, u, other, entering) {
				2
			} else {
				1
			};
		}
		*slot == 2
	}
	fn ignores_terrain(&self, gs: &mut GameState, t: i32) -> bool {
		if (t as u32) < 14 {
			return u32::from(self.u_ignores_terrain) & 1u32 << t != 0;
		}
		Unit::ignores_movement_cost(gs, self.u.expect("a unit's search"), t) != 0
	}
	fn terrain_impassable(&self, gs: &GameState, t: i32) -> bool {
		if (t as u32) < 14 {
			return u32::from(self.u_impassable_terrain) & 1u32 << t != 0;
		}
		let tr = scenario::terrain(gs, t);
		tr.impassable != 0 || (self.u_wheeled && tr.impassable_by_wheeled != 0)
	}
}

const BUCKETS: u32 = 65536;
const WORDS: u32 = BUCKETS / 64;

/// A host-side index of the frontier's sorted list by bucket of estimates,
/// giving each bucket's last item, so that an insertion finds its place
/// without walking the list from its head.
struct FrontierIndex {
	mask: [u64; WORDS as usize],
	tail: Box<[u16]>,
}

impl FrontierIndex {
	fn new() -> FrontierIndex {
		FrontierIndex {
			mask: [0; WORDS as usize],
			tail: vec![0; BUCKETS as usize].into_boxed_slice(),
		}
	}

	/// Many routes tie on whole moves. Subdivide by the low-bit
	/// penalties, keeping extra precision for railroads. Reserve the
	/// last 1024 buckets for longer routes at whole-move resolution.
	fn bucket_of(est: u32) -> u32 {
		let moves = est >> 16;
		if moves == 0 {
			return (est >> 4).min(511);
		}
		const LONG: u32 = BUCKETS - 1024;
		const FIRST_LONG: u32 = (LONG - 512) / 64 + 1;
		if moves >= FIRST_LONG {
			return (LONG + moves - FIRST_LONG).min(BUCKETS - 1);
		}
		512 + (moves - 1) * 64 + ((est & 0xffff) >> 6).min(63)
	}

	fn set_bit(&mut self, b: u32) {
		self.mask[(b >> 6) as usize] |= 1u64 << (b & 63);
	}
	fn clear_bit(&mut self, b: u32) {
		self.mask[(b >> 6) as usize] &= !(1u64 << (b & 63));
	}
	fn has_bit(&self, b: u32) -> bool {
		self.mask[(b >> 6) as usize] & 1u64 << (b & 63) != 0
	}

	fn prev_nonempty(&self, b: u32, first: u32) -> u32 {
		let mut w = b >> 6;
		let bit = b & 63;
		if bit != 0 {
			let m = self.mask[w as usize] & ((1u64 << bit) - 1);
			if m != 0 {
				return w << 6 | (63 - m.leading_zeros());
			}
		}
		while w > first >> 6 {
			w -= 1;
			let m = self.mask[w as usize];
			if m != 0 {
				return w << 6 | (63 - m.leading_zeros());
			}
		}
		BUCKETS
	}

	fn rebuild(&mut self, frontier: &[PathStep]) {
		self.mask = [0; WORDS as usize];
		let mut j = u32::from(frontier[0].next);
		while j != 0 {
			let b = FrontierIndex::bucket_of(frontier[j as usize].estimate);
			self.set_bit(b);
			self.tail[b as usize] = j as u16;
			j = u32::from(frontier[j as usize].next);
		}
	}

	fn on_remove(&mut self, frontier: &[PathStep], idx: u32, prev: u32, old_est: u32) {
		let b = FrontierIndex::bucket_of(old_est);
		if u32::from(self.tail[b as usize]) == idx {
			if prev != 0 && FrontierIndex::bucket_of(frontier[prev as usize].estimate) == b {
				self.tail[b as usize] = prev as u16;
			} else {
				self.clear_bit(b);
			}
		}
	}

	fn find_before_and_insert(&mut self, frontier: &[PathStep], idx: u32, est: u32) -> u32 {
		let b = FrontierIndex::bucket_of(est);
		let occupied = self.has_bit(b);
		if occupied {
			let t = u32::from(self.tail[b as usize]);
			if est >= frontier[t as usize].estimate {
				self.tail[b as usize] = idx as u16;
				return t;
			}
		}

		// Avoid looking backwards through empty buckets for a new minimum.
		let head = frontier[0].next;
		let mut before = 0;
		if head != 0 && est >= frontier[head as usize].estimate {
			let bp = self.prev_nonempty(b, Self::bucket_of(frontier[head as usize].estimate));
			if bp < BUCKETS {
				before = u32::from(self.tail[bp as usize]);
			}
			if occupied {
				let mut j = u32::from(frontier[before as usize].next);
				while j != 0 && est >= frontier[j as usize].estimate {
					before = j;
					j = u32::from(frontier[j as usize].next);
				}
			}
		}
		if !occupied {
			self.set_bit(b);
			self.tail[b as usize] = idx as u16;
		}
		before
	}
}

// Some tiles can only be entered from another tile with the same property.
// Impassable terrain needs a physical road at both ends, even where the
// player cannot use that road for a movement discount.
const ROAD: u8 = 1;
const FOREIGN: u8 = 2;
const AT_WAR: u8 = 4;
const THREATENED: u8 = 8;
const EXPLORED: u8 = 16;
const PORT: u8 = 32;

const BY_ROAD: u8 = 1;
const BY_RAIL: u8 = 2;

#[derive(Clone, Copy, Default)]
struct Departure {
	provides: u8,
	connections: u8,
	rivers: u8,
	unbridged: u8,
	water: bool,
	blocked: bool,
}

#[derive(Clone, Copy, Default)]
enum EntryRule {
	#[default]
	Blocked,
	Move,
	/// A safe unit can enter an unexplored tile before any of the usual
	/// destination checks. A barricade can cost more than the moves left.
	Unexplored,
}

/// Only the two ends of an edge, its direction and the moves left vary
/// between approaches to the same tile. Keep the two ends separate: the
/// start need not be enterable, and a unit can reach a tile it cannot leave.
#[derive(Clone, Copy, Default)]
struct Arrival {
	rule: EntryRule,
	requires: u8,
	connections: u8,
	railroad: bool,
	check_corners: bool,
	sinks: bool,
	ashore: bool,
	cost: i32,
	penalty: u32,
	river_penalty: u32,
}

#[derive(Clone, Copy, Default)]
struct Entry {
	generation: u32,
	from: Departure,
	to: Arrival,
}

const MAX_TILES: u32 = 0x10000;

/// Host state for one expansion of a path search. During expansion the only
/// writes outside the path arrays are to connected_city and the list of
/// connected tiles, neither of which affects movement. A new goal, even for
/// a kept frontier, starts a new generation (the goal gets river defence).
struct PathTileMemo {
	generation: u32,
	frontier_index: Box<FrontierIndex>,
	entries: Box<[Entry]>,
}

/// The map can change between loads. Within a map the order and
/// positions of the eight neighbours depend only on its size and wraps.
/// A tile count fits in u16, so u16::MAX cannot name an on-map tile.
struct Neighbours {
	x: u16,
	y: u16,
	adjacent: [u16; 8],
}

#[derive(Default)]
struct SearchGrid {
	key: (i32, i32, u32),
	tiles: Arc<[Neighbours]>,
}

impl SearchGrid {
	// On an even map the search preserves coordinate parity, so each
	// index names just one (x, y). For dimensions over four its direction
	// also gives neighbor_index across a seam.
	fn distinct_neighbours(map: &Civ3World) -> bool {
		map.width > 4 && map.height > 4 && (map.width | map.height) & 1 == 0
	}

	fn for_map(&mut self, map: &Civ3World) -> Arc<[Neighbours]> {
		let key = (map.width, map.height, map.wrap_flags);
		if self.key != key || self.tiles.len() != usize::from(map.tile_count) {
			self.key = key;
			self.tiles = (0..i32::from(map.tile_count))
				.map(|i| {
					let pos = map.tile_coords(i, "PathManager::compute_path");
					let adjacent = PATH_EXPLORE_ORDER.map(|direction| {
						let (dx, dy) = neighbor_offset(direction);
						let x = map.wrap_x(pos.x + dx);
						let y = map.wrap_y(pos.y + dy);
						if map.in_bounds(x, y) {
							map.tile_index(x, y) as u16
						} else {
							u16::MAX
						}
					});
					Neighbours {
						x: pos.x as u16,
						y: pos.y as u16,
						adjacent,
					}
				})
				.collect();
		}
		Arc::clone(&self.tiles)
	}
}

/// New searches need zeroed arrays, including unused records in the
/// kept arrays. Only a prefix of the frontier is ever allocated, and
/// most searches write just a few blocks of 64 steps.
#[derive(Default)]
struct SearchWrites {
	blocks: [u64; MAX_TILES as usize / (64 * 64)],
	frontier: usize,
}

impl SearchWrites {
	fn record(&mut self, tile: usize, slot: usize) {
		self.blocks[tile >> 12] |= 1 << ((tile >> 6) & 63);
		self.frontier = self.frontier.max(slot + 1);
	}

	fn clear(&mut self, a: &mut Arrays<'_>) {
		a.frontier[..self.frontier].fill(PathStep::default());
		self.frontier = 0;
		for (word, bits) in self.blocks.iter_mut().enumerate() {
			while *bits != 0 {
				let first = word * 4096 + bits.trailing_zeros() as usize * 64;
				let end = (first + 64).min(a.steps.len());
				a.steps[first..end].fill(PathStep::default());
				*bits &= *bits - 1;
			}
		}
	}
}

#[derive(Default)]
pub struct PathTileMemos {
	grid: SearchGrid,
	writes: [SearchWrites; 2],
	memos: [Option<PathTileMemo>; PATH_MEMO_DEPTHS as usize],
	depth: u32,
}

impl PathTileMemos {
	pub(super) fn reset_arrays(&mut self) {
		self.writes = Default::default();
	}
}

const PATH_MEMO_DEPTHS: u32 = 4;

impl PathTileMemo {
	fn new() -> PathTileMemo {
		PathTileMemo {
			generation: 0,
			frontier_index: Box::new(FrontierIndex::new()),
			entries: vec![Entry::default(); MAX_TILES as usize].into_boxed_slice(),
		}
	}

	fn restart(&mut self) {
		self.generation = self.generation.wrapping_add(1);
		if self.generation == 0 {
			self.entries.fill(Entry::default());
			self.generation = 1;
		}
	}

	#[inline(always)]
	fn at(
		&mut self,
		gs: &mut GameState,
		ctx: &mut SearchContext,
		pos: &Neighbours,
		i: i32,
	) -> &Entry {
		let entry = &mut self.entries[i as u16 as usize];
		if entry.generation != self.generation {
			let t = gs.scenario.map.tile_unchecked(i);

			ctx.price_tile(
				gs,
				t,
				i32::from(pos.x),
				i32::from(pos.y),
				i == ctx.goal,
				entry,
			);
			entry.generation = self.generation;
		}
		entry
	}
}

impl SearchContext {
	/// Whether another player's presence prevents departure or arrival.
	/// In fog the human checks every known obstacle on departure, but only
	/// the first of city, building and camp on arrival.
	fn occupation(&mut self, gs: &mut GameState, tile_ref: TileRef) -> (bool, bool) {
		let tile = &gs.tiles[tile_ref];
		let player = self.player;
		if !tile.has_city()
			&& !tile.has_units()
			&& !tile.has_satellite()
			&& !tile.has_barbarian_camp(player as u32)
		{
			return (false, false);
		}
		let other = |h: i32| h >= 0 && h != player;
		let can_attack = self.flags & PathFlag::MAY_ATTACK != 0 && self.u_attack != 0;
		if self.by_sight {
			let seen = tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon;
			let (leave, holder) = if seen & self.player_bit != 0 {
				let h = holder_of(gs, tile, player, true, true);
				(other(h), h)
			} else if tile.explored & self.player_bit != 0 {
				let city = tile.city_owner(gs);
				let building = tile.satellite_owner(gs);
				let camp = tile.has_barbarian_camp(player as u32);
				let h = if city != -1 {
					city
				} else if building != -1 {
					building
				} else if camp {
					0
				} else {
					-1
				};
				(other(city) || other(building) || camp, h)
			} else {
				return (false, false);
			};
			return (
				self.rules && leave,
				other(holder) && !(can_attack && at_war(gs, player, holder)),
			);
		}
		let h = holder_of(gs, tile, player, true, true);
		if !other(h) {
			return (false, false);
		}
		let leave = self.rules
			&& (!can_attack
				|| !self.unit_enemy_of(gs, h, false)
				|| has_defender(
					gs,
					&gs.tiles[tile_ref],
					player,
					i32::from(gs.tiles[tile_ref].is_water()),
				));
		(leave, !can_attack || !self.unit_enemy_of(gs, h, true))
	}

	#[inline(never)]
	fn price_tile(
		&mut self,
		gs: &mut GameState,
		tile_ref: TileRef,
		x: i32,
		y: i32,
		goal: bool,
		entry: &mut Entry,
	) {
		let player = self.player;
		let flags = self.flags;
		let unit = self.u.is_some();
		let from = &mut entry.from;
		let to = &mut entry.to;
		*from = Departure::default();
		*to = Arrival::default();
		let mut blocked = false;
		if unit {
			(from.blocked, blocked) = self.occupation(gs, tile_ref);
		}
		let tile = &gs.tiles[tile_ref];
		let water = tile.is_water();
		let terrain = tile.terrain_type();
		let held = i32::from(tile.territory());
		let explored = tile.explored & self.player_bit != 0;
		let foreign = held > 0 && held != player && !has_passage(gs, player, held);
		let road = tile.has_road(gs, 0);
		let rail = !foreign && tile.has_railroad(gs, 0);
		let barricade =
			unit && tile.has_barricade(0) && held != player && !has_passage(gs, player, held);
		from.water = water;
		from.rivers = tile.rivers();
		if from.rivers != 0 && !self.player_knows_bridges(gs) {
			from.unbridged = from.rivers;
		}
		if road {
			from.provides |= ROAD;
		}
		if !foreign && !water {
			from.connections = (u8::from(road) * BY_ROAD) | (u8::from(rail) * BY_RAIL);
		}
		if self.rules {
			if flags & PathFlag::OWN_GROUND != 0 && foreign {
				from.provides |= FOREIGN;
				to.requires |= FOREIGN;
			}
			if flags & PathFlag::NO_WAR_GROUND != 0 && held > 0 && at_war(gs, player, held) {
				from.provides |= AT_WAR;
				to.requires |= AT_WAR;
			}
			if flags & PathFlag::AVOID_BORDER_THREATS != 0
				&& held > 0
				&& held != player
				&& border_threats_from(gs, player, held) > 0
			{
				from.provides |= THREATENED;
				to.requires |= THREATENED;
			}
			if self.player_is_human || flags & PathFlag::SEA_TRADE != 0 {
				if explored {
					from.provides |= EXPLORED;
				}
				to.requires |= EXPLORED;
				blocked |= !explored;
			}
			if flags & PathFlag::SEA_TRADE != 0 {
				let port = (water || tile.has_city())
					&& (terrain != Tile::SEA || self.player_can_sea_trade(gs))
					&& (terrain != Tile::OCEAN || self.player_can_ocean_trade(gs));
				if port {
					from.provides |= PORT;
				}
				to.requires |= PORT;
				blocked |= !port || (held > 0 && at_war(gs, player, held));
			}
			if flags & PathFlag::IRRIGABLE != 0
				&& !tile.has_city()
				&& tile.irrigation_bonus(gs) == 0
			{
				blocked = true;
			}
		}

		let capped = self.rules
			&& unit
			&& flags & PathFlag::CAP_UNEXPLORED_COST != 0
			&& !explored
			&& self.unit_safe_at_sea(gs)
			&& self.unit_safe_in_ocean(gs);
		if capped {
			to.rule = EntryRule::Unexplored;
			to.cost = if barricade {
				self.u_moves_left * self.rate
			} else {
				i32::MIN
			};
		} else if self.rules && self.roads {
			if !tile.is_trade_road(gs, player as u8) {
				return;
			}
			to.rule = EntryRule::Move;
			to.requires = 0;
		} else {
			if blocked {
				return;
			}
			if unit
				&& self.u_class != UnitPrototype::AIR
				&& !(tile.has_city() && tile.city_owner(gs) == self.u_owner)
			{
				let impassable = self.terrain_impassable(gs, terrain);
				if self.u_class == UnitPrototype::SEA {
					if !water || impassable {
						return;
					}
					to.check_corners = true;
				} else if water || (impassable && !road) {
					return;
				} else if impassable {
					to.requires |= ROAD;
				}
			}
			if self.rules && flags & PathFlag::NO_WAR_UNITS != 0 {
				let occupier = combat_occupier_at(gs, x, y, player, false);
				if occupier >= 0 && at_war(gs, player, occupier) {
					return;
				}
			}
			// Enemy scans start at neighbour 1. The original ring comparison
			// therefore compares two zeroes even for AWAY_FROM_ENEMIES.
			if self.u_checks_enemies
				&& !has_defender(gs, &gs.tiles[tile_ref], -1, i32::from(water))
				&& Leader::find_enemy_near_memo(
					gs,
					player,
					x as u32,
					y as u32,
					true,
					self.u_enemy_at_war_only,
					false,
					true,
					false,
					self.u_enemy_reach,
					&mut 0,
				) as u8
					!= 0
			{
				return;
			}
			to.rule = EntryRule::Move;
			to.sinks = unit
				&& self.rules
				&& ((terrain == Tile::SEA && !self.unit_safe_at_sea(gs))
					|| (terrain == Tile::OCEAN && !self.unit_safe_in_ocean(gs)));
			if barricade {
				to.cost = self.u_moves_left * self.rate;
			} else {
				to.connections = from.connections;
				to.ashore =
					self.u_class == UnitPrototype::SEA && !water && !self.u_all_terrain_as_roads;
				to.cost = if self.u_all_terrain_as_roads {
					1
				} else if unit
					&& (self.u_class == UnitPrototype::AIR || self.ignores_terrain(gs, terrain))
				{
					self.rate
				} else {
					gs.tiles[tile_ref].movement_cost(gs) * self.rate
				};
			}
		}

		let tile = &gs.tiles[tile_ref];
		to.railroad = rail;
		let ground = if held == player {
			1u32
		} else if foreign {
			3
		} else {
			2
		};
		let crowd = if self.u_is_offence && tile.has_units() {
			count_units_at(gs, x, y, OF_TYPE, self.u_type, -1, -1) / 4
		} else {
			0
		};
		let base = ground.wrapping_add(crowd as u32);
		to.penalty = base;
		if flags & PathFlag::BY_TERRAIN != 0 {
			to.penalty = base.wrapping_add(tile.movement_cost(gs) as u32);
		} else if self.ai && !self.roads {
			let defence = tile
				.defence_bonus(gs)
				.wrapping_add(building_defence_bonus_on(gs, tile, player, true));
			let exposed =
				|river: i32| (river.wrapping_sub(defence).wrapping_add(100) / 5).clamp(0, 40);
			to.penalty = base.wrapping_add(exposed(0) as u32);
			if goal {
				to.river_penalty =
					base.wrapping_add(exposed(gs.scenario.rules.river_defence_bonus) as u32);
				return;
			}
		}
		to.river_penalty = to.penalty;
	}
}

impl Arrival {
	#[inline]
	fn step_cost(
		&self,
		gs: &GameState,
		ctx: &SearchContext,
		from: Departure,
		here: &Neighbours,
		direction: i32,
		left: i32,
	) -> i32 {
		if from.blocked {
			return -1;
		}
		match self.rule {
			EntryRule::Blocked => return -1,
			EntryRule::Unexplored => return self.cost.max(ctx.rate.min(left)),
			EntryRule::Move => {}
		}
		if self.requires & !from.provides != 0 {
			return -1;
		}
		if self.check_corners && from.water && direction & 1 == 0 {
			// The four diagonal neighbours come first, in clockwise
			// order. A ship needs water on either side of the crossing.
			let water = |d: usize| {
				let i = here.adjacent[d];
				i != u16::MAX && gs.tiles[gs.scenario.map.tile_unchecked(i32::from(i))].is_water()
			};
			let side = direction as usize / 2;
			if !water(side - 1) && !water(side % 4) {
				return -1;
			}
		}
		let connections = from.connections & self.connections;
		let cost = if connections != 0 && from.unbridged & (1 << (direction & 7)) == 0 {
			i32::from(connections & BY_RAIL == 0)
		} else if self.ashore && from.water {
			ctx.rate
		} else {
			self.cost
		};
		if !ctx.rules || ctx.u.is_none() {
			cost
		} else if self.sinks && left <= cost {
			-1
		} else {
			cost.min(left)
		}
	}
}

/// Keep the reusable storage together with the unit and movement rules
/// for this search. Nested searches borrow different slots.
struct CachedSearch {
	ctx: SearchContext,
	tiles: PathTileMemo,
}

impl PathTileMemos {
	fn begin(
		gs: &mut GameState,
		unit: Option<UnitRef>,
		player: i32,
		flags: u32,
		to: i32,
	) -> Option<CachedSearch> {
		let slot = gs.path_tile_memos.depth;
		gs.path_tile_memos.depth += 1;
		if slot >= PATH_MEMO_DEPTHS
			|| scan_memo_mode() == MemoMode::Off
			|| !SearchGrid::distinct_neighbours(&gs.scenario.map)
		{
			return None;
		}
		let mut tiles = gs.path_tile_memos.memos[slot as usize]
			.take()
			.unwrap_or_else(PathTileMemo::new);
		tiles.restart();
		Some(CachedSearch {
			ctx: SearchContext::new(gs, unit, player, flags, to),
			tiles,
		})
	}

	fn end(&mut self, search: Option<CachedSearch>) {
		self.depth -= 1;
		if let Some(search) = search {
			self.memos[self.depth as usize] = Some(search.tiles);
		}
	}
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
struct StepPrice {
	cost: i32,
	total: u32,
	railroad: bool,
}

impl CachedSearch {
	fn frontier_index(&mut self) -> Option<&mut FrontierIndex> {
		(!self.ctx.roads).then_some(&mut self.tiles.frontier_index)
	}

	#[inline]
	fn price(
		&mut self,
		gs: &mut GameState,
		here: &Neighbours,
		at: &Neighbours,
		current: PathStep,
		from: Departure,
		there: i32,
		direction: i32,
	) -> StepPrice {
		let dest = &self.tiles.at(gs, &mut self.ctx, at, there).to;
		let cost = dest.step_cost(
			gs,
			&self.ctx,
			from,
			here,
			direction,
			i32::from(current.moves_left()),
		);
		let penalty = if there == self.ctx.goal && from.rivers & (1 << (direction & 7)) != 0 {
			dest.river_penalty
		} else {
			dest.penalty
		};
		let total = current
			.cost
			.wrapping_add((cost as u32) << 16)
			.wrapping_add(penalty);
		StepPrice {
			cost,
			total,
			railroad: dest.railroad,
		}
	}
}

/// The independent calculation for uncached searches and for checking
/// the memo on every edge, including impassable steps.
#[cold]
fn full_step_price(
	cx: &mut Cx<'_>,
	here: i32,
	there: i32,
	to: i32,
	direction: i32,
	unit: Option<UnitRef>,
	player: i32,
	flags: u32,
) -> StepPrice {
	let map = &cx.gs.scenario.map;
	let pos = map.tile_coords(here, "PathManager::compute_path");
	let (dx, dy) = neighbor_offset(direction);
	let (nx, ny) = (map.wrap_x(pos.x + dx), map.wrap_y(pos.y + dy));
	let kept = flags & PathFlag::KEEP_ARRAYS != 0;
	let cost = PathManager::step_cost(
		cx,
		pos.x,
		pos.y,
		nx,
		ny,
		unit,
		player,
		flags,
		direction,
		Some(kept),
	);
	if cost < 0 {
		return StepPrice {
			cost,
			..Default::default()
		};
	}
	let gs = &*cx.gs;
	let at_cost = steps_of(&gs.path_manager, kept)[here as usize].cost;
	let here_tile = gs.scenario.map.tile(gs, here);
	let tile = gs.scenario.map.tile(gs, there);
	let roads = flags & PathFlag::ROADS_ONLY != 0;
	let full_held = i32::from(gs.tiles[tile].territory());
	let full_ground = if full_held == player {
		1
	} else if full_held == 0 || has_passage(gs, player, full_held) {
		2
	} else {
		3
	};
	let full_ai = !is_human(gs, player);
	let full_crowd = match unit {
		Some(u)
			if full_ai
				&& scenario::unit_type(gs, gs.units[u].r#type).ai_strategies & OFFENCE != 0 =>
		{
			let r#type = gs.units[u].r#type;
			count_units_at(gs, nx, ny, OF_TYPE, r#type, -1, -1) / 4
		}
		_ => 0,
	};
	let mut full_exposed = 0;
	if full_ai && flags & PathFlag::BY_TERRAIN == 0 && !roads {
		let mut river = 0;
		if there == to {
			let bit = if direction != 8 { direction } else { 0 };
			if (1u32 << bit) & u32::from(gs.tiles[here_tile].rivers()) & 0xff != 0 {
				river = gs.scenario.rules.river_defence_bonus;
			}
		}
		let buildings = building_defence_bonus_at(gs, nx, ny, player);
		let lack = ((river as u32)
			.wrapping_sub(gs.tiles[tile].defence_bonus(gs) as u32)
			.wrapping_sub(buildings as u32)
			.wrapping_add(100) as i32)
			/ 5;
		full_exposed = lack.clamp(0, 40);
	}
	let full_terrain = if flags & PathFlag::BY_TERRAIN != 0 {
		gs.tiles[tile].movement_cost(gs) as u32
	} else {
		0
	};
	let full_total = ((cost as u32) << 16)
		.wrapping_add(at_cost)
		.wrapping_add(full_terrain)
		.wrapping_add(full_exposed as u32)
		.wrapping_add(full_crowd as u32)
		.wrapping_add(full_ground as u32);
	let railroad = gs.tiles[tile].has_railroad(gs, 0)
		&& !(full_held > 0 && full_held != player && !has_passage(gs, player, full_held));
	StepPrice {
		cost,
		total: full_total,
		railroad,
	}
}

#[cold]
fn check_price(
	price: StepPrice,
	expected: StepPrice,
	here: u32,
	there: i32,
	direction: i32,
	player: i32,
	flags: u32,
) {
	if price.cost != expected.cost || (price.cost >= 0 && price != expected) {
		fatal(format_args!(
			"path search memo: {here}->{there} dir {direction} player {player} flags {flags:#x} got {price:?}, full {expected:?}"
		));
	}
}

/// Cold deterministic-mode cross-check of the frontier index's insertion
/// point.
fn check_frontier_before(frontier: &[PathStep], estimate: u32, before: u32) {
	let mut full_before = 0;
	let mut j = u32::from(frontier[0].next);
	while j != 0 && estimate >= frontier[j as usize].estimate {
		full_before = j;
		j = u32::from(frontier[j as usize].next);
	}
	if before != full_before {
		fatal(format_args!(
			"path search frontier index: estimate {estimate:#x} gave before={before}, full={full_before}"
		));
	}
}

impl Unit {
	/// Adds a direction to the end of its path, dropping the first where the
	/// path is full. The original moves the path a byte at a time, forwards.
	pub fn add_path_step(&mut self, direction: i8) {
		let n = self.path_length;
		let len = self.path.len();
		if n < len as i32 {
			self.path[n as usize] = direction;
			self.path_length = n + 1;
			return;
		}
		for i in 0..len - 1 {
			self.path[i] = self.path[i + 1];
		}
		self.path[len - 1] = direction;
	}
}

impl PathManager {
	/// Road searches only label tiles. Every usable step costs zero and
	/// goes to the head of the list, so a stack visits the same tiles in
	/// the same order without building paths in the scratch arrays.
	pub(super) fn connect_roads(cx: &mut Cx<'_>, x: i32, y: i32, player: i32) {
		let map = &cx.gs.scenario.map;
		if !SearchGrid::distinct_neighbours(map) || scan_memo_mode() == MemoMode::Off {
			Self::compute_path(cx, x, y, -1, -1, None, player, PathFlag::ROADS_ONLY, None);
			return;
		}
		let start = map.tile_index(x, y);
		if !cx.gs.tiles[map.tile_unchecked(start)].is_trade_road(cx.gs, player as u8) {
			return;
		}
		let city = cx.gs.cities[city_at(cx.gs, x, y).expect("a road search starts at a city")].id;
		let grid = cx.gs.path_tile_memos.grid.for_map(map);
		// During a partial rebuild other cities' labels can still be on
		// the network. Only visits in this search count.
		let mut seen = [0u64; MAX_TILES as usize / 64];
		seen[start as usize / 64] |= 1 << (start & 63);
		let mut stack = vec![start as u16];
		while let Some(i) = stack.pop() {
			let tile = map.tile_unchecked(i32::from(i));
			cx.gs.tiles[tile].connected_city[player as usize] = city as i16;
			if let Some(trade) = &mut cx.gs.scenario_trade {
				trade.roads[city as usize].push(tile);
			}
			for &j in &grid[i as usize].adjacent {
				let word = &mut seen[j as usize / 64];
				let bit = 1 << (j & 63);
				if j == u16::MAX || *word & bit != 0 {
					continue;
				}
				*word |= bit;
				if cx.gs.tiles[map.tile_unchecked(i32::from(j))].is_trade_road(cx.gs, player as u8)
				{
					stack.push(j);
				}
			}
		}
	}

	/// 0x00581330: of the kept searches' steps or the others', the tile's
	/// direction back where the search reached it, else 0.
	pub fn next_direction(&self, x: i32, y: i32, kept: u8) -> i32 {
		let table = steps_of(self, kept != 0);
		let index = (self.map_width / 2) * y + x / 2;
		let flags = table[index as usize].flags;
		if flags & PathStep::REACHED == 0 {
			return 0;
		}
		((flags >> PathStep::BACK_SHIFT) & 7) as i32 + 1
	}

	/// The game's trade net's cost of a step, the search's steps its kept
	/// arrays' (Some(true)) or its scratch ones' (Some(false)), or none.
	pub fn step_cost(
		cx: &mut Cx<'_>,
		x: i32,
		y: i32,
		to_x: i32,
		to_y: i32,
		unit: Option<UnitRef>,
		player: i32,
		flags: u32,
		mut direction: i32,
		steps_kept: Option<bool>,
	) -> i32 {
		let rules = flags & PathFlag::TERRAIN_ONLY == 0;
		let half = (cx.gs.path_manager.map_width / 2) as u32;
		let from = half.wrapping_mul(y as u32).wrapping_add((x / 2) as u32) as i32;
		let to = half
			.wrapping_mul(to_y as u32)
			.wrapping_add((to_x / 2) as u32) as i32;
		let map = &cx.gs.scenario.map;
		let on_map = |px: i32, py: i32| px >= 0 && px < map.width && py >= 0 && py < map.height;
		if !on_map(to_x, to_y) || !on_map(x, y) {
			return -1;
		}
		if !(1..=8).contains(&direction) {
			return -1;
		}
		if direction == 8 {
			direction = 0;
		}
		let dx = map.distance_x(x, to_x);
		let dy = map.distance_y(y, to_y);
		if ((dx as u32).wrapping_add(dy as u32) as i32) / 2 != 1 {
			return -1;
		}
		let here = map.tile(cx.gs, from);
		let there = map.tile(cx.gs, to);
		let rate = cx.gs.scenario.rules.road_movement_rate;
		let step_of = |gs: &GameState| {
			moves_left_at(
				gs,
				steps_kept.expect("a search's steps, which give the moves left"),
				from,
			)
		};
		// Whether a human player's unit acts as the player sees it: one not
		// automated.
		let by_sight = |gs: &GameState, unit_ref: UnitRef| {
			is_human(gs, gs.units[unit_ref].owner) && gs.units[unit_ref].automated == 0
		};

		if rules {
			if let Some(unit_ref) = unit {
				// Whether it may leave its tile: one held by another player it
				// can only fight its way out of.
				let gs = &mut *cx.gs;
				if !by_sight(gs, unit_ref) {
					let h = holder_at(gs, x, y, player, true);
					if h >= 0 && h != player {
						if flags & PathFlag::MAY_ATTACK == 0
							|| !enemy_of(gs, unit_ref, h, false)
							|| Unit::attack_strength(gs, unit_ref) == 0
						{
							return -1;
						}
						let water = i32::from(gs.tiles[here].is_water());
						if count_units_at(gs, x, y, DEFENDERS, player, water, -1) > 0 {
							return -1;
						}
					}
				} else if in_sight(gs, player, x, y) {
					let h = holder_at(gs, x, y, player, true);
					if h >= 0 && h != player {
						return -1;
					}
				} else if explored(gs, player, x, y) {
					let city = city_owner_at(gs, x, y);
					if city >= 0 && city != player {
						return -1;
					}
					let building = building_owner_at(gs, x, y);
					if building >= 0 && building != player {
						return -1;
					}
					if gs.tiles[here].has_barbarian_camp(player as u32) {
						return -1;
					}
				}
				// A unit that cannot sink at sea steps onto a tile the player
				// has not explored for a move at most (or the moves it has
				// left at the start, if fewer), or onto a barricade there of a
				// player it has no right of passage from for its moves left
				// this turn, if more.
				if flags & PathFlag::CAP_UNEXPLORED_COST != 0 {
					let owner = gs.units[unit_ref].owner;
					let safe = (!ability(gs, unit_ref, UnitPrototype::SINKS_AT_SEA)
						|| knows(gs, owner, Tech::SEA_TRADE)
						|| safe_at_sea(gs, owner))
						&& (!ability(gs, unit_ref, UnitPrototype::SINKS_IN_OCEAN)
							|| knows(gs, owner, Tech::OCEAN_TRADE));
					if safe && !explored(gs, player, to_x, to_y) {
						let mut most = step_of(gs);
						if rate < most {
							most = rate;
						}
						let held = i32::from(gs.tiles[there].territory());
						if gs.tiles[there].has_barricade(0)
							&& i32::from(gs.tiles[there].territory()) != player
							&& !has_passage(gs, player, held)
							&& inlined_moves_left(gs, unit_ref) * rate > most
						{
							return inlined_moves_left(gs, unit_ref) * rate;
						}
						return most;
					}
				}
			}
			let gs = &mut *cx.gs;
			if flags & PathFlag::ROADS_ONLY != 0 {
				return if gs.tiles[there].is_trade_road(gs, player as u8) {
					0
				} else {
					-1
				};
			}
			if (is_human(gs, player) || flags & PathFlag::SEA_TRADE != 0)
				&& (!explored(gs, player, x, y) || !explored(gs, player, to_x, to_y))
			{
				return -1;
			}
			if flags & PathFlag::NO_WAR_UNITS != 0 {
				let occupier = combat_occupier_at(gs, to_x, to_y, player, false);
				if occupier >= 0 && at_war(gs, player, occupier) {
					return -1;
				}
			}
		}

		if let Some(unit_ref) = unit {
			let gs = &mut *cx.gs;
			// Units that cannot defend themselves keep away from the enemies
			// they fear: those near the destination, unless the step leaves
			// them no nearer to it [what the original means to compare: its
			// rings are all 0, so no such step is allowed].
			if rules
				&& flags & PathFlag::NEAR_ENEMIES == 0
				&& Unit::defence_strength(gs, unit_ref) == 0
				&& (!is_human(gs, gs.units[unit_ref].owner)
					|| gs.units[unit_ref].automated != 0
					|| gs.units[unit_ref].orders == Unit::EXPLORE)
			{
				let water = i32::from(gs.tiles[there].is_water());
				if count_units_at(gs, to_x, to_y, DEFENDERS, -1, water, -1) == 0 {
					let strategies =
						scenario::unit_type(gs, gs.units[unit_ref].r#type).ai_strategies;
					let reach = if strategies & TERRAFORM != 0 {
						WORKER_NEIGHBOURS
					} else {
						NEIGHBOURS
					};
					let mut to_found = 0;
					let mut from_found = 0;
					if enemy_near(gs, unit_ref, player, to_x, to_y, reach, &mut to_found) {
						if flags & PathFlag::AWAY_FROM_ENEMIES == 0 {
							return -1;
						}
						if !enemy_near(gs, unit_ref, player, x, y, reach, &mut from_found) {
							return -1;
						}
						let ring_from = ring(from_found);
						if ring(to_found) <= ring_from {
							return -1;
						}
					}
				}
			}
			// Whether it may enter the destination: one held by another player
			// only to attack, a human's unit as its owner sees the tile and
			// only a player it is at war with.
			let mut h = -1;
			let sees = by_sight(gs, unit_ref);
			if sees {
				if in_sight(gs, player, to_x, to_y) {
					h = holder_at(gs, to_x, to_y, player, true);
				} else if explored(gs, player, to_x, to_y) {
					h = city_owner_at(gs, to_x, to_y);
					if h == -1 {
						h = building_owner_at(gs, to_x, to_y);
					}
					if h == -1 && gs.tiles[there].has_barbarian_camp(player as u32) {
						h = 0;
					}
				}
			} else {
				h = holder_at(gs, to_x, to_y, player, true);
			}
			if h >= 0 && h != player {
				if flags & PathFlag::MAY_ATTACK == 0 {
					return -1;
				}
				if if sees {
					!at_war(gs, player, h)
				} else {
					!enemy_of(gs, unit_ref, h, true)
				} {
					return -1;
				}
				if Unit::attack_strength(gs, unit_ref) == 0 {
					return -1;
				}
			}
			if Unit::cannot_get_to(cx, unit_ref, x, y, to_x, to_y, false) != 0 {
				return -1;
			}
		}

		let gs = &mut *cx.gs;
		let held_here = i32::from(gs.tiles[here].territory());
		let held_there = i32::from(gs.tiles[there].territory());
		// Another player's territory that the player has no right of passage
		// into.
		let foreign = |gs: &GameState, tile_owner: i32| {
			tile_owner > 0 && tile_owner != player && !has_passage(gs, player, tile_owner)
		};
		if rules {
			if flags & PathFlag::OWN_GROUND != 0
				&& !foreign(gs, held_here)
				&& foreign(gs, held_there)
			{
				return -1;
			}
			if flags & PathFlag::NO_WAR_GROUND != 0
				&& !(held_here > 0 && at_war(gs, player, held_here))
				&& held_there > 0
				&& at_war(gs, player, held_there)
			{
				return -1;
			}
			if flags & PathFlag::IRRIGABLE != 0 {
				let bonus = gs.tiles[there].irrigation_bonus(gs);
				if !gs.tiles[there].has_city() && bonus == 0 {
					return -1;
				}
			}
			if flags & PathFlag::SEA_TRADE != 0 {
				// Trade by sea: from water or a city to water or a city, the
				// sea with its tech or a wonder of safe sea travel, the ocean
				// with its tech, and not into the waters of an enemy.
				if held_there > 0 && at_war(gs, player, held_there) {
					return -1;
				}
				let port = |tile: TileRef| gs.tiles[tile].is_water() || gs.tiles[tile].has_city();
				if !port(here) || !port(there) {
					return -1;
				}
				let terrain = |tile: TileRef| gs.tiles[tile].terrain_type();
				if (terrain(here) == Tile::SEA || terrain(there) == Tile::SEA)
					&& !knows(gs, player, Tech::SEA_TRADE)
					&& !safe_at_sea(gs, player)
				{
					return -1;
				}
				if (terrain(here) == Tile::OCEAN || terrain(there) == Tile::OCEAN)
					&& !knows(gs, player, Tech::OCEAN_TRADE)
				{
					return -1;
				}
			}
			if flags & PathFlag::AVOID_BORDER_THREATS != 0 {
				let threatened = |owner: i32| {
					owner > 0 && owner != player && border_threats_from(gs, player, owner) > 0
				};
				if !threatened(held_here) && threatened(held_there) {
					return -1;
				}
			}
		}

		// The cost: none along a railroad, a third of a move along a road (but
		// over a river without bridges, or into territory it has no right of
		// passage into), else the terrain's, a whole move for an air unit,
		// for a sea unit going ashore and onto a terrain the unit ignores, a
		// third for one that takes all terrain as roads.
		let along = |gs: &GameState, connected: bool| {
			if !connected {
				return false;
			}
			if (1u32 << direction) & u32::from(gs.tiles[here].rivers()) & 0xff != 0
				&& !knows(gs, player, Tech::BRIDGES)
			{
				return false;
			}
			!foreign(gs, held_here) && !foreign(gs, held_there)
		};
		let terrain_cost = |gs: &GameState| gs.tiles[there].movement_cost(gs) * rate;
		let unit_cost = |gs: &mut GameState, by_sea: bool| {
			let Some(unit_ref) = unit else {
				return terrain_cost(gs);
			};
			if ability(gs, unit_ref, UnitPrototype::ALL_TERRAIN_AS_ROADS) {
				return 1;
			}
			let cls = scenario::unit_type(gs, gs.units[unit_ref].r#type).unit_class;
			if by_sea
				&& cls == UnitPrototype::SEA
				&& !gs.tiles[map::tile_at(gs, to_x, to_y)].is_water()
			{
				return rate;
			}
			if scenario::unit_type(gs, gs.units[unit_ref].r#type).unit_class == UnitPrototype::AIR {
				return rate;
			}
			let terrain = gs.tiles[there].terrain_type();
			if Unit::ignores_movement_cost(gs, unit_ref, terrain) != 0 {
				return rate;
			}
			terrain_cost(gs)
		};
		let water_to = gs.tiles[gs.scenario.map.tile_at(gs, to_x, to_y)].is_water();
		let water_from = gs.tiles[gs.scenario.map.tile_at(gs, x, y)].is_water();
		let mut cost = if water_to || water_from {
			unit_cost(gs, true)
		} else if along(
			gs,
			gs.tiles[here].has_railroad(gs, 0) && gs.tiles[there].has_railroad(gs, 0),
		) {
			0
		} else if along(
			gs,
			gs.tiles[here].has_road(gs, 0) && gs.tiles[there].has_road(gs, 0),
		) {
			1
		} else {
			unit_cost(gs, false)
		};
		// Into a barricade of a player it has no right of passage from, all
		// its moves left.
		if let Some(unit_ref) = unit
			&& held_there != player
			&& !has_passage(gs, player, held_there)
			&& gs.tiles[there].has_barricade(0)
		{
			cost = inlined_moves_left(gs, unit_ref) * rate;
		}

		let Some(unit_ref) = unit else {
			return cost;
		};
		if !rules || steps_kept.is_none() {
			return cost;
		}
		// Onto a sea or ocean it may sink in, only with more moves left than
		// the step costs; and never more than the moves left.
		let left = step_of(gs);
		let owner = gs.units[unit_ref].owner;
		if gs.tiles[there].terrain_type() == Tile::SEA
			&& ability(gs, unit_ref, UnitPrototype::SINKS_AT_SEA)
			&& !knows(gs, owner, Tech::SEA_TRADE)
			&& !safe_at_sea(gs, owner)
			&& left <= cost
		{
			return -1;
		}
		if gs.tiles[there].terrain_type() == Tile::OCEAN
			&& ability(gs, unit_ref, UnitPrototype::SINKS_IN_OCEAN)
			&& !knows(gs, owner, Tech::OCEAN_TRADE)
			&& left <= cost
		{
			return -1;
		}
		if cost < left { cost } else { left }
	}

	/// The first step's direction (1 to 8, or 0 if unreachable), and the cost
	/// to `length`.
	///
	/// The search is Dijkstra's over the tiles, with a frontier ordered by
	/// the cost so far and the distance left: steps[t] holds what it knows
	/// of tile t, and frontier[1..] the tiles to explore, a list from
	/// frontier[0].next whose free records start at the count (and run on to
	/// unused ones). A tile's link is its frontier item's previous, so that
	/// an item can be taken out when a cheaper way to the tile turns up.
	pub fn compute_path(
		cx: &mut Cx<'_>,
		x: i32,
		y: i32,
		to_x: i32,
		to_y: i32,
		unit: Option<UnitRef>,
		player: i32,
		flags: u32,
		mut length: Option<&mut i32>,
	) -> i32 {
		let half = (cx.gs.path_manager.map_width / 2) as u32;
		let index =
			|px: i32, py: i32| half.wrapping_mul(py as u32).wrapping_add((px / 2) as u32) as i32;
		let from = index(x, y);
		let to = index(to_x, to_y);
		if let Some(length) = length.as_deref_mut() {
			*length = -1;
		}
		if x == to_x && y == to_y {
			if let Some(length) = length {
				*length = 0;
			}
			return 0;
		}
		let rate = cx.gs.scenario.rules.road_movement_rate;
		let tile = |gs: &GameState, i: i32| gs.scenario.map.tile(gs, i);
		// A unit that sinks there goes nowhere onto the sea or the ocean
		// without the tech or the wonder that make it safe.
		{
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			if let Some(unit_ref) = unit
				&& to_x >= 0
				&& to_x < map.width
				&& to_y >= 0
				&& to_y < map.height
			{
				let owner = gs.units[unit_ref].owner;
				let terrain = gs.tiles[tile(gs, to)].terrain_type();
				if terrain == Tile::SEA
					&& Unit::has_ability(gs, unit_ref, UnitPrototype::SINKS_AT_SEA as i32)
					&& !Leader::has_tech_flag(gs, owner, Tech::SEA_TRADE)
					&& Leader::count_wonders_with_flag(gs, owner, Building::SAFE_SEA_TRAVEL, None)
						== 0
				{
					return 0;
				}
				if gs.tiles[tile(gs, to)].terrain_type() == Tile::OCEAN
					&& Unit::has_ability(gs, unit_ref, UnitPrototype::SINKS_IN_OCEAN as i32)
					&& !Leader::has_tech_flag(gs, owner, Tech::OCEAN_TRADE)
				{
					return 0;
				}
			}
		}
		let roads = flags & PathFlag::ROADS_ONLY != 0;
		let mut city: i16 = 0;
		if roads {
			let gs = &*cx.gs;
			if !gs.tiles[tile(gs, from)].is_trade_road(gs, player as u8) {
				return 0;
			}
			let at = city_at(gs, x, y).expect("the city a road search starts from");
			city = gs.cities[at].id as i16;
		}
		// A sea unit that does not take all terrain as roads estimates the
		// distance left in moves, the others in tiles (by railroad) or in
		// move points.
		let at_sea = unit.is_some_and(|u| {
			let gs = &*cx.gs;
			scenario::unit_type(gs, gs.units[u].r#type).unit_class == UnitPrototype::SEA
				&& !Unit::has_ability(gs, u, UnitPrototype::ALL_TERRAIN_AS_ROADS as i32)
		});

		let kept = flags & PathFlag::KEEP_ARRAYS != 0;
		let net = &cx.gs.path_manager;
		if !kept
			|| net.key_x != x
			|| net.key_y != y
			|| net.key_unit != unit
			|| net.key_player != player
			|| (net.key_flags ^ flags) & !PathFlag::NEW_PATH != 0
		{
			let moves = unit.map(|u| {
				let gs = &*cx.gs;
				let moves = inlined_moves_left(gs, u);
				if moves == 0 {
					Unit::max_move_points(gs, u)
				} else {
					moves
				}
			});
			let net = &mut cx.gs.path_manager;
			if kept {
				net.key_x = x;
				net.key_unit = unit;
				net.key_y = y;
				net.key_player = player;
				net.key_flags = flags;
			}
			// Both arrays cleared, and the start the frontier's one item.
			let mut a = arrays(net, kept);
			let writes = &mut cx.gs.path_tile_memos.writes[kept as usize];
			writes.clear(&mut a);
			writes.record(from as usize, 1);
			if roads {
				// Inserting at the head of an empty road frontier writes
				// the link at step zero through frontier[0].
				writes.record(0, 0);
			}
			a.frontier[0].next = 1;
			let start = &mut a.frontier[1];
			start.flags = PathStep::IN_FRONTIER;
			start.cost = 0;
			start.estimate = 0;
			if let Some(moves) = moves {
				start.flags =
					(start.flags & 0xff00_ffff) | (moves as u32 & 0xff) << PathStep::MOVES_SHIFT;
			}
			start.link = from as u16;
			start.next = 0;
			let start = *start;
			let first = &mut a.steps[from as usize];
			copy(first, &start);
			first.link = 0;
			*a.free = 2;
		}

		// A goal whose step is outside the array, as a unit's cleared go-to
		// (-1, -1) gives, is never reached; the original reads out-of-bounds
		// heap memory there.
		let goal_in = (to as u32) < u32::from(cx.gs.scenario.map.tile_count);
		let needs_expansion = |net: &PathManager| {
			let a = (steps_of(net, kept), frontier_of(net, kept));
			(roads || !goal_in || a.0[to as usize].flags & PathStep::REACHED == 0)
				&& a.1[0].next != 0
		};
		if needs_expansion(&cx.gs.path_manager) {
			// The search's enemy scans and per-tile queries remembered while it
			// explores, which changes nothing they read; they end before the
			// unit's path is written. Deferred until the first expansion so
			// kept-search hits avoid constructing the search context or
			// rebuilding the frontier index.
			let remembered_scans = Scope::new(cx.gs);
			let check = scan_memo_mode() == MemoMode::Check;
			let mut cached = PathTileMemos::begin(cx.gs, unit, player, flags, to);
			if let Some(index) = cached.as_mut().and_then(CachedSearch::frontier_index) {
				index.rebuild(frontier_of(&cx.gs.path_manager, kept));
			}
			let map = &cx.gs.scenario.map;
			let (map_width, map_height) = (map.width, map.height);
			let wraps_x = map.wrap_flags & Civ3World::WRAPS_X != 0;
			let wraps_y = map.wrap_flags & Civ3World::WRAPS_Y != 0;
			let grid = cx.gs.path_tile_memos.grid.for_map(map);
			loop {
				// The frontier's first item, the cheapest, reached.
				let a = arrays(&mut cx.gs.path_manager, kept);
				let k = u32::from(a.frontier[0].next);
				let current = a.frontier[k as usize];
				let here = u32::from(current.link);
				let neighbours = &grid[here as usize];
				a.steps[here as usize].flags |= PathStep::REACHED;
				if let Some(frontier_index) = cached.as_mut().and_then(CachedSearch::frontier_index)
				{
					frontier_index.on_remove(a.frontier, k, 0, current.estimate);
				}
				if current.next != 0 {
					let link = a.frontier[current.next as usize].link;
					a.steps[link as usize].link = 0;
				}
				a.frontier[0].next = current.next;
				a.frontier[k as usize].next = *a.free as u16;
				*a.free = k as i32;
				if roads {
					let here_tile = tile(cx.gs, here as i32);
					cx.gs.tiles[here_tile].connected_city[player as usize] = city;
					if let Some(trade) = &mut cx.gs.scenario_trade {
						trade.roads[city as usize].push(here_tile);
					}
				}
				let departure = cached
					.as_mut()
					.map(|search| {
						search
							.tiles
							.at(cx.gs, &mut search.ctx, neighbours, here as i32)
							.from
					})
					.unwrap_or_default();

				for (offset, &index) in neighbours.adjacent.iter().enumerate() {
					let direction = PATH_EXPLORE_ORDER[offset];
					if index == u16::MAX {
						continue;
					}
					let there = i32::from(index);
					let next = steps_of(&cx.gs.path_manager, kept)[there as usize];
					if next.flags & PathStep::REACHED != 0 {
						continue;
					}
					if roads && next.flags & PathStep::IN_FRONTIER != 0 {
						continue;
					}
					let dest = &grid[index as usize];
					let full = |cx: &mut Cx<'_>| {
						full_step_price(cx, here as i32, there, to, direction, unit, player, flags)
					};
					let price = if let Some(search) = &mut cached {
						let price = search.price(
							cx.gs, neighbours, dest, current, departure, there, direction,
						);
						if check {
							check_price(price, full(cx), here, there, direction, player, flags);
						}
						price
					} else {
						full(cx)
					};
					let StepPrice {
						cost,
						total,
						railroad,
					} = price;
					if cost < 0
						|| (next.flags & PathStep::IN_FRONTIER != 0
							&& total as i32 >= next.cost as i32)
					{
						continue;
					}
					let left = i32::from(current.moves_left());
					let mut moves = left - cost;
					if moves == 0
						&& let Some(unit_ref) = unit
					{
						moves = match &cached {
							Some(search) => search.ctx.u_max_moves,
							None => Unit::max_move_points(cx.gs, unit_ref),
						};
						if check && moves != Unit::max_move_points(cx.gs, unit_ref) {
							fatal(format_args!("path search memo: max_move_points disagreed"));
						}
					}
					let (nx, ny) = if cached.is_some() {
						(i32::from(dest.x), i32::from(dest.y))
					} else {
						let (dx, dy) = neighbor_offset(direction);
						(
							wrap_coord(i32::from(neighbours.x) + dx, map_width, wraps_x),
							wrap_coord(i32::from(neighbours.y) + dy, map_height, wraps_y),
						)
					};
					let left = ((span(nx, to_x, map_width, wraps_x)
						+ span(ny, to_y, map_height, wraps_y))
						/ 2) as u32;
					let estimate = if at_sea {
						(left.wrapping_mul(rate as u32) << 16).wrapping_add(total)
					} else if railroad {
						left.wrapping_add(total)
					} else {
						(left << 16).wrapping_add(total)
					};
					let back =
						((OPPOSITE[direction as usize] - 1) as u32 & 7) << PathStep::BACK_SHIFT;

					let path_arrays = arrays(&mut cx.gs.path_manager, kept);
					let listed = next.flags & PathStep::IN_FRONTIER != 0;
					let mut flags = (next.flags & 0xf8ff_ffff) | back | PathStep::IN_FRONTIER;
					if unit.is_some() {
						flags =
							(flags & 0xff00_ffff) | (moves as u32 & 0xff) << PathStep::MOVES_SHIFT;
					}
					let step = PathStep {
						flags,
						cost: total,
						estimate,
						..next
					};
					path_arrays.steps[there as usize] = step;

					// Its frontier item: the one it has, taken out of the list,
					// or a free one.
					let i;
					if listed {
						let before_rm = u32::from(next.link);
						i = u32::from(path_arrays.frontier[before_rm as usize].next);
						if let Some(frontier_index) =
							cached.as_mut().and_then(CachedSearch::frontier_index)
						{
							let old = path_arrays.frontier[i as usize].estimate;
							frontier_index.on_remove(path_arrays.frontier, i, before_rm, old);
						}
						let after = path_arrays.frontier[i as usize].next;
						if after != 0 {
							let link = path_arrays.frontier[after as usize].link;
							path_arrays.steps[link as usize].link = before_rm as u16;
						}
						path_arrays.frontier[before_rm as usize].next = after;
					} else {
						i = *path_arrays.free as u32;
						cx.gs.path_tile_memos.writes[kept as usize]
							.record(there as usize, i as usize);
						let spare = path_arrays.frontier[i as usize].next;
						*path_arrays.free = if spare != 0 {
							i32::from(spare)
						} else {
							(i + 1) as i32
						};
					}
					path_arrays.frontier[i as usize] = PathStep {
						link: there as u16,
						..step
					};
					// In the list: first for the roads' search, else in order of
					// the estimate.
					let mut before = 0;
					if roads {
						path_arrays.steps[there as usize].link = 0;
						let head_next = path_arrays.frontier[0].next;
						let link = path_arrays.frontier[head_next as usize].link;
						path_arrays.steps[link as usize].link = i as u16;
					} else {
						if let Some(frontier_index) =
							cached.as_mut().and_then(CachedSearch::frontier_index)
						{
							before = frontier_index.find_before_and_insert(
								path_arrays.frontier,
								i,
								estimate,
							);
							if check {
								check_frontier_before(path_arrays.frontier, estimate, before);
							}
						} else {
							let mut j = u32::from(path_arrays.frontier[0].next);
							while j != 0 && estimate >= path_arrays.frontier[j as usize].estimate {
								before = j;
								j = u32::from(path_arrays.frontier[j as usize].next);
							}
						}
						path_arrays.steps[there as usize].link = before as u16;
						let after = path_arrays.frontier[before as usize].next;
						if after != 0 {
							let link = path_arrays.frontier[after as usize].link;
							path_arrays.steps[link as usize].link = i as u16;
						}
					}
					path_arrays.frontier[i as usize].next =
						path_arrays.frontier[before as usize].next;
					path_arrays.frontier[before as usize].next = i as u16;
				}
				if !needs_expansion(&cx.gs.path_manager) {
					break;
				}
			}
			cx.gs.path_tile_memos.end(cached);
			remembered_scans.end(cx.gs);
		}
		if roads || !goal_in {
			return 0;
		}
		let steps = steps_of(&cx.gs.path_manager, kept);
		let last = steps[index(to_x, to_y) as usize];
		if last.flags & PathStep::REACHED == 0 {
			return 0;
		}
		if let Some(length) = length {
			*length = (steps[to as usize].cost >> 16) as i32;
		}
		let back = |s: &PathStep| {
			if s.flags & PathStep::REACHED != 0 {
				((s.flags >> PathStep::BACK_SHIFT) & 7) as i32 + 1
			} else {
				0
			}
		};
		let Some(unit_ref) = unit else {
			return OPPOSITE[back(&steps[index(to_x, to_y) as usize]) as usize];
		};
		// The way back from the destination: the unit's path is the steps
		// after the first, which it gives.
		let write = flags & PathFlag::NEW_PATH != 0;
		if write {
			cx.gs.units[unit_ref].path_length = 0;
		}
		let mut px = to_x;
		let mut py = to_y;
		let mut n = 1;
		loop {
			let d = back(&steps_of(&cx.gs.path_manager, kept)[index(px, py) as usize]);
			let (dx, dy) = neighbor_offset(d);
			let map = &cx.gs.scenario.map;
			px = wrap_coord(px + dx, map.width, map.wrap_flags & Civ3World::WRAPS_X != 0);
			py = wrap_coord(
				py + dy,
				map.height,
				map.wrap_flags & Civ3World::WRAPS_Y != 0,
			);
			if px == x && py == y {
				return OPPOSITE[d as usize];
			}
			if write {
				cx.gs.units[unit_ref].add_path_step(OPPOSITE[d as usize] as i8);
			}
			if n > MOST_STEPS {
				return OPPOSITE[d as usize];
			}
			n += 1;
		}
	}
}

fn frontier_of(net: &PathManager, kept: bool) -> &[PathStep] {
	let frontier = if kept {
		&net.kept_frontier
	} else {
		&net.frontier
	};
	frontier
		.as_deref()
		.expect("the trade net's arrays, which its set-up makes")
}

/// A step's flags, cost and estimate copied, as the search moves them
/// between a tile's step and its frontier item.
fn copy(dst: &mut PathStep, src: &PathStep) {
	dst.flags = src.flags;
	dst.cost = src.cost;
	dst.estimate = src.estimate;
}

#[cfg(test)]
mod tests {
	use super::*;

	/// Checks `ring` from -3 to 50: the loop only executes below 1 until the
	/// square wraps past `i32::MAX`.
	#[test]
	fn ring_counts_only_below_one() {
		for n in -3..=50 {
			assert_eq!(ring(n), if n < 1 { 23170 } else { 0 }, "ring({n})");
		}
	}

	/// Checks `span` with wrapping enabled and disabled.
	#[test]
	fn span_goes_the_short_way_round_where_the_map_wraps() {
		let cases = [
			(0, 0, 100, true, 0),
			(3, 97, 100, true, 6),
			(97, 3, 100, false, 94),
			(10, 60, 100, true, 50),
			(10, 61, 100, true, 49),
			(-1, 5, 50, true, 6),
			(49, 0, 50, true, 1),
			(0, 49, 50, false, 49),
			(7, 2, 9, true, 4),
		];
		for (a, b, size, wraps, expected) in cases {
			assert_eq!(
				span(a, b, size, wraps),
				expected,
				"span({a}, {b}, {size}, {wraps})"
			);
		}
	}

	#[test]
	fn search_grid_follows_map_edges_and_both_row_parities() {
		let mut grid = SearchGrid::default();
		let mut map = Civ3World {
			width: 10,
			height: 8,
			tile_count: 40,
			..Default::default()
		};
		let (east, north) = (Civ3World::WRAPS_X, Civ3World::WRAPS_Y);
		for flags in [0, east, north, east | north] {
			map.wrap_flags = flags;
			let tiles = grid.for_map(&map);
			for (i, tile) in tiles.iter().enumerate() {
				let (x, y) = (i32::from(tile.x), i32::from(tile.y));
				assert_eq!(map.tile_index(x, y), i as i32);
				assert_eq!((x + y) & 1, 0);
				for (j, d) in tile.adjacent.into_iter().zip(PATH_EXPLORE_ORDER) {
					let (dx, dy) = neighbor_offset(d);
					if (flags & east == 0 && !(0..map.width).contains(&(x + dx)))
						|| (flags & north == 0 && !(0..map.height).contains(&(y + dy)))
					{
						assert_eq!(j, u16::MAX);
					} else {
						let dest = &tiles[j as usize];
						assert_eq!(i32::from(dest.x), (x + dx).rem_euclid(map.width));
						assert_eq!(i32::from(dest.y), (y + dy).rem_euclid(map.height));
					}
				}
			}
		}
	}

	#[test]
	fn clearing_written_search_records_matches_clearing_both_arrays() {
		let mut writes = SearchWrites::default();
		let mut steps = vec![PathStep::default(); 65522];
		let mut frontier = vec![PathStep::default(); 65522];
		let mut free = 0;
		let mut a = Arrays {
			steps: &mut steps,
			frontier: &mut frontier,
			free: &mut free,
		};
		// Include writes to an existing frontier slot and the last
		// partial block of a map close to the tile limit.
		for pass in [
			&[(64, 1), (4095, 2), (4096, 3), (65521, 2), (0, 0)][..],
			&[(63, 1)],
		] {
			for &(tile, slot) in pass {
				writes.record(tile, slot);
				a.steps[tile].flags = PathStep::REACHED;
				a.frontier[slot].link = 7;
			}
			writes.clear(&mut a);
			assert!(
				a.steps
					.iter()
					.chain(a.frontier.iter())
					.all(|s| *s == PathStep::default())
			);
		}
	}

	/// The frontier index gives the place the walk of the sorted list from
	/// its head gives, through inserts, cheaper ways to listed tiles and
	/// pops, as the deterministic mode's check compares them.
	#[test]
	fn frontier_index_matches_the_sorted_walk() {
		let walk = |f: &[PathStep], est: u32| {
			let mut before = 0;
			let mut j = u32::from(f[0].next);
			while j != 0 && est >= f[j as usize].estimate {
				before = j;
				j = u32::from(f[j as usize].next);
			}
			before
		};
		let mut seed: u32 = 0x1234_5678;
		let mut rand = move || {
			seed = seed.wrapping_mul(1_103_515_245).wrapping_add(12345);
			seed >> 8
		};
		let mut f = vec![PathStep::default(); 800];
		let mut index = FrontierIndex::new();
		index.rebuild(&f);
		let mut free: Vec<_> = (1..f.len() as u32).rev().collect();
		let mut inserted = 0;
		for turn in 0..20000 {
			if turn % 113 == 0 {
				index.rebuild(&f);
			}
			let r = rand() % 10;
			let listed: Vec<u32> = {
				let mut items = Vec::new();
				let mut j = u32::from(f[0].next);
				while j != 0 {
					items.push(j);
					j = u32::from(f[j as usize].next);
				}
				items
			};
			if r < 6
				&& let Some(i) = free.pop()
			{
				let est = match rand() % 5 {
					3 => 0x7_0000 + rand() % 8,
					4 => 0xfffe_0000 + rand() % 0x20000,
					0 => rand() % 0x2000,
					1 => 0x10000 * (1 + rand() % 40) + rand() % 0x100,
					_ => 0x10000 * (1 + rand() % 3000) + rand() % 0x10000,
				};
				f[i as usize].estimate = est;
				let before = index.find_before_and_insert(&f, i, est);
				assert_eq!(before, walk(&f, est));
				f[i as usize].next = f[before as usize].next;
				f[before as usize].next = i as u16;
				inserted += 1;
			} else if r < 8 && !listed.is_empty() {
				// A cheaper way to a listed tile: taken out and put back.
				let at = rand() as usize % listed.len();
				let i = listed[at];
				let prev = if at == 0 { 0 } else { listed[at - 1] };
				index.on_remove(&f, i, prev, f[i as usize].estimate);
				f[prev as usize].next = f[i as usize].next;
				let est =
					f[i as usize].estimate - rand() % f[i as usize].estimate.saturating_add(1);
				f[i as usize].estimate = est;
				let before = index.find_before_and_insert(&f, i, est);
				assert_eq!(before, walk(&f, est));
				f[i as usize].next = f[before as usize].next;
				f[before as usize].next = i as u16;
			} else if let Some(&k) = listed.first() {
				index.on_remove(&f, k, 0, f[k as usize].estimate);
				f[0].next = f[k as usize].next;
				free.push(k);
			}
		}
		assert!(inserted > 4000);
	}

	#[test]
	fn add_path_step_drops_the_first_when_full() {
		let mut unit = Unit::default();
		for d in 0..0x100 {
			unit.add_path_step((d % 8 + 1) as i8);
		}
		assert_eq!(unit.path_length, 0x100);
		unit.add_path_step(5);
		assert_eq!(unit.path_length, 0x100);
		assert_eq!(unit.path[0], 2);
		assert_eq!(unit.path[0xfe], 8);
		assert_eq!(unit.path[0xff], 5);
	}

	#[test]
	fn back_direction_of_a_reached_step() {
		let mut net = PathManager {
			map_width: 10,
			..PathManager::default()
		};
		let mut steps = vec![PathStep::default(); 50];
		steps[5 * 3 + 2].flags = PathStep::REACHED | 6 << PathStep::BACK_SHIFT;
		steps[5 * 3 + 3].flags = 6 << PathStep::BACK_SHIFT;
		net.kept_steps = Some(steps);
		net.steps = Some(vec![PathStep::default(); 50]);
		assert_eq!(net.next_direction(4, 3, 1), 7);
		assert_eq!(net.next_direction(5, 3, 1), 7);
		assert_eq!(net.next_direction(6, 3, 1), 0);
		assert_eq!(net.next_direction(4, 3, 0), 0);
	}
}
