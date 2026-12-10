//! Reference test vectors for qsort: each line of `qsort.txt` is a count
//! of items whose keys an LCG draws below `keys`, the items' final order
//! by their first positions, and the comparator's calls (their number,
//! FNV-1a 64 of the pairs of positions, and for up to ten items the pairs
//! themselves).

use super::*;
use crate::hash::{FNV_BASIS, fnv1a64};

#[derive(Clone, Copy, Debug)]
struct Item {
	key: i32,
	id: i32,
}

#[test]
fn order_and_comparisons_match_msvc_qsort() {
	let mut seed = 12345u32;
	let mut next = || {
		seed = seed.wrapping_mul(1_103_515_245).wrapping_add(12345);
		seed >> 16
	};
	for line in include_str!("qsort.txt").lines() {
		let words: Vec<&str> = line.split(' ').collect();
		let n: usize = words[1].parse().unwrap();
		let keys: u32 = words[2].parse().unwrap();
		let mut items: Vec<Item> = (0..n)
			.map(|i| Item {
				key: (next() % keys) as i32,
				id: i as i32,
			})
			.collect();
		let mut calls = Vec::new();
		qsort(&mut items, |a, b| {
			calls.push((a.id, b.id));
			a.key.cmp(&b.key) as i32
		});
		let order: Vec<String> = items.iter().map(|it| it.id.to_string()).collect();
		let calls_at = words.iter().position(|w| *w == "calls").unwrap();
		assert_eq!(order, words[4..calls_at], "order of {line}");
		let hash = calls.iter().fold(FNV_BASIS, |h, (a, b)| {
			let mut pair = a.to_le_bytes().to_vec();
			pair.extend_from_slice(&b.to_le_bytes());
			fnv1a64(&pair, h)
		});
		assert_eq!(
			calls.len().to_string(),
			words[calls_at + 1],
			"calls of {line}"
		);
		assert_eq!(
			format!("{hash:016x}"),
			words[calls_at + 2],
			"calls of {line}"
		);
		if let Some(seq) = words.iter().position(|w| *w == "seq") {
			let pairs: Vec<String> = calls.iter().map(|(a, b)| format!("{a},{b}")).collect();
			assert_eq!(pairs, words[seq + 1..], "calls of {line}");
		}
	}
}

#[test]
fn equal_keys_move_as_the_originals_do() {
	// Below nine items each round takes the first largest found to the
	// top, so equals do not keep their order.
	let mut v = [(1, 'a'), (0, 'b'), (1, 'c'), (0, 'd')];
	qsort(&mut v, |x, y| x.0 - y.0);
	assert_eq!(v, [(0, 'b'), (0, 'd'), (1, 'c'), (1, 'a')]);
}
