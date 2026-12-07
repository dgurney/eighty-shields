//! MSVC 6 scanf's primitives (_input, 0x00650627), as the game's fscanf and
//! sscanf calls use them: whitespace, literal bytes, `%d` that wraps in 32
//! bits, and `%s`. A source gives a byte (0 to 255) or `END`, and takes back
//! any byte but `END`.

use super::strings::{is_decimal_digit, is_space};

pub const END: i32 = -1;

pub trait Source {
	fn get(&mut self) -> i32;
	fn unget(&mut self, byte: i32);
}

/// sscanf's source: a C string, which ends at its NUL.
pub struct Text<'a> {
	text: &'a [u8],
	at: usize,
}

impl<'a> Text<'a> {
	pub fn new(text: &'a [u8]) -> Self {
		Self { text, at: 0 }
	}
	/// The bytes not yet read.
	#[cfg(test)]
	pub(crate) fn rest(&self) -> &'a [u8] {
		&self.text[self.at..]
	}
}

impl Source for Text<'_> {
	fn get(&mut self) -> i32 {
		match self.text.get(self.at) {
			Some(&b) if b != 0 => {
				self.at += 1;
				i32::from(b)
			}
			_ => END,
		}
	}
	fn unget(&mut self, ch: i32) {
		if ch != END {
			self.at -= 1;
		}
	}
}

/// _whiteout (0x006510b4): the first byte that is not whitespace.
fn skip_space(s: &mut impl Source) -> i32 {
	loop {
		let ch = s.get();
		if !is_space(ch) {
			return ch;
		}
	}
}

/// Whitespace in the format: the source's whitespace read.
pub fn white(s: &mut impl Source) {
	let ch = skip_space(s);
	s.unget(ch);
}

/// Whitespace at the end of the format peeks and takes back one byte more
/// (_input, 0x00650f9d).
pub fn white_at_end(s: &mut impl Source) {
	white(s);
	let ch = s.get();
	s.unget(ch);
}

/// A literal byte of the format: read if it is next, else taken back.
pub fn literal(s: &mut impl Source, want: u8) -> bool {
	let ch = s.get();
	if ch == i32::from(want) {
		return true;
	}
	s.unget(ch);
	false
}

/// A conversion's result; once `ended`, _input converts nothing more
/// (0x00650fdb).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Read {
	pub converted: bool,
	pub ended: bool,
}

/// `%d` without a width: wraps in 32 bits (0x00650d6f); a sign with no
/// digits stays read, and `out` keeps its value.
pub fn decimal(s: &mut impl Source, out: &mut i32) -> Read {
	let mut ch = skip_space(s);
	let negative = ch == i32::from(b'-');
	if ch == i32::from(b'-') || ch == i32::from(b'+') {
		ch = s.get();
	}
	let mut total = 0u32;
	let mut digits = false;
	while is_decimal_digit(ch) {
		total = total
			.wrapping_mul(10)
			.wrapping_add((ch - i32::from(b'0')) as u32);
		ch = s.get();
		digits = true;
	}
	s.unget(ch);
	if digits {
		*out = (if negative {
			total.wrapping_neg()
		} else {
			total
		}) as i32;
	}
	Read {
		converted: digits,
		ended: ch == END,
	}
}

/// `%s` without a width: the bytes up to whitespace, each to `put`.
pub fn word(s: &mut impl Source, mut put: impl FnMut(u8)) -> Read {
	let ch = skip_space(s);
	s.unget(ch);
	let mut any = false;
	let mut ch;
	loop {
		ch = s.get();
		if ch == END || is_space(ch) {
			break;
		}
		put(ch as u8);
		any = true;
	}
	s.unget(ch);
	Read {
		converted: any,
		ended: ch == END,
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn conversions() {
		let mut s = Text::new(b"  -12 abc\tx 4294967297");
		let mut n = 0;
		assert_eq!(
			decimal(&mut s, &mut n),
			Read {
				converted: true,
				ended: false
			}
		);
		assert_eq!(n, -12);
		let mut word_text = Vec::new();
		assert_eq!(
			word(&mut s, |b| word_text.push(b)),
			Read {
				converted: true,
				ended: false
			}
		);
		assert_eq!(word_text, b"abc");
		white(&mut s);
		assert!(literal(&mut s, b'x'));
		assert!(!literal(&mut s, b'y'));
		assert_eq!(
			decimal(&mut s, &mut n),
			Read {
				converted: true,
				ended: true
			}
		);
		assert_eq!(n, 1);
		assert_eq!(
			decimal(&mut s, &mut n),
			Read {
				converted: false,
				ended: true
			}
		);
		assert_eq!(n, 1);

		let mut s = Text::new(b"+ 5");
		assert_eq!(
			decimal(&mut s, &mut n),
			Read {
				converted: false,
				ended: false
			}
		);
		assert_eq!(s.rest(), b" 5");
		let mut s = Text::new(b"ab \0cd");
		let mut word_text = Vec::new();
		word(&mut s, |b| word_text.push(b));
		white_at_end(&mut s);
		assert_eq!(s.rest(), b"\0cd");
	}
}
