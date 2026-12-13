//! Espionage missions (ESPN records) run by a player's diplomat or spy
//! object.

use civ3_base::Fields;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct EspionageMissionDetails {
	/// 0x00, city id
	pub city: i32,
	/// 0x04, 0..2: 100%, 150%, or 200% cost
	pub level: i32,
}

pub mod mission {
	pub const ESTABLISH_EMBASSY: i32 = 0;
	pub const INVESTIGATE_CITY: i32 = 1;
	pub const STEAL_TECH: i32 = 2;
	pub const STEAL_WORLD_MAP: i32 = 3;
	pub const PLANT_SPY: i32 = 4;
	pub const STEAL_PLANS: i32 = 5;
	pub const PROPAGANDA: i32 = 6;
	pub const SABOTAGE_PRODUCTION: i32 = 7;
	pub const EXPOSE_SPY: i32 = 8;
}
