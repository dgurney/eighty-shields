//! The MSVC 6 runtime's C-locale character classes and number conversions.
//! C strings are byte slices: a read stops at a NUL or at the slice's end.

use crate::text::{cstr, until_nul};

pub const fn is_space(ch: i32) -> bool {
	ch == b' ' as i32 || (ch >= b'\t' as i32 && ch <= b'\r' as i32)
}
pub const fn is_decimal_digit(ch: i32) -> bool {
	ch >= b'0' as i32 && ch <= b'9' as i32
}
pub const fn lower_ascii(ch: u8) -> u8 {
	ch.to_ascii_lowercase()
}

// The byte at k of a C string: 0 at and past its end.
fn at(s: &[u8], k: usize) -> u8 {
	s.get(k).copied().unwrap_or(0)
}

crate::literal!(
	/// MSVC 6's _ctype table (0x0073a958): the C locale's class bits of EOF
	/// and each byte.
	pub _ctype: [u16; 257] = [
		0x0000, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0028, 0x0028,
		0x0028, 0x0028, 0x0028, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020,
		0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0020, 0x0048, 0x0010, 0x0010,
		0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010,
		0x0010, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0084, 0x0010,
		0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0010, 0x0081, 0x0081, 0x0081, 0x0081, 0x0081, 0x0081,
		0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001,
		0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0001, 0x0010, 0x0010, 0x0010, 0x0010,
		0x0010, 0x0010, 0x0082, 0x0082, 0x0082, 0x0082, 0x0082, 0x0082, 0x0002, 0x0002, 0x0002, 0x0002,
		0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002, 0x0002,
		0x0002, 0x0002, 0x0002, 0x0002, 0x0010, 0x0010, 0x0010, 0x0010, 0x0020, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
		0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
	]
);

/// For signed text bytes -128 through -1, bit i is the predicate on the
/// little-endian word at 0x0073a85a + 2*i: the game passes signed chars to
/// isdigit (0x0064ba04) and isprint (0x0064ba81), so bytes from 0x80 read
/// the static data before _ctype (0x0073a85a..0x0073a957).
const fn negative_byte_class(ch: i8, first: u64, second: u64) -> bool {
	let index = (ch as i32 + 128) as u32;
	((if index < 64 { first } else { second }) >> (index % 64)) & 1 != 0
}

/// isdigit of a signed char.
pub const fn is_digit(ch: i8) -> bool {
	if ch < 0 {
		negative_byte_class(ch, 0x5aad_0c41_7d6f_b420, 0x0018_09ba_907e_2005)
	} else {
		is_decimal_digit(ch as i32)
	}
}

/// isprint of a signed char.
pub const fn is_print(ch: i8) -> bool {
	if ch < 0 {
		negative_byte_class(ch, 0xfeff_fffb_ff7f_befb, 0x7838_09ff_987e_a06f)
	} else {
		ch >= b' ' as i8 && ch <= b'~' as i8
	}
}

/// _stricmp in the C locale (0x0064ccc0): ASCII letters folded down, other
/// bytes as they are.
pub fn compare_ignoring_case(a: &[u8], b: &[u8]) -> i32 {
	let mut k = 0;
	loop {
		let (x, y) = (lower_ascii(at(a, k)), lower_ascii(at(b, k)));
		if x != y {
			return if x < y { -1 } else { 1 };
		}
		if x == 0 {
			return 0;
		}
		k += 1;
	}
}

/// _strnicmp(a, b, n) == 0 in the C locale (0x0064cfc0).
pub fn starts_ignoring_case(a: &[u8], b: &[u8], n: u32) -> bool {
	for k in 0..n as usize {
		let (x, y) = (at(a, k), at(b, k));
		if lower_ascii(x) != lower_ascii(y) {
			return false;
		}
		if x == 0 {
			return true;
		}
	}
	true
}

/// _stricmp(a, b) == 0.
pub fn same_ignoring_case(a: &[u8], b: &[u8]) -> bool {
	compare_ignoring_case(a, b) == 0
}

/// toupper in the C locale: ASCII letters, and any other value as it is.
pub fn to_upper(ch: u32) -> u32 {
	if (u32::from(b'a')..=u32::from(b'z')).contains(&ch) {
		ch - 0x20
	} else {
		ch
	}
}

/// tolower in the C locale.
pub fn to_lower(ch: u32) -> u32 {
	if (u32::from(b'A')..=u32::from(b'Z')).contains(&ch) {
		ch + 0x20
	} else {
		ch
	}
}

/// _strupr in the C locale, to the text's NUL.
pub fn upper_case(s: &mut [u8]) {
	for ch in s.iter_mut().take_while(|ch| **ch != 0) {
		*ch = ch.to_ascii_uppercase();
	}
}

/// _itoa(value, dst, 10): the decimal text and a NUL.
pub fn write_decimal(dst: &mut [u8], value: i32) {
	cstr::copy(dst, value.to_string().as_bytes());
}

