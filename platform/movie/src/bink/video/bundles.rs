// The Huffman trees a plane declares and the bundles, the queues of values
// its blocks draw from.
use super::super::bits::BitReader;
use super::super::tables::{TREE_CODES, TREE_LENGTHS, TYPE_RUN_LENGTHS};
use super::super::{Error, Result};

const LOOKUP_BITS: u32 = 7;

// For each fixed tree, the (length << 4) | leaf of the code that the next
// seven bits start with.
const LOOKUP: [[u8; 1 << LOOKUP_BITS]; 16] = {
	let mut lookup = [[0; 1 << LOOKUP_BITS]; 16];
	let mut tree = 0;
	while tree < 16 {
		let mut leaf = 0;
		while leaf < 16 {
			let length = TREE_LENGTHS[tree][leaf] as usize;
			let mut high = 0;
			while high < 1 << (LOOKUP_BITS as usize - length) {
				let index = TREE_CODES[tree][leaf] as usize | (high << length);
				lookup[tree][index] = ((length as u8) << 4) | leaf as u8;
				high += 1;
			}
			leaf += 1;
		}
		tree += 1;
	}
	lookup
};

#[derive(Clone, Copy)]
pub(crate) struct Tree {
	lookup: &'static [u8; 1 << LOOKUP_BITS],
	symbols: [u8; 16],
}

impl Default for Tree {
	fn default() -> Self {
		Self {
			lookup: &LOOKUP[0],
			symbols: std::array::from_fn(|i| i as u8),
		}
	}
}

impl Tree {
	pub fn read(bits: &mut BitReader) -> Result<Self> {
		let number = bits.bits(4)? as usize;
		let mut symbols: [u8; 16] = std::array::from_fn(|i| i as u8);
		if number != 0 {
			if bits.bit()? {
				let count = bits.bits(3)? as usize + 1;
				let mut used = [false; 16];
				for symbol in &mut symbols[..count] {
					let value = bits.bits(4)? as u8;
					if std::mem::replace(&mut used[usize::from(value)], true) {
						return Err(Error::new("repeated symbol in a tree"));
					}
					*symbol = value;
				}
				let unused = (0..16).filter(|&value| !used[usize::from(value)]);
				for (symbol, value) in symbols[count..].iter_mut().zip(unused) {
					*symbol = value;
				}
			} else {
				let depth = bits.bits(2)?;
				let mut size = 1;
				for _ in 0..=depth {
					let mut merged = [0; 16];
					for start in (0..16).step_by(2 * size) {
						merge(
							bits,
							&symbols[start..start + size],
							&symbols[start + size..start + 2 * size],
							&mut merged[start..start + 2 * size],
						)?;
					}
					symbols = merged;
					size *= 2;
				}
			}
		}
		Ok(Self {
			lookup: &LOOKUP[number],
			symbols,
		})
	}

	pub fn decode(&self, bits: &mut BitReader) -> Result<u8> {
		let entry = self.lookup[bits.peek(LOOKUP_BITS) as usize];
		bits.skip(u32::from(entry >> 4))?;
		Ok(self.symbols[usize::from(entry & 15)])
	}
}

fn merge<'a>(bits: &mut BitReader, mut a: &'a [u8], mut b: &'a [u8], out: &mut [u8]) -> Result<()> {
	for slot in out {
		let take_b = match (a.is_empty(), b.is_empty()) {
			(false, false) => bits.bit()?,
			(a_empty, _) => a_empty,
		};
		let source = if take_b { &mut b } else { &mut a };
		*slot = source[0];
		*source = &source[1..];
	}
	Ok(())
}

#[derive(Clone, Copy)]
pub(crate) enum Kind {
	BlockTypes,
	SubBlockTypes,
	Colours,
	Patterns,
	XMotion,
	YMotion,
	IntraDc,
	InterDc,
	Runs,
}

pub(crate) const KINDS: [Kind; 9] = [
	Kind::BlockTypes,
	Kind::SubBlockTypes,
	Kind::Colours,
	Kind::Patterns,
	Kind::XMotion,
	Kind::YMotion,
	Kind::IntraDc,
	Kind::InterDc,
	Kind::Runs,
];

#[derive(Default)]
pub(crate) struct Bundle {
	values: Vec<i16>,
	next: usize,
	finished: bool,
	pub(super) length_width: u32,
}

