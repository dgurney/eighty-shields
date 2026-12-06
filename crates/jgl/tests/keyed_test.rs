//! Exhaustively compare `keyed::copy` against a scalar pixel loop across
//! row widths, alignments, key densities, key runs, and destination
//! fills.

use civ3_jgl::keyed;
use rand_mt::Mt;

fn pixel_loop(to: &mut [u8], from: &[u8], n: u32, key: u16) {
	for k in 0..n as usize {
		let pixel = u16::from_le_bytes([from[2 * k], from[2 * k + 1]]);
		if pixel != key {
			to[2 * k..2 * k + 2].copy_from_slice(&pixel.to_le_bytes());
		}
	}
}

#[test]
fn keyed_copy_matches_the_pixel_loop() {
	const KEY: u16 = 0x7c1f;
	let mut random = Mt::new(1);
	let (mut failures, mut checked) = (0, 0);
	for n in 0..=300u32 {
		for offset in 0..4usize {
			for quarters in 0..=5u32 {
				// The source at odd addresses too, and bytes either side of
				// the destination's row, which the copy must not touch.
				let mut from = vec![0u8; 2 * n as usize + offset];
				let row = &mut from[offset..];
				// Five quarters: runs of key and drawn pixels of random
				// lengths, as a sprite's edges have them.
				let mut keyed = false;
				let mut run = 0u32;
				for k in 0..n as usize {
					if quarters == 5 {
						let was = run;
						run = run.wrapping_sub(1);
						if was == 0 {
							keyed = !keyed;
							run = 1 + random.next_u32() % 40;
						}
					}
					let is_key = if quarters == 5 {
						keyed
					} else {
						random.next_u32() % 4 < quarters
					};
					let pixel = if is_key {
						KEY
					} else {
						random.next_u32() as u16
					};
					row[2 * k..2 * k + 2].copy_from_slice(&pixel.to_le_bytes());
				}
				let row = &from[offset..];
				// A fill of -1 is random bytes, the same in both rows.
				for fill in [0x00i32, 0xa5, -1] {
					let mut want = vec![fill as u8; 2 * n as usize + 64];
					if fill < 0 {
						for b in &mut want {
							*b = random.next_u32() as u8;
						}
					}
					let mut got = want.clone();
					pixel_loop(&mut want[32..], row, n, KEY);
					keyed::copy(&mut got[32..], row, n, KEY);
					checked += 1;
					if got != want {
						if failures < 10 {
							println!(
								"FAIL {n} pixels, offset {offset}, {quarters} quarters the key (5: runs), fill {fill}"
							);
						}
						failures += 1;
					}
				}
			}
		}
	}
	println!("{failures} of {checked} rows differ");
	assert_eq!(failures, 0);
}
