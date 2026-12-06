//! Text as the game keeps it: NUL-terminated CP1252 bytes in fixed-size
//! fields, and C strings in buffers whose size only their caller knows.
//!
//! A `const char*` the game passes is a byte slice without its NUL; every
//! function here that reads one stops at the slice's end or at its first
//! NUL, whichever comes first, as a C string ends at its NUL.

use std::fmt;
use std::ops::{Index, IndexMut};

use civ3_core::log::fatal;

/// The bytes of `s` before its first NUL, or all of them.
pub fn until_nul(s: &[u8]) -> &[u8] {
	match s.iter().position(|&b| b == 0) {
		Some(end) => &s[..end],
		None => s,
	}
}

/// A `char[N]` field. The copies reproduce the C calls the original makes;
/// a source that does not fit ends the game instead of writing past the
/// field, so a site whose original really overruns writes the spill itself.
#[derive(Clone, Copy, PartialEq, Eq, Hash)]
pub struct FixedString<const N: usize> {
	pub chars: [u8; N],
}

impl<const N: usize> Default for FixedString<N> {
	fn default() -> Self {
		Self { chars: [0; N] }
	}
}

impl<const N: usize> FixedString<N> {
	pub const CAPACITY: usize = N;

	/// All zero, as the zeroed heap and frames leave a field.
	pub const fn new() -> Self {
		Self { chars: [0; N] }
	}

	/// The field holding `s` (`assign`).
	pub fn from_text(s: &[u8]) -> Self {
		let mut text = Self::new();
		text.assign(s);
		text
	}

	pub fn data(&self) -> &[u8; N] {
		&self.chars
	}
	pub fn data_mut(&mut self) -> &mut [u8; N] {
		&mut self.chars
	}

	/// To the first NUL, or the whole field when it has none.
	pub fn view(&self) -> &[u8] {
		until_nul(&self.chars)
	}
	pub fn size(&self) -> usize {
		self.view().len()
	}
	pub fn is_empty(&self) -> bool {
		self.chars[0] == 0
	}

	/// strcpy: the text to its first NUL, and a NUL.
	pub fn assign(&mut self, s: &[u8]) {
		self.place(0, s);
	}
	/// strcat.
	pub fn append(&mut self, s: &[u8]) {
		self.place(self.size(), s);
	}
	/// strcpy and strcat cut to the field: as much of the text as fits before
	/// the last byte, and a NUL. For the copies where the original's runs
	/// past the field only on hand-edited input, and the rewrite keeps the
	/// start of the text instead of ending the game.
	pub fn assign_truncated(&mut self, s: &[u8]) {
		self.place_truncated(0, s);
	}
	pub fn append_truncated(&mut self, s: &[u8]) {
		self.place_truncated(self.size(), s);
	}
	/// strncpy: at most n bytes, the rest of the n NUL; no NUL when s fills
	/// them.
	pub fn assign_n(&mut self, s: &[u8], n: usize) {
		Self::fits(n);
		let s = until_nul(s);
		let s = &s[..s.len().min(n)];
		self.chars[..s.len()].copy_from_slice(s);
		self.chars[s.len()..n].fill(0);
	}
	/// strncpy(field, s, N - 1) and a NUL in the last byte: the text cut to
	/// the field, the rest of it NUL.
	pub fn assign_padded(&mut self, s: &[u8]) {
		self.assign_n(s, N - 1);
		self.chars[N - 1] = 0;
	}
	/// lstrcpynA: at most n - 1 bytes a byte at a time, then a NUL, the rest
	/// left as it was.
	pub fn assign_capped(&mut self, s: &[u8], n: usize) {
		Self::fits(n);
		if n == 0 {
			return;
		}
		let s = until_nul(s);
		let k = s.len().min(n - 1);
		self.chars[..k].copy_from_slice(&s[..k]);
		self.chars[k] = 0;
	}