impl Bundle {
	pub fn new(kind: Kind, width: usize) -> Self {
		let (width, k) = match kind {
			Kind::SubBlockTypes => (width >> 1, 1),
			Kind::Colours => (width, 64),
			Kind::Patterns => (width, 8),
			Kind::Runs => (width, 48),
			_ => (width, 1),
		};
		let largest = 511 + (width >> 3) * k;
		Self {
			length_width: usize::BITS - largest.leading_zeros(),
			..Self::default()
		}
	}

	pub fn take(&mut self) -> Result<i16> {
		let value = *self
			.values
			.get(self.next)
			.ok_or_else(|| Error::new("bundle exhausted"))?;
		self.next += 1;
		Ok(value)
	}

	// The count of a refill, or None when the bundle needs none.
	fn start_refill(&mut self, bits: &mut BitReader) -> Result<Option<usize>> {
		if self.finished || self.next < self.values.len() {
			return Ok(None);
		}
		self.values.clear();
		self.next = 0;
		let count = bits.bits(self.length_width)? as usize;
		if count == 0 {
			self.finished = true;
			return Ok(None);
		}
		Ok(Some(count))
	}
}

// What a plane reads once, before its first row.
#[derive(Default)]
pub(crate) struct Trees {
	pub block_types: Tree,
	pub sub_block_types: Tree,
	pub colour_high: [Tree; 16],
	pub colour_low: Tree,
	pub patterns: Tree,
	pub x_motion: Tree,
	pub y_motion: Tree,
	pub runs: Tree,
	pub last_colour_high: u8,
}

impl Trees {
	pub fn read(bits: &mut BitReader) -> Result<Self> {
		let block_types = Tree::read(bits)?;
		let sub_block_types = Tree::read(bits)?;
		let mut colour_high = [Tree::default(); 16];
		for tree in &mut colour_high {
			*tree = Tree::read(bits)?;
		}
		Ok(Self {
			block_types,
			sub_block_types,
			colour_high,
			colour_low: Tree::read(bits)?,
			patterns: Tree::read(bits)?,
			x_motion: Tree::read(bits)?,
			y_motion: Tree::read(bits)?,
			runs: Tree::read(bits)?,
			last_colour_high: 0,
		})
	}

	pub fn refill(
		&mut self,
		kind: Kind,
		bundle: &mut Bundle,
		bits: &mut BitReader,
		old_colours: bool,
	) -> Result<()> {
		let Some(count) = bundle.start_refill(bits)? else {
			return Ok(());
		};
		let values = &mut bundle.values;
		match kind {
			Kind::BlockTypes => read_types(&self.block_types, count, values, bits),
			Kind::SubBlockTypes => read_types(&self.sub_block_types, count, values, bits),
			Kind::Colours => self.read_colours(count, values, bits, old_colours),
			Kind::Patterns => {
				for _ in 0..count {
					let low = self.patterns.decode(bits)?;
					let high = self.patterns.decode(bits)?;
					values.push(i16::from((high << 4) | low));
				}
				Ok(())
			}
			Kind::XMotion => read_motion(&self.x_motion, count, values, bits),
			Kind::YMotion => read_motion(&self.y_motion, count, values, bits),
			Kind::IntraDc => read_dc(false, count, values, bits),
			Kind::InterDc => read_dc(true, count, values, bits),
			Kind::Runs => {
				if bits.bit()? {
					values.resize(count, bits.bits(4)? as i16);
				} else {
					for _ in 0..count {
						values.push(i16::from(self.runs.decode(bits)?));
					}
				}
				Ok(())
			}
		}
	}

	fn read_colours(
		&mut self,
		count: usize,
		values: &mut Vec<i16>,
		bits: &mut BitReader,
		old_colours: bool,
	) -> Result<()> {
		let repeat = bits.bit()?;
		for _ in 0..if repeat { 1 } else { count } {
			let high = self.colour_high[usize::from(self.last_colour_high)].decode(bits)?;
			let low = self.colour_low.decode(bits)?;
			self.last_colour_high = high;
			let mut value = (high << 4) | low;
			if old_colours {
				value = if value & 0x80 != 0 {
					0x80 - (value & 0x7f)
				} else {
					0x80 + value
				};
			}
			values.push(i16::from(value));
		}
		if repeat {
			values.resize(count, values[0]);
		}
		Ok(())
	}
}

