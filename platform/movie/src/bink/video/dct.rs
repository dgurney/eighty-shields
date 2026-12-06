// The transform blocks' coefficients, the residues added to motion, and the
// integer inverse DCT.
use std::num::Wrapping;

use super::super::bits::BitReader;
use super::super::tables::SCAN;
use super::super::{Error, Result};

// Modes of a work-list entry; `DEAD` entries are skipped.
const GROUP: u8 = 0;
const SPLIT: u8 = 1;
const LAST_GROUP: u8 = 2;
const SINGLE: u8 = 3;
const DEAD: u8 = 4;

// The work lists never hold more than 6 initial, 9 appended, and 60 newly
// found entries.
const CAPACITY: usize = 128;

// The list of coefficient positions still to be found, as `(coding index,
// mode)`.
struct WorkList {
	entries: [(u8, u8); CAPACITY],
	len: usize,
	front: [(u8, u8); CAPACITY],
	front_len: usize,
}

fn index_error() -> Error {
	Error::new("coefficient index out of range")
}

fn list_full() -> Error {
	Error::new("coefficient work list full")
}

impl WorkList {
	fn new(start: &[(u8, u8)]) -> Self {
		let mut list = Self {
			entries: [(0, DEAD); CAPACITY],
			len: start.len(),
			front: [(0, DEAD); CAPACITY],
			front_len: 0,
		};
		list.entries[..start.len()].copy_from_slice(start);
		list
	}

	fn push(&mut self, index: u8, mode: u8) -> Result<()> {
		*self.entries.get_mut(self.len).ok_or_else(list_full)? = (index, mode);
		self.len += 1;
		Ok(())
	}

	fn push_front(&mut self, index: u8) -> Result<()> {
		*self.front.get_mut(self.front_len).ok_or_else(list_full)? = (index, SINGLE);
		self.front_len += 1;
		Ok(())
	}

	// One pass over the list at one bit width. `set` gives a value to a
	// coding index and says whether decoding is to stop.
	fn pass(
		&mut self,
		bits: &mut BitReader,
		set: &mut impl FnMut(&mut BitReader, usize) -> Result<bool>,
	) -> Result<bool> {
		self.front_len = 0;
		let mut i = 0;
		while i < self.len {
			let (index, mode) = self.entries[i];
			if mode == DEAD || !bits.bit()? {
				i += 1;
				continue;
			}
			match mode {
				GROUP => {
					self.entries[i] = (step(index, 4)?, SPLIT);
					if self.group(bits, index, set)? {
						return Ok(true);
					}
				}
				SPLIT => {
					self.entries[i] = (index, LAST_GROUP);
					for offset in [4, 8, 12] {
						self.push(step(index, offset)?, LAST_GROUP)?;
					}
				}
				LAST_GROUP => {
					self.entries[i].1 = DEAD;
					i += 1;
					if self.group(bits, index, set)? {
						return Ok(true);
					}
				}
				_ => {
					if set(bits, usize::from(index))? {
						return Ok(true);
					}
					self.entries[i].1 = DEAD;
					i += 1;
				}
			}
		}
		// The entries found in this pass go first, the last found first.
		// Dead entries read nothing, so they are dropped here.
		let mut merged = [(0, DEAD); CAPACITY];
		let mut len = 0;
		let found = self.front[..self.front_len].iter().rev();
		for &entry in found.chain(&self.entries[..self.len]) {
			if entry.1 != DEAD {
				*merged.get_mut(len).ok_or_else(list_full)? = entry;
				len += 1;
			}
		}
		self.entries = merged;
		self.len = len;
		Ok(false)
	}

	fn group(
		&mut self,
		bits: &mut BitReader,
		index: u8,
		set: &mut impl FnMut(&mut BitReader, usize) -> Result<bool>,
	) -> Result<bool> {
		for k in 0..4 {
			let index = step(index, k)?;
			if bits.bit()? {
				self.push_front(index)?;
			} else if set(bits, usize::from(index))? {
				return Ok(true);
			}
		}
		Ok(false)
	}
}

fn step(index: u8, offset: u8) -> Result<u8> {
	let index = index + offset;
	if index > 63 {
		return Err(index_error());
	}
	Ok(index)
}

