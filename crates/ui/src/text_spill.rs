//! The original's strcpy run on past a field, what does not fit written,
//! byte by byte, into the named fields that follow it in the original's
//! layout.

use civ3_base::raw::Raw;
use civ3_core::log::fatal;

/// A text and its NUL, the bytes the original's copy writes, run over the
/// fields named in turn.
pub struct TextSpill<'a> {
	text: &'a [u8],
	written: usize,
}

impl<'a> TextSpill<'a> {
	/// The text to its first NUL.
	pub fn new(text: &'a [u8]) -> Self {
		Self {
			text: civ3_base::text::until_nul(text),
			written: 0,
		}
	}

	/// The next bytes into a field of bytes (a `FixedString`'s data).
	pub fn field(&mut self, at: &mut [u8]) -> &mut Self {
		for byte in at.iter_mut() {
			if self.done() {
				break;
			}
			*byte = self.text.get(self.written).copied().unwrap_or(0);
			self.written += 1;
		}
		self
	}

	/// A number's bytes as the text reaches them, the rest of it kept.
	pub fn value<T: Raw>(&mut self, field: &mut T) -> &mut Self {
		let mut bytes = [0u8; 8];
		field.store_le(&mut bytes[..T::SIZE]);
		self.field(&mut bytes[..T::SIZE]);
		*field = T::load_le(&bytes[..T::SIZE]);
		self
	}

	/// Padding that nothing reads: its bytes passed over, not written.
	pub fn skip(&mut self, n: usize) -> &mut Self {
		let mut k = 0;
		while k < n && !self.done() {
			self.written += 1;
			k += 1;
		}
		self
	}

	pub fn done(&self) -> bool {
		self.written > self.text.len()
	}

	/// Past the last field named, where the original's bytes land in memory
	/// with nothing determinate to reproduce: the game ends there.
	pub fn end(&self, place: &str) {
		if !self.done() {
			fatal(format_args!(
				"{} bytes of text past {place}",
				self.text.len() + 1 - self.written
			));
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn spills_into_the_next_field() {
		let mut first = [0xaau8; 4];
		let mut second = [0xaau8; 4];
		let mut s = TextSpill::new(b"abcdef");
		s.field(&mut first).field(&mut second);
		assert!(s.done());
		assert_eq!(&first, b"abcd");
		assert_eq!(&second, b"ef\0\xaa");
	}

	#[test]
	fn a_short_text_stops_at_its_nul() {
		let mut first = [0xaau8; 4];
		let mut second = [0xaau8; 4];
		let mut s = TextSpill::new(b"ab\0zz");
		s.field(&mut first).field(&mut second);
		assert_eq!(&first, b"ab\0\xaa");
		assert_eq!(second, [0xaa; 4]);
	}

	#[test]
	fn a_number_takes_its_bytes() {
		let mut first = [0u8; 2];
		let mut value: i32 = -1;
		let mut s = TextSpill::new(b"abcd");
		s.field(&mut first).value(&mut value);
		assert_eq!(value.to_le_bytes(), [b'c', b'd', 0, 0xff]);
	}
}
