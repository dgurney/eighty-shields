//! The MSVC 6 runtime's C-locale string comparisons and number conversions.
//! C strings are byte slices: a read stops at a NUL or at the slice's end.

use crate::text::{cstr, until_nul};

/// isspace in the C locale, which unlike `u8::is_ascii_whitespace` takes
/// the vertical tab.
pub const fn is_space(ch: i32) -> bool {
	ch == b' ' as i32 || (ch >= b'\t' as i32 && ch <= b'\r' as i32)
}

// A C string's bytes with ASCII letters folded down, other bytes as they
// are. No byte folds to the NUL that ends it, so the order of two of these
// is C's order of the strings.
fn folded(s: &[u8]) -> impl Iterator<Item = u8> + '_ {
	until_nul(s).iter().map(u8::to_ascii_lowercase)
}

/// _stricmp in the C locale (0x0064ccc0): ASCII letters folded down, other
/// bytes as they are.
pub fn compare_ignoring_case(a: &[u8], b: &[u8]) -> i32 {
	folded(a).cmp(folded(b)) as i32
}

/// _strnicmp(a, b, n) == 0 in the C locale (0x0064cfc0).
pub fn starts_ignoring_case(a: &[u8], b: &[u8], n: u32) -> bool {
	folded(a).take(n as usize).eq(folded(b).take(n as usize))
}

/// _stricmp(a, b) == 0.
pub fn same_ignoring_case(a: &[u8], b: &[u8]) -> bool {
	compare_ignoring_case(a, b) == 0
}

/// _itoa(value, dst, 10): the decimal text and a NUL.
pub fn write_decimal(dst: &mut [u8], value: i32) {
	cstr::copy(dst, value.to_string().as_bytes());
}

/// MSVC atoi: spaces, a sign, digits, wrapping on 32-bit overflow rather
/// than saturating.
pub fn read_decimal(s: &[u8]) -> i32 {
	let (sign, rest) = split_sign(skip_space(s));
	let total = digits(rest).iter().fold(0u32, |total, &c| {
		total.wrapping_mul(10).wrapping_add(u32::from(c - b'0'))
	});
	(if sign == Some(b'-') {
		total.wrapping_neg()
	} else {
		total
	}) as i32
}

/// MSVC strtoul base 10 (strtoxl, 0x0064c702): saturates at 32-bit
/// ULONG_MAX whatever the sign, and negates otherwise for a '-'.
pub fn read_unsigned_decimal(s: &[u8]) -> u32 {
	let (sign, rest) = split_sign(skip_space(s));
	let Some(total) = digits(rest).iter().try_fold(0u32, |total, &c| {
		total.checked_mul(10)?.checked_add(u32::from(c - b'0'))
	}) else {
		return u32::MAX;
	};
	if sign == Some(b'-') {
		total.wrapping_neg()
	} else {
		total
	}
}

/// MSVC atof (0x0064ad85): spaces, a sign, digits with a point, and an
/// exponent after e, E, d or D; no infinities, NaNs or hex. The value is
/// the decimal text's correctly rounded double, 0 without digits.
pub fn read_float(s: &[u8]) -> f64 {
	let (sign, rest) = split_sign(skip_space(s));
	let whole = digits(rest).len();
	let (number, fraction) = match rest.get(whole) {
		Some(b'.') => {
			let fraction = digits(&rest[whole + 1..]).len();
			(&rest[..whole + 1 + fraction], fraction)
		}
		_ => (&rest[..whole], 0),
	};
	if whole + fraction == 0 {
		return 0.0;
	}
	let mut text: String = sign.iter().chain(number).map(|&c| char::from(c)).collect();
	// An exponent without digits is left unread.
	if let Some(b'e' | b'E' | b'd' | b'D') = rest.get(number.len()) {
		let (exponent_sign, after) = split_sign(&rest[number.len() + 1..]);
		let exponent = digits(after);
		if !exponent.is_empty() {
			text.push('e');
			text.extend(exponent_sign.iter().chain(exponent).map(|&c| char::from(c)));
		}
	}
	text.parse().unwrap_or(0.0)
}

// A C string's text after its leading white space.
fn skip_space(s: &[u8]) -> &[u8] {
	let s = until_nul(s);
	&s[s.iter().take_while(|&&c| is_space(i32::from(c))).count()..]
}

// The sign that `s` starts with, if it has one, and the bytes after it.
fn split_sign(s: &[u8]) -> (Option<u8>, &[u8]) {
	match s.split_first() {
		Some((&sign @ (b'-' | b'+'), rest)) => (Some(sign), rest),
		_ => (None, s),
	}
}

// The decimal digits at the start of `s`.
fn digits(s: &[u8]) -> &[u8] {
	&s[..s.iter().take_while(|c| c.is_ascii_digit()).count()]
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn comparisons() {
		assert!(is_space(i32::from(b'\x0b')) && !is_space(0) && !is_space(-1));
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
	// texts, _stricmp and _strnicmp of pairs, and sscanf's %d, %s and
	// trailing whitespace of texts (what each read, and how far).
	#[test]
	fn matches_msvc_string_helpers() {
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
