//! The path search (`trade_net`), the search of a unit's path, and the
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

use civ3_base::x86::divide_error;
use civ3_core::log::fatal;

use crate::biq::building::Building;
use crate::biq::unit_type::UnitType;
use crate::city::city_queries::building_defence_bonus_at;
use crate::combat::enemy_scan::scan_memo_mode;
use crate::enemy_scan::{MemoMode, Scope};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::occupancy::{
	building_owner_at, city_owner_at, combat_occupier_at, count_units_at, holder_at,
};
use crate::map::{Map, Tile, TileRef, wrap_coord};
use crate::player::Player;
use crate::state::{Cx, GameState, map, scenario};
use crate::trade_net::{PathFlag, PathStep, TradeNet};
use crate::unit::{Unit, UnitRef};

/// The AI strategies of the workers and the settlers (PRTO ai_strategies).
const terraform: u32 = 1 << 12;
const settle: u32 = 1 << 13;
/// The techs' flags it asks for (TECH flags): bridges, and trade over the
/// sea and over the ocean.
const bridges: u32 = 4;
const sea_trade_tech: u32 = 0x2000;
const ocean_trade_tech: u32 = 0x4000;
/// The treaty bit of a right of passage (Player::treaties).
const passage: u32 = 2;
/// count_units_at's filter of the defenders (a defence above 0) of a class
/// that a player (-1 for any) sees: the cost asks for those of the land on
/// land and of the sea on water.
const defenders: u32 = 6;
/// The enemy scan's reach: the 8 neighbours, or for a worker the 48 within
/// 3.
const neighbours: i32 = 9;
const worker_neighbours: i32 = 0x31;
/// The moves left are clamped to this.
const most_moves: i32 = 9999;

// The search's neighbor_offset's offsets, in its frame, and the calls below
// them; the order it explores the neighbours in, diagonal steps first; each
// direction's opposite (neighbor_offset's numbering, 0 for none); and how
// many steps of the unit's path it walks back at most.
civ3_base::literal!(path_explore_order: [i32; 9] = [0, 1, 3, 5, 7, 2, 4, 6, 8]);
const opposite: [i32; 9] = [0, 5, 6, 7, 8, 1, 2, 3, 4];
/// Ring-1 offsets of neighbor_offset(1..8), clockwise from NE.
const dir_dx: [i8; 9] = [0, 1, 2, 1, 0, -1, -2, -1, 0];
const dir_dy: [i8; 9] = [0, -1, 0, 1, 2, 1, 0, -1, -2];
const most_steps: i32 = 0x100;
/// The unit types' AI strategy of offence (PRTO ai_strategies bit 0), whose
/// units the search keeps apart, and count_units_at's filter of a unit type.
const offence: u32 = 1;
const of_type: u32 = 1;

fn id_bit(gs: &GameState, player: i32) -> u32 {
	1u32 << (gs.players[player as usize].id as u32 & 31)
}
fn is_human(gs: &GameState, player: i32) -> bool {
	gs.game.human_players & id_bit(gs, player) != 0
}
// Another player by a tile's holder or territory: one past the players,
// which only an edited save gives a tile, is in no war, treaty or relation
// with the searching player.
fn at_war(gs: &GameState, player: i32, other: i32) -> bool {
	gs.players[player as usize].is_at_war_with(other as u32)
}
fn has_passage(gs: &GameState, player: i32, other: i32) -> bool {
	let p = &gs.players[player as usize];
	p.treaties
		.get(other as u32 as usize)
		.is_some_and(|&t| t & passage != 0)
}
fn relation_18(gs: &GameState, player: i32, other: i32) -> i32 {
	let p = &gs.players[player as usize];
	p.relations.get(other as u32 as usize).map_or(0, |r| r[18])
}

// The tile's index, as the original inlines tile_at's: unchecked.

/// Whether the player has explored (x, y).
fn explored(gs: &GameState, player: i32, x: i32, y: i32) -> bool {
	gs.tiles[gs.scenario.map.tile_at(gs, x, y)].explored & id_bit(gs, player) != 0
}
/// Whether it sees it now.
fn in_sight(gs: &GameState, player: i32, x: i32, y: i32) -> bool {
	let t = &gs.tiles[gs.scenario.map.tile_at(gs, x, y)];
	let at = &gs.tiles[map::tile_at(gs, x, y)];
	let seen = t.visible[0] | t.visible[1] | at.visible[2] | at.visible_by_recon;
	seen & id_bit(gs, player) != 0
}

fn ability(gs: &GameState, u: UnitRef, which: u32) -> bool {
	Unit::has_ability(gs, u, which as i32)
}
fn knows(gs: &GameState, player: i32, flags: u32) -> bool {
	Player::knows_tech_with_flags(gs, player, flags)
}
fn safe_at_sea(gs: &GameState, player: i32) -> bool {
	Player::count_wonders_with_flag(gs, player, Building::safe_sea_travel, None) != 0
}
/// Whether the unit may enter the territory of a player it meets there (the
/// unit's virtual is_enemy_of_player).
fn enemy_of(gs: &mut GameState, u: UnitRef, other: i32, entering: bool) -> bool {
	Unit::is_enemy_of_player(gs, u, other, u32::from(entering)) != 0
}