fn read_types(
	tree: &Tree,
	count: usize,
	values: &mut Vec<i16>,
	bits: &mut BitReader,
) -> Result<()> {
	if bits.bit()? {
		values.resize(count, bits.bits(4)? as i16);
		return Ok(());
	}
	let mut last = 0;
	while values.len() < count {
		let symbol = tree.decode(bits)?;
		if symbol < 12 {
			values.push(i16::from(symbol));
			last = i16::from(symbol);
		} else {
			let run = usize::from(TYPE_RUN_LENGTHS[usize::from(symbol - 12)]);
			if values.len() + run > count {
				return Err(Error::new("block type run too long"));
			}
			values.resize(values.len() + run, last);
		}
	}
	Ok(())
}

fn read_motion(
	tree: &Tree,
	count: usize,
	values: &mut Vec<i16>,
	bits: &mut BitReader,
) -> Result<()> {
	if bits.bit()? {
		values.resize(count, bits.signed(4)? as i16);
	} else {
		for _ in 0..count {
			let value = i16::from(tree.decode(bits)?);
			values.push(if value != 0 && bits.bit()? {
				-value
			} else {
				value
			});
		}
	}
	Ok(())
}

fn read_dc(signed: bool, count: usize, values: &mut Vec<i16>, bits: &mut BitReader) -> Result<()> {
	let mut value = if signed {
		bits.signed(10)?
	} else {
		bits.bits(11)? as i32
	} as i16;
	values.push(value);
	let mut remaining = count - 1;
	while remaining > 0 {
		let group = remaining.min(8);
		let size = bits.bits(4)?;
		if size == 0 {
			values.resize(values.len() + group, value);
		} else {
			for _ in 0..group {
				value = value.wrapping_add(bits.signed(size)? as i16);
				values.push(value);
			}
		}
		remaining -= group;
	}
	Ok(())
}

#[cfg(test)]
mod tests {
	use super::super::super::bits::tests::BitWriter;
	use super::*;

	#[test]
	fn every_leaf_of_every_tree_decodes() {
		// Each independent stream contains the tree's sixteen leaf codes in
		// leaf order, followed by zero padding to a byte boundary.
		let wires: [(usize, &[u8]); 16] = [
			(64, &[0x10, 0x32, 0x54, 0x76, 0x98, 0xba, 0xdc, 0xfe]),
			(
				75,
				&[0x62, 0x94, 0x93, 0x56, 0x7b, 0xb3, 0xde, 0xbc, 0xfb, 0x07],
			),
			(72, &[0x18, 0x59, 0x6a, 0xeb, 0x63, 0xae, 0x7d, 0xee, 0xfb]),
			(70, &[0xc8, 0x91, 0xd5, 0xfa, 0x98, 0x6b, 0x9f, 0xfb, 0x3e]),
			(68, &[0xa0, 0x1c, 0x59, 0x3d, 0xe6, 0xda, 0xe7, 0xbe, 0x0f]),
			(66, &[0xa0, 0xa8, 0x79, 0x64, 0xf5, 0xec, 0xb9, 0xef, 0x03]),
			(68, &[0x88, 0x9a, 0x47, 0x56, 0xcf, 0xda, 0xe7, 0xbe, 0x0f]),
			(
				82,
				&[
					0xd2, 0x31, 0xd7, 0xb6, 0x1f, 0xe7, 0x75, 0x3f, 0xef, 0xf7, 0x03,
				],
			),
			(
				85,
				&[
					0x1a, 0x73, 0x59, 0xb7, 0xfd, 0x38, 0xaf, 0xfb, 0x79, 0xbf, 0x1f,
				],
			),
			(
				80,
				&[0x52, 0x3d, 0xe6, 0xda, 0xc7, 0x79, 0xdd, 0xcf, 0xfb, 0xfd],
			),
			(
				76,
				&[0x98, 0xea, 0x31, 0xd7, 0x3e, 0xd7, 0xfd, 0xbc, 0xdf, 0x0f],
			),
			(
				78,
				&[0x22, 0xab, 0xc7, 0x5c, 0xfb, 0x5c, 0xf7, 0xf3, 0x7e, 0x3f],
			),
			(
				81,
				&[
					0xd8, 0x98, 0x6b, 0xdb, 0x8f, 0xf3, 0xba, 0x9f, 0xf7, 0xfb, 0x01,
				],
			),
			(
				90,
				&[
					0xd2, 0x1d, 0xe7, 0x75, 0x3f, 0x9e, 0xaf, 0xf7, 0xe7, 0xfb, 0xfb, 0x03,
				],
			),
			(
				91,
				&[
					0xd2, 0x9d, 0xeb, 0x76, 0x7f, 0x3c, 0x5f, 0xef, 0xcf, 0xf7, 0xf7, 0x07,
				],
			),
			(
				85,
				&[
					0x98, 0xee, 0x38, 0xaf, 0xfb, 0x79, 0xbd, 0x3f, 0xdf, 0xdf, 0x1f,
				],
			),
		];
		for (tree, (lookup, (bits_used, wire))) in LOOKUP.iter().zip(wires).enumerate() {
			let mut bits = BitReader::new(wire);
			let decoder = Tree {
				lookup,
				symbols: std::array::from_fn(|i| i as u8),
			};
			for leaf in 0..16 {
				assert_eq!(
					decoder.decode(&mut bits).unwrap(),
					leaf as u8,
					"tree {tree}, leaf {leaf}"
				);
			}
			assert_eq!(bits.position(), bits_used);
		}
	}

