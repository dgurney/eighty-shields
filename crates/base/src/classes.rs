//! The game's classes' support beyond their derives: four-character codes
//! and the identity of a class's original vtable.

/// A four-character code as the game keeps one: the first character in the
/// low byte, as mmioStringToFOURCC makes it and as it is in the files.
pub const fn fourcc(s: &[u8; 4]) -> u32 {
	u32::from_le_bytes(*s)
}

/// mmioStringToFOURCCA: short text padded with spaces, and with `uppercase`
/// (MMIO_TOUPPER) ASCII letters folded up.
pub const fn record_code(text: &[u8], uppercase: bool) -> u32 {
	let mut result = 0u32;
	let mut at = 0;
	let mut i = 0;
	while i < 4 {
		let mut ch = if at < text.len() && text[at] != 0 {
			at += 1;
			text[at - 1]
		} else {
			b' '
		};
		if uppercase && ch.is_ascii_lowercase() {
			ch -= b'a' - b'A';
		}
		result |= (ch as u32) << (8 * i);
		i += 1;
	}
	result
}

/// A class's original vtable, by its address in the image (0 for none):
/// what a class's `vtable` field holds, what its constructors and
/// destructors write there, and what the value hash and a save of the
/// original's vtable word see.
#[derive(Clone, Copy, Default, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct Vtable(pub u32);

impl Vtable {
	pub const NONE: Vtable = Vtable(0);

	/// The vtable at `address` (a `symbols::globals` vtable).
	pub const fn new(address: u32) -> Self {
		Self(address)
	}
	pub const fn address(self) -> u32 {
		self.0
	}
	pub const fn is_some(self) -> bool {
		self.0 != 0
	}
}

/// One of Civ3Conquests.exe's vtables by its symbol's name.
#[macro_export]
macro_rules! vtable {
	($name:ident) => {
		$crate::Vtable::new($crate::symbols::globals::$name)
	};
}

/// One of jgl.dll's vtables by its symbol's name.
#[macro_export]
macro_rules! jgl_vtable {
	($name:ident) => {
		$crate::Vtable::new($crate::symbols::jgl::$name)
	};
}

impl std::fmt::Debug for Vtable {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		write!(f, "Vtable({:#010x})", self.0)
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn codes() {
		assert_eq!(fourcc(b"GAME"), 0x454d_4147);
		assert_eq!(record_code(b"game", true), fourcc(b"GAME"));
		assert_eq!(record_code(b"ab\0zz", false), fourcc(b"ab  "));
		assert_eq!(record_code(b"", false), fourcc(b"    "));
		assert_eq!(
			record_code(b"xXy\xe9", true),
			u32::from_le_bytes(*b"XXY\xe9")
		);
	}

	#[test]
	fn vtables() {
		assert!(!Vtable::default().is_some());
		assert_eq!(vtable!(dataio_vtable).address(), 0x0066_8f48);
		assert_eq!(jgl_vtable!(surface_vtable), Vtable(0x1006_8238));
	}
}
