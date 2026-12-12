//! A float or a double as the game keeps it in memory.

use std::fmt;

/// ARM's default NaN has the opposite sign to the x87 indefinite, so a NaN's
/// sign is turned over between memory and arithmetic: a record then holds
/// the bits that the original's x87 code would store. Wasm leaves the sign
/// and payload of arithmetic NaNs to the engine. Use the x87 indefinite.
pub const fn float_value_f32(value: f32) -> f32 {
	if cfg!(target_arch = "wasm32") && value.is_nan() {
		f32::from_bits(0xffc0_0000)
	} else if cfg!(target_arch = "aarch64") && value.is_nan() {
		-value
	} else {
		value
	}
}

/// The same for a double.
pub const fn float_value_f64(value: f64) -> f64 {
	if cfg!(target_arch = "wasm32") && value.is_nan() {
		f64::from_bits(0xfff8_0000_0000_0000)
	} else if cfg!(target_arch = "aarch64") && value.is_nan() {
		-value
	} else {
		value
	}
}

/// A field of type float. Equality compares the stored bits, as two
/// records compare equal when their bytes do.
#[derive(Clone, Copy, Default, PartialEq, Eq, Hash)]
pub struct F32 {
	stored: u32,
}

impl F32 {
	pub const fn new(value: f32) -> Self {
		Self {
			stored: float_value_f32(value).to_bits(),
		}
	}
	/// The value the bits in memory hold, for arithmetic.
	pub const fn get(self) -> f32 {
		float_value_f32(f32::from_bits(self.stored))
	}
	pub fn set(&mut self, value: f32) {
		*self = Self::new(value);
	}
	/// The bits in memory: the original's.
	pub const fn stored(self) -> u32 {
		self.stored
	}
	pub const fn from_stored(stored: u32) -> Self {
		Self { stored }
	}
}

impl From<f32> for F32 {
	fn from(value: f32) -> Self {
		Self::new(value)
	}
}
impl From<F32> for f32 {
	fn from(value: F32) -> f32 {
		value.get()
	}
}
impl fmt::Debug for F32 {
	fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
		fmt::Debug::fmt(&self.get(), f)
	}
}

/// A field of type double (MSVC's long double is a double too).
#[derive(Clone, Copy, Default, PartialEq, Eq, Hash)]
pub struct F64 {
	stored: u64,
}

impl F64 {
	pub const fn new(value: f64) -> Self {
		Self {
			stored: float_value_f64(value).to_bits(),
		}
	}
	pub const fn get(self) -> f64 {
		float_value_f64(f64::from_bits(self.stored))
	}
	pub fn set(&mut self, value: f64) {
		*self = Self::new(value);
	}
	pub const fn stored(self) -> u64 {
		self.stored
	}
	pub const fn from_stored(stored: u64) -> Self {
		Self { stored }
	}
}

impl From<f64> for F64 {
	fn from(value: f64) -> Self {
		Self::new(value)
	}
}
impl From<F64> for f64 {
	fn from(value: F64) -> f64 {
		value.get()
	}
}
impl fmt::Debug for F64 {
	fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
		fmt::Debug::fmt(&self.get(), f)
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn stored_bits_are_the_x87_bits() {
		// Force the host to produce its own NaN at run time. Wasm engines
		// may return either sign, even within a single run.
		let nan = std::hint::black_box(0.0f32) / std::hint::black_box(0.0f32);
		let x = F32::new(nan);
		assert_eq!(x.stored(), 0xffc0_0000);
		if cfg!(target_arch = "wasm32") {
			assert_eq!(F32::new(f32::from_bits(0x7fc0_1234)).stored(), x.stored());
			assert_eq!(x.get().to_bits(), x.stored());
		} else {
			assert_eq!(x.get().to_bits(), nan.to_bits());
		}
		assert_eq!(F32::new(1.5).stored(), 0x3fc0_0000);
		assert_eq!(F32::new(-0.0).get().to_bits(), 0x8000_0000);

		let nan = std::hint::black_box(0.0f64) / std::hint::black_box(0.0f64);
		let x = F64::new(nan);
		assert_eq!(x.stored(), 0xfff8_0000_0000_0000);
		if cfg!(target_arch = "wasm32") {
			assert_eq!(
				F64::new(f64::from_bits(0x7ff8_0000_0000_1234)).stored(),
				x.stored()
			);
			assert_eq!(x.get().to_bits(), x.stored());
		} else {
			assert_eq!(x.get().to_bits(), nan.to_bits());
		}
		assert_eq!(F64::from_stored(0x3ff0_0000_0000_0000).get(), 1.0);
		let mut y = F64::default();
		y.set(2.0);
		assert_eq!(f64::from(y), 2.0);
	}
}