/// _ultoa(value, dst, 10).
pub fn write_unsigned_decimal(dst: &mut [u8], value: u32) {
	cstr::copy(dst, value.to_string().as_bytes());
}

/// MSVC atoi: spaces, a sign, digits, wrapping on 32-bit overflow rather
/// than saturating.
pub fn read_decimal(s: &[u8]) -> i32 {
	let s = until_nul(s);
	let mut k = 0;
	while k < s.len() && is_space(i32::from(s[k])) {
		k += 1;
	}
	let sign = at(s, k);
	if sign == b'-' || sign == b'+' {
		k += 1;
	}
	let mut total = 0u32;
	while k < s.len() && s[k].is_ascii_digit() {
		total = total.wrapping_mul(10).wrapping_add(u32::from(s[k] - b'0'));
		k += 1;
	}
	(if sign == b'-' {
		total.wrapping_neg()
	} else {
		total
	}) as i32
}

/// MSVC strtoul base 10 (strtoxl, 0x0064c702): saturates at 32-bit
/// ULONG_MAX whatever the sign, and negates otherwise for a '-'.
pub fn read_unsigned_decimal(s: &[u8]) -> u32 {
	let s = until_nul(s);
	let mut k = 0;
	while k < s.len() && is_space(i32::from(s[k])) {
		k += 1;
	}
	let sign = at(s, k);
	if sign == b'-' || sign == b'+' {
		k += 1;
	}
	let mut total = 0u32;
	let mut overflow = false;
	while k < s.len() && s[k].is_ascii_digit() {
		let digit = u32::from(s[k] - b'0');
		if total < u32::MAX / 10 || (total == u32::MAX / 10 && digit <= u32::MAX % 10) {
			total = total * 10 + digit;
		} else {
			overflow = true;
		}
		k += 1;
	}
	if overflow {
		return u32::MAX;
	}
	if sign == b'-' {
		total.wrapping_neg()
	} else {
		total
	}
}

