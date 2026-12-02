use std::sync::{LazyLock, Mutex};

use rand_mt::Mt;

use crate::clock;
use crate::log::fatal;

fn generate(deterministic: &LazyLock<Mutex<Mt>>) -> [u8; 16] {
	if clock::deterministic() {
		next(&mut deterministic.lock().unwrap())
	} else {
		let mut guid = [0; 16];
		getrandom::fill(&mut guid)
			.unwrap_or_else(|error| fatal(format_args!("cannot generate a GUID: {error}")));
		guid
	}
}

fn next(rng: &mut Mt) -> [u8; 16] {
	let mut guid = [0; 16];
	for word in guid.chunks_exact_mut(4) {
		word.copy_from_slice(&rng.next_u32().to_le_bytes());
	}
	guid
}

pub fn make_guid() -> [u8; 16] {
	static RNG: LazyLock<Mutex<Mt>> = LazyLock::new(|| Mutex::new(Mt::new(0x4349_5633)));
	generate(&RNG)
}

pub fn instance_guid() -> [u8; 16] {
	// Network discovery has its own stream so it cannot change save GUIDs.
	static RNG: LazyLock<Mutex<Mt>> = LazyLock::new(|| Mutex::new(Mt::new(0x4e45_5438)));
	let mut guid = generate(&RNG);
	guid[7] = (guid[7] & 0x0f) | 0x40;
	guid[8] = (guid[8] & 0x3f) | 0x80;
	guid
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn matches_the_game_guid_stream() {
		let mut rng = Mt::new(0x4349_5633);
		// First eight words from std::mt19937, in little endian order.
		assert_eq!(next(&mut rng), EXPECTED[0]);
		assert_eq!(next(&mut rng), EXPECTED[1]);
	}

	const EXPECTED: [[u8; 16]; 2] = [
		[
			0xaa, 0x0d, 0x28, 0x21, 0x90, 0xa0, 0x5f, 0x12, 0x89, 0x50, 0xe0, 0x1b, 0x3f, 0xbc,
			0x62, 0x78,
		],
		[
			0xf0, 0x2c, 0x5b, 0xb7, 0x87, 0xbb, 0x1f, 0xcd, 0xa3, 0xa0, 0x55, 0xfc, 0xbf, 0xc6,
			0x16, 0x31,
		],
	];
}