	fn fits(bytes: usize) {
		if bytes > N {
			fatal(format_args!("{bytes} bytes of text for a field of {N}"));
		}
	}
	fn place(&mut self, at: usize, s: &[u8]) {
		let s = until_nul(s);
		Self::fits(at + s.len() + 1);
		self.chars[at..at + s.len()].copy_from_slice(s);
		self.chars[at + s.len()] = 0;
	}
	fn place_truncated(&mut self, at: usize, s: &[u8]) {
		let at = at.min(N - 1);
		let s = until_nul(s);
		let s = &s[..s.len().min(N - 1 - at)];
		self.chars[at..at + s.len()].copy_from_slice(s);
		self.chars[at + s.len()] = 0;
	}
}

impl<const N: usize> Index<usize> for FixedString<N> {
	type Output = u8;
	fn index(&self, i: usize) -> &u8 {
		&self.chars[i]
	}
}
impl<const N: usize> IndexMut<usize> for FixedString<N> {
	fn index_mut(&mut self, i: usize) -> &mut u8 {
		&mut self.chars[i]
	}
}

impl<const N: usize> PartialEq<[u8]> for FixedString<N> {
	fn eq(&self, other: &[u8]) -> bool {
		self.view() == other
	}
}
impl<const N: usize, const M: usize> PartialEq<[u8; M]> for FixedString<N> {
	fn eq(&self, other: &[u8; M]) -> bool {
		self.view() == other
	}
}
impl<const N: usize> PartialEq<&[u8]> for FixedString<N> {
	fn eq(&self, other: &&[u8]) -> bool {
		self.view() == *other
	}
}

impl<const N: usize> fmt::Debug for FixedString<N> {
	fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
		write!(f, "\"{}\"", self.view().escape_ascii())
	}
}

/// A C string read on past a field without a NUL: the field's bytes, then
/// each named member after it in the original's layout, up to the first zero
/// byte.
#[derive(Clone, Debug, Default)]
pub struct TextRead {
	text: Vec<u8>,
	done: bool,
}

impl TextRead {
	pub fn new() -> Self {
		Self::default()
	}
	pub fn from_text<const N: usize>(&mut self, field: &FixedString<N>) -> &mut Self {
		self.from_bytes(&field.chars)
	}
	/// A number's bytes as the read reaches them, up to the first zero byte.
	pub fn from_value<T: crate::raw::Raw>(&mut self, field: T) -> &mut Self {
		let mut bytes = [0; 8];
		field.store_le(&mut bytes[..T::SIZE]);
		self.from_bytes(&bytes[..T::SIZE])
	}
	/// Bytes of memory as the read reaches them.
	pub fn from_bytes(&mut self, at: &[u8]) -> &mut Self {
		if self.done {
			return self;
		}
		let text = until_nul(at);
		self.text.extend_from_slice(text);
		if text.len() < at.len() {
			self.done = true;
		}
		self
	}
	pub fn done(&self) -> bool {
		self.done
	}
	pub fn text(&self) -> &[u8] {
		&self.text
	}
	pub fn take(self) -> Vec<u8> {
		self.text
	}
}

/// C strings in buffers of a size the callee is not told, as the original
/// passes them. A Rust slice knows its size, so a copy past the buffer ends
/// the game here instead of writing past it.
pub mod cstr {
	use super::until_nul;
	use civ3_core::log::fatal;

	/// The text at the start of a buffer: to its first NUL.
	pub fn view(s: &[u8]) -> &[u8] {
		until_nul(s)
	}

	/// strlen.
	pub fn len(s: &[u8]) -> usize {
		until_nul(s).len()
	}

	fn fits(buffer: usize, bytes: usize) {
		if bytes > buffer {
			fatal(format_args!(
				"{bytes} bytes of text for a buffer of {buffer}"
			));
		}
	}

	/// strcpy into `dst`.
	pub fn copy(dst: &mut [u8], s: &[u8]) {
		let s = until_nul(s);
		fits(dst.len(), s.len() + 1);
		dst[..s.len()].copy_from_slice(s);
		dst[s.len()] = 0;
	}

