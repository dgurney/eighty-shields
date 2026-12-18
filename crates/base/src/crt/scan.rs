//! MSVC 6 scanf's primitives (_input, 0x00650627), as the game's fscanf and
//! sscanf calls use them: whitespace, literal bytes, `%d` that wraps in 32
//! bits, and `%s`. A source gives a byte or None at its end, and takes back
//! a byte it gave.

use super::strings::is_space;

pub trait Source {
	fn get(&mut self) -> Option<u8>;
	fn unget(&mut self, byte: u8);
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
	fn get(&mut self) -> Option<u8> {
		let byte = self.text.get(self.at).copied().filter(|&b| b != 0)?;
		self.at += 1;
		Some(byte)
	}
	fn unget(&mut self, _: u8) {
		self.at -= 1;
	}
}

/// _un_inc: what was read taken back, which is nothing at the end.
fn take_back(s: &mut impl Source, ch: Option<u8>) {
	if let Some(byte) = ch {
		s.unget(byte);
	}
}

fn is_space_byte(ch: Option<u8>) -> bool {
	ch.is_some_and(|byte| is_space(i32::from(byte)))
}

/// _whiteout (0x006510b4): the first byte that is not whitespace.
fn skip_space(s: &mut impl Source) -> Option<u8> {
	loop {
		let ch = s.get();
		if !is_space_byte(ch) {
			return ch;
		}
	}
}

/// Whitespace in the format: the source's whitespace read.
pub fn white(s: &mut impl Source) {
	let ch = skip_space(s);
	take_back(s, ch);
}

/// Whitespace at the end of the format peeks and takes back one byte more
/// (_input, 0x00650f9d).
pub fn white_at_end(s: &mut impl Source) {
	white(s);
	let ch = s.get();
	take_back(s, ch);
}

/// A literal byte of the format: read if it is next, else taken back.
pub fn literal(s: &mut impl Source, want: u8) -> bool {
	let ch = s.get();
	if ch == Some(want) {
		return true;
	}
	take_back(s, ch);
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
	let negative = ch == Some(b'-');
	if matches!(ch, Some(b'-' | b'+')) {
		ch = s.get();
	}
	let mut total = 0u32;
	let mut digits = false;
	while let Some(digit) = ch.filter(u8::is_ascii_digit) {
		total = total.wrapping_mul(10).wrapping_add(u32::from(digit - b'0'));
		ch = s.get();
		digits = true;
	}
	take_back(s, ch);
	if digits {
		*out = (if negative {
			total.wrapping_neg()
		} else {
			total
		}) as i32;
	}
	Read {
		converted: digits,
		ended: ch.is_none(),
	}
}

/// `%s` without a width: the bytes up to whitespace, each to `put`.
pub fn word(s: &mut impl Source, mut put: impl FnMut(u8)) -> Read {
	let ch = skip_space(s);
	take_back(s, ch);
	let mut any = false;
	let ch = loop {
		let ch = s.get();
		match ch {
			Some(byte) if !is_space_byte(ch) => {
				put(byte);
				any = true;
			}
			_ => break ch,
		}
	};
	take_back(s, ch);
	Read {
		converted: any,
		ended: ch.is_none(),
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn conversions() {
		let mut text = Text::new(b"  -12 abc\tx 4294967297");
		let mut n = 0;
		assert_eq!(
			decimal(&mut text, &mut n),
			Read {
				converted: true,
				ended: false
			}
		);
		assert_eq!(n, -12);
		let mut word_text = Vec::new();
		assert_eq!(
			word(&mut text, |b| word_text.push(b)),
			Read {
				converted: true,
				ended: false
			}
		);
		assert_eq!(word_text, b"abc");
		white(&mut text);
		assert!(literal(&mut text, b'x'));
		assert!(!literal(&mut text, b'y'));
		assert_eq!(
			decimal(&mut text, &mut n),
			Read {
				converted: true,
				ended: true
			}
		);
		assert_eq!(n, 1);
		assert_eq!(
			decimal(&mut text, &mut n),
			Read {
				converted: false,
				ended: true
			}
		);
		assert_eq!(n, 1);

		let mut text = Text::new(b"+ 5");
		assert_eq!(
			decimal(&mut text, &mut n),
			Read {
				converted: false,
				ended: false
			}
		);
		assert_eq!(text.rest(), b" 5");
		let mut s = Text::new(b"ab \0cd");
		word(&mut s, |_| {});
		white_at_end(&mut s);
		assert_eq!(s.rest(), b"\0cd");
	}
}
