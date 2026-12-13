//! Map generation: midpoint-displacement noise maps, and the landmass,
//! terrain and river passes (`map::map_generation`).

use civ3_base::{F64, Fields};

use crate::random::Civ3Random;

/// A 129x65 midpoint-displacement noise grid sampled by bilinear
/// interpolation.
#[derive(Fields, Clone)]
#[layout(size = 0x20e8)]
pub struct NoiseMap {
	/// 0x00, the map's width in tiles
	pub width: i32,
	/// 0x04
	pub height: i32,
	/// 0x08, NoiseMap::Flags
	pub flags: u32,
	/// 0x0c
	pub random: Civ3Random,
	/// 0x10, 128 / width
	pub scale_x: F64,
	/// 0x18, 64 / height
	pub scale_y: F64,
	/// 0x20, indexed [x][y]
	pub cells: [[u8; 65]; 129],
}

impl Default for NoiseMap {
	fn default() -> Self {
		NoiseMap {
			width: 0,
			height: 0,
			flags: 0,
			random: Civ3Random::default(),
			scale_x: F64::default(),
			scale_y: F64::default(),
			cells: [[0; 65]; 129],
		}
	}
}

impl NoiseMap {
	pub const COLUMNS: i32 = 128;
	pub const ROWS: i32 = 64;

	// NoiseMap::Flags
	pub const WRAPS_X: u32 = 1 << 0;
	pub const WRAPS_Y: u32 = 1 << 1;
	/// at() scales its output to 0..99 instead of 0..255.
	pub const PERCENT: u32 = 1 << 2;
	/// The top and bottom rows zero (water poles).
	pub const LOW_POLES: u32 = 1 << 3;
	/// carve() also cuts a second seam at x = 64.
	pub const TWO_SEAMS: u32 = 1 << 4;
}