// The AC coefficients of a transform block, by block position, with `dc`
// at position 0.
pub(crate) fn read_coefficients(bits: &mut BitReader, dc: i16) -> Result<[i32; 64]> {
	let mut coef = [0i32; 64];
	let count = bits.bits(4)?;
	if count != 0 {
		let mut list = WorkList::new(&[
			(4, GROUP),
			(24, GROUP),
			(44, GROUP),
			(1, SINGLE),
			(2, SINGLE),
			(3, SINGLE),
		]);
		for width in (0..count).rev() {
			list.pass(bits, &mut |bits, index| {
				let mut value = if width == 0 {
					1
				} else {
					(bits.bits(width)? | (1 << width)) as i32
				};
				if bits.bit()? {
					value = -value;
				}
				coef[index] = value;
				Ok(false)
			})?;
		}
	}
	let mut block = [0i32; 64];
	block[0] = i32::from(dc);
	for k in 1..64 {
		block[usize::from(SCAN[k])] = coef[k];
	}
	Ok(block)
}

// The residue added to a motion block, by block position. `events` is the
// 7-bit count the caller read: decoding ends after `events + 1` values are
// created or refined.
pub(crate) fn read_residue(bits: &mut BitReader, events: u32) -> Result<[i32; 64]> {
	let mut value = [0i32; 64];
	let mut nonzero = [0u8; 64];
	let mut nonzero_len = 0;
	let mut left = events + 1;
	let mut list = WorkList::new(&[(4, GROUP), (24, GROUP), (44, GROUP), (0, LAST_GROUP)]);
	let top = bits.bits(3)?;
	'passes: for shift in (0..=top).rev() {
		let mask = 1 << shift;
		for &index in &nonzero[..nonzero_len] {
			if bits.bit()? {
				let index = usize::from(index);
				value[index] += if value[index] < 0 { -mask } else { mask };
				left -= 1;
				if left == 0 {
					break 'passes;
				}
			}
		}
		let done = list.pass(bits, &mut |bits, index| {
			*nonzero.get_mut(nonzero_len).ok_or_else(index_error)? = index as u8;
			nonzero_len += 1;
			value[index] = if bits.bit()? { -mask } else { mask };
			left -= 1;
			Ok(left == 0)
		})?;
		if done {
			break;
		}
	}
	let mut block = [0i32; 64];
	for (k, &position) in SCAN.iter().enumerate() {
		block[usize::from(position)] = value[k];
	}
	Ok(block)
}

type W = Wrapping<i32>;

fn transform(t: [W; 8]) -> [W; 8] {
	let a = t[0] + t[4];
	let b = t[0] - t[4];
	let c = t[2] + t[6];
	let d = (((t[2] - t[6]) * Wrapping(2896)) >> 11) - c;
	let e0 = a + c;
	let e3 = a - c;
	let e1 = b + d;
	let e2 = b - d;

	let p = t[5] + t[3];
	let m = t[5] - t[3];
	let s = t[1] + t[7];
	let r = t[1] - t[7];
	let f0 = s + p;
	let z = ((r + m) * Wrapping(3784)) >> 11;
	let f1 = ((m * Wrapping(-5352)) >> 11) - f0 + z;
	let f2 = (((s - p) * Wrapping(2896)) >> 11) - f1;
	let f3 = ((r * Wrapping(2217)) >> 11) - z + f2;

	[
		e0 + f0,
		e1 + f1,
		e2 + f2,
		e3 - f3,
		e3 + f3,
		e2 - f2,
		e1 - f1,
		e0 - f0,
	]
}

// The inverse DCT of a block of coefficients by position. The output is not
// clamped: the caller keeps its low 8 bits, as the original does.
pub(crate) fn idct(block: &[i32; 64], quant: &[i32; 64]) -> [i32; 64] {
	let dequant = |i: usize| (Wrapping(block[i]) * Wrapping(quant[i])) >> 11;
	let mut tmp = [Wrapping(0); 64];
	for c in 0..8 {
		if (1..8).all(|i| block[8 * i + c] == 0) {
			let dc = dequant(c);
			for i in 0..8 {
				tmp[8 * i + c] = dc;
			}
		} else {
			let out = transform(std::array::from_fn(|i| dequant(8 * i + c)));
			for i in 0..8 {
				tmp[8 * i + c] = out[i];
			}
		}
	}
	let mut out = [0; 64];
	for r in 0..8 {
		let row = transform(std::array::from_fn(|i| tmp[8 * r + i]));
		for i in 0..8 {
			out[8 * r + i] = ((row[i] + Wrapping(127)) >> 8).0;
		}
	}
	out
}

#[cfg(test)]
mod tests {
	use super::super::super::bits::tests::BitWriter;
	use super::super::super::tables::{INTER_QUANT, INTRA_QUANT};
	use super::*;

	// A block with only a DC coefficient passes it through both passes
	// unchanged, so every pixel is the dequantised DC, rounded.
	fn flat(dc: i32, quant: &[i32; 64]) -> i32 {
		(((dc * quant[0]) >> 11) + 127) >> 8
	}

