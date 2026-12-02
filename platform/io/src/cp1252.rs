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
