//! `BattleManager` (0x009c7348) holds the two sides of the current battle.
//! The combat modules implement its methods.

use civ3_base::Fields;

use crate::unit::UnitRef;

/// The AI's weighing of an attack (attack_odds, 0x004a7280)
/// leaves its attacker and defender in the record, and nothing clears them
/// when those units die or another game is loaded: the hash sees only
/// whether they are set.
#[derive(Clone, Default, Fields)]
pub struct BattleManager {
	/// 0x00
	#[hash(presence)]
	pub attacker: Option<UnitRef>,
	/// 0x04
	#[hash(presence)]
	pub defender: Option<UnitRef>,
	/// 0x08
	pub defender_may_retreat: u8,
	/// 0x09
	pub attacker_may_retreat: u8,
	/// 0x0a
	pub play_animations: u8,
	/// 0x0b
	pub attacker_advanced: u8,
	/// 0x0c, neighbor_offset 1..8 from attacker to defender
	pub attack_direction: i32,
	/// 0x10, opposite direction
	pub defence_direction: i32,
	/// 0x14
	pub attacker_x: i32,
	/// 0x18
	pub attacker_y: i32,
	/// 0x1c
	pub defender_x: i32,
	/// 0x20
	pub defender_y: i32,
}
