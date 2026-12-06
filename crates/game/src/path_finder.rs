//! The target search around a tile for bombard, airdrop, airlift, strike,
//! and rebase (0x00a46958). The game keeps one, at a fixed place of its
//! state; its methods take it from there.

use civ3_base::{Fields, Vtable};

#[derive(Fields, Clone, Copy, Default, PartialEq, Debug)]
pub struct PathFinder {
	pub vtable: Vtable,
	/// 0x04, the searching unit's id
	pub unit: i32,
	/// 0x08, searches (2 * range + 1)^2 tiles
	pub range: i32,
	/// 0x0c
	pub x: i32,
	/// 0x10
	pub y: i32,
	/// 0x14, the searching player
	pub player: i32,
	/// 0x18, the ability PathFinder::with_ability requires
	pub ability: i32,
	/// 0x1c, the flags PathFinder::with_improvement requires
	pub improvement_flags: u32,
	/// 0x20, PathFinder::Kind
	pub kinds: u32,
	/// 0x24, PathFinder::Relation
	pub relations: u32,
}

impl PathFinder {
	// PathFinder::Kind
	pub const units: u32 = 1;
	pub const cities: u32 = 2;
	pub const tiles: u32 = 4;
	/// An attack, defence, bombard, or nuke ability.
	pub const armed: u32 = 0x100;
	/// Excludes allies; for units, checks bombard eligibility.
	pub const not_allied: u32 = 0x200;
	/// Units that can carry the searching unit.
	pub const carriers: u32 = 0x400;
	pub const with_ability: u32 = 0x800;
	pub const with_improvement: u32 = 0x1000;
	pub const no_city: u32 = 0x2000;

	// PathFinder::Relation
	pub const own: u32 = 1;
	pub const at_war: u32 = 2;
	pub const at_peace: u32 = 4;
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<PathFinder>(
			0x28,
			&[
				("vtable", 0x00),
				("unit", 0x04),
				("range", 0x08),
				("x", 0x0c),
				("y", 0x10),
				("player", 0x14),
				("ability", 0x18),
				("improvement_flags", 0x1c),
				("kinds", 0x20),
				("relations", 0x24),
			],
		);
	}
}