/// Its moves left this turn, as clamp_int(max_move_points - moves_used, 0,
/// 9999) gives them.
fn inlined_moves_left(gs: &GameState, u: UnitRef) -> i32 {
	let used = gs.units[u].moves_used;
	let v = (Unit::max_move_points(gs, u) as u32).wrapping_sub(used as u32) as i32;
	v.clamp(0, most_moves)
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
/// set_unit_path installs, where it does (`enemy_scan`). From below the
/// found slots, which movement_cost reads after both searches.
fn enemy_near(
	gs: &mut GameState,
	u: UnitRef,
	player: i32,
	x: i32,
	y: i32,
	reach: i32,
	found: &mut i32,
) -> bool {
	let at_war_only = !Unit::has_ability(gs, u, UnitType::hidden_nationality as i32)
		&& scenario::unit_type(gs, gs.units[u].r#type).ai_strategies & settle == 0;
	Player::find_enemy_near_memo(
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
	) as u8 != 0
}

/// The moves left of a search's step, of its kept arrays' or its scratch
/// ones'.
fn moves_left_at(gs: &GameState, steps_kept: bool, i: i32) -> i32 {
	i32::from(steps_of(&gs.trade_net, steps_kept)[i as usize].moves_left())
}

fn steps_of(net: &TradeNet, kept: bool) -> &[PathStep] {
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

fn arrays(net: &mut TradeNet, kept: bool) -> Arrays<'_> {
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
/// TradeNet::set_unit_path search. Between the loop's start and end nothing
/// writes the map's dimensions/wrap flags, the road movement rate, the
/// scenario's unit types or terrains, any player's humanity/techs/wonders/
/// diplomacy/treaties/relations, or any unit's owner/type/automated/state/
/// moves_used/unknown_1ed/container/position. Checked against the full
/// movement_cost in deterministic mode (CIV3R_SCAN_MEMO=check).
struct SearchContext {
	map_width: i32,
	map_height: i32,
	wraps_x: bool,
	wraps_y: bool,
	rate: i32,
	player: i32,
	player_bit: u32,
	player_is_human: bool,
	ai: bool,
	flags: u32,
	rules: bool,
	roads: bool,
	check_mode: bool,
	knows_bridges: Option<bool>,
	player_sea_trade: Option<bool>,
	player_ocean_trade: Option<bool>,

	u: Option<UnitRef>,
	u_owner: i32,
	u_owner_is_human: bool,
	by_sight: bool,
	u_type: i32,
	u_class: i32,
	u_attack: i32,
	u_defence: i32,
	u_max_moves: i32,
	u_moves_left: i32,
	u_all_terrain_as_roads: bool,
	u_wheeled: bool,
	u_hidden_nationality: bool,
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
		p: i32,
		f: u32,
		check: bool,
	) -> SearchContext {
		let map = &gs.scenario.map;
		let player_bit = id_bit(gs, p);
		let player_is_human = gs.game.human_players & player_bit != 0;
		let rules = f & PathFlag::terrain_only == 0;
		let mut ctx = SearchContext {
			map_width: map.width,
			map_height: map.height,
			wraps_x: map.wrap_flags & Map::wraps_x != 0,
			wraps_y: map.wrap_flags & Map::wraps_y != 0,
			rate: gs.scenario.rules.road_movement_rate,
			player: p,
			player_bit,
			player_is_human,
			ai: !player_is_human,
			flags: f,
			rules,
			roads: f & PathFlag::roads_only != 0,
			check_mode: check,
			knows_bridges: None,
			player_sea_trade: None,
			player_ocean_trade: None,
			u: unit,
			u_owner: 0,
			u_owner_is_human: false,
			by_sight: false,
			u_type: -1,
			u_class: 0,
			u_attack: 0,
			u_defence: 0,
			u_max_moves: 0,
			u_moves_left: 0,
			u_all_terrain_as_roads: false,
			u_wheeled: false,
			u_hidden_nationality: false,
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
		let Some(u) = unit else {
			return ctx;
		};
		ctx.u_owner = gs.units[u].owner;
		ctx.u_owner_is_human = is_human(gs, ctx.u_owner);
		ctx.by_sight = ctx.u_owner_is_human && gs.units[u].automated == 0;
		ctx.u_type = gs.units[u].r#type;
		ctx.u_class = scenario::unit_type(gs, ctx.u_type).unit_class;
		let of_army = Unit::army_type(gs, u);
		let has_ab = |gs: &GameState, ab: u32| {
			scenario::unit_type(gs, ctx.u_type).has_ability(ab as i32)
				|| (of_army != -1 && scenario::unit_type(gs, of_army).has_ability(ab as i32))
		};
		ctx.u_attack = Unit::attack_strength(gs, u);
		ctx.u_defence = Unit::defence_strength(gs, u);
		ctx.u_max_moves = Unit::max_move_points(gs, u);
		let v = (ctx.u_max_moves as u32).wrapping_sub(gs.units[u].moves_used as u32) as i32;
		ctx.u_moves_left = v.clamp(0, most_moves);
		ctx.u_all_terrain_as_roads = has_ab(gs, UnitType::all_terrain_as_roads);
		ctx.u_wheeled = has_ab(gs, UnitType::wheeled);
		ctx.u_hidden_nationality = has_ab(gs, UnitType::hidden_nationality);
		ctx.u_sinks_at_sea = has_ab(gs, UnitType::sinks_at_sea);
		ctx.u_sinks_in_ocean = has_ab(gs, UnitType::sinks_in_ocean);
		let unit = &gs.units[u];
		ctx.u_checks_enemies = rules
			&& f & PathFlag::near_enemies == 0
			&& ctx.u_defence == 0
			&& (!ctx.u_owner_is_human || unit.automated != 0 || unit.state == Unit::explore);
		let strategies = scenario::unit_type(gs, ctx.u_type).ai_strategies;
		ctx.u_enemy_reach = if strategies & terraform != 0 {
			worker_neighbours
		} else {
			neighbours
		};
		ctx.u_enemy_at_war_only = !ctx.u_hidden_nationality && strategies & settle == 0;
		ctx.u_is_offence = ctx.ai && strategies & offence != 0;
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
			.get_or_insert_with(|| knows(gs, self.player, bridges))
	}
	fn player_can_sea_trade(&mut self, gs: &GameState) -> bool {
		let player = self.player;
		*self
			.player_sea_trade
			.get_or_insert_with(|| knows(gs, player, sea_trade_tech) || safe_at_sea(gs, player))
	}
	fn player_can_ocean_trade(&mut self, gs: &GameState) -> bool {
		*self
			.player_ocean_trade
			.get_or_insert_with(|| knows(gs, self.player, ocean_trade_tech))
	}
	fn unit_safe_at_sea(&mut self, gs: &GameState) -> bool {
		if !self.u_sinks_at_sea {
			return true;
		}
		let owner = self.u_owner;
		*self
			.u_safe_at_sea
			.get_or_insert_with(|| knows(gs, owner, sea_trade_tech) || safe_at_sea(gs, owner))
	}
	fn unit_safe_in_ocean(&mut self, gs: &GameState) -> bool {
		if !self.u_sinks_in_ocean {
			return true;
		}
		*self
			.u_safe_in_ocean
			.get_or_insert_with(|| knows(gs, self.u_owner, ocean_trade_tech))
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

const buckets: u32 = 2048;
const words: u32 = buckets / 64;

/// A host-side index of the frontier's sorted list by bucket of estimates,
/// giving each bucket's last item, so that an insertion finds its place
/// without walking the list from its head.
struct FrontierIndex {
	mask: [u64; words as usize],
	tail: [u16; buckets as usize],
}

impl FrontierIndex {
	fn new() -> FrontierIndex {
		FrontierIndex {
			mask: [0; words as usize],
			tail: [0; buckets as usize],
		}
	}

	/// Monotonic bucket map: buckets 0..511 cover low-bit (railroad)
	/// estimates in steps of 16; buckets 512..2047 cover move-point
	/// estimates >= 0x10000 one per unit in the upper 16 bits.
	fn bucket_of(est: u32) -> u32 {
		if est < 0x10000 {
			let b = est >> 4;
			return b.min(511);
		}
		let b = 512 + ((est >> 16) - 1);
		b.min(buckets - 1)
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

	fn prev_nonempty(&self, b: u32) -> u32 {
		let mut w = b >> 6;
		let bit = b & 63;
		if bit != 0 {
			let m = self.mask[w as usize] & ((1u64 << bit) - 1);
			if m != 0 {
				return w << 6 | (63 - m.leading_zeros());
			}
		}
		while w > 0 {
			w -= 1;
			let m = self.mask[w as usize];
			if m != 0 {
				return w << 6 | (63 - m.leading_zeros());
			}
		}
		buckets
	}

	fn rebuild(&mut self, frontier: &[PathStep]) {
		self.mask = [0; words as usize];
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
		if self.has_bit(b) {
			let t = u32::from(self.tail[b as usize]);
			if est >= frontier[t as usize].estimate {
				self.tail[b as usize] = idx as u16;
				return t;
			}
			let bp = self.prev_nonempty(b);
			let mut before = if bp < buckets {
				u32::from(self.tail[bp as usize])
			} else {
				0
			};
			let mut j = u32::from(frontier[before as usize].next);
			while j != 0 && est >= frontier[j as usize].estimate {
				before = j;
				j = u32::from(frontier[j as usize].next);
			}
			return before;
		}
		let bp = self.prev_nonempty(b);
		let before = if bp < buckets {
			u32::from(self.tail[bp as usize])
		} else {
			0
		};
		self.set_bit(b);
		self.tail[b as usize] = idx as u16;
		before
	}
}

// What the memo knows of a tile (PathTileMemo::Known).
const k_is_water: u32 = 1 << 0;
const k_terrain: u32 = 1 << 1;
const k_territory: u32 = 1 << 2;
const k_rivers: u32 = 1 << 3;
const k_has_city: u32 = 1 << 4;
const k_has_road: u32 = 1 << 5;
const k_has_railroad: u32 = 1 << 6;
const k_has_barricade: u32 = 1 << 7;
const k_has_camp: u32 = 1 << 8;
const k_has_road_for: u32 = 1 << 9;
const k_holder: u32 = 1 << 10;
const k_city_owner: u32 = 1 << 11;
const k_building_owner: u32 = 1 << 12;
const k_move_cost: u32 = 1 << 13;
const k_can_leave: u32 = 1 << 14;
const k_can_enter_holder: u32 = 1 << 15;
const k_no_war_units: u32 = 1 << 16;
const k_defenders_any: u32 = 1 << 17;
const k_defenders_player: u32 = 1 << 18;
const k_enemy_near: u32 = 1 << 19;
const k_irrigable: u32 = 1 << 20;
const k_ai_defence: u32 = 1 << 21;
const k_ai_crowd: u32 = 1 << 22;
const k_surface: u32 = 1 << 23;

// Its answers of yes or no (PathTileMemo::Flag).
const f_is_water: u16 = 1 << 0;
const f_has_city: u16 = 1 << 1;
const f_has_road: u16 = 1 << 2;
const f_has_railroad: u16 = 1 << 3;
const f_has_barricade: u16 = 1 << 4;
const f_has_camp: u16 = 1 << 5;
const f_has_road_for: u16 = 1 << 6;
const f_can_leave_ok: u16 = 1 << 7;
const f_can_enter_holder_ok: u16 = 1 << 8;
const f_no_war_units_ok: u16 = 1 << 9;
const f_defenders_any: u16 = 1 << 10;
const f_defenders_player: u16 = 1 << 11;
const f_enemy_near_hit: u16 = 1 << 12;
const f_irrigable_ok: u16 = 1 << 13;

#[derive(Clone, Copy, Default)]
struct Entry {
	r#gen: u32,
	place: u32,
	known: u32,
	flags: u16,
	territory: u8,
	rivers: u8,
	terrain: u8,
	holder: i8,
	city_owner: i8,
	building_owner: i8,
	move_cost: i32,
	enemy_found: i32,
	ai_defence: i32,
	ai_crowd: i32,
}

const max_tiles: u32 = 0x10000;

/// Per-tile memo for one TradeNet::set_unit_path search: host state, never
/// part of the game, hashed or saved. Each entry is valid only under the
/// generation and on-map (x, y) place it was written for, so a new search
/// starts in O(1).
///
/// Proof that nothing remembered changes during the search:
/// - The memo remembers only what movement_cost (0x0057f360),
/// can_pass_between (with transport == false), and set_unit_path
/// (0x00580540) read of one tile: is_water, terrain_type, get_territory,
/// get_rivers, has_city, has_road(0), has_railroad(0), has_barricade(0),
/// has_camp(player), has_road_for(player), irrigation_bonus, movement_cost,
/// defence_bonus, city_owner_at, building_owner_at,
/// building_defence_bonus_at, holder_at, combat_occupier_at,
/// count_units_at, and find_enemy_near_memo. All Tile queries go through
/// Tile's virtual methods on first touch.
/// - Between the memo's start and end, set_unit_path writes only its steps
/// and frontier arrays, its free count, and with roads_only the tiles'
/// connected_city (which none of the remembered queries read). The unit's
/// path is written after the loop ends. Nothing draws a random number.
/// - In deterministic mode (CIV3R_SCAN_MEMO=check), every step's cost,
/// per-tile set_unit_path values, and frontier insertion point are also
/// computed in full and compared, trapping on any difference.
pub struct PathTileMemo {
	generation: u32,
	frontier_index: FrontierIndex,
	entries: Box<[Entry]>,
}

/// The search's memos by depth of search within search (path_tile_memos and
/// path_memo_depth): host state of the game's thread, never the game's, in
/// no walk and no save.
#[derive(Default)]
pub struct PathTileMemos {
	memos: [Option<Box<PathTileMemo>>; path_memo_depths as usize],
	depth: u32,
}

const path_memo_depths: u32 = 4;

impl PathTileMemo {
	fn new() -> PathTileMemo {
		PathTileMemo {
			generation: 0,
			frontier_index: FrontierIndex::new(),
			entries: vec![Entry::default(); max_tiles as usize].into_boxed_slice(),
		}
	}

	fn restart(&mut self) {
		self.generation = self.generation.wrapping_add(1);
		if self.generation == 0 {
			self.entries.fill(Entry::default());
			self.generation = 1;
		}
	}

	fn at(&mut self, tile_index: u32, x: i32, y: i32) -> usize {
		let i = (tile_index & 0xffff) as usize;
		let p = (y as u32) << 16 | (x as u32 & 0xffff);
		let generation = self.generation;
		let e = &mut self.entries[i];
		if e.r#gen != generation || e.place != p {
			e.r#gen = generation;
			e.place = p;
			e.known = 0;
			e.flags = 0;
		}
		i
	}

	/// Whether the entry knows `k`, marking it known.
	fn learn(&mut self, e: usize, k: u32) -> bool {
		let entry = &mut self.entries[e];
		let known = entry.known & k != 0;
		entry.known |= k;
		!known
	}

	fn flag(&self, e: usize, f: u16) -> bool {
		self.entries[e].flags & f != 0
	}

	fn set_flag(&mut self, e: usize, f: u16, on: bool) {
		if on {
			self.entries[e].flags |= f;
		}
	}

	fn tile_is_water(&mut self, gs: &GameState, e: usize, t: TileRef) -> bool {
		if self.learn(e, k_is_water) {
			self.set_flag(e, f_is_water, gs.tiles[t].is_water() != 0);
		}
		self.flag(e, f_is_water)
	}
	fn tile_terrain(&mut self, gs: &GameState, e: usize, t: TileRef) -> i32 {
		if self.learn(e, k_terrain) {
			self.entries[e].terrain = gs.tiles[t].terrain_type() as u8;
		}
		i32::from(self.entries[e].terrain)
	}
	fn tile_territory(&mut self, gs: &GameState, e: usize, t: TileRef) -> i32 {
		if self.learn(e, k_territory) {
			self.entries[e].territory = gs.tiles[t].get_territory();
		}
		i32::from(self.entries[e].territory)
	}
	fn tile_rivers(&mut self, gs: &GameState, e: usize, t: TileRef) -> u8 {
		if self.learn(e, k_rivers) {
			self.entries[e].rivers = gs.tiles[t].get_rivers();
		}
		self.entries[e].rivers
	}
	fn tile_has_city(&mut self, gs: &GameState, e: usize, t: TileRef) -> bool {
		if self.learn(e, k_has_city) {
			self.set_flag(e, f_has_city, gs.tiles[t].has_city());
		}
		self.flag(e, f_has_city)
	}
	fn tile_has_road(&mut self, gs: &GameState, e: usize, t: TileRef) -> bool {
		if self.learn(e, k_has_road) {
			self.set_flag(e, f_has_road, gs.tiles[t].has_road(gs, 0) != 0);
		}
		self.flag(e, f_has_road)
	}
	fn tile_has_railroad(&mut self, gs: &GameState, e: usize, t: TileRef) -> bool {
		if self.learn(e, k_has_railroad) {
			self.set_flag(e, f_has_railroad, gs.tiles[t].has_railroad(gs, 0) != 0);
		}
		self.flag(e, f_has_railroad)
	}
	fn tile_has_barricade(&mut self, gs: &GameState, e: usize, t: TileRef) -> bool {
		if self.learn(e, k_has_barricade) {
			self.set_flag(e, f_has_barricade, gs.tiles[t].has_barricade(0) != 0);
		}
		self.flag(e, f_has_barricade)
	}
	fn tile_has_camp(&mut self, gs: &GameState, e: usize, t: TileRef, player: i32) -> bool {
		if self.learn(e, k_has_camp) {
			self.set_flag(e, f_has_camp, gs.tiles[t].has_camp(player as u32) != 0);
		}
		self.flag(e, f_has_camp)
	}
	fn tile_has_road_for(&mut self, gs: &GameState, e: usize, t: TileRef, player: i32) -> bool {
		if self.learn(e, k_has_road_for) {
			self.set_flag(
				e,
				f_has_road_for,
				gs.tiles[t].has_road_for(gs, player as u8),
			);
		}
		self.flag(e, f_has_road_for)
	}
	fn tile_holder(&mut self, gs: &GameState, e: usize, x: i32, y: i32, player: i32) -> i32 {
		if self.learn(e, k_holder) {
			self.entries[e].holder = holder_at(gs, x, y, player, true) as i8;
		}
		i32::from(self.entries[e].holder)
	}
	fn tile_city_owner(&mut self, gs: &GameState, e: usize, x: i32, y: i32) -> i32 {
		if self.learn(e, k_city_owner) {
			self.entries[e].city_owner = city_owner_at(gs, x, y) as i8;
		}
		i32::from(self.entries[e].city_owner)
	}
	fn tile_building_owner(&mut self, gs: &GameState, e: usize, x: i32, y: i32) -> i32 {
		if self.learn(e, k_building_owner) {
			self.entries[e].building_owner = building_owner_at(gs, x, y) as i8;
		}
		i32::from(self.entries[e].building_owner)
	}
	fn tile_move_cost(&mut self, gs: &GameState, e: usize, t: TileRef) -> i32 {
		if self.learn(e, k_move_cost) {
			self.entries[e].move_cost = gs.tiles[t].movement_cost(gs);
		}
		self.entries[e].move_cost
	}
	fn tile_defenders_any(
		&mut self,
		gs: &mut GameState,
		e: usize,
		x: i32,
		y: i32,
		t: TileRef,
	) -> bool {
		if self.learn(e, k_defenders_any) {
			let water = i32::from(self.tile_is_water(gs, e, t));
			let any = count_units_at(gs, x, y, defenders, -1, water, -1) > 0;
			self.set_flag(e, f_defenders_any, any);
		}
		self.flag(e, f_defenders_any)
	}
	fn tile_defenders_player(
		&mut self,
		gs: &mut GameState,
		e: usize,
		x: i32,
		y: i32,
		t: TileRef,
		player: i32,
	) -> bool {
		if self.learn(e, k_defenders_player) {
			let water = i32::from(self.tile_is_water(gs, e, t));
			let any = count_units_at(gs, x, y, defenders, player, water, -1) > 0;
			self.set_flag(e, f_defenders_player, any);
		}
		self.flag(e, f_defenders_player)
	}
	fn tile_enemy_near(
		&mut self,
		gs: &mut GameState,
		ctx: &SearchContext,
		e: usize,
		x: i32,
		y: i32,
		found: &mut i32,
	) -> bool {
		if self.learn(e, k_enemy_near) {
			let mut f = 0;
			let hit = Player::find_enemy_near_memo(
				gs,
				ctx.player,
				x as u32,
				y as u32,
				true,
				ctx.u_enemy_at_war_only,
				false,
				true,
				false,
				ctx.u_enemy_reach,
				&mut f,
			) as u8 != 0;
			self.set_flag(e, f_enemy_near_hit, hit);
			self.entries[e].enemy_found = f;
		} else if ctx.check_mode {
			let mut full_found = 0;
			let full_hit = Player::find_enemy_near(
				gs,
				ctx.player,
				x as u32,
				y as u32,
				true,
				ctx.u_enemy_at_war_only,
				false,
				true,
				false,
				ctx.u_enemy_reach,
				&mut full_found,
			) as u8 != 0;
			let cached_hit = self.flag(e, f_enemy_near_hit);
			let cached_found = self.entries[e].enemy_found;
			if cached_hit != full_hit || cached_found != full_found {
				fatal(format_args!(
					"path tile memo: enemy_near at ({x}, {y}) player {} got hit={} found={cached_found}, full hit={} found={full_found}",
					ctx.player,
					i32::from(cached_hit),
					i32::from(full_hit),
				));
			}
		}
		*found = self.entries[e].enemy_found;
		self.flag(e, f_enemy_near_hit)
	}
	fn tile_irrigable_ok(&mut self, gs: &GameState, e: usize, t: TileRef) -> bool {
		if self.learn(e, k_irrigable) {
			let bonus = gs.tiles[t].irrigation_bonus(gs);
			let ok = self.tile_has_city(gs, e, t) || bonus != 0;
			self.set_flag(e, f_irrigable_ok, ok);
		}
		self.flag(e, f_irrigable_ok)
	}
	fn tile_ai_defence(
		&mut self,
		gs: &mut GameState,
		e: usize,
		x: i32,
		y: i32,
		t: TileRef,
		player: i32,
	) -> i32 {
		if self.learn(e, k_ai_defence) {
			let bonus = gs.tiles[t].defence_bonus(gs) as u32;
			let buildings = building_defence_bonus_at(gs, x, y, player) as u32;
			self.entries[e].ai_defence = bonus.wrapping_add(buildings) as i32;
		}
		self.entries[e].ai_defence
	}
	fn tile_ai_crowd(
		&mut self,
		gs: &mut GameState,
		e: usize,
		x: i32,
		y: i32,
		unit_type: i32,
	) -> i32 {
		if self.learn(e, k_ai_crowd) {
			self.entries[e].ai_crowd = count_units_at(gs, x, y, of_type, unit_type, -1, -1) / 4;
		}
		self.entries[e].ai_crowd
	}

	/// Populates the surface fields every passable land tile needs on first
	/// entry into step pricing, so subsequent visits read them directly with
	/// no calls.
	fn fill_surface(&mut self, gs: &GameState, e: usize, t: TileRef) {
		self.tile_territory(gs, e, t);
		self.tile_rivers(gs, e, t);
		self.tile_is_water(gs, e, t);
		self.tile_has_railroad(gs, e, t);
		self.tile_has_road(gs, e, t);
		self.tile_has_barricade(gs, e, t);
		self.entries[e].known |= k_surface;
	}
}

/// A memo installed for a search at the depth it runs at, while it runs
/// (PathTileMemoScope): taken out of the state's slot and put back at its
/// end, none where the memos are off or the searches nest too deep.
struct PathTileMemoScope {
	memo: Option<(usize, Box<PathTileMemo>)>,
}

impl PathTileMemoScope {
	fn new(gs: &mut GameState, active: bool) -> PathTileMemoScope {
		let memos = &mut gs.path_tile_memos;
		let mut memo = None;
		if active && memos.depth < path_memo_depths {
			let slot = memos.depth as usize;
			let mut m = memos.memos[slot]
				.take()
				.unwrap_or_else(|| Box::new(PathTileMemo::new()));
			m.restart();
			memo = Some((slot, m));
		}
		memos.depth += 1;
		PathTileMemoScope { memo }
	}

	/// The memo's frontier index, where the search keeps one.
	fn frontier_index(&mut self, use_index: bool) -> Option<&mut FrontierIndex> {
		if !use_index {
			return None;
		}
		self.memo.as_mut().map(|(_, memo)| &mut memo.frontier_index)
	}

	fn end(self, gs: &mut GameState) {
		let memos = &mut gs.path_tile_memos;
		memos.depth -= 1;
		if let Some((slot, m)) = self.memo {
			memos.memos[slot] = Some(m);
		}
	}
}

/// Unit::can_pass_between with transport == false, using search-invariant
/// unit properties and the per-tile memo. When transport is false, a land
/// unit on a water tile always fails without needing select_transport
/// (which is read-only when ask == false).
fn can_pass_step(
	gs: &GameState,
	ctx: &SearchContext,
	memo: &mut PathTileMemo,
	x: i32,
	y: i32,
	to_x: i32,
	to_y: i32,
	here: TileRef,
	there: TileRef,
	fe: usize,
	te: usize,
) -> bool {
	if memo.tile_city_owner(gs, te, to_x, to_y) == ctx.u_owner {
		return true;
	}
	if ctx.u_class == UnitType::air {
		return true;
	}
	let map = &gs.scenario.map;
	if ctx.u_class == UnitType::sea {
		let here_water = memo.tile_is_water(gs, fe, here);
		let there_water = memo.tile_is_water(gs, te, there);
		if here_water && there_water {
			let n = map.neighbor_index(x, y, to_x, to_y, 9);
			if n == 2 || n == 4 || n == 6 || n == 8 {
				let mut corner_water = |k: i32| {
					let (mut dx, mut dy) = (0, 0);
					neighbor_offset(k % 8 + 1, &mut dx, &mut dy);
					let cx = map.wrap_x(x + dx);
					let cy = map.wrap_y(y + dy);
					if !map.in_bounds(cx, cy) {
						return false;
					}
					let ci = map.tile_index(cx, cy) as u32;
					let e = memo.at(ci, cx, cy);
					memo.tile_is_water(gs, e, map.tile(gs, ci as i32))
				};
				if !corner_water(n + 6) && !corner_water(n) {
					return false;
				}
			}
		}
		if !there_water {
			return false;
		}
		let terrain = memo.tile_terrain(gs, te, there);
		return !ctx.terrain_impassable(gs, terrain);
	}
	if memo.tile_is_water(gs, te, there) {
		return false;
	}
	let terrain = memo.tile_terrain(gs, te, there);
	if !ctx.terrain_impassable(gs, terrain) {
		return true;
	}
	memo.tile_has_road(gs, te, there) && memo.tile_has_road(gs, fe, here)
}

/// movement_cost through the search's context and memo: the step from
/// (x, y), the step `from` of the search's arrays, to (to_x, to_y).
fn movement_cost_in_search(
	gs: &mut GameState,
	ctx: &mut SearchContext,
	memo: &mut PathTileMemo,
	x: i32,
	y: i32,
	to_x: i32,
	to_y: i32,
	from: i32,
	here: TileRef,
	there: TileRef,
	fe: usize,
	te: usize,
	mut direction: i32,
	steps_kept: bool,
) -> i32 {
	let on_map = |px: i32, py: i32| px >= 0 && px < ctx.map_width && py >= 0 && py < ctx.map_height;
	if !on_map(to_x, to_y) || !on_map(x, y) {
		return -1;
	}
	if direction > 8 || direction < 1 {
		return -1;
	}
	if direction == 8 {
		direction = 0;
	}
	let dx = span(x, to_x, ctx.map_width, ctx.wraps_x);
	let dy = span(y, to_y, ctx.map_height, ctx.wraps_y);
	if ((dx as u32).wrapping_add(dy as u32) as i32) / 2 != 1 {
		return -1;
	}
	let player = ctx.player;
	let flags = ctx.flags;
	let rate = ctx.rate;
	let u = ctx.u;
	let player_bit = ctx.player_bit;
	let explored_tile = |gs: &GameState, t: TileRef| gs.tiles[t].explored & player_bit != 0;
	let seen_tile = |gs: &GameState, t: TileRef| {
		let t = &gs.tiles[t];
		(t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon) & player_bit != 0
	};

	if ctx.rules {
		if u.is_some() {
			if memo.learn(fe, k_can_leave) {
				let mut ok = true;
				if !ctx.by_sight {
					let h = memo.tile_holder(gs, fe, x, y, player);
					if h >= 0
						&& h != player && (flags & PathFlag::may_attack == 0
						|| !ctx.unit_enemy_of(gs, h, false)
						|| ctx.u_attack == 0
						|| memo.tile_defenders_player(gs, fe, x, y, here, player))
					{
						ok = false;
					}
				} else if seen_tile(gs, here) {
					let h = memo.tile_holder(gs, fe, x, y, player);
					if h >= 0 && h != player {
						ok = false;
					}
				} else if explored_tile(gs, here) {
					let city = memo.tile_city_owner(gs, fe, x, y);
					if city >= 0 && city != player {
						ok = false;
					} else {
						let building = memo.tile_building_owner(gs, fe, x, y);
						if (building >= 0 && building != player)
							|| memo.tile_has_camp(gs, fe, here, player)
						{
							ok = false;
						}
					}
				}
				memo.set_flag(fe, f_can_leave_ok, ok);
			}
			if !memo.flag(fe, f_can_leave_ok) {
				return -1;
			}

			if flags & PathFlag::unknown_capped != 0 {
				let safe = ctx.unit_safe_at_sea(gs) && ctx.unit_safe_in_ocean(gs);
				if safe && !explored_tile(gs, there) {
					let mut most = moves_left_at(gs, steps_kept, from);
					if rate < most {
						most = rate;
					}
					let held = memo.tile_territory(gs, te, there);
					if memo.tile_has_barricade(gs, te, there)
						&& held != player && !has_passage(gs, player, held)
					{
						if ctx.u_moves_left * rate > most {
							return ctx.u_moves_left * rate;
						}
					}
					return most;
				}
			}
		}
		if ctx.roads {
			return if memo.tile_has_road_for(gs, te, there, player) {
				0
			} else {
				-1
			};
		}
		if (ctx.player_is_human || flags & PathFlag::sea_trade != 0)
			&& (!explored_tile(gs, here) || !explored_tile(gs, there))
		{
			return -1;
		}
		if flags & PathFlag::no_war_units != 0 {
			if memo.learn(te, k_no_war_units) {
				let o = combat_occupier_at(gs, to_x, to_y, player, false);
				memo.set_flag(te, f_no_war_units_ok, !(o >= 0 && at_war(gs, player, o)));
			}
			if !memo.flag(te, f_no_war_units_ok) {
				return -1;
			}
		}
	}

	if u.is_some() {
		if ctx.u_checks_enemies && !memo.tile_defenders_any(gs, te, to_x, to_y, there) {
			let mut to_found = 0;
			if memo.tile_enemy_near(gs, ctx, te, to_x, to_y, &mut to_found) {
				if flags & PathFlag::away_from_enemies == 0 {
					return -1;
				}
				let mut from_found = 0;
				if !memo.tile_enemy_near(gs, ctx, fe, x, y, &mut from_found) {
					return -1;
				}
				if ring(to_found) <= ring(from_found) {
					return -1;
				}
			}
		}
		if memo.learn(te, k_can_enter_holder) {
			let mut h = -1;
			if ctx.by_sight {
				if seen_tile(gs, there) {
					h = memo.tile_holder(gs, te, to_x, to_y, player);
				} else if explored_tile(gs, there) {
					h = memo.tile_city_owner(gs, te, to_x, to_y);
					if h == -1 {
						h = memo.tile_building_owner(gs, te, to_x, to_y);
					}
					if h == -1 && memo.tile_has_camp(gs, te, there, player) {
						h = 0;
					}
				}
			} else {
				h = memo.tile_holder(gs, te, to_x, to_y, player);
			}
			let mut ok = true;
			if h >= 0 && h != player {
				if flags & PathFlag::may_attack == 0 {
					ok = false;
				} else if if ctx.by_sight {
					!at_war(gs, player, h)
				} else {
					!ctx.unit_enemy_of(gs, h, true)
				} {
					ok = false;
				} else if ctx.u_attack == 0 {
					ok = false;
				}
			}
			memo.set_flag(te, f_can_enter_holder_ok, ok);
		}
		if !memo.flag(te, f_can_enter_holder_ok) {
			return -1;
		}
		if !can_pass_step(gs, ctx, memo, x, y, to_x, to_y, here, there, fe, te) {
			return -1;
		}
	}

	if memo.entries[fe].known & k_surface == 0 {
		memo.fill_surface(gs, fe, here);
	}
	if memo.entries[te].known & k_surface == 0 {
		memo.fill_surface(gs, te, there);
	}
	let held_here = i32::from(memo.entries[fe].territory);
	let held_there = i32::from(memo.entries[te].territory);
	let foreign = |gs: &GameState, o: i32| o > 0 && o != player && !has_passage(gs, player, o);
	if ctx.rules {
		if flags & PathFlag::own_ground != 0 && !foreign(gs, held_here) && foreign(gs, held_there) {
			return -1;
		}
		if flags & PathFlag::no_war_ground != 0
			&& !(held_here > 0 && at_war(gs, player, held_here))
			&& held_there > 0
			&& at_war(gs, player, held_there)
		{
			return -1;
		}
		if flags & PathFlag::irrigable != 0 && !memo.tile_irrigable_ok(gs, te, there) {
			return -1;
		}
		if flags & PathFlag::sea_trade != 0 {
			if held_there > 0 && at_war(gs, player, held_there) {
				return -1;
			}
			if !(memo.flag(fe, f_is_water) || memo.tile_has_city(gs, fe, here))
				|| !(memo.flag(te, f_is_water) || memo.tile_has_city(gs, te, there))
			{
				return -1;
			}
			let th = memo.tile_terrain(gs, fe, here);
			let tt = memo.tile_terrain(gs, te, there);
			if (th == Tile::sea || tt == Tile::sea) && !ctx.player_can_sea_trade(gs) {
				return -1;
			}
			if (th == Tile::ocean || tt == Tile::ocean) && !ctx.player_can_ocean_trade(gs) {
				return -1;
			}
		}
		if flags & PathFlag::liked_ground != 0 {
			let liked = |o: i32| o > 0 && o != player && relation_18(gs, player, o) > 0;
			if !liked(held_here) && liked(held_there) {
				return -1;
			}
		}
	}

	let rivers = u32::from(memo.entries[fe].rivers);
	let along = |gs: &GameState, ctx: &mut SearchContext, connected: bool| {
		if !connected {
			return false;
		}
		if (1u32 << direction) & rivers & 0xff != 0 && !ctx.player_knows_bridges(gs) {
			return false;
		}
		!foreign(gs, held_here) && !foreign(gs, held_there)
	};
	// A unit's cost of the terrain: a whole move for an air unit or onto a
	// terrain it ignores.
	let unit_terrain_cost = |gs: &mut GameState, ctx: &SearchContext, memo: &mut PathTileMemo| {
		if ctx.u_class == UnitType::air {
			return rate;
		}
		let terrain = memo.tile_terrain(gs, te, there);
		if ctx.ignores_terrain(gs, terrain) {
			return rate;
		}
		memo.tile_move_cost(gs, te, there) * rate
	};
	let here_water = memo.flag(fe, f_is_water);
	let there_water = memo.flag(te, f_is_water);
	let railroads = memo.flag(fe, f_has_railroad) && memo.flag(te, f_has_railroad);
	let roads = memo.flag(fe, f_has_road) && memo.flag(te, f_has_road);
	let mut cost;
	if there_water || here_water {
		cost = if u.is_none() {
			memo.tile_move_cost(gs, te, there) * rate
		} else if ctx.u_all_terrain_as_roads {
			1
		} else if ctx.u_class == UnitType::sea && !there_water {
			rate
		} else {
			unit_terrain_cost(gs, ctx, memo)
		};
	} else if along(gs, ctx, railroads) {
		cost = 0;
	} else if along(gs, ctx, roads) {
		cost = 1;
	} else {
		cost = if u.is_none() {
			memo.tile_move_cost(gs, te, there) * rate
		} else if ctx.u_all_terrain_as_roads {
			1
		} else {
			unit_terrain_cost(gs, ctx, memo)
		};
	}
	if memo.flag(te, f_has_barricade)
		&& u.is_some()
		&& held_there != player
		&& !has_passage(gs, player, held_there)
	{
		cost = ctx.u_moves_left * rate;
	}

	if !ctx.rules || u.is_none() {
		return cost;
	}
	let left = moves_left_at(gs, steps_kept, from);
	if ctx.u_sinks_at_sea
		&& memo.tile_terrain(gs, te, there) == Tile::sea
		&& !ctx.unit_safe_at_sea(gs)
		&& left <= cost
	{
		return -1;
	}
	if ctx.u_sinks_in_ocean
		&& memo.tile_terrain(gs, te, there) == Tile::ocean
		&& !ctx.unit_safe_in_ocean(gs)
		&& left <= cost
	{
		return -1;
	}
	if cost < left { cost } else { left }
}

/// Cold deterministic-mode cross-check of set_unit_path's per-tile step
/// values, kept out of the hot loop.
fn check_step_total(
	gs: &mut GameState,
	here_tile: TileRef,
	t: TileRef,
	nx: i32,
	ny: i32,
	there: i32,
	to: i32,
	direction: i32,
	u: Option<UnitRef>,
	player: i32,
	flags: u32,
	roads: bool,
	cost: i32,
	at_cost: u32,
	total: u32,
	held: i32,
) {
	let full_held = i32::from(gs.tiles[t].get_territory());
	let full_ground = if full_held == player {
		1
	} else if full_held == 0 || has_passage(gs, player, full_held) {
		2
	} else {
		3
	};
	let full_ai = !is_human(gs, player);
	let full_crowd = match u {
		Some(u)
			if full_ai
				&& scenario::unit_type(gs, gs.units[u].r#type).ai_strategies & offence != 0 =>
		{
			let r#type = gs.units[u].r#type;
			count_units_at(gs, nx, ny, of_type, r#type, -1, -1) / 4
		}
		_ => 0,
	};
	let mut full_exposed = 0;
	if full_ai && flags & PathFlag::by_terrain == 0 && !roads {
		let mut river = 0;
		if there == to {
			let bit = if direction != 8 { direction } else { 0 };
			if (1u32 << bit) & u32::from(gs.tiles[here_tile].get_rivers()) & 0xff != 0 {
				river = gs.scenario.rules.river_defence_bonus;
			}
		}
		let buildings = building_defence_bonus_at(gs, nx, ny, player);
		let lack = ((river as u32)
			.wrapping_sub(gs.tiles[t].defence_bonus(gs) as u32)
			.wrapping_sub(buildings as u32)
			.wrapping_add(100) as i32)
			/ 5;
		full_exposed = lack.clamp(0, 40);
	}
	let full_terrain = if flags & PathFlag::by_terrain != 0 {
		gs.tiles[t].movement_cost(gs) as u32
	} else {
		0
	};
	let full_total = ((cost as u32) << 16)
		.wrapping_add(at_cost)
		.wrapping_add(full_terrain)
		.wrapping_add(full_exposed as u32)
		.wrapping_add(full_crowd as u32)
		.wrapping_add(full_ground as u32);
	if total != full_total || held != full_held {
		fatal(format_args!(
			"path search memo: step total at ({nx}, {ny}) got {total:#x} (held {held}), full {full_total:#x} (held {full_held})"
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

impl TradeNet {
	/// 0x00581330: of the kept searches' steps or the others', the tile's
	/// direction back where the search reached it, else 0.
	pub fn back_direction(&self, x: i32, y: i32, kept: u8) -> i32 {
		let table = steps_of(self, kept != 0);
		let index = (self.map_width / 2) * y + x / 2;
		let flags = table[index as usize].flags;
		if flags & PathStep::reached == 0 {
			return 0;
		}
		((flags >> PathStep::back_shift) & 7) as i32 + 1
	}

	/// The game's trade net's cost of a step, the search's steps its kept
	/// arrays' (Some(true)) or its scratch ones' (Some(false)), or none.
	pub fn movement_cost(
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
		let rules = flags & PathFlag::terrain_only == 0;
		let half = (cx.gs.trade_net.map_width / 2) as u32;
		let from = half.wrapping_mul(y as u32).wrapping_add((x / 2) as u32) as i32;
		let to = half
			.wrapping_mul(to_y as u32)
			.wrapping_add((to_x / 2) as u32) as i32;
		let map = &cx.gs.scenario.map;
		let on_map = |px: i32, py: i32| px >= 0 && px < map.width && py >= 0 && py < map.height;
		if !on_map(to_x, to_y) || !on_map(x, y) {
			return -1;
		}
		if direction > 8 || direction < 1 {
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
		let by_sight = |gs: &GameState, u: UnitRef| {
			is_human(gs, gs.units[u].owner) && gs.units[u].automated == 0
		};

		if rules {
			if let Some(u) = unit {
				// Whether it may leave its tile: one held by another player it
				// can only fight its way out of.
				let gs = &mut *cx.gs;
				if !by_sight(gs, u) {
					let h = holder_at(gs, x, y, player, true);
					if h >= 0 && h != player {
						if flags & PathFlag::may_attack == 0
							|| !enemy_of(gs, u, h, false)
							|| Unit::attack_strength(gs, u) == 0
						{
							return -1;
						}
						let water = i32::from(gs.tiles[here].is_water() != 0);
						if count_units_at(gs, x, y, defenders, player, water, -1) > 0 {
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
					if gs.tiles[here].has_camp(player as u32) != 0 {
						return -1;
					}
				}
				// A unit that cannot sink at sea steps onto a tile the player
				// has not explored for a move at most (or the moves it has
				// left at the start, if fewer), or onto a barricade there of a
				// player it has no right of passage from for its moves left
				// this turn, if more.
				if flags & PathFlag::unknown_capped != 0 {
					let owner = gs.units[u].owner;
					let safe = (!ability(gs, u, UnitType::sinks_at_sea)
						|| knows(gs, owner, sea_trade_tech)
						|| safe_at_sea(gs, owner))
						&& (!ability(gs, u, UnitType::sinks_in_ocean)
							|| knows(gs, owner, ocean_trade_tech));
					if safe && !explored(gs, player, to_x, to_y) {
						let mut most = step_of(gs);
						if rate < most {
							most = rate;
						}
						let held = i32::from(gs.tiles[there].get_territory());
						if gs.tiles[there].has_barricade(0) != 0
							&& i32::from(gs.tiles[there].get_territory()) != player
							&& !has_passage(gs, player, held)
							&& inlined_moves_left(gs, u) * rate > most
						{
							return inlined_moves_left(gs, u) * rate;
						}
						return most;
					}
				}
			}
			let gs = &mut *cx.gs;
			if flags & PathFlag::roads_only != 0 {
				return if gs.tiles[there].has_road_for(gs, player as u8) {
					0
				} else {
					-1
				};
			}
			if (is_human(gs, player) || flags & PathFlag::sea_trade != 0)
				&& (!explored(gs, player, x, y) || !explored(gs, player, to_x, to_y))
			{
				return -1;
			}
			if flags & PathFlag::no_war_units != 0 {
				let o = combat_occupier_at(gs, to_x, to_y, player, false);
				if o >= 0 && at_war(gs, player, o) {
					return -1;
				}
			}
		}

		if let Some(u) = unit {
			let gs = &mut *cx.gs;
			// Units that cannot defend themselves keep away from the enemies
			// they fear: those near the destination, unless the step leaves
			// them no nearer to it [what the original means to compare: its
			// rings are all 0, so no such step is allowed].
			if rules
				&& flags & PathFlag::near_enemies == 0
				&& Unit::defence_strength(gs, u) == 0
				&& (!is_human(gs, gs.units[u].owner)
					|| gs.units[u].automated != 0
					|| gs.units[u].state == Unit::explore)
			{
				let water = i32::from(gs.tiles[there].is_water() != 0);
				if count_units_at(gs, to_x, to_y, defenders, -1, water, -1) == 0 {
					let strategies = scenario::unit_type(gs, gs.units[u].r#type).ai_strategies;
					let reach = if strategies & terraform != 0 {
						worker_neighbours
					} else {
						neighbours
					};
					let mut to_found = 0;
					let mut from_found = 0;
					if enemy_near(gs, u, player, to_x, to_y, reach, &mut to_found) {
						if flags & PathFlag::away_from_enemies == 0 {
							return -1;
						}
						if !enemy_near(gs, u, player, x, y, reach, &mut from_found) {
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
			let sees = by_sight(gs, u);
			if sees {
				if in_sight(gs, player, to_x, to_y) {
					h = holder_at(gs, to_x, to_y, player, true);
				} else if explored(gs, player, to_x, to_y) {
					h = city_owner_at(gs, to_x, to_y);
					if h == -1 {
						h = building_owner_at(gs, to_x, to_y);
					}
					if h == -1 && gs.tiles[there].has_camp(player as u32) != 0 {
						h = 0;
					}
				}
			} else {
				h = holder_at(gs, to_x, to_y, player, true);
			}
			if h >= 0 && h != player {
				if flags & PathFlag::may_attack == 0 {
					return -1;
				}
				if if sees {
					!at_war(gs, player, h)
				} else {
					!enemy_of(gs, u, h, true)
				} {
					return -1;
				}
				if Unit::attack_strength(gs, u) == 0 {
					return -1;
				}
			}
			if Unit::can_pass_between(cx, u, x, y, to_x, to_y, false) != 0 {
				return -1;
			}
		}

		let gs = &mut *cx.gs;
		let held_here = i32::from(gs.tiles[here].get_territory());
		let held_there = i32::from(gs.tiles[there].get_territory());
		// Another player's territory that the player has no right of passage
		// into.
		let foreign = |gs: &GameState, o: i32| o > 0 && o != player && !has_passage(gs, player, o);
		if rules {
			if flags & PathFlag::own_ground != 0
				&& !foreign(gs, held_here)
				&& foreign(gs, held_there)
			{
				return -1;
			}
			if flags & PathFlag::no_war_ground != 0
				&& !(held_here > 0 && at_war(gs, player, held_here))
				&& held_there > 0
				&& at_war(gs, player, held_there)
			{
				return -1;
			}
			if flags & PathFlag::irrigable != 0 {
				let bonus = gs.tiles[there].irrigation_bonus(gs);
				if !gs.tiles[there].has_city() && bonus == 0 {
					return -1;
				}
			}
			if flags & PathFlag::sea_trade != 0 {
				// Trade by sea: from water or a city to water or a city, the
				// sea with its tech or a wonder of safe sea travel, the ocean
				// with its tech, and not into the waters of an enemy.
				if held_there > 0 && at_war(gs, player, held_there) {
					return -1;
				}
				let port = |t: TileRef| gs.tiles[t].is_water() != 0 || gs.tiles[t].has_city();
				if !port(here) || !port(there) {
					return -1;
				}
				let terrain = |t: TileRef| gs.tiles[t].terrain_type();
				if (terrain(here) == Tile::sea || terrain(there) == Tile::sea)
					&& !knows(gs, player, sea_trade_tech)
					&& !safe_at_sea(gs, player)
				{
					return -1;
				}
				if (terrain(here) == Tile::ocean || terrain(there) == Tile::ocean)
					&& !knows(gs, player, ocean_trade_tech)
				{
					return -1;
				}
			}
			if flags & PathFlag::liked_ground != 0 {
				let liked = |o: i32| o > 0 && o != player && relation_18(gs, player, o) > 0;
				if !liked(held_here) && liked(held_there) {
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
			if (1u32 << direction) & u32::from(gs.tiles[here].get_rivers()) & 0xff != 0
				&& !knows(gs, player, bridges)
			{
				return false;
			}
			!foreign(gs, held_here) && !foreign(gs, held_there)
		};
		let terrain_cost = |gs: &GameState| gs.tiles[there].movement_cost(gs) * rate;
		let unit_cost = |gs: &mut GameState, by_sea: bool| {
			let Some(u) = unit else {
				return terrain_cost(gs);
			};
			if ability(gs, u, UnitType::all_terrain_as_roads) {
				return 1;
			}
			let cls = scenario::unit_type(gs, gs.units[u].r#type).unit_class;
			if by_sea
				&& cls == UnitType::sea
				&& gs.tiles[map::tile_at(gs, to_x, to_y)].is_water() == 0
			{
				return rate;
			}
			if scenario::unit_type(gs, gs.units[u].r#type).unit_class == UnitType::air {
				return rate;
			}
			let terrain = gs.tiles[there].terrain_type();
			if Unit::ignores_movement_cost(gs, u, terrain) != 0 {
				return rate;
			}
			terrain_cost(gs)
		};
		let water_to = gs.tiles[gs.scenario.map.tile_at(gs, to_x, to_y)].is_water() != 0;
		let water_from = gs.tiles[gs.scenario.map.tile_at(gs, x, y)].is_water() != 0;
		let mut cost = if water_to || water_from {
			unit_cost(gs, true)
		} else if along(
			gs,
			gs.tiles[here].has_railroad(gs, 0) != 0 && gs.tiles[there].has_railroad(gs, 0) != 0,
		) {
			0
		} else if along(
			gs,
			gs.tiles[here].has_road(gs, 0) != 0 && gs.tiles[there].has_road(gs, 0) != 0,
		) {
			1
		} else {
			unit_cost(gs, false)
		};
		// Into a barricade of a player it has no right of passage from, all
		// its moves left.
		if let Some(u) = unit
			&& held_there != player
			&& !has_passage(gs, player, held_there)
			&& gs.tiles[there].has_barricade(0) != 0
		{
			cost = inlined_moves_left(gs, u) * rate;
		}

		let Some(u) = unit else {
			return cost;
		};
		if !rules || steps_kept.is_none() {
			return cost;
		}
		// Onto a sea or ocean it may sink in, only with more moves left than
		// the step costs; and never more than the moves left.
		let left = step_of(gs);
		let owner = gs.units[u].owner;
		if gs.tiles[there].terrain_type() == Tile::sea
			&& ability(gs, u, UnitType::sinks_at_sea)
			&& !knows(gs, owner, sea_trade_tech)
			&& !safe_at_sea(gs, owner)
			&& left <= cost
		{
			return -1;
		}
		if gs.tiles[there].terrain_type() == Tile::ocean
			&& ability(gs, u, UnitType::sinks_in_ocean)
			&& !knows(gs, owner, ocean_trade_tech)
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
	pub fn set_unit_path(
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
		let mut dx = 0;
		let mut dy = 0;
		let half = (cx.gs.trade_net.map_width / 2) as u32;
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
			if let Some(u) = unit
				&& to_x >= 0 && to_x < map.width
				&& to_y >= 0 && to_y < map.height
			{
				let owner = gs.units[u].owner;
				let terrain = gs.tiles[tile(gs, to)].terrain_type();
				if terrain == Tile::sea
					&& Unit::has_ability(gs, u, UnitType::sinks_at_sea as i32)
					&& !Player::knows_tech_with_flags(gs, owner, sea_trade_tech)
					&& Player::count_wonders_with_flag(gs, owner, Building::safe_sea_travel, None)
						== 0
				{
					return 0;
				}
				if gs.tiles[tile(gs, to)].terrain_type() == Tile::ocean
					&& Unit::has_ability(gs, u, UnitType::sinks_in_ocean as i32)
					&& !Player::knows_tech_with_flags(gs, owner, ocean_trade_tech)
				{
					return 0;
				}
			}
		}
		let roads = flags & PathFlag::roads_only != 0;
		let mut city: i16 = 0;
		if roads {
			let gs = &*cx.gs;
			if !gs.tiles[tile(gs, from)].has_road_for(gs, player as u8) {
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
			scenario::unit_type(gs, gs.units[u].r#type).unit_class == UnitType::sea
				&& !Unit::has_ability(gs, u, UnitType::all_terrain_as_roads as i32)
		});

		let kept = flags & PathFlag::keep_arrays != 0;
		let net = &cx.gs.trade_net;
		if !kept
			|| net.key_x != x
			|| net.key_y != y
			|| net.key_unit != unit
			|| net.key_player != player
			|| (net.key_flags ^ flags) & !PathFlag::new_path != 0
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
			let tile_count = usize::from(cx.gs.scenario.map.tile_count);
			let net = &mut cx.gs.trade_net;
			if kept {
				net.key_x = x;
				net.key_unit = unit;
				net.key_y = y;
				net.key_player = player;
				net.key_flags = flags;
			}
			// Both arrays cleared, and the start the frontier's one item.
			let a = arrays(net, kept);
			a.steps[..tile_count].fill(PathStep::default());
			a.frontier[..tile_count].fill(PathStep::default());
			a.frontier[0].next = 1;
			let start = &mut a.frontier[1];
			start.flags = PathStep::in_frontier;
			start.cost = 0;
			start.estimate = 0;
			if let Some(moves) = moves {
				start.flags =
					(start.flags & 0xff00_ffff) | (moves as u32 & 0xff) << PathStep::moves_shift;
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
		let needs_expansion = |net: &TradeNet| {
			let a = (steps_of(net, kept), frontier_of(net, kept));
			(roads || !goal_in || a.0[to as usize].flags & PathStep::reached == 0)
				&& a.1[0].next != 0
		};
		if needs_expansion(&cx.gs.trade_net) {
			// The search's enemy scans and per-tile queries remembered while it
			// explores, which changes nothing they read; they end before the
			// unit's path is written. Deferred until the first expansion so
			// kept-search hits avoid constructing the search context or
			// rebuilding the frontier index.
			let remembered_scans = Scope::new(cx.gs);
			let memo_mode = scan_memo_mode();
			let check = memo_mode == MemoMode::check;
			let mut tile_memo_scope = PathTileMemoScope::new(cx.gs, memo_mode != MemoMode::off);
			let mut search_ctx = if tile_memo_scope.memo.is_some() {
				Some(SearchContext::new(cx.gs, unit, player, flags, check))
			} else {
				None
			};
			let use_index = !roads && tile_memo_scope.memo.is_some();
			if let Some(frontier_index) = tile_memo_scope.frontier_index(use_index) {
				frontier_index.rebuild(frontier_of(&cx.gs.trade_net, kept));
			}
			let map = &cx.gs.scenario.map;
			let (map_width, map_height) = (map.width, map.height);
			let wraps_x = map.wrap_flags & Map::wraps_x != 0;
			let wraps_y = map.wrap_flags & Map::wraps_y != 0;
			let half = cx.gs.trade_net.map_width / 2;
			loop {
				// The frontier's first item, the cheapest, reached.
				let a = arrays(&mut cx.gs.trade_net, kept);
				let k = u32::from(a.frontier[0].next);
				let current = a.frontier[k as usize];
				let here = u32::from(current.link);
				if half == 0 {
					divide_error("TradeNet::set_unit_path");
				}
				let cy = here as i32 / half;
				let cx_ = (cy & 1) + here as i32 % half * 2;
				a.steps[here as usize].flags |= PathStep::reached;
				if let Some(frontier_index) = tile_memo_scope.frontier_index(use_index) {
					frontier_index.on_remove(a.frontier, k, 0, current.estimate);
				}
				if current.next != 0 {
					let link = a.frontier[current.next as usize].link;
					a.steps[link as usize].link = 0;
				}
				a.frontier[0].next = current.next;
				a.frontier[k as usize].next = *a.free as u16;
				*a.free = k as i32;
				let here_tile = tile(cx.gs, here as i32);
				if roads {
					cx.gs.tiles[here_tile].connected_city[player as usize] = city;
				}
				let from_entry = tile_memo_scope
					.memo
					.as_mut()
					.map(|(_, memo)| memo.at(here, cx_, cy));

				for n in 1..9 {
					let direction = path_explore_order.get()[n];
					if memo_mode == MemoMode::check {
						neighbor_offset(direction, &mut dx, &mut dy);
						let (tdx, tdy) = (
							i32::from(dir_dx[direction as usize]),
							i32::from(dir_dy[direction as usize]),
						);
						if dx != tdx || dy != tdy {
							fatal(format_args!(
								"path search direction table: dir {direction} got ({tdx}, {tdy}), full ({dx}, {dy})"
							));
						}
					}
					let nx = wrap_coord(
						cx_ + i32::from(dir_dx[direction as usize]),
						map_width,
						wraps_x,
					);
					let ny = wrap_coord(
						cy + i32::from(dir_dy[direction as usize]),
						map_height,
						wraps_y,
					);
					if nx < 0 || nx >= map_width || ny < 0 || ny >= map_height {
						continue;
					}
					let there = index(nx, ny);
					let next = steps_of(&cx.gs.trade_net, kept)[there as usize];
					if next.flags & PathStep::reached != 0 {
						continue;
					}
					if roads && next.flags & PathStep::in_frontier != 0 {
						continue;
					}
					let t = tile(cx.gs, there);
					let to_entry = tile_memo_scope
						.memo
						.as_mut()
						.map(|(_, memo)| memo.at(there as u32, nx, ny));
					let cost;
					if let (Some(ctx), Some((_, memo)), Some(fe), Some(te)) = (
						search_ctx.as_mut(),
						tile_memo_scope.memo.as_mut(),
						from_entry,
						to_entry,
					) {
						cost = movement_cost_in_search(
							cx.gs,
							ctx,
							memo,
							cx_,
							cy,
							nx,
							ny,
							here as i32,
							here_tile,
							t,
							fe,
							te,
							direction,
							kept,
						);
						if memo_mode == MemoMode::check {
							let full = TradeNet::movement_cost(
								cx,
								cx_,
								cy,
								nx,
								ny,
								unit,
								player,
								flags,
								direction,
								Some(kept),
							);
							if cost != full {
								fatal(format_args!(
									"path search memo: step ({cx_}, {cy})->({nx}, {ny}) dir {direction} player {player} flags {flags:#x} got {cost}, full {full}"
								));
							}
						}
					} else {
						cost = TradeNet::movement_cost(
							cx,
							cx_,
							cy,
							nx,
							ny,
							unit,
							player,
							flags,
							direction,
							Some(kept),
						);
					}
					if cost < 0 {
						continue;
					}
					let at = steps_of(&cx.gs.trade_net, kept)[here as usize];
					let mut moves = 0;
					if let Some(u) = unit {
						moves = i32::from(at.moves_left()) - cost;
						if moves == 0 {
							moves = match &search_ctx {
								Some(ctx) => ctx.u_max_moves,
								None => Unit::max_move_points(cx.gs, u),
							};
							if memo_mode == MemoMode::check && search_ctx.is_some() {
								let full_max = Unit::max_move_points(cx.gs, u);
								if moves != full_max {
									fatal(format_args!(
										"path search memo: max_move_points got {moves}, full {full_max}"
									));
								}
							}
						}
					}
					let memo = tile_memo_scope.memo.as_mut().map(|(_, memo)| memo);
					let mut memo = memo;
					let held = match (memo.as_deref_mut(), to_entry) {
						(Some(memo), Some(te)) => memo.tile_territory(cx.gs, te, t),
						_ => i32::from(cx.gs.tiles[t].get_territory()),
					};
					// Its own territory first, then no one's and its partners',
					// then the others'.
					let ground = if held == player {
						1
					} else if held == 0 || has_passage(cx.gs, player, held) {
						2
					} else {
						3
					};
					// An AI's offensive units keep a quarter of a tile's units of
					// their type apart, and its units prefer tiles they defend
					// better: a fifth of what their defence lacks of 100, 40 at
					// most.
					let ai = match &search_ctx {
						Some(ctx) => ctx.ai,
						None => !is_human(cx.gs, player),
					};
					let mut crowd = 0;
					let offensive = match &search_ctx {
						Some(ctx) => ctx.u_is_offence,
						None => unit.is_some_and(|u| {
							ai && scenario::unit_type(cx.gs, cx.gs.units[u].r#type).ai_strategies
								& offence != 0
						}),
					};
					if offensive && let Some(u) = unit {
						let r#type = cx.gs.units[u].r#type;
						crowd = match (memo.as_deref_mut(), to_entry) {
							(Some(memo), Some(te)) => memo.tile_ai_crowd(cx.gs, te, nx, ny, r#type),
							_ => count_units_at(cx.gs, nx, ny, of_type, r#type, -1, -1) / 4,
						};
					}
					let mut exposed = 0;
					if ai && flags & PathFlag::by_terrain == 0 && !roads {
						let mut river = 0;
						if there == to {
							let bit = if direction != 8 { direction } else { 0 };
							let rivers_here = match (memo.as_deref_mut(), from_entry) {
								(Some(memo), Some(fe)) => memo.tile_rivers(cx.gs, fe, here_tile),
								_ => cx.gs.tiles[here_tile].get_rivers(),
							};
							if (1u32 << bit) & u32::from(rivers_here) & 0xff != 0 {
								river = cx.gs.scenario.rules.river_defence_bonus;
							}
						}
						let def = match (memo.as_deref_mut(), to_entry) {
							(Some(memo), Some(te)) => {
								memo.tile_ai_defence(cx.gs, te, nx, ny, t, player)
							}
							_ => (cx.gs.tiles[t].defence_bonus(cx.gs) as u32).wrapping_add(
								building_defence_bonus_at(cx.gs, nx, ny, player) as u32,
							) as i32,
						};
						let lack =
							((river as u32).wrapping_sub(def as u32).wrapping_add(100) as i32) / 5;
						exposed = lack.clamp(0, 40);
					}
					let terrain = if flags & PathFlag::by_terrain != 0 {
						(match (memo.as_deref_mut(), to_entry) {
							(Some(memo), Some(te)) => memo.tile_move_cost(cx.gs, te, t),
							_ => cx.gs.tiles[t].movement_cost(cx.gs),
						}) as u32
					} else {
						0
					};
					let total = ((cost as u32) << 16)
						.wrapping_add(at.cost)
						.wrapping_add(terrain)
						.wrapping_add(exposed as u32)
						.wrapping_add(crowd as u32)
						.wrapping_add(ground as u32);
					if memo_mode == MemoMode::check && to_entry.is_some() {
						check_step_total(
							cx.gs, here_tile, t, nx, ny, there, to, direction, unit, player, flags,
							roads, cost, at.cost, total, held,
						);
					}
					if next.flags & PathStep::in_frontier != 0 && total as i32 >= next.cost as i32 {
						continue;
					}
					let left = ((span(nx, to_x, map_width, wraps_x)
						+ span(ny, to_y, map_height, wraps_y))
						/ 2) as u32;
					let mut railroad = || {
						let has_rr = match (memo.as_deref_mut(), to_entry) {
							(Some(memo), Some(te)) => memo.tile_has_railroad(cx.gs, te, t),
							_ => cx.gs.tiles[t].has_railroad(cx.gs, 0) != 0,
						};
						if memo_mode == MemoMode::check
							&& to_entry.is_some() && has_rr
							!= (cx.gs.tiles[t].has_railroad(cx.gs, 0) != 0)
						{
							fatal(format_args!(
								"path search memo: railroad at ({nx}, {ny}) disagreed"
							));
						}
						has_rr && !(held > 0 && held != player && !has_passage(cx.gs, player, held))
					};
					let estimate = if at_sea {
						(left.wrapping_mul(rate as u32) << 16).wrapping_add(total)
					} else if railroad() {
						left.wrapping_add(total)
					} else {
						(left << 16).wrapping_add(total)
					};
					let back =
						((opposite[direction as usize] - 1) as u32 & 7) << PathStep::back_shift;

					let a = arrays(&mut cx.gs.trade_net, kept);
					let next = &mut a.steps[there as usize];
					if unit.is_some() {
						next.flags = (next.flags & 0xff00_ffff)
							| (moves as u32 & 0xff) << PathStep::moves_shift;
					}
					next.cost = total;
					next.estimate = estimate;
					next.flags = (next.flags & 0xf8ff_ffff) | back;

					// Its frontier item: the one it has, taken out of the list,
					// or a free one.
					let i;
					if a.steps[there as usize].flags & PathStep::in_frontier != 0 {
						let before_rm = u32::from(a.steps[there as usize].link);
						i = u32::from(a.frontier[before_rm as usize].next);
						if let Some(frontier_index) = tile_memo_scope.frontier_index(use_index) {
							let old = a.frontier[i as usize].estimate;
							frontier_index.on_remove(a.frontier, i, before_rm, old);
						}
						let next = a.steps[there as usize];
						copy(&mut a.frontier[i as usize], &next);
						let after = a.frontier[i as usize].next;
						if after != 0 {
							let link = a.frontier[after as usize].link;
							a.steps[link as usize].link = before_rm as u16;
						}
						a.frontier[before_rm as usize].next = after;
					} else {
						i = *a.free as u32;
						let spare = a.frontier[i as usize].next;
						*a.free = if spare != 0 {
							i32::from(spare)
						} else {
							(i + 1) as i32
						};
						a.steps[there as usize].flags |= PathStep::in_frontier;
						let next = a.steps[there as usize];
						copy(&mut a.frontier[i as usize], &next);
						a.frontier[i as usize].link = there as u16;
					}
					// In the list: first for the roads' search, else in order of
					// the estimate.
					let mut before = 0;
					if roads {
						a.steps[there as usize].link = 0;
						let head_next = a.frontier[0].next;
						let link = a.frontier[head_next as usize].link;
						a.steps[link as usize].link = i as u16;
					} else {
						let estimate = a.steps[there as usize].estimate;
						if let Some(frontier_index) = tile_memo_scope.frontier_index(use_index) {
							before = frontier_index.find_before_and_insert(a.frontier, i, estimate);
							if memo_mode == MemoMode::check {
								check_frontier_before(a.frontier, estimate, before);
							}
						} else {
							let mut j = u32::from(a.frontier[0].next);
							while j != 0 && estimate >= a.frontier[j as usize].estimate {
								before = j;
								j = u32::from(a.frontier[j as usize].next);
							}
						}
						a.steps[there as usize].link = before as u16;
						let after = a.frontier[before as usize].next;
						if after != 0 {
							let link = a.frontier[after as usize].link;
							a.steps[link as usize].link = i as u16;
						}
					}
					a.frontier[i as usize].next = a.frontier[before as usize].next;
					a.frontier[before as usize].next = i as u16;
				}
				if !needs_expansion(&cx.gs.trade_net) {
					break;
				}
			}
			tile_memo_scope.end(cx.gs);
			remembered_scans.end(cx.gs);
		}
		if roads || !goal_in {
			return 0;
		}
		let steps = steps_of(&cx.gs.trade_net, kept);
		let last = steps[index(to_x, to_y) as usize];
		if last.flags & PathStep::reached == 0 {
			return 0;
		}
		if let Some(length) = length {
			*length = (steps[to as usize].cost >> 16) as i32;
		}
		let back = |s: &PathStep| {
			if s.flags & PathStep::reached != 0 {
				((s.flags >> PathStep::back_shift) & 7) as i32 + 1
			} else {
				0
			}
		};
		let Some(u) = unit else {
			return opposite[back(&steps[index(to_x, to_y) as usize]) as usize];
		};
		// The way back from the destination: the unit's path is the steps
		// after the first, which it gives.
		let write = flags & PathFlag::new_path != 0;
		if write {
			cx.gs.units[u].path_length = 0;
		}
		let mut px = to_x;
		let mut py = to_y;
		let mut n = 1;
		loop {
			let d = back(&steps_of(&cx.gs.trade_net, kept)[index(px, py) as usize]);
			neighbor_offset(d, &mut dx, &mut dy);
			let map = &cx.gs.scenario.map;
			px = wrap_coord(px + dx, map.width, map.wrap_flags & Map::wraps_x != 0);
			py = wrap_coord(py + dy, map.height, map.wrap_flags & Map::wraps_y != 0);
			if px == x && py == y {
				return opposite[d as usize];
			}
			if write {
				cx.gs.units[u].add_path_step(opposite[d as usize] as i8);
			}
			if n > most_steps {
				return opposite[d as usize];
			}
			n += 1;
		}
	}
}

fn frontier_of(net: &TradeNet, kept: bool) -> &[PathStep] {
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
		let mut free = 1;
		let mut inserted = 0;
		for _ in 0..20000 {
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
			if r < 6 && free < f.len() {
				let i = free as u32;
				free += 1;
				let est = match rand() % 3 {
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
				let est = f[i as usize].estimate - rand() % (f[i as usize].estimate + 1);
				f[i as usize].estimate = est;
				let before = index.find_before_and_insert(&f, i, est);
				assert_eq!(before, walk(&f, est));
				f[i as usize].next = f[before as usize].next;
				f[before as usize].next = i as u16;
			} else if let Some(&k) = listed.first() {
				index.on_remove(&f, k, 0, f[k as usize].estimate);
				f[0].next = f[k as usize].next;
			}
		}
		assert!(inserted > 700);
	}

	#[test]
	fn add_path_step_drops_the_first_when_full() {
		let mut u = Unit::default();
		for d in 0..0x100 {
			u.add_path_step((d % 8 + 1) as i8);
		}
		assert_eq!(u.path_length, 0x100);
		u.add_path_step(5);
		assert_eq!(u.path_length, 0x100);
		assert_eq!(u.path[0], 2);
		assert_eq!(u.path[0xfe], 8);
		assert_eq!(u.path[0xff], 5);
	}

	#[test]
	fn back_direction_of_a_reached_step() {
		let mut net = TradeNet::default();
		net.map_width = 10;
		let mut steps = vec![PathStep::default(); 50];
		steps[5 * 3 + 2].flags = PathStep::reached | 6 << PathStep::back_shift;
		steps[5 * 3 + 3].flags = 6 << PathStep::back_shift;
		net.kept_steps = Some(steps);
		net.steps = Some(vec![PathStep::default(); 50]);
		assert_eq!(net.back_direction(4, 3, 1), 7);
		assert_eq!(net.back_direction(5, 3, 1), 7);
		assert_eq!(net.back_direction(6, 3, 1), 0);
		assert_eq!(net.back_direction(4, 3, 0), 0);
	}
}
