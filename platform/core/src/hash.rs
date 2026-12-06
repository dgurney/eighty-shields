//! FNV-1a over 64 bits, which the game and the platform use for cheap,
//! stable keys of bytes.

pub const FNV_BASIS: u64 = 0xcbf2_9ce4_8422_2325;

pub fn fnv1a64(bytes: &[u8], hash: u64) -> u64 {
	bytes.iter().fold(hash, |hash, &byte| {
		(hash ^ u64::from(byte)).wrapping_mul(0x100_0000_01b3)
	})
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn matches_the_reference_vectors() {
		assert_eq!(fnv1a64(b"", FNV_BASIS), 0xcbf2_9ce4_8422_2325);
		assert_eq!(fnv1a64(b"a", FNV_BASIS), 0xaf63_dc4c_8601_ec8c);
		assert_eq!(fnv1a64(b"foobar", FNV_BASIS), 0x8594_4171_f739_67e8);
	}
}
