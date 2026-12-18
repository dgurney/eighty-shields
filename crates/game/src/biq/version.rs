//! The scenario's version as the section readers compare it: `major +
//! minor * 0.01f`, compared with float constants, unrounded or after storing
//! it as a float.

use crate::scenario::Scenario;

#[derive(Clone, Copy, Debug)]
pub struct ScenarioVersionInfo {
	unrounded: f64,
	rounded: f32,
}

impl ScenarioVersionInfo {
	/// Minor (as an unsigned dword) * 0.01f + major (signed).
	pub fn of(scenario: &Scenario) -> Self {
		let unrounded = i64::from(scenario.version.minor) as f64 * f64::from(0.01f32)
			+ f64::from(scenario.version.major as i32);
		Self {
			unrounded,
			rounded: unrounded as f32,
		}
	}

	/// The version a caller computed, as a float (the GAME reader's
	/// argument).
	pub fn from_float(version: f32) -> Self {
		Self {
			unrounded: f64::from(version),
			rounded: version,
		}
	}

	/// The float's bits, as the readers pass them on.
	pub fn bits(&self) -> u32 {
		self.rounded.to_bits()
	}

	// Plain comparisons match the original's `test ah, 5; jp` (<) and
	// `test ah, 0x41; jp` (<=) for both ordered values and NaN.
	pub fn below(&self, limit: f32) -> bool {
		f64::from(self.rounded) < f64::from(limit)
	}
	pub fn at_most(&self, limit: f32) -> bool {
		f64::from(self.rounded) <= f64::from(limit)
	}
	pub fn unrounded_below(&self, limit: f32) -> bool {
		self.unrounded < f64::from(limit)
	}
	pub fn unrounded_at_most(&self, limit: f32) -> bool {
		self.unrounded <= f64::from(limit)
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn versions() {
		let mut s = Scenario::default();
		s.version.major = 12;
		s.version.minor = 8;
		let v = ScenarioVersionInfo::of(&s);
		assert!(v.below(12.09) && !v.below(12.08) && v.at_most(12.08));
		assert_eq!(
			ScenarioVersionInfo::from_float(1.5).bits(),
			1.5f32.to_bits()
		);
	}
}
