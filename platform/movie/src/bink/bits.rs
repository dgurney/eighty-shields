use super::{Error, Result};

// Bink's bit order: bytes in file order, bit 0 of each byte first, and the
// first bit read lands in bit 0 of the value.
pub(crate) struct BitReader<'a> {
	data: &'a [u8],
	pos: usize,
	end: usize,
}

fn past_end() -> Error {
	Error::new("read past the end of the packet")
}

impl<'a> BitReader<'a> {
	pub fn new(data: &'a [u8]) -> Self {
		Self {
			data,
			pos: 0,
			end: data.len().saturating_mul(8),
		}
	}

	// The 32 or more bits from the read position on, zero past the end.
	fn window(&self) -> u64 {
		let byte = self.pos >> 3;
		let mut word = [0; 8];
		let rest = self.data.get(byte..).unwrap_or_default();
		let count = rest.len().min(8);
		word[..count].copy_from_slice(&rest[..count]);
		u64::from_le_bytes(word) >> (self.pos & 7)
	}

	pub fn bits(&mut self, count: u32) -> Result<u32> {
		debug_assert!(count <= 32);
		let value = self.peek(count);
		self.skip(count)?;
		Ok(value)
	}

	pub fn bit(&mut self) -> Result<bool> {
		Ok(self.bits(1)? == 1)
	}

	// The next `count` bits without consuming them; bits past the end read
	// as 0, which lets a code lookup see a fixed width near the end.
	pub fn peek(&self, count: u32) -> u32 {
		(self.window() & ((1u64 << count) - 1)) as u32
	}

	pub fn skip(&mut self, count: u32) -> Result<()> {
		let pos = self.pos + count as usize;
		if pos > self.end {
			return Err(past_end());
		}
		self.pos = pos;
		Ok(())
	}

	// A value whose sign follows it when it is not zero.
	pub fn signed(&mut self, count: u32) -> Result<i32> {
		let value = self.bits(count)? as i32;
		Ok(if value != 0 && self.bit()? {
			-value
		} else {
			value
		})
	}

	pub fn position(&self) -> usize {
		self.pos
	}

	// Moves to the next 32-bit boundary from the start of the data.
	pub fn align32(&mut self) {
		self.pos = self.pos.next_multiple_of(32);
	}
}

#[cfg(test)]
pub(crate) mod tests {
	use super::*;

	// The writer the tests build packets with, in the reader's bit order.
	#[derive(Default)]
	pub struct BitWriter {
		pub bytes: Vec<u8>,
		bits: usize,
	}

	impl BitWriter {
		pub fn put(&mut self, count: u32, value: u32) -> &mut Self {
			for i in 0..count {
				if self.bits.is_multiple_of(8) {
					self.bytes.push(0);
				}
				let bit = ((value >> i) & 1) as u8;
				*self.bytes.last_mut().unwrap() |= bit << (self.bits % 8);
				self.bits += 1;
			}
			self
		}

		pub fn bit(&mut self, value: bool) -> &mut Self {
			self.put(1, u32::from(value))
		}

		pub fn align32(&mut self) -> &mut Self {
			while !self.bits.is_multiple_of(32) {
				self.put(1, 0);
			}
			self
		}

		pub fn len(&self) -> usize {
			self.bits
		}
	}

	#[test]
	fn reads_least_significant_bit_first() {
		let mut bits = BitReader::new(&[0b1011_0110, 0xff, 0x01]);
		assert!(!bits.bit().unwrap());
		assert_eq!(bits.bits(3).unwrap(), 0b011);
		assert_eq!(bits.bits(8).unwrap(), 0xfb);
		assert_eq!(bits.peek(7), 0b1_1111);
		assert_eq!(bits.bits(5).unwrap(), 0b1_1111);
		assert_eq!(bits.position(), 17);
		assert_eq!(bits.bits(7).unwrap(), 0);
		assert!(bits.bit().is_err());
		assert_eq!(bits.position(), 24);
	}

	#[test]
	fn reads_32_bits_across_bytes_and_aligns_to_words() {
		let mut bits = BitReader::new(&[0xff, 0x78, 0x56, 0x34, 0x12, 0, 0, 0, 0xaa]);
		bits.skip(8).unwrap();
		assert_eq!(bits.bits(32).unwrap(), 0x1234_5678);
		bits.align32();
		assert_eq!(bits.position(), 64);
		bits.align32();
		assert_eq!(bits.position(), 64);
		assert_eq!(bits.bits(8).unwrap(), 0xaa);
		assert!(bits.skip(1).is_err());
	}

	#[test]
	fn reads_signed_values_with_trailing_sign() {
		let mut writer = BitWriter::default();
		writer
			.put(4, 5)
			.bit(true)
			.put(4, 5)
			.bit(false)
			.put(4, 0)
			.put(4, 3);
		let mut bits = BitReader::new(&writer.bytes);
		assert_eq!(bits.signed(4).unwrap(), -5);
		assert_eq!(bits.signed(4).unwrap(), 5);
		assert_eq!(bits.signed(4).unwrap(), 0);
		assert_eq!(bits.bits(4).unwrap(), 3);
	}
}