	#[test]
	fn a_dc_only_block_is_flat() {
		let mut block = [0; 64];
		block[0] = 100;
		let out = idct(&block, &INTRA_QUANT[0]);
		assert!(out[0] > 0);
		assert!(out.iter().all(|&v| v == flat(100, &INTRA_QUANT[0])));
	}

	#[test]
	fn the_output_is_not_clamped() {
		let mut block = [0; 64];
		block[0] = 2047;
		let out = idct(&block, &INTRA_QUANT[15]);
		assert!(out[0] > 255);
		assert!(out.iter().all(|&v| v == flat(2047, &INTRA_QUANT[15])));
		block[0] = -2047;
		let out = idct(&block, &INTER_QUANT[15]);
		assert!(out[0] < 0);
		assert!(out.iter().all(|&v| v == flat(-2047, &INTER_QUANT[15])));
	}

	#[test]
	fn idct_matches_its_one_dimensional_definition() {
		// A single coefficient in row 0, column 1: pass 1 leaves column 1's
		// DC in every row; pass 2 spreads it with the odd half.
		let mut block = [0; 64];
		block[1] = 64;
		let quant = [2048; 64];
		let out = idct(&block, &quant);
		let row = transform(std::array::from_fn(|i| {
			Wrapping(if i == 1 { 64 } else { 0 })
		}));
		for r in 0..8 {
			for i in 0..8 {
				assert_eq!(out[8 * r + i], (row[i].0 + 127) >> 8);
			}
		}
	}

	#[test]
	fn no_ac_coefficients_with_a_zero_width() {
		let mut writer = BitWriter::default();
		writer.put(4, 0);
		let block = read_coefficients(&mut BitReader::new(&writer.bytes), -7).unwrap();
		assert_eq!(block[0], -7);
		assert!(block[1..].iter().all(|&v| v == 0));
	}

	#[test]
	fn reads_single_coefficients_with_width_and_sign() {
		let mut writer = BitWriter::default();
		// Width 2: one pass at width 1, one at width 0.
		writer.put(4, 2);
		// Pass at width 1: the three groups stay, index 1 is 0b1_1 = 3,
		// negative; 2 and 3 stay.
		writer.bit(false).bit(false).bit(false);
		writer.bit(true).put(1, 1).bit(true);
		writer.bit(false).bit(false);
		// Pass at width 0: groups stay, 2 is 1, 3 is -1.
		writer.bit(false).bit(false).bit(false);
		writer.bit(true).bit(false);
		writer.bit(true).bit(true);
		let mut bits = BitReader::new(&writer.bytes);
		let block = read_coefficients(&mut bits, 0).unwrap();
		assert_eq!(bits.position(), writer.len());
		assert_eq!(block[usize::from(SCAN[1])], -3);
		assert_eq!(block[usize::from(SCAN[2])], 1);
		assert_eq!(block[usize::from(SCAN[3])], -1);
		assert_eq!(block.iter().filter(|&&v| v != 0).count(), 3);
	}

	#[test]
	fn residue_stops_after_its_event_count() {
		let mut writer = BitWriter::default();
		// Top shift 1 (mask 2). The three groups stay; index 0's group sets
		// 0 to +2 and 1 to -2, which ends decoding after two events.
		writer.put(3, 1);
		writer.bit(false).bit(false).bit(false);
		writer.bit(true);
		writer.bit(false).bit(false);
		writer.bit(false).bit(true);
		let mut bits = BitReader::new(&writer.bytes);
		let block = read_residue(&mut bits, 1).unwrap();
		assert_eq!(bits.position(), writer.len());
		assert_eq!(block[usize::from(SCAN[0])], 2);
		assert_eq!(block[usize::from(SCAN[1])], -2);
		assert_eq!(block.iter().filter(|&&v| v != 0).count(), 2);
	}

	#[test]
	fn residue_refines_earlier_values() {
		let mut writer = BitWriter::default();
		// Top shift 1. Pass 1: index 0's group sets 0..4 to 2, 2, 2, 2
		// (four events). Pass 0: refine index 0 to 3 (fifth event, the last).
		writer.put(3, 1);
		writer.bit(false).bit(false).bit(false).bit(true);
		for _ in 0..4 {
			writer.bit(false).bit(false);
		}
		writer.bit(true);
		let mut bits = BitReader::new(&writer.bytes);
		let block = read_residue(&mut bits, 4).unwrap();
		assert_eq!(bits.position(), writer.len());
		assert_eq!(block[usize::from(SCAN[0])], 3);
		for k in 1..4 {
			assert_eq!(block[usize::from(SCAN[k])], 2);
		}
	}
}
