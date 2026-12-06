//! The game's small helpers of texts (0x005cda00 to 0x005cdcd0), which the
//! game's screens and messages call.

use civ3_base::crt::strings::to_upper;
use civ3_base::text::cstr;
use civ3_io::cp1252;

/// text_change_case(s, how): for 1 its first character raised (toupper of
/// it as a signed char), for 2 all of it (CharUpperA); otherwise unchanged.
/// The original returns s.
pub fn text_change_case(text: &mut [u8], how: i32) {
	match how {
		1 => {
			let first = text[0] as i8;
			text[0] = to_upper(i32::from(first) as u32) as u8;
		}
		2 => cp1252::uppercase(text),
		_ => {}
	}
}

/// text_spread inserts `gap` fill characters between adjacent letters. Its
/// callers display the string starting at text[0]. The original's backward
/// loop also wrote before the buffer after the first letter. The original
/// returns `text`, and takes the buffer's size (`unused`) without heeding
/// it: a spread text that does not fit its buffer is cut to it, its last
/// byte NUL, where the original's writes run past it.
pub fn text_spread(text: &mut [u8], unused: u32, fill: u8, gap: u32) {
	let n = cstr::len(text);
	if n < 2 {
		return;
	}
	let mut end = n + (n - 1) * gap as usize;
	if end >= text.len() {
		let mut spread = Vec::with_capacity(end);
		for (i, &letter) in text[..n].iter().enumerate() {
			if i != 0 {
				spread.extend(std::iter::repeat_n(fill, gap as usize));
			}
			spread.push(letter);
		}
		let kept = text.len() - 1;
		text[..kept].copy_from_slice(&spread[..kept]);
		text[kept] = 0;
		return;
	}
	text[end] = 0;
	for i in (1..n).rev() {
		end -= 1;
		text[end] = text[i];
		for _ in 0..gap {
			end -= 1;
			text[end] = fill;
		}
	}
}

/// sort_by_values(count, indices, values, descending): both arrays put in
/// the order of the values, in place: for each value from the greatest
/// down (with `descending`, from the least up), its entries swapped (as the
/// original's xors) to the end of the part not yet sorted, which a value's
/// span of passes walk. The original keeps the walk's index in count's
/// slot, which no caller reads: it returns the value after the last pass's.
pub fn sort_by_values(
	count: i32,
	indices: &mut [u32],
	values: &mut [i32],
	descending: bool,
) -> u32 {
	let value = |values: &[i32], i: i32| values[i as usize] as u32;
	let mut least = 0x7fff_ffffu32;
	let mut most = 0x8000_0000u32;
	for i in 0..count {
		if (value(values, i) as i32) < least as i32 {
			least = value(values, i);
		}
	}
	for i in 0..count {
		if (value(values, i) as i32) > most as i32 {
			most = value(values, i);
		}
	}
	let mut last = count - 1;
	let span = most.wrapping_sub(least) as i32;
	let mut down = most;
	let mut k = 0;
	while span >= 0 && k <= span {
		let target = if descending {
			(k as u32).wrapping_add(least)
		} else {
			down
		};
		if last >= 0 {
			let mut i = 0;
			loop {
				if value(values, i) == target {
					if i != last {
						let (a, b) = (i as usize, last as usize);
						values[a] ^= values[b];
						values[b] ^= values[a];
						values[a] ^= values[b];
						indices[a] ^= indices[b];
						indices[b] ^= indices[a];
						indices[a] ^= indices[b];
					}
					last -= 1;
				} else {
					i += 1;
				}
				if i > last {
					break;
				}
			}
		}
		k += 1;
		down = down.wrapping_sub(1);
	}
	down
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::fmt::Write as _;

	/// Verifies text spreading, case conversion, and value-based sorting.
	#[test]
	fn helpers_as_the_cpp() {
		let mut text = [0u8; 64];
		text[..3].copy_from_slice(b"civ");
		text_spread(&mut text, 0, b'-', 2);
		assert_eq!(cstr::view(&text), b"c--i--v");
		let mut one = *b"a\0";
		text_spread(&mut one, 0, b'-', 2);
		assert_eq!(&one, b"a\0");
		let mut cased = *b"\xe9t\xe9 abc\0";
		text_change_case(&mut cased, 1);
		assert_eq!(&cased, b"\xe9t\xe9 abc\0");
		text_change_case(&mut cased, 2);
		assert_eq!(&cased, b"\xc9T\xc9 ABC\0");
		let mut lower = *b"hello\0";
		text_change_case(&mut lower, 1);
		assert_eq!(&lower, b"Hello\0");

		let mut o = String::new();
		for descending in [false, true] {
			let mut indices = [0u32, 1, 2, 3, 4, 5, 6];
			let mut values = [3, -1, 7, 3, 0, 7, -5];
			let last = sort_by_values(7, &mut indices, &mut values, descending);
			write!(o, "sort {}: {last:#x}", u8::from(descending)).unwrap();
			for (index, value) in indices.iter().zip(values) {
				write!(o, " {index}:{value}").unwrap();
			}
			writeln!(o).unwrap();
		}
		let (mut one_index, mut one_value) = ([4u32], [9]);
		writeln!(
			o,
			"sort one: {:#x}",
			sort_by_values(1, &mut one_index, &mut one_value, false)
		)
		.unwrap();
		writeln!(
			o,
			"sort none: {:#x}",
			sort_by_values(0, &mut one_index, &mut one_value, true)
		)
		.unwrap();
		assert_eq!(
			o,
			"sort 0: 0xfffffffa 6:-5 1:-1 4:0 3:3 0:3 5:7 2:7\n\
			sort 1: 0xfffffffa 5:7 2:7 3:3 0:3 4:0 1:-1 6:-5\n\
			sort one: 0x8\nsort none: 0x7ffffffe\n"
		);
	}

	/// A spread text cut to its buffer, its last byte NUL.
	#[test]
	fn a_spread_is_cut_to_its_buffer() {
		let mut text = *b"abcdef\0\0";
		text_spread(&mut text, 8, b'-', 2);
		assert_eq!(&text, b"a--b--c\0");
		let mut fits = *b"abc\0\0\0\0\0";
		text_spread(&mut fits, 8, b'-', 2);
		assert_eq!(&fits, b"a--b--c\0");
	}
}
