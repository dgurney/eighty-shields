//! The exe's float constants that more than one file of the game reads. A
//! constant that one file reads is defined there.

civ3_base::literal!(
	/// A quarter more: the science age's factor of science
	/// (`crate::city::city_queries`, `crate::player::player_research`).
	pub float_1_25: f32 = 1.25
);