	/// strcat.
	pub fn append(dst: &mut [u8], s: &[u8]) {
		let at = len(dst);
		copy(&mut dst[at..], s);
	}

	/// strcpy from `src` to `dst` within one buffer, with memmove, so that a
	/// source inside the destination copies as the original's did.
	pub fn copy_within(buffer: &mut [u8], dst: usize, src: usize) {
		let n = len(&buffer[src..]);
		fits(buffer.len() - dst.min(buffer.len()), n + 1);
		buffer.copy_within(src..src + n, dst);
		buffer[dst + n] = 0;
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::testing::fatal_test;

	#[test]
	fn copies_follow_the_c_calls() {
		let mut s = FixedString::<8>::new();
		s.assign(b"abc\0def");
		assert_eq!(s.view(), b"abc");
		assert_eq!(&s.chars, b"abc\0\0\0\0\0");
		s.append(b"de");
		assert_eq!(s.view(), b"abcde");
		assert_eq!(s.size(), 5);
		s.assign_truncated(b"0123456789");
		assert_eq!(&s.chars, b"0123456\0");
		s.assign(b"ab");
		s.append_truncated(b"0123456789");
		assert_eq!(&s.chars, b"ab01234\0");

		let mut s = FixedString::<8> {
			chars: *b"xxxxxxxx",
		};
		s.assign_n(b"ab", 4);
		assert_eq!(&s.chars, b"ab\0\0xxxx");
		s.assign_n(b"abcdef", 4);
		assert_eq!(&s.chars, b"abcdxxxx");
		assert_eq!(s.view(), b"abcdxxxx");
		s.assign_padded(b"0123456789");
		assert_eq!(&s.chars, b"0123456\0");

		let mut s = FixedString::<8> {
			chars: *b"xxxxxxxx",
		};
		s.assign_capped(b"abcdef", 4);
		assert_eq!(&s.chars, b"abc\0xxxx");
		s.assign_capped(b"z", 8);
		assert_eq!(&s.chars, b"z\0c\0xxxx");
		s.assign_capped(b"q", 0);
		assert_eq!(&s.chars, b"z\0c\0xxxx");
		assert!(s == *b"z");
	}

	/// The C calls the copies stand for, written out on a field's bytes:
	/// strcpy through memmove (the source's length and its NUL), strcat,
	/// strncpy, and lstrcpynA a byte at a time.
	mod c {
		pub fn strcpy(dst: &mut [u8], src: &[u8]) {
			let n = super::until_nul(src).len();
			dst[..n].copy_from_slice(&src[..n]);
			dst[n] = 0;
		}
		pub fn strcat(dst: &mut [u8], src: &[u8]) {
			let at = super::until_nul(dst).len();
			strcpy(&mut dst[at..], src);
		}
		pub fn strncpy(dst: &mut [u8], src: &[u8], n: usize) {
			let src = super::until_nul(src);
			for (k, byte) in dst[..n].iter_mut().enumerate() {
				*byte = src.get(k).copied().unwrap_or(0);
			}
		}
		pub fn lstrcpyn(dst: &mut [u8], src: &[u8], n: usize) {
			if n == 0 {
				return;
			}
			let src = super::until_nul(src);
			let mut k = 0;
			while k + 1 < n && k < src.len() {
				dst[k] = src[k];
				k += 1;
			}
			dst[k] = 0;
		}
		/// strcpy within one buffer, as memmove moves it.
		pub fn strcpy_within(buffer: &mut [u8], dst: usize, src: usize) {
			let n = super::until_nul(&buffer[src..]).len();
			buffer.copy_within(src..src + n + 1, dst);
		}
	}

	/// The field and its reference filled with the letters from a.
	fn filled<const N: usize>() -> (FixedString<N>, [u8; N]) {
		let chars = std::array::from_fn(|i| b'a' + (i % 26) as u8);
		(FixedString { chars }, chars)
	}

	#[test]
	fn copies_match_the_c_calls_they_stand_for() {
		let (mut s, mut r) = filled::<8>();
		s.assign(b"abc");
		c::strcpy(&mut r, b"abc");
		assert_eq!(s.chars, r, "assign leaves the bytes after the NUL");
		assert!(s.view() == b"abc" && s.size() == 3, "view stops at the NUL");

		s.append(b"defg");
		c::strcat(&mut r, b"defg");
		assert_eq!(s.chars, r, "append fills the field to its last byte");

		let (mut s, mut r) = filled::<8>();
		s.assign(b"ab\0cd");
		c::strcpy(&mut r, b"ab");
		assert_eq!(s.chars, r, "assign stops at the source's NUL");

		let (mut s, mut r) = filled::<8>();
		s.assign_n(b"abc", 6);
		c::strncpy(&mut r, b"abc", 6);
		assert_eq!(s.chars, r, "assign_n pads with NULs to its count");

		let (mut s, mut r) = filled::<8>();
		s.assign_n(b"abcdefghij", 8);
		c::strncpy(&mut r, b"abcdefghij", 8);
		assert_eq!(s.chars, r, "assign_n truncates without a NUL");
		assert_eq!(s.view(), b"abcdefgh", "view of a full field is the field");

		let (mut s, mut r) = filled::<8>();
		s.assign_capped(b"abcdefghij", 5);
		c::lstrcpyn(&mut r, b"abcdefghij", 5);
		assert_eq!(s.chars, r, "assign_capped keeps n - 1 bytes and a NUL");

		let (mut s, mut r) = filled::<8>();
		s.assign_capped(b"ab", 8);
		c::lstrcpyn(&mut r, b"ab", 8);
		assert_eq!(s.chars, r, "assign_capped leaves the rest");

		let (mut s, r) = filled::<8>();
		s.assign_capped(b"abc", 0);
		assert_eq!(s.chars, r, "assign_capped of no bytes writes nothing");

		let (mut s, mut r) = filled::<8>();
		s.assign_truncated(b"abc");
		c::strcpy(&mut r, b"abc");
		assert_eq!(s.chars, r, "assign_truncated of a text that fits is strcpy");

		let (mut s, mut r) = filled::<8>();
		s.assign_truncated(b"abcdefghij");
		c::lstrcpyn(&mut r, b"abcdefghij", 8);
		assert_eq!(s.chars, r, "assign_truncated keeps 7 bytes and a NUL");

		let (mut s, mut r) = filled::<8>();
		s.assign(b"abcde");
		c::strcpy(&mut r, b"abcde");
		s.append_truncated(b"fghij");
		c::lstrcpyn(&mut r[5..], b"fghij", 3);
		assert_eq!(s.chars, r, "append_truncated fills to the last byte");

		let (mut s, mut r) = filled::<8>();
		s.append_truncated(b"xyz");
		r[7] = 0;
		assert_eq!(s.chars, r);
		assert_eq!(
			s.view(),
			b"abcdefg",
			"append_truncated onto a field without a NUL ends it"
		);
	}

	/// A copy within one field, which a FixedString cannot be the source of
	/// as it is written: `cstr::copy_within`, as memmove makes strcpy.
	#[test]
	fn copies_within_a_field_match_memmove() {
		// From later in the field.
		let (mut s, mut r) = filled::<8>();
		s.chars[6] = 0;
		r[6] = 0;
		cstr::copy_within(&mut s.chars, 0, 2);
		c::strcpy_within(&mut r, 0, 2);
		assert_eq!(s.chars, r, "a copy from later in the field");

		// Its own tail appended.
		let (mut s, mut r) = filled::<8>();
		s.chars[3] = 0;
		r[3] = 0;
		let end = s.size();
		cstr::copy_within(&mut s.chars, end, 1);
		c::strcpy_within(&mut r, 3, 1);
		assert_eq!(s.chars, r, "an append of its own tail");

		// Onto a later part of its source.
		let (mut wide, mut w) = filled::<16>();
		wide.chars[5] = 0;
		w[5] = 0;
		cstr::copy_within(&mut wide.chars, 3, 0);
		c::strcpy_within(&mut w, 3, 0);
		assert_eq!(wide.chars, w, "a copy onto a later part of its source");
	}

	#[test]
	fn reads_run_on_past_fields_without_a_nul() {
		let mut head = FixedString::<4>::new();
		let mut tail = FixedString::<4>::new();
		// "ABC\0" in little-endian.
		let number = 0x0043_4241i32;
		head.assign(b"hi");
		tail.assign(b"end");
		let mut read = TextRead::new();
		read.from_text(&head).from_value(number).from_text(&tail);
		assert!(
			read.done() && read.text() == b"hi",
			"a read stops at the NUL inside the first field"
		);

		head.assign_n(b"wxyz", 4);
		let mut read = TextRead::new();
		read.from_text(&head).from_value(number).from_text(&tail);
		assert!(
			read.done() && read.text() == b"wxyzABC",
			"a read runs on into a following number until its zero byte"
		);

		// "1234".
		let full_number = 0x3433_3231i32;
		tail.assign(b"pq");
		let mut read = TextRead::new();
		read.from_text(&head)
			.from_value(full_number)
			.from_text(&tail);
		assert!(
			read.done() && read.text() == b"wxyz1234pq",
			"a read runs on past a number without a zero byte into the next text"
		);

		tail.assign_n(b"PQRS", 4);
		let mut read = TextRead::new();
		read.from_text(&head)
			.from_value(full_number)
			.from_text(&tail);
		assert!(!read.done(), "a read stops at the last field named");
		assert_eq!(read.take(), b"wxyz1234PQRS");
	}

	fatal_test!(
		assign_past_the_field_is_fatal,
		"5 bytes of text for a field of 4",
		{
			let mut s = FixedString::<4>::new();
			s.assign(b"abcd");
		}
	);

	fatal_test!(
		append_past_the_field_is_fatal,
		"5 bytes of text for a field of 4",
		{
			let mut s = FixedString::<4>::from_text(b"ab");
			s.append(b"cd");
		}
	);

	fatal_test!(
		strncpy_past_the_field_is_fatal,
		"5 bytes of text for a field of 4",
		{
			let mut s = FixedString::<4>::new();
			s.assign_n(b"a", 5);
		}
	);

	fatal_test!(
		cstr_copy_past_the_buffer_is_fatal,
		"3 bytes of text for a buffer of 2",
		{
			let mut buffer = [0u8; 2];
			cstr::copy(&mut buffer, b"ab");
		}
	);

	#[test]
	fn reads_run_on_to_a_nul() {
		let mut read = TextRead::new();
		read.from_text(&FixedString::<2> { chars: *b"ab" })
			.from_value(0x0063_6463u32)
			.from_bytes(b"zz");
		assert!(read.done());
		assert_eq!(read.text(), b"abcdc");
		let mut read = TextRead::new();
		read.from_bytes(b"xy").from_value(0x41i8);
		assert!(!read.done());
		assert_eq!(read.take(), b"xyA");
	}

	#[test]
	fn c_strings_in_buffers() {
		let mut buffer = *b"hello\0world\0\0\0\0\0";
		assert_eq!(cstr::view(&buffer), b"hello");
		cstr::append(&mut buffer, b"!");
		assert_eq!(cstr::view(&buffer), b"hello!");
		cstr::copy_within(&mut buffer, 2, 0);
		assert_eq!(cstr::view(&buffer), b"hehello!");
		cstr::copy_within(&mut buffer, 0, 3);
		assert_eq!(cstr::view(&buffer), b"ello!");
	}
}