	#[test]
	fn reads_raw_explicit_and_merged_trees() {
		let mut writer = BitWriter::default();
		// Tree 0: identity symbols.
		writer.put(4, 0);
		// Tree 3, explicit list 7, 2, 9.
		writer
			.put(4, 3)
			.bit(true)
			.put(3, 2)
			.put(4, 7)
			.put(4, 2)
			.put(4, 9);
		// Tree 5, merge depth 0: take b in the first pair only.
		writer.put(4, 5).bit(false).put(2, 0).bit(true);
		for _ in 1..8 {
			writer.bit(false);
		}
		// Tree 1, merge depth 1: pairs unchanged, then merge [0,1] with
		// [2,3] as b, a, b, a.
		writer.put(4, 1).bit(false).put(2, 1);
		for _ in 0..8 {
			writer.bit(false);
		}
		writer.bit(true).bit(false).bit(true);
		for _ in 1..4 {
			writer.bit(false).bit(false);
		}
		let mut bits = BitReader::new(&writer.bytes);
		let identity: [u8; 16] = std::array::from_fn(|i| i as u8);
		assert_eq!(Tree::read(&mut bits).unwrap().symbols, identity);
		assert_eq!(
			Tree::read(&mut bits).unwrap().symbols,
			[7, 2, 9, 0, 1, 3, 4, 5, 6, 8, 10, 11, 12, 13, 14, 15]
		);
		assert_eq!(
			Tree::read(&mut bits).unwrap().symbols,
			[1, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]
		);
		assert_eq!(
			Tree::read(&mut bits).unwrap().symbols,
			[2, 0, 3, 1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15]
		);
		assert_eq!(bits.position(), writer.len());
	}

	#[test]
	fn rejects_an_explicit_tree_with_a_repeated_symbol() {
		let mut writer = BitWriter::default();
		writer.put(4, 2).bit(true).put(3, 1).put(4, 6).put(4, 6);
		assert!(Tree::read(&mut BitReader::new(&writer.bytes)).is_err());
	}

	#[test]
	fn length_widths_follow_the_plane_width() {
		assert_eq!(Bundle::new(Kind::BlockTypes, 8).length_width, 10);
		assert_eq!(Bundle::new(Kind::SubBlockTypes, 8).length_width, 9);
		assert_eq!(Bundle::new(Kind::Colours, 640).length_width, 13);
		assert_eq!(Bundle::new(Kind::Runs, 320).length_width, 12);
	}

	fn refill(kind: Kind, width: usize, writer: &BitWriter) -> Result<Vec<i16>> {
		let mut trees = Trees::default();
		let mut bundle = Bundle::new(kind, width);
		let mut bits = BitReader::new(&writer.bytes);
		trees.refill(kind, &mut bundle, &mut bits, false)?;
		assert_eq!(bits.position(), writer.len());
		Ok(bundle.values)
	}