/// MSVC atof (0x0064ad85): spaces, a sign, digits with a point, and an
/// exponent after e, E, d or D; no infinities, NaNs or hex. The value is
/// the decimal text's correctly rounded double, 0 without digits.
pub fn read_float(s: &[u8]) -> f64 {
	let s = until_nul(s);
	let mut k = 0;
	while k < s.len() && is_space(i32::from(s[k])) {
		k += 1;
	}
	let mut text = String::new();
	if matches!(at(s, k), b'+' | b'-') {
		text.push(char::from(s[k]));
		k += 1;
	}
	let mut digits = false;
	while at(s, k).is_ascii_digit() {
		text.push(char::from(s[k]));
		k += 1;
		digits = true;
	}
	if at(s, k) == b'.' {
		text.push('.');
		k += 1;
		while at(s, k).is_ascii_digit() {
			text.push(char::from(s[k]));
			k += 1;
			digits = true;
		}
	}
	if !digits {
		return 0.0;
	}
	if matches!(at(s, k), b'e' | b'E' | b'd' | b'D') {
		let mut q = k + 1;
		let mut exponent = String::from("e");
		if matches!(at(s, q), b'+' | b'-') {
			exponent.push(char::from(s[q]));
			q += 1;
		}
		if at(s, q).is_ascii_digit() {
			while at(s, q).is_ascii_digit() {
				exponent.push(char::from(s[q]));
				q += 1;
			}
			text.push_str(&exponent);
		}
	}
	text.parse().unwrap_or(0.0)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn classes() {
		assert!(is_space(i32::from(b'\x0b')) && !is_space(0) && !is_space(-1));
		assert!(is_digit(b'7' as i8) && !is_digit(b'a' as i8));
		assert!(is_print(b' ' as i8) && !is_print(0x7f));
		assert_eq!(_ctype.get()[1 + b'A' as usize], 0x81);
		assert_eq!(_ctype.address, crate::symbols::globals::_ctype);
		// The bytes from 0x80 as the reads before the table see them.
		let digits: Vec<i8> = (-128..0).filter(|&ch| is_digit(ch)).collect();
		assert_eq!(
			digits.len(),
			0x5aad_0c41_7d6f_b420u64.count_ones() as usize
				+ 0x0018_09ba_907e_2005u64.count_ones() as usize
		);
	}

	#[test]
	fn comparisons() {
		assert_eq!(compare_ignoring_case(b"Rome", b"rOME"), 0);
		assert_eq!(compare_ignoring_case(b"abc", b"abd"), -1);
		assert_eq!(compare_ignoring_case(b"b\0x", b"a"), 1);
		assert_eq!(compare_ignoring_case(b"ab", b"abc"), -1);
		// Bytes from 0x80 are not folded.
		assert_eq!(compare_ignoring_case(b"\xc9", b"\xe9"), -1);
		assert!(same_ignoring_case(b"X", b"x"));
		assert!(starts_ignoring_case(b"CIV3x", b"civ3y", 4));
		assert!(!starts_ignoring_case(b"CIV3x", b"civ3y", 5));
		assert!(starts_ignoring_case(b"ab", b"AB", 9));
		let mut s = *b"abc\xe9\0de";
		upper_case(&mut s);
		assert_eq!(&s, b"ABC\xe9\0de");
		assert_eq!(
			(
				to_upper(u32::from(b'q')),
				to_lower(0x1c9),
				to_lower(u32::from(b'Q'))
			),
			(u32::from(b'Q'), 0x1c9, u32::from(b'q'))
		);
	}

	#[test]
	fn numbers() {
		assert_eq!(read_decimal(b"  -42x"), -42);
		assert_eq!(read_decimal(b"4294967297"), 1);
		assert_eq!(read_decimal(b"+"), 0);
		assert_eq!(read_unsigned_decimal(b"\t-5"), 5u32.wrapping_neg());
		assert_eq!(read_unsigned_decimal(b"4294967295"), u32::MAX);
		assert_eq!(read_unsigned_decimal(b"-4294967296"), u32::MAX);
		assert_eq!(read_float(b" -1.5e2junk"), -150.0);
		assert_eq!(read_float(b"2.5D1"), 25.0);
		assert_eq!(read_float(b"3.e"), 3.0);
		assert_eq!(read_float(b".25"), 0.25);
		assert_eq!(read_float(b"inf"), 0.0);
		assert_eq!(read_float(b"1e999"), f64::INFINITY);
		assert_eq!(read_float(b"0.1"), 0.1);
		let mut buffer = [0xffu8; 12];
		write_decimal(&mut buffer, i32::MIN);
		assert_eq!(cstr::view(&buffer), b"-2147483648");
		write_unsigned_decimal(&mut buffer, u32::MAX);
		assert_eq!(cstr::view(&buffer), b"4294967295");
	}

	fn unescape(s: &str) -> Vec<u8> {
		if s == "!" {
			return Vec::new();
		}
		let b = s.as_bytes();
		let mut out = Vec::new();
		let mut i = 0;
		while i < b.len() {
			if b[i] == b'\\' && b[i + 1] == b'x' {
				out.push(u8::from_str_radix(&s[i + 2..i + 4], 16).unwrap());
				i += 4;
			} else if b[i] == b'\\' {
				out.push(b[i + 1]);
				i += 2;
			} else {
				out.push(b[i]);
				i += 1;
			}
		}
		out
	}

	// Reference test vectors for string and scan functions:
	// `strings_vectors.txt` has atoi, strtoul and atof (the double's bits) of
	// texts, isdigit and isprint of each signed char, _stricmp and _strnicmp
	// of pairs, and sscanf's %d, %s and trailing whitespace of texts (what
	// each read, and how far).
	#[test]
	fn as_the_cpp_runtime() {
		for line in include_str!("strings_vectors.txt").lines() {
			let w: Vec<&str> = line.split(' ').collect();
			match w[0] {
				"N" => {
					let text = unescape(w[1]);
					let got = format!(
						"N {} {} {} {:016x}",
						w[1],
						read_decimal(&text),
						read_unsigned_decimal(&text),
						read_float(&text).to_bits()
					);
					assert_eq!(got, line);
				}
				"C" => {
					let got: Vec<String> = (-128..128)
						.map(|c| {
							format!(
								"{}{}",
								u8::from(is_digit(c as i8)),
								u8::from(is_print(c as i8))
							)
						})
						.collect();
					assert_eq!(got, w[1..]);
				}
				"I" => {
					let (a, b) = (unescape(w[1]), unescape(w[2]));
					let got = format!(
						"I {} {} {} {} {}",
						w[1],
						w[2],
						compare_ignoring_case(&a, &b),
						u8::from(starts_ignoring_case(&a, &b, 2)),
						u8::from(starts_ignoring_case(&a, &b, 4))
					);
					assert_eq!(got, line);
				}
				_ => {
					use super::super::scan;
					let text = unescape(w[1]);
					let mut s = scan::Text::new(&text);
					let mut out = -777;
					let d = scan::decimal(&mut s, &mut out);
					let mut word = Vec::new();
					let r = scan::word(&mut s, |b| word.push(b));
					scan::white_at_end(&mut s);
					let word = if word.is_empty() {
						"!".to_string()
					} else {
						String::from_utf8(word).unwrap()
					};
					let got = format!(
						"S {} {} {} {out} {word} {} {} {}",
						w[1],
						u8::from(d.converted),
						u8::from(d.ended),
						u8::from(r.converted),
						u8::from(r.ended),
						text.len() - s.rest().len()
					);
					assert_eq!(got, line);
				}
			}
		}
	}
}
