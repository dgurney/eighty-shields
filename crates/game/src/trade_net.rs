//! The trade network and the path search's state (0x00b72888).

use civ3_base::hash::{Hasher, ObjectKey, Visit};
use civ3_base::layout::{Layout, OriginalLayout};
use civ3_base::{Fields, Vtable};

use crate::state::WalkCounts;
use crate::unit::UnitRef;

/// A tile's search step and a priority frontier's node (0x10 bytes).
#[derive(Fields, Clone, Copy, Default, PartialEq, Eq, Debug)]
pub struct PathStep {
	/// 0x0, PathStep's flags, and the moves left in bits 16 to 23
	pub flags: u32,
	/// 0x4, the step's cost in the high 16 bits, the penalties in the low 16
	pub cost: u32,
	/// 0x8, the cost and the heuristic (the frontier's sort key)
	pub estimate: u32,
	/// 0xc, a tile's frontier node before it, or a frontier node's tile
	pub link: u16,
	/// 0xe, the next frontier node's index
	pub next: u16,
}

impl PathStep {
	// The bits of `flags` (PathStep::Flags).
	/// The moves left (8 bits).
	pub const moves_shift: u32 = 16;
	/// The parent's direction - 1 (3 bits).
	pub const back_shift: u32 = 24;
	pub const in_frontier: u32 = 1 << 30;
	pub const reached: u32 = 1 << 31;

	pub const size: u32 = 0x10;

	pub fn moves_left(&self) -> u8 {
		(self.flags >> Self::moves_shift) as u8
	}
}

/// The connections between the cities, [city_a][city_b], a bit per player:
/// a megabyte, which the heap holds.
#[derive(Clone)]
pub struct Connections(pub Box<[[i32; 512]; 512]>);

impl Default for Connections {
	fn default() -> Self {
		let rows: Box<[[i32; 512]]> = vec![[0; 512]; 512].into_boxed_slice();
		Connections(rows.try_into().expect("512 rows"))
	}
}

impl OriginalLayout for Connections {
	const LAYOUT: Layout = <[[i32; 512]; 512] as OriginalLayout>::LAYOUT;
}

/// The trade network: the connections of the cities and the path search's
/// key and arrays. The game keeps one, at a fixed place of its state.
#[derive(Fields, Clone, Default)]
#[save(none)]
#[hash(custom)]
pub struct TradeNet {
	pub vtable: Vtable,
	/// 0x04
	pub map_width: i32,
	/// 0x08, the kept search's key (keep_arrays)
	pub key_x: i32,
	/// 0x0c
	pub key_y: i32,
	/// 0x10
	#[hash(custom)]
	pub key_unit: Option<UnitRef>,
	/// 0x14
	pub key_player: i32,
	/// 0x18
	pub key_flags: u32,
	/// 0x1c, per-tile visit counts
	#[hash(skip)]
	pub per_tile: Option<Vec<i32>>,
	/// 0x20, the kept search's arrays (keep_arrays)
	#[hash(custom)]
	pub kept_steps: Option<Vec<PathStep>>,
	/// 0x24
	#[hash(custom)]
	pub kept_frontier: Option<Vec<PathStep>>,
	/// 0x28
	pub kept_count: i32,
	/// 0x2c, a search's scratch arrays
	#[hash(skip)]
	pub steps: Option<Vec<PathStep>>,
	/// 0x30
	#[hash(skip)]
	pub frontier: Option<Vec<PathStep>>,
	/// 0x34
	#[hash(skip)]
	pub count: i32,
	/// 0x38, [city_a][city_b], a bit per player
	#[hash(custom)]
	pub connections: Connections,
}

/// The searches' key, the kept arrays from the first search with keep_arrays
/// that clears them on (before, they are the heap's), and the cities'
/// connections, a row each in the dump. A search's working storage (steps,
/// frontier, count and per_tile) is not the game's.
impl Visit for TradeNet {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		// Despawn unlinks the unit before deferred deletion: at a hash in
		// between, no live search operand equals the key. Interturn
		// recomputes city connections (clearing the key) before flushing
		// deletions; a load sets up the network before placing the
		// replacement units. A search compares the key by the whole pointer,
		// so only a live unit counts.
		h.exact_object(
			"key_unit",
			self.key_unit.map(ObjectKey::of),
			"unit",
			"no live unit",
		);
		if self.kept_count != 0 {
			let tiles = i64::from(h.context::<WalkCounts>().tile_count);
			h.array("kept_steps", self.kept_steps.as_deref(), tiles);
			h.array("kept_frontier", self.kept_frontier.as_deref(), tiles);
		}
		h.group("connections", |h| {
			for (i, row) in self.connections.0.iter().enumerate() {
				let bytes: Vec<u8> = row.iter().flat_map(|c| c.to_le_bytes()).collect();
				h.bytes(i as i64, &bytes);
			}
		});
	}
}

/// The path search's flags (trade_net::PathFlag).
pub struct PathFlag;

impl PathFlag {
	/// Reuse the kept search arrays when the key matches.
	pub const keep_arrays: u32 = 0x1;
	/// The terrain's cost without the AI's penalties.
	pub const by_terrain: u32 = 0x2;
	/// Usable roads at no cost; marks connected_city.
	pub const roads_only: u32 = 0x4;
	/// A sea trade route over explored tiles.
	pub const sea_trade: u32 = 0x8;
	/// A city or terrain with an irrigation bonus.
	pub const irrigable: u32 = 0x10;
	/// Avoid foreign territory without a right of passage.
	pub const own_ground: u32 = 0x20;
	/// Avoid enemy territory.
	pub const no_war_ground: u32 = 0x40;
	/// Enter occupied tiles to attack.
	pub const may_attack: u32 = 0x80;
	/// Write the steps into the unit's path.
	pub const new_path: u32 = 0x100;
	/// Allow undefended units near feared enemies.
	pub const near_enemies: u32 = 0x200;
	/// Avoid the territory of players with threats above 0.
	pub const liked_ground: u32 = 0x400;
	pub const away_from_enemies: u32 = 0x800;
	/// Avoid tiles held by enemy units.
	pub const no_war_units: u32 = 0x1000;
	/// Cap the cost on unexplored tiles.
	pub const unknown_capped: u32 = 0x2000;
	/// The terrain's cost only, ignoring unit and player rules.
	pub const terrain_only: u32 = 0x8000_0000;
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<PathStep>(
			0x10,
			&[
				("flags", 0x0),
				("cost", 0x4),
				("estimate", 0x8),
				("link", 0xc),
				("next", 0xe),
			],
		);
		crate::engine::check_layout::<TradeNet>(
			0x100038,
			&[
				("vtable", 0x00),
				("map_width", 0x04),
				("key_x", 0x08),
				("key_y", 0x0c),
				("key_unit", 0x10),
				("key_player", 0x14),
				("key_flags", 0x18),
				("per_tile", 0x1c),
				("kept_steps", 0x20),
				("kept_frontier", 0x24),
				("kept_count", 0x28),
				("steps", 0x2c),
				("frontier", 0x30),
				("count", 0x34),
				("connections", 0x38),
				("connections[1][2]", 0x38 + 0x800 + 8),
			],
		);
	}
}
