//! The target search around a tile for bombard, airdrop, airlift, strike,
//! and rebase (0x00a46958). The game keeps one, at a fixed place of its
//! state; its methods take it from there.

use civ3_base::{Fields, Vtable};

#[derive(Fields, Clone, Copy, Default, PartialEq, Debug)]
pub struct TargetFinder {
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
	/// 0x18, the ability TargetFinder::with_ability requires
	pub ability: i32,
	/// 0x1c, the flags TargetFinder::with_improvement requires
	pub improvement_flags: u32,
	/// 0x20, TargetFinder::Kind
	pub kinds: u32,
	/// 0x24, TargetFinder::Relation
	pub relations: u32,
}

impl TargetFinder {
	// TargetFinder::Kind
	pub const UNITS: u32 = 1;
	pub const CITIES: u32 = 2;
	pub const TILES: u32 = 4;
	/// An attack, defence, bombard, or nuke ability.
	pub const ARMED: u32 = 0x100;
	/// Excludes allies; for units, checks bombard eligibility.
	pub const NOT_ALLIED: u32 = 0x200;
	/// Units that can carry the searching unit.
	pub const CARRIERS: u32 = 0x400;
	pub const WITH_ABILITY: u32 = 0x800;
	pub const WITH_IMPROVEMENT: u32 = 0x1000;
	pub const NO_CITY: u32 = 0x2000;

	// TargetFinder::Relation
	pub const OWN: u32 = 1;
	pub const AT_WAR: u32 = 2;
	pub const AT_PEACE: u32 = 4;
}
