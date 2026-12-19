//! Raw data (file contents, pixels, packets): bytes with no structure the
//! code names, read and written a little-endian value at a time at any
//! offset, as the original's unaligned reads and writes.

/// A value that raw data holds: its little-endian bytes.
pub trait Raw: Copy {
	const SIZE: usize;
	fn load_le(bytes: &[u8]) -> Self;
	fn store_le(self, bytes: &mut [u8]);
}

macro_rules! raw_integer {
	($($t:ty),*) => {$(
		impl Raw for $t {
			const SIZE: usize = size_of::<$t>();
			fn load_le(bytes: &[u8]) -> Self {
				<$t>::from_le_bytes(bytes[..Self::SIZE].try_into().unwrap())
			}
			#[inline]
			fn store_le(self, bytes: &mut [u8]) {
				bytes[..Self::SIZE].copy_from_slice(&self.to_le_bytes());
			}
		}
	)*};
}
raw_integer!(u8, i8, u16, i16, u32, i32, u64, i64);

impl Raw for f32 {
	const SIZE: usize = 4;
	fn load_le(bytes: &[u8]) -> Self {
		f32::from_bits(u32::load_le(bytes))
	}
	fn store_le(self, bytes: &mut [u8]) {
		self.to_bits().store_le(bytes);
	}
}
impl Raw for f64 {
	const SIZE: usize = 8;
	fn load_le(bytes: &[u8]) -> Self {
		f64::from_bits(u64::load_le(bytes))
	}
	fn store_le(self, bytes: &mut [u8]) {
		self.to_bits().store_le(bytes);
	}
}

/// The value at byte `at`.
pub fn load<T: Raw>(bytes: &[u8], at: usize) -> T {
	T::load_le(&bytes[at..at + T::SIZE])
}

/// `value` at byte `at`.
pub fn store<T: Raw>(bytes: &mut [u8], at: usize, value: T) {
	value.store_le(&mut bytes[at..at + T::SIZE]);
}

/// The file writers copy whole dwords before trailing bytes. Within one
/// buffer, where the destination overlaps a later source dword, each dword
/// sees the write before it; otherwise the copy is a memmove.
fn copy_dwords_forward(buffer: &mut [u8], dst: usize, src: usize, count: u32) {
	let bytes = count as usize * 4;
	if bytes == 0 {
		return;
	}
	if dst.abs_diff(src) >= bytes || dst <= src {
		buffer.copy_within(src..src + bytes, dst);
		return;
	}
	for i in (0..bytes).step_by(4) {
		let word: u32 = load(buffer, src + i);
		store(buffer, dst + i, word);
	}
}

/// `n` bytes: the whole dwords as `copy_dwords_forward`, then the rest a
/// byte at a time, forward.
pub fn copy_forward(buffer: &mut [u8], dst: usize, src: usize, n: u32) {
	copy_dwords_forward(buffer, dst, src, n / 4);
	for i in (n - n % 4) as usize..n as usize {
		buffer[dst + i] = buffer[src + i];
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn values_at_any_byte() {
		let mut bytes = [0u8; 12];
		store(&mut bytes, 1, 0x1122_3344u32);
		store(&mut bytes, 5, -2i16);
		store(&mut bytes, 7, 1.5f32);
		assert_eq!(
			bytes,
			[0, 0x44, 0x33, 0x22, 0x11, 0xfe, 0xff, 0, 0, 0xc0, 0x3f, 0]
		);
		assert_eq!(load::<u32>(&bytes, 1), 0x1122_3344);
		assert_eq!(load::<i16>(&bytes, 5), -2);
		assert_eq!(load::<f32>(&bytes, 7), 1.5);
		assert_eq!(load::<u8>(&bytes, 4), 0x11);
	}

	#[test]
	fn overlapping_copies_run_forward() {
		// The destination a byte past the source: each dword sees the one
		// written before it, and the tail bytes their own writes.
		let mut buffer: Vec<u8> = (0..16).collect();
		copy_forward(&mut buffer, 1, 0, 10);
		assert_eq!(&buffer[..12], &[0, 0, 1, 2, 3, 3, 5, 6, 7, 7, 7, 11]);
		// Apart, or the destination first: a memmove.
		let mut buffer: Vec<u8> = (0..16).collect();
		copy_forward(&mut buffer, 0, 2, 9);
		assert_eq!(&buffer[..11], &[2, 3, 4, 5, 6, 7, 8, 9, 10, 9, 10]);
		let mut buffer: Vec<u8> = (0..16).collect();
		copy_dwords_forward(&mut buffer, 8, 0, 2);
		assert_eq!(&buffer[8..16], &[0, 1, 2, 3, 4, 5, 6, 7]);
	}
}
