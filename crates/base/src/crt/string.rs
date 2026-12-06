//! MSVC 6's strncpy (0x0064b2a0), whose order of reads and writes shows
//! where its source and destination overlap: the scenario loader copies a
//! path's name into a buffer that the path's own copy runs on into.

use civ3_core::log::fatal;

// A byte of the buffer, 0 past its end, where only the source's text would
// have its NUL.
fn byte(buffer: &[u8], at: usize) -> u8 {
	buffer.get(at).copied().unwrap_or(0)
}

fn dword(buffer: &[u8], at: usize) -> u32 {
	u32::from_le_bytes([
		byte(buffer, at),
		byte(buffer, at + 1),
		byte(buffer, at + 2),
		byte(buffer, at + 3),
	])
}

// The index of the first zero byte of a dword, or 4 if it has none.
fn zero_byte(x: u32) -> u32 {
	(0..4).find(|&k| x >> (8 * k) & 0xff == 0).unwrap_or(4)
}

fn put(buffer: &mut [u8], at: usize, bytes: &[u8]) {
	if at + bytes.len() > buffer.len() {
		fatal(format_args!(
			"strncpy writes past its buffer of {}",
			buffer.len()
		));
	}
	buffer[at..at + bytes.len()].copy_from_slice(bytes);
}

// `n` zero bytes from `d` as strncpy pads: dwords, aligned or not, then
// bytes.
fn pad(buffer: &mut [u8], mut d: usize, mut n: u32) {
	while n >= 4 {
		put(buffer, d, &[0; 4]);
		n -= 4;
		d += 4;
	}
	while n > 0 {
		put(buffer, d, &[0]);
		d += 1;
		n -= 1;
	}
}

/// strncpy(buffer + dst, buffer + src, n) within one buffer whose first
/// byte is at the original address `base` (its low two bits decide where
/// the dword copies start): the source a byte at a time up to a dword
/// boundary, then a dword at a time, then a byte at a time, and the rest of
/// the `n` bytes zero after its NUL, each read after the writes before it.
pub fn strncpy_within(buffer: &mut [u8], base: u32, dst: usize, src: usize, n: u32) {
	let mut n = n;
	if n == 0 {
		return;
	}
	let aligned = |at: usize| (base as usize).wrapping_add(at) & 3 == 0;
	let (mut s, mut d) = (src, dst);
	while !aligned(s) {
		let b = byte(buffer, s);
		put(buffer, d, &[b]);
		s += 1;
		d += 1;
		n -= 1;
		if n == 0 {
			return;
		}
		if b == 0 {
			while !aligned(d) {
				put(buffer, d, &[0]);
				d += 1;
				if n == 1 {
					return;
				}
				n -= 1;
			}
			return pad(buffer, d, n);
		}
	}
	while n >= 4 {
		let x = dword(buffer, s);
		let k = zero_byte(x);
		if k < 4 {
			let kept = if k == 0 {
				0
			} else {
				x & (u32::MAX >> (8 * (4 - k)))
			};
			put(buffer, d, &kept.to_le_bytes());
			return pad(buffer, d + 4, n - 4);
		}
		put(buffer, d, &x.to_le_bytes());
		n -= 4;
		s += 4;
		d += 4;
	}
	while n > 0 {
		let b = byte(buffer, s);
		s += 1;
		put(buffer, d, &[b]);
		d += 1;
		if b == 0 {
			return pad(buffer, d, n - 1);
		}
		n -= 1;
	}
}

/// strncpy between buffers that do not overlap: the text to its NUL, at
/// most `n` bytes, and the rest of the `n` bytes zero.
pub fn strncpy(dst: &mut [u8], src: &[u8], n: u32) {
	let n = n as usize;
	if n > dst.len() {
		fatal(format_args!(
			"strncpy of {n} bytes to a buffer of {}",
			dst.len()
		));
	}
	let text = crate::text::until_nul(src);
	let k = text.len().min(n);
	dst[..k].copy_from_slice(&text[..k]);
	dst[k..n].fill(0);
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn copies_between_buffers() {
		let mut dst = [b'x'; 8];
		strncpy(&mut dst, b"abc", 6);
		assert_eq!(&dst, b"abc\0\0\0xx");
		strncpy(&mut dst, b"abcdefgh", 4);
		assert_eq!(&dst, b"abcd\0\0xx");
	}

	// Reference test vectors for overlapping strncpy at each buffer alignment:
	// `string_vectors.txt` has the base's low bits, the destination, the
	// source, the count and FNV-1a 64 of the 64 bytes after.
	#[test]
	fn overlapping_copies_as_the_cpp_strncpy() {
		for line in include_str!("string_vectors.txt").lines() {
			let w: Vec<&str> = line.split(' ').collect();
			let (base, dst, src, n): (u32, usize, usize, u32) = (
				w[1].parse().unwrap(),
				w[2].parse().unwrap(),
				w[3].parse().unwrap(),
				w[4].parse().unwrap(),
			);
			let mut buffer =
				b"abcdefghij\0klmnopqrstuvwxyz0123456789ABCDEFGHIJ\0KLMNOP\0\0########".to_vec();
			strncpy_within(&mut buffer, base, dst, src, n);
			let hash = crate::hash::fnv1a64(&buffer, crate::hash::FNV_BASIS);
			assert_eq!(
				format!("{hash:016x}"),
				w[5],
				"{line}: {:?}",
				buffer.escape_ascii().to_string()
			);
		}
	}
}
