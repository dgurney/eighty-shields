//! Small helpers of the drawing code: numbers parsed from text, a character
//! found backwards, integer square roots, fills of words, the legacy
//! default font, and rectangles and colours made.

use civ3_base::crt::strings::read_decimal;
use civ3_base::raw::store;

use crate::drawing::DrawingFontRef;
use crate::regions::UiRect;
use crate::state::EngineState;

/// The byte at `at`, or the NUL past the text's end.
fn byte(text: &[u8], at: usize) -> u8 {
	text.get(at).copied().unwrap_or(0)
}

fn binary(text: &[u8]) -> u32 {
	let mut value = 0u32;
	let mut at = 0;
	loop {
		let ch = byte(text, at);
		if ch != b'0' && ch != b'1' {
			return value;
		}
		value = value * 2 + u32::from(ch) - u32::from(b'0');
		at += 1;
	}
}

fn hexadecimal(text: &[u8]) -> u32 {
	let mut value = 0u32;
	let mut at = 0;
	loop {
		let ch = byte(text, at);
		at += 1;
		let digit = match ch {
			b'0'..=b'9' => ch - b'0',
			b'A'..=b'F' => ch - b'A' + 10,
			b'a'..=b'f' => ch - b'a' + 10,
			_ => return value,
		};
		value = value * 16 + u32::from(digit);
	}
}

/// The binary digits of `text`'s number.
pub fn parse_binary(text: &[u8]) -> u32 {
	binary(text)
}

/// The hexadecimal digits of `text`'s number.
pub fn parse_hexadecimal(text: &[u8]) -> u32 {
	hexadecimal(text)
}

/// `text`'s number, decimal, or binary or hexadecimal by its prefix.
pub fn parse_engine_number(text: &mut [u8]) -> u32 {
	let mut at = 0;
	if byte(text, 0) == b'0' {
		at = 1;
		let prefix = byte(text, at);
		if prefix == b'B' || prefix == b'b' {
			return binary(&text[at + 1..]);
		}
		if prefix == b'X' || prefix == b'x' {
			return hexadecimal(&text[at + 1..]);
		}
		if prefix == b'D' || prefix == b'd' {
			at += 1;
		}
	}
	read_decimal(text.get(at..).unwrap_or(&[])) as u32
}

/// The two swapped; the original leaves one dword swapped with itself as it
/// is, which two borrows cannot be.
pub fn swap_dwords(first: &mut u32, second: &mut u32) {
	std::mem::swap(first, second);
}

/// The last `ch` of `text` from its `last` byte back, its first byte not
/// looked at: its offset, or none.
pub fn find_character_back(text: &[u8], last: usize, ch: u8) -> Option<usize> {
	let mut at = last;
	for _ in 0..last {
		if byte(text, at) == ch {
			return Some(at);
		}
		at -= 1;
	}
	None
}

pub fn integer_square_root(value: i32) -> u32 {
	if value <= 1 {
		return value as u32;
	}
	let mut guess = value >> 1;
	loop {
		let next = (value / guess + guess) >> 1;
		if next >= guess {
			return guess as u32;
		}
		guess = next;
	}
}

/// `count` words of `word` from `dest`'s start: an odd count's first word
/// alone, then the rest as dwords of two, of which a count read as negative
/// has none.
pub fn fill16(dest: &mut [u8], word: u16, count: u32) {
	let mut at = 0;
	if count & 1 != 0 {
		store(dest, 0, word);
		at = 2;
	}
	let pair = u32::from(word) | u32::from(word) << 16;
	let pairs = (count as i32) / 2;
	for _ in 0..pairs {
		store(dest, at, pair);
		at += 4;
	}
}

/// The legacy default font (`EngineState::legacy_font_default`) set.
pub fn font_set_default(es: &mut EngineState, font: Option<DrawingFontRef>) {
	es.legacy_font_default = font;
}

/// `rect` made (x, y, x + width, y + height) (0x0048bdc0); the original
/// returns it.
pub fn rect_set(rect: &mut UiRect, x: u32, y: u32, width: u32, height: u32) {
	rect.left = x as i32;
	rect.top = y as i32;
	rect.right = (x + width) as i32;
	rect.bottom = (y + height) as i32;
}

/// 8-bit channels packed into a pixel of the screen's format with bit 31
/// set (0x0048d180). The original asks jgl's IsRGB565 (slot 0xb4), which
/// answers 0, and packs RGB565's otherwise: the pixel is RGB555's.
pub fn color_from_rgb(red: u32, green: u32, blue: u32) -> u32 {
	let b = (blue & 0xff) >> 3;
	0x8000_0000 | (red & 0xf8) << 7 | (green & 0xf8) << 2 | b
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn numbers() {
		assert_eq!(parse_binary(b"1011x"), 11);
		assert_eq!(parse_hexadecimal(b"fF0g"), 0xff0);
		assert_eq!(parse_engine_number(&mut b"0b101".to_vec()), 5);
		assert_eq!(parse_engine_number(&mut b"0X1f".to_vec()), 0x1f);
		assert_eq!(parse_engine_number(&mut b"0d42".to_vec()), 42);
		assert_eq!(parse_engine_number(&mut b"-7".to_vec()), -7i32 as u32);
		assert_eq!(parse_engine_number(&mut b"0".to_vec()), 0);
		assert_eq!(parse_engine_number(&mut b"012".to_vec()), 12);
		assert_eq!(parse_engine_number(&mut b"  77".to_vec()), 77);
	}

	#[test]
	fn character_back_skips_the_first_byte() {
		assert_eq!(find_character_back(b"a.b.c", 4, b'.'), Some(3));
		assert_eq!(find_character_back(b".abc", 3, b'.'), None);
		assert_eq!(find_character_back(b"abc", 0, b'a'), None);
	}

	#[test]
	fn roots_and_fills() {
		let roots: Vec<u32> = [-3, 0, 1, 2, 3, 4, 15, 16, 17, 1_000_000]
			.into_iter()
			.map(integer_square_root)
			.collect();
		assert_eq!(roots, [-3i32 as u32, 0, 1, 1, 1, 2, 3, 4, 4, 1000]);
		let mut bytes = [0u8; 8];
		fill16(&mut bytes, 0x1234, 3);
		assert_eq!(bytes, [0x34, 0x12, 0x34, 0x12, 0x34, 0x12, 0, 0]);
		assert_eq!(color_from_rgb(0xff, 0x80, 0x08), 0x8000_7e01);
		assert_eq!(color_from_rgb(1, 2, 3), 0x8000_0000);
	}
}
