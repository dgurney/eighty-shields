//! MSVC 6's qsort (0x0064aa7a): its median-less quicksort with an insertion
//! of the largest into place below 9 elements, so equal elements end in the
//! original's order (which `map_sort_continents` shows) and the comparator
//! is called on the same pairs in the same order, as the game's comparators
//! can have effects of their own.

const CUTOFF: usize = 8;

/// Sorts `array` by `compare` (negative, zero or positive, as C's), as the
/// original's qsort does.
pub fn qsort<T, F: FnMut(&T, &T) -> i32>(array: &mut [T], mut compare: F) {
	let num = array.len();
	if num < 2 {
		return;
	}
	let mut stack: Vec<(usize, usize)> = Vec::new();
	let (mut lo, mut hi) = (0usize, num - 1);
	loop {
		let size = hi - lo + 1;
		let mut done = true;
		if size <= CUTOFF {
			shortsort(array, lo, hi, &mut compare);
		} else {
			// The middle element as the pivot, at the front.
			array.swap(lo + (size >> 1), lo);
			let (mut loguy, mut higuy) = (lo, hi + 1);
			loop {
				loop {
					loguy += 1;
					if loguy > hi || compare(&array[loguy], &array[lo]) > 0 {
						break;
					}
				}
				loop {
					higuy -= 1;
					if higuy <= lo || compare(&array[higuy], &array[lo]) < 0 {
						break;
					}
				}
				if higuy < loguy {
					break;
				}
				array.swap(loguy, higuy);
			}
			array.swap(lo, higuy);
			// The larger part waits; the smaller is sorted next. The
			// original compares byte distances, higuy - 1 - lo against
			// hi - loguy, which is the comparison of these counts.
			if higuy as i64 - lo as i64 > hi as i64 - loguy as i64 {
				if lo + 1 < higuy {
					stack.push((lo, higuy - 1));
				}
				if loguy < hi {
					lo = loguy;
					done = false;
				}
			} else {
				if loguy < hi {
					stack.push((loguy, hi));
				}
				if lo + 1 < higuy {
					hi = higuy - 1;
					done = false;
				}
			}
		}
		if !done {
			continue;
		}
		match stack.pop() {
			Some((l, h)) => (lo, hi) = (l, h),
			None => break,
		}
	}
}

// Each time the largest of [lo, hi] (the last of equals but the first
// found) to the top.
fn shortsort<T, F: FnMut(&T, &T) -> i32>(
	array: &mut [T],
	lo: usize,
	mut hi: usize,
	compare: &mut F,
) {
	while hi > lo {
		let mut largest = lo;
		for p in lo + 1..=hi {
			if compare(&array[p], &array[largest]) > 0 {
				largest = p;
			}
		}
		array.swap(largest, hi);
		hi -= 1;
	}
}

#[cfg(test)]
mod tests;
