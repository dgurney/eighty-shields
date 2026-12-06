//! MSVC 6's rand (0x0064a20e) and srand (0x0064a201): a linear
//! congruential generator seeded with 1. The original keeps its state per
//! thread; here it is a value of the state that owns it, which the value
//! hash reads (`holdrand`).

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Rand {
	pub holdrand: u32,
}

impl Default for Rand {
	fn default() -> Self {
		Self { holdrand: 1 }
	}
}

impl Rand {
	pub const fn new() -> Self {
		Self { holdrand: 1 }
	}

	pub fn srand(&mut self, seed: u32) {
		self.holdrand = seed;
	}

	/// The next number, from 0 to 0x7fff.
	pub fn rand(&mut self) -> u32 {
		self.holdrand = self.holdrand.wrapping_mul(214_013).wrapping_add(2_531_011);
		self.holdrand >> 16 & 0x7fff
	}

	pub fn state(&self) -> u32 {
		self.holdrand
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn msvc_sequence() {
		let mut r = Rand::new();
		let first: Vec<u32> = (0..5).map(|_| r.rand()).collect();
		assert_eq!(first, [41, 18467, 6334, 26500, 19169]);
		r.srand(12345);
		assert_eq!(r.rand(), 7584);
		assert_eq!(
			r.state(),
			12345u32.wrapping_mul(214_013).wrapping_add(2_531_011)
		);
	}
}
