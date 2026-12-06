//! What every game crate shares: the game's text, floats and x86
//! arithmetic, raw byte access, handles and arenas, the value hash's core,
//! the original's symbols, the MSVC 6 runtime's pieces whose behaviour the
//! game's state or files show, and PKWARE DCL.
#![forbid(unsafe_code)]

// Only x86-64 and ARM64 are supported: other architectures have not been
// verified for the game's NaN bit patterns and unaligned atomics.
#[cfg(not(any(target_arch = "x86_64", target_arch = "aarch64")))]
compile_error!("only x86-64 and ARM64 are supported");

// The derives name this crate's items by `::civ3_base`, here as in the game
// crates.
extern crate self as civ3_base;

pub mod arena;
pub mod classes;
pub mod crt;
pub mod dcl;
pub mod diagnostics;
pub mod float;
pub mod hash;
pub mod layout;
pub mod literals;
pub mod raw;
pub mod symbols;
pub mod text;
pub mod x86;

pub use arena::{Arena, Handle};
pub use civ3_derive::Fields;
pub use classes::{Vtable, fourcc, record_code};
pub use float::{F32, F64};
pub use text::FixedString;

#[cfg(test)]
pub(crate) mod testing;

#[cfg(test)]
mod tests {
	#[test]
	fn integers_wrap() {
		// The workspace's profiles turn overflow checks off, so the game's
		// arithmetic wraps as the original's does.
		let max = std::hint::black_box(i32::MAX);
		assert_eq!(max + 1, i32::MIN);
		let min = std::hint::black_box(i32::MIN);
		assert_eq!(min - 1, i32::MAX);
		assert_eq!(-min, i32::MIN);
		assert_eq!(std::hint::black_box(0x10000i32) * 0x10000, 0);
	}
}
