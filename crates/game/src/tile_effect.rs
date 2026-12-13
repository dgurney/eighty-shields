//! An animated effect on a tile (volcano smoke and lava), linked in the
//! game's list of tile effects.

use civ3_base::{Fields, Handle};
use civ3_engine::animation::Animation;

/// Its construction is its animation's, the rest left as the heap has it;
/// its destructor (0x004efb60) is its animation's too.
#[derive(Fields, Clone, Default)]
pub struct TileEffect {
	/// 0x000
	pub x: i32,
	/// 0x004
	pub y: i32,
	/// 0x008, effect art kind
	pub kind: i32,
	/// 0x00c
	pub animation: Animation,
	/// 0x194, non-looping effects stay visible for 500 ms after completion
	pub expires_at_ms: i32,
	/// 0x198
	#[hash(reference)]
	pub next: Option<TileEffectRef>,
	/// 0x19c
	#[hash(reference)]
	pub prev: Option<TileEffectRef>,
	/// 0x1a0
	pub random_start: u8,
}

pub type TileEffectRef = Handle<TileEffect>;
