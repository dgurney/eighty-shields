//! The global unit art manager (0x0073da40): player palettes, animation
//! step timing, and loaded unit type arts (freed after ten refreshes with
//! zero active animation users). The functions that walk the units, read
//! the scenario's art paths, or reach the animator are the rules' and the
//! interface's.

use civ3_base::{F32, Fields, Vtable};

use crate::animation::UnitTypeArt;
use crate::flc::PaletteRef;
use crate::list_template::ListNodeRef;
use crate::state::EngineState;

/// Where unit art finds the files its INI names: the scenario's search
/// (`Scenario::resolve`), which the rules implement over the game's state
/// and the interface. The engine's state is lent to each search, as the
/// reader holds it and the search's error names the file in its text
/// parameters.
pub trait ArtPaths {
	/// The path of `name` in the scenario's folders, then the game's: the
	/// first that exists, else `name`, which for `fatal` the interface's
	/// error reports. A copy of the scenario's buffer that the search
	/// writes, which the next search writes again.
	fn resolve(&mut self, es: &mut EngineState, name: &[u8], fatal: bool) -> Vec<u8>;
}

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct UnitArt {
	/// Its vtable (0x0066550c), whose one slot nothing calls.
	pub vtable: Vtable,
	/// 0x04, by colour scheme, which unit_art_load_palettes makes
	#[hash(skip)]
	pub palettes: [Option<PaletteRef>; 32],
	/// 0x84, the seconds of the last step (UnitArt::step_animations), at
	/// most 0.5
	pub step: F32,
	/// 0x88, 0.033, for a longer one [guess: a frame's time, a 30th of a
	/// second]
	pub default_step: F32,
	/// 0x8c, an empty class's byte (std::list's allocator), which nothing
	/// reads
	pub released_allocator: u8,
	pub pad8c: [u8; 3],
	/// 0x90, the list's head: the arts no animation holds
	#[hash(skip)]
	pub released: Option<ListNodeRef<UnitTypeArt>>,
	/// 0x94
	pub released_count: u32,
	/// 0x98
	pub loaded_allocator: u8,
	pub pad98: [u8; 3],
	/// 0x9c, the arts loaded, which it owns
	#[hash(skip)]
	pub loaded: Option<ListNodeRef<UnitTypeArt>>,
	/// 0xa0
	pub loaded_count: u32,
}

impl UnitArt {
	pub fn step_bits(&self) -> u32 {
		self.step.stored()
	}

	pub fn set_step_bits(&mut self, bits: u32) {
		self.step = F32::from_stored(bits);
	}

	pub fn default_step_bits(&self) -> u32 {
		self.default_step.stored()
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(civ3_base::original_offset!(UnitArt, "step"), 0x84);
		assert_eq!(civ3_base::original_offset!(UnitArt, "released"), 0x90);
		assert_eq!(civ3_base::original_offset!(UnitArt, "loaded"), 0x9c);
		assert_eq!(UnitArt::LAYOUT.size, 0xa4);
	}

	#[test]
	fn step_bits() {
		let mut art = UnitArt::default();
		art.set_step_bits(0x3d08_8889);
		assert_eq!(art.step_bits(), 0x3d08_8889);
	}
}
