//! Espionage missions (ESPN records) run by a player's diplomat or spy
//! object.

use civ3_base::Fields;

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct EspionageChoice {
	/// 0x00, city id
	pub city: i32,
	/// 0x04, 0..2: 100%, 150%, or 200% cost
	pub level: i32,
}

pub mod mission {
	pub const establish_embassy: i32 = 0;
	pub const investigate_city: i32 = 1;
	pub const steal_tech: i32 = 2;
	pub const steal_world_map: i32 = 3;
	pub const plant_spy: i32 = 4;
	pub const steal_plans: i32 = 5;
	pub const propaganda: i32 = 6;
	pub const sabotage_production: i32 = 7;
	pub const expose_spy: i32 = 8;
}
