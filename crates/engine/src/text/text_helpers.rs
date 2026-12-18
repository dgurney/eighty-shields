//! The game's small helpers of texts (0x005cda00 to 0x005cdcd0), which the
//! game's screens and messages call.

use civ3_base::text::cstr;
use civ3_io::cp1252;

/// text_change_case(s, how): for 1 its first character raised (toupper of
/// it as a signed char), for 2 all of it (CharUpperA); otherwise unchanged.
/// The original returns s.
pub fn text_change_case(text: &mut [u8], how: i32) {
	match how {
		1 => text[0].make_ascii_uppercase(),
		2 => cp1252::uppercase(text),
		_ => {}
	}
}

/// text_spread inserts `gap` fill characters between adjacent letters. Its
/// callers display the string starting at text[0]. The original's backward
/// loop also wrote before the buffer after the first letter. The original
/// returns `text`, and takes the buffer's size without heeding it: a
/// spread text that does not fit its buffer is cut to it, its last
/// byte NUL, where the original's writes run past it.
pub fn text_spread(text: &mut [u8], fill: u8, gap: u32) {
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

/// The original moves each value to the end of the remaining prefix,
/// least first for descending order. It returns the maximum decremented
/// once per integer in the range, including the values it never found.
pub fn sort_by_values(
	count: i32,
	indices: &mut [u32],
	values: &mut [i32],
	descending: bool,
) -> u32 {
	if count <= 0 {
		// With no entries, the maximum stays at i32::MIN and the minimum
		// at i32::MAX. Their difference wraps to 1, so the original runs
		// passes 0 and 1, decrementing the return value from 0x8000_0000 twice.
		return 0x7fff_fffe;
	}
	// Starting sites can have scores a million apart. Skip the empty passes,
	// but keep the exact swaps within each pass: ties decide who starts where.
	let mut targets = values[..count as usize].to_vec();
	targets.sort_unstable();
	targets.dedup();
	let least = targets[0];
	let most = targets[targets.len() - 1];
	if most.wrapping_sub(least) < 0 {
		return most as u32;
	}
	if !descending {
		targets.reverse();
	}
	let mut end = count as usize;
	for target in targets {
		let mut i = 0;
		while i < end {
			if values[i] == target {
				end -= 1;
				values.swap(i, end);
				indices.swap(i, end);
			} else {
				i += 1;
			}
		}
	}
	least.wrapping_sub(1) as u32
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::fmt::Write as _;

	#[test]
	fn sparse_site_scores_keep_the_original_tie_order() {
		let mut indices = [0, 1, 2, 3, 4, 5, 6];
		let mut scores = [3, 1, 1_000_000, 3, 2, 1_000_000, 0];
		let last = sort_by_values(7, &mut indices, &mut scores, true);
		assert_eq!(indices, [5, 2, 3, 0, 4, 1, 6]);
		assert_eq!(scores, [1_000_000, 1_000_000, 3, 3, 2, 1, 0]);
		assert_eq!(last, u32::MAX);
	}

	/// Verifies text spreading, case conversion, and value-based sorting.
	#[test]
	fn text_helpers_match_expected() {
		let mut text = [0u8; 64];
		text[..3].copy_from_slice(b"civ");
		text_spread(&mut text, b'-', 2);
		assert_eq!(cstr::view(&text), b"c--i--v");
		let mut one = *b"a\0";
		text_spread(&mut one, b'-', 2);
		assert_eq!(&one, b"a\0");
		let mut cased = *b"\xe9t\xe9 abc\0";
		text_change_case(&mut cased, 1);
		assert_eq!(&cased, b"\xe9t\xe9 abc\0");
		text_change_case(&mut cased, 2);
		assert_eq!(&cased, b"\xc9T\xc9 ABC\0");
		let mut lower = *b"hello\0";
		text_change_case(&mut lower, 1);
		assert_eq!(&lower, b"Hello\0");

		let mut output = String::new();
		for descending in [false, true] {
			let mut indices = [0u32, 1, 2, 3, 4, 5, 6];
			let mut values = [3, -1, 7, 3, 0, 7, -5];
			let last = sort_by_values(7, &mut indices, &mut values, descending);
			write!(output, "sort {}: {last:#x}", u8::from(descending)).unwrap();
			for (index, value) in indices.iter().zip(values) {
				write!(output, " {index}:{value}").unwrap();
			}
			writeln!(output).unwrap();
		}
		let (mut one_index, mut one_value) = ([4u32], [9]);
		writeln!(
			output,
			"sort one: {:#x}",
			sort_by_values(1, &mut one_index, &mut one_value, false)
		)
		.unwrap();
		writeln!(
			output,
			"sort none: {:#x}",
			sort_by_values(0, &mut one_index, &mut one_value, true)
		)
		.unwrap();
		assert_eq!(
			output,
			"sort 0: 0xfffffffa 6:-5 1:-1 4:0 3:3 0:3 5:7 2:7\n\
			sort 1: 0xfffffffa 5:7 2:7 3:3 0:3 4:0 1:-1 6:-5\n\
			sort one: 0x8\nsort none: 0x7ffffffe\n"
		);
	}

	/// A spread text cut to its buffer, its last byte NUL.
	#[test]
	fn a_spread_is_cut_to_its_buffer() {
		let mut text = *b"abcdef\0\0";
		text_spread(&mut text, b'-', 2);
		assert_eq!(&text, b"a--b--c\0");
		let mut fits = *b"abc\0\0\0\0\0";
		text_spread(&mut fits, b'-', 2);
		assert_eq!(&fits, b"a--b--c\0");
	}
}
