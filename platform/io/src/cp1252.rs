//! Windows-1252, the game's ANSI code page: its conversion to and from
//! Unicode, its case mapping (CharUpperA, CharLowerA) and its bounded copy
//! (lstrcpynA).

const HIGH: [char; 32] = [
	'€', '\u{81}', '‚', 'ƒ', '„', '…', '†', '‡', 'ˆ', '‰', 'Š', '‹', 'Œ', '\u{8d}', 'Ž', '\u{8f}',
	'\u{90}', '‘', '’', '“', '”', '•', '–', '—', '˜', '™', 'š', '›', 'œ', '\u{9d}', 'ž', 'Ÿ',
];

pub fn to_unicode(byte: u8) -> char {
	match byte {
		0x80..=0x9f => HIGH[usize::from(byte - 0x80)],
		_ => char::from(byte),
	}
}

pub fn from_unicode(ch: char) -> Option<u8> {
	match ch as u32 {
		0..=0x7f | 0xa0..=0xff => Some(ch as u8),
		_ => HIGH
			.iter()
			.position(|&value| value == ch)
			.map(|i| 0x80 + i as u8),
	}
}

pub fn to_utf8(bytes: &[u8]) -> String {
	bytes.iter().copied().map(to_unicode).collect()
}

pub fn from_utf8(bytes: &[u8]) -> Vec<u8> {
	let mut out = Vec::with_capacity(bytes.len());
	for chunk in bytes.utf8_chunks() {
		out.extend(
			chunk
				.valid()
				.chars()
				.map(|ch| from_unicode(ch).unwrap_or(b'?')),
		);
		// SDL_StepUTF8 consumed one byte per invalid sequence.
		out.extend(std::iter::repeat_n(b'?', chunk.invalid().len()));
	}
	out
}

pub fn upper(byte: u8) -> u8 {
	match byte {
		b'a'..=b'z' | 0xe0..=0xf6 | 0xf8..=0xfe => byte - 32,
		0x9a | 0x9c | 0x9e => byte - 16,
		0xff => 0x9f,
		_ => byte,
	}
}

pub fn lower(byte: u8) -> u8 {
	match byte {
		b'A'..=b'Z' | 0xc0..=0xd6 | 0xd8..=0xde => byte + 32,
		0x8a | 0x8c | 0x8e => byte + 16,
		0x9f => 0xff,
		_ => byte,
	}
}

pub fn lowercase(bytes: &[u8]) -> Vec<u8> {
	bytes.iter().copied().map(lower).collect()
}

// CharUpperA in place, to the first NUL.
pub fn uppercase(text: &mut [u8]) {
	for byte in text.iter_mut().take_while(|byte| **byte != 0) {
		*byte = upper(*byte);
	}
}

// lstrcpynA: at most `destination.len()` - 1 bytes of `source` (to its first
// NUL or its end), then a NUL; nothing for an empty destination.
pub fn copy_bounded(destination: &mut [u8], source: &[u8]) {
	let Some(room) = destination.len().checked_sub(1) else {
		return;
	};
	let text = source.split(|&byte| byte == 0).next().unwrap_or_default();
	let count = text.len().min(room);
	destination[..count].copy_from_slice(&text[..count]);
	destination[count] = 0;
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn all_bytes_round_trip() {
		let all: Vec<_> = (0..=255).collect();
		assert_eq!(from_utf8(to_utf8(&all).as_bytes()), all);
		assert_eq!(from_utf8(b"\xe2\x82Z\0"), b"??Z\0");
		assert_eq!(from_utf8("€ŠŸ🐈".as_bytes()), b"\x80\x8a\x9f?");
		for byte in [0x81, 0x8d, 0x8f, 0x90, 0x9d] {
			assert_eq!(to_unicode(byte), char::from(byte));
		}
	}

	#[test]
	fn bounded_copies_stop_at_the_capacity_or_the_nul() {
		let mut out = [0xaa; 5];
		copy_bounded(&mut out, b"abcdef");
		assert_eq!(&out, b"abcd\0");
		copy_bounded(&mut out, b"x\0yz");
		assert_eq!(&out, b"x\0cd\0");
		copy_bounded(&mut [], b"x");
		let mut text = *b"caf\xe9\0x";
		uppercase(&mut text);
		assert_eq!(&text, b"CAF\xc9\0x");
	}

	#[test]
	fn windows_case_pairs() {
		for (lo, hi) in [
			(b'a', b'A'),
			(0xe0, 0xc0),
			(0xfe, 0xde),
			(0x9a, 0x8a),
			(0x9c, 0x8c),
			(0x9e, 0x8e),
			(0xff, 0x9f),
		] {
			assert_eq!(upper(lo), hi);
			assert_eq!(lower(hi), lo);
		}
		for byte in [0xb5, 0xd7, 0xdf, 0xf7] {
			assert_eq!(upper(byte), byte);
			assert_eq!(lower(byte), byte);
		}
	}
}
