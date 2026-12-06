//! What the code of the scenario's records shares: the resizes of the
//! sections' arrays, and the blocks that the records allocate.
//!
//! The original's operator new fails for a request of more than 0xffffffe0
//! bytes (the heap's limit), and its callers then leave the array null;
//! here a request is that many bytes counted without the original's 32-bit
//! wrap, so a count from a damaged file whose bytes would wrap gets no
//! array rather than a small one that the original then runs past.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::{file_length, ftell};
use civ3_base::layout::OriginalLayout;

/// The most bytes the original's heap gives (_heap_alloc's limit).
const most_bytes: u64 = 0xffff_ffe0;

/// Whether operator new gives a block of `count` items of `V` and `extra`
/// bytes more.
fn allocates<V: OriginalLayout>(count: u32, extra: u32) -> bool {
	u64::from(count) * u64::from(V::LAYOUT.size) + u64::from(extra) <= most_bytes
}

/// operator new's block of `count` items of `T`, each `value`, as the
/// records' allocations fill theirs: none where the heap gives no block.
pub fn new_block<T: Clone + OriginalLayout>(count: u32, value: T) -> Option<Vec<T>> {
	allocates::<T>(count, 0).then(|| vec![value; count as usize])
}

/// The resize of a section's array of records with a destructor (PRTO's,
/// TERR's, RACE's and the map's sections' and LEAD's), the scenario's
/// method: the records ended and the array freed, then `count` records made
/// by `make` (the records' constructor) in an array with the count before
/// it (none for 0 or less, or if the allocation fails); the array and its
/// count are the scenario's fields. The original leaves operator delete's
/// eax, or the constructor iterator's count, which no caller reads; here the
/// count made, or 0.
pub fn resize_array<V: OriginalLayout>(
	array: &mut Option<Vec<V>>,
	count_field: &mut i32,
	count: i32,
	make: impl FnMut() -> V,
) -> u32 {
	*array = None;
	let mut result = 0;
	// new[]'s block has the count before the records.
	if count > 0 && allocates::<V>(count as u32, 4) {
		*array = Some(std::iter::repeat_with(make).take(count as usize).collect());
		result = count as u32;
	}
	*count_field = count;
	result
}

/// The resize of a section's array of records without a destructor
/// (BLDG's, TECH's, CTZN's and GOOD's), as resize_array's: the array freed,
/// then `count` records, each made by its constructor in a loop of the
/// original's (none for 0 or less, or if the allocation fails).
pub fn resize_records<V: OriginalLayout>(
	array: &mut Option<Vec<V>>,
	count_field: &mut i32,
	count: i32,
	make: impl FnMut() -> V,
) {
	*array = None;
	if count > 0 && allocates::<V>(count as u32, 0) {
		*array = Some(std::iter::repeat_with(make).take(count as usize).collect());
	}
	*count_field = count;
}

/// The record at `index` of a section's array where the array has it. The
/// original writes and reads some records by an index it does not check
/// against the array (a file's count past what the reader made, an id past
/// the count); those reads and writes go nowhere here.
pub fn record_at<V>(array: &mut Option<Vec<V>>, index: usize) -> Option<&mut V> {
	array.as_mut().and_then(|records| records.get_mut(index))
}

/// A record read by `read` from `file` into the array's record at `index`,
/// or, where the array has none there (the original reads it past the
/// array), into a record of its own that goes after: the file moves on as
/// the original's does. Past the array with the file's position at or past
/// its end, no read could take anything from it, and none is made: false,
/// on which the section's loop ends, where a count far past the records the
/// heap gave (whose null array the original faults on) would read the
/// file's end over and over.
pub fn read_record<V: Default>(
	array: &mut Option<Vec<V>>,
	index: usize,
	file: &mut CrtFile,
	read: impl FnOnce(&mut V, &mut CrtFile),
) -> bool {
	match record_at(array, index) {
		Some(record) => read(record, file),
		None if ftell(file) as u32 >= file_length(file) => return false,
		None => read(&mut V::default(), file),
	}
	true
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn resizes() {
		let (mut array, mut count) = (Some(vec![1i32, 2]), 2);
		assert_eq!(resize_array(&mut array, &mut count, 3, || 7), 3);
		assert_eq!((array.as_deref(), count), (Some(&[7, 7, 7][..]), 3));
		resize_records(&mut array, &mut count, -1, || 0);
		assert_eq!((array.as_deref(), count), (None, -1));
		// A count whose bytes pass the heap's limit gets no array.
		assert_eq!(resize_array(&mut array, &mut count, 0x3fff_fff8, || 0), 0);
		assert_eq!((array.as_deref(), count), (None, 0x3fff_fff8));
		assert_eq!(new_block(2u32, -1i32).as_deref(), Some(&[-1, -1][..]));
		assert_eq!(new_block(0x4000_0001u32, 0i32), None);
		assert!(record_at(&mut Some(vec![1, 2]), 2).is_none());
	}
}
