//! The linear congruential generator of the game's play, terrain art and
//! map generation. Its step and draw are `crate::game`'s (`crate::game`).

use civ3_base::Fields;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct Civ3Random {
	/// 0x0
	pub state: u32,
}
