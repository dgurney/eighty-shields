//! A 16-bit colour-keyed row copy for non-overlapping rows. Most pixels are
//! the key (~92%), so 32-pixel all-key runs are skipped in bulk; a group of
//! eight only drawn pixels is stored whole, and a mixed one keeps the
//! destination's pixels where the source has the key. Eight pixels are one
//! 128-bit word, whose 16-bit lanes are compared with the key at once.

/// Every 16-bit lane's low bit, and its high bit.
const LOW_BITS: u128 = 0x0001_0001_0001_0001_0001_0001_0001_0001;
const HIGH_BITS: u128 = LOW_BITS << 15;

fn group(pixels: &[u8], k: usize) -> u128 {
	u128::from_le_bytes(pixels[2 * k..2 * k + 16].try_into().unwrap())
}

fn one(to: &mut [u8], from: &[u8], k: usize, key: u16) {
	let pixel = u16::from_le_bytes([from[2 * k], from[2 * k + 1]]);
	if pixel != key {
		to[2 * k..2 * k + 2].copy_from_slice(&pixel.to_le_bytes());
	}
}

/// Eight pixels: a group of only drawn pixels is stored whole, and a mixed
/// one takes the destination's pixels where the source has the key.
fn eight(to: &mut [u8], from: &[u8], k: usize, key: u16, keys: u128) {
	let other = group(from, k) ^ keys;
	// A lane of `other` is 0 where the pixel is the key; the borrow of the
	// subtraction marks the lowest such lane, and so whether there is one.
	let some_key = other.wrapping_sub(LOW_BITS) & !other & HIGH_BITS != 0;
	if !some_key {
		to[2 * k..2 * k + 16].copy_from_slice(&from[2 * k..2 * k + 16]);
	} else if other != 0 {
		for i in k..k + 8 {
			one(to, from, i, key);
		}
	}
}

/// The `n` pixels of `from` that are not `key` copied over `to`'s.
pub fn copy(to: &mut [u8], from: &[u8], n: u32, key: u16) {
	let n = n as usize;
	let keys = u128::from(key) * LOW_BITS;
	let runs = n - n % 32;
	for k in (0..runs).step_by(32) {
		let other = (group(from, k) ^ keys)
			| (group(from, k + 8) ^ keys)
			| (group(from, k + 16) ^ keys)
			| (group(from, k + 24) ^ keys);
		if other != 0 {
			for i in (k..k + 32).step_by(8) {
				eight(to, from, i, key, keys);
			}
		}
	}
	let groups = n - n % 8;
	for k in (runs..groups).step_by(8) {
		eight(to, from, k, key, keys);
	}
	for k in groups..n {
		one(to, from, k, key);
	}
}