	#[test]
	fn block_types_expand_runs_of_the_last_type() {
		let mut writer = BitWriter::default();
		// Width 8: a 10-bit count of 7, then 3, a run of 4, 9, 9 with tree 0.
		writer
			.put(10, 7)
			.bit(false)
			.put(4, 3)
			.put(4, 12)
			.put(4, 9)
			.put(4, 9);
		assert_eq!(
			refill(Kind::BlockTypes, 8, &writer).unwrap(),
			[3, 3, 3, 3, 3, 9, 9]
		);

		let mut writer = BitWriter::default();
		writer.put(10, 3).bit(false).put(4, 13);
		assert!(refill(Kind::BlockTypes, 8, &writer).is_err());

		let mut writer = BitWriter::default();
		writer.put(10, 5).bit(true).put(4, 6);
		assert_eq!(refill(Kind::BlockTypes, 8, &writer).unwrap(), [6; 5]);
	}

	#[test]
	fn dc_values_accumulate_in_groups_of_eight() {
		let mut writer = BitWriter::default();
		// Count 10: start -5, a group of 8 with size 2 deltas, then one
		// repeated value.
		writer.put(10, 10).put(10, 5).bit(true).put(4, 2);
		for delta in [1i32, -2, 3, 0, 1, 1, -1, 2] {
			writer.put(2, delta.unsigned_abs());
			if delta != 0 {
				writer.bit(delta < 0);
			}
		}
		writer.put(4, 0);
		assert_eq!(
			refill(Kind::InterDc, 8, &writer).unwrap(),
			[-5, -4, -6, -3, -3, -2, -1, -2, 0, 0]
		);

		let mut writer = BitWriter::default();
		writer
			.put(10, 2)
			.put(11, 2047)
			.put(4, 15)
			.put(15, 0x7fff)
			.bit(false);
		assert_eq!(
			refill(Kind::IntraDc, 8, &writer).unwrap(),
			[2047, 2047i16.wrapping_add(0x7fff)]
		);
	}

	#[test]
	fn motion_and_runs_read_their_signs_and_repeats() {
		let mut writer = BitWriter::default();
		writer
			.put(10, 3)
			.bit(false)
			.put(4, 4)
			.bit(true)
			.put(4, 0)
			.put(4, 15)
			.bit(false);
		assert_eq!(refill(Kind::XMotion, 8, &writer).unwrap(), [-4, 0, 15]);

		let mut writer = BitWriter::default();
		writer.put(10, 2).bit(true).put(4, 7).bit(true);
		assert_eq!(refill(Kind::YMotion, 8, &writer).unwrap(), [-7, -7]);

		let mut writer = BitWriter::default();
		writer.put(10, 4).bit(true).put(4, 11);
		assert_eq!(refill(Kind::Runs, 8, &writer).unwrap(), [11; 4]);
	}

	#[test]
	fn colours_combine_nibbles_and_convert_old_colours() {
		let mut writer = BitWriter::default();
		writer
			.put(10, 2)
			.bit(false)
			.put(4, 0xf)
			.put(4, 0x3)
			.put(4, 0x1)
			.put(4, 0x2);
		assert_eq!(refill(Kind::Colours, 8, &writer).unwrap(), [0xf3, 0x12]);

		let mut trees = Trees::default();
		let mut bundle = Bundle::new(Kind::Colours, 8);
		let mut writer = BitWriter::default();
		writer.put(10, 3).bit(true).put(4, 0x8).put(4, 0x5);
		let mut bits = BitReader::new(&writer.bytes);
		trees
			.refill(Kind::Colours, &mut bundle, &mut bits, true)
			.unwrap();
		assert_eq!(bundle.values, [0x80 - 5; 3]);
		assert_eq!(trees.last_colour_high, 8);
	}

	#[test]
	fn a_zero_count_finishes_the_bundle() {
		let mut trees = Trees::default();
		let mut bundle = Bundle::new(Kind::Patterns, 8);
		let mut writer = BitWriter::default();
		writer.put(10, 0).put(10, 1);
		let mut bits = BitReader::new(&writer.bytes);
		trees
			.refill(Kind::Patterns, &mut bundle, &mut bits, false)
			.unwrap();
		trees
			.refill(Kind::Patterns, &mut bundle, &mut bits, false)
			.unwrap();
		assert_eq!(bits.position(), 10);
		assert!(bundle.take().is_err());
	}
}
