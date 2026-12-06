use super::*;
use civ3_base::hash::Hasher;

fn state(v: &IntVector) -> (Vec<i32>, u32, bool) {
	(v.items().to_vec(), v.end, v.first.is_some())
}

#[test]
fn resize_grows_as_msvc_6_does() {
	let mut v = IntVector::new();
	assert_eq!(v.size(), 0);
	// A vector without a block that resizes to none makes none.
	v.resize(0, 1);
	assert_eq!(state(&v), (vec![], 0, false));
	// No room: a block of what it needs.
	v.resize(3, 7);
	assert_eq!(state(&v), (vec![7, 7, 7], 3, true));
	// No room for 2 more: twice its size, its 3 being more than the 2.
	v.resize(5, 9);
	assert_eq!(state(&v), (vec![7, 7, 7, 9, 9], 6, true));
	// Room: filled in place.
	v.resize(6, 1);
	assert_eq!(state(&v), (vec![7, 7, 7, 9, 9, 1], 6, true));
	// Smaller: cut, the block kept.
	v.resize(2, 0);
	assert_eq!(state(&v), (vec![7, 7], 6, true));
	assert_eq!(v.size(), 2);
	// No room for 10 more of a size of 2: what it needs.
	v.resize_entry(12, 4);
	assert_eq!(
		state(&v),
		(vec![7, 7, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4], 12, true)
	);
}

#[test]
fn insert_moves_the_rest_up() {
	let mut v = IntVector::new();
	// Nothing at all into nothing.
	v.insert(0, 0, 1);
	assert_eq!(state(&v), (vec![], 0, false));
	v.insert(0, 2, 5);
	assert_eq!(state(&v), (vec![5, 5], 2, true));
	v.resize(4, 6);
	assert_eq!(state(&v), (vec![5, 5, 6, 6], 4, true));
	// No room for 1: twice the size of 4.
	v.insert(1, 1, 8);
	assert_eq!(state(&v), (vec![5, 8, 5, 6, 6], 8, true));
	// Room, the moved elements past the old end.
	v.insert(4, 2, 3);
	assert_eq!(state(&v), (vec![5, 8, 5, 6, 3, 3, 6], 8, true));
	// Room, the moved elements within it.
	v.insert(0, 1, 2);
	assert_eq!(state(&v), (vec![2, 5, 8, 5, 6, 3, 3, 6], 8, true));
	// No room for more than its size: what it needs.
	v.insert(8, 9, 0);
	assert_eq!(v.end, 17);
	assert_eq!(v.size(), 17);
}

#[test]
fn erase_moves_the_rest_down() {
	let mut v = IntVector::new();
	v.insert(0, 1, 1);
	v.insert(1, 1, 2);
	v.insert(2, 1, 3);
	v.insert(3, 1, 4);
	assert_eq!(state(&v), (vec![1, 2, 3, 4], 4, true));
	assert_eq!(v.erase(1, 3), 1);
	assert_eq!(state(&v), (vec![1, 4], 4, true));
	*int_vector_at(&mut v, 1) = 9;
	assert_eq!(v.items(), [1, 9]);
}

#[test]
fn assign_keeps_a_block_with_room() {
	let mut from = IntVector::new();
	from.resize(3, 5);
	let mut to = IntVector::new();
	to.resize(5, 1);
	to.resize(1, 0);
	// Room for them: copied into the block.
	to.assign(&from);
	assert_eq!(state(&to), (vec![5, 5, 5], 5, true));
	// No room: a block of their count.
	let mut small = IntVector::new();
	small.resize(1, 0);
	small.assign(&to);
	assert_eq!(state(&small), (vec![5, 5, 5], 3, true));
	// From a vector without a block: none left, the block kept.
	small.assign(&IntVector::new());
	assert_eq!(state(&small), (vec![], 3, true));
}

#[test]
fn copy_writes_every_place() {
	let mut to = [0; 4];
	assert_eq!(copy(&[1, 2, 3], &mut to), 3);
	assert_eq!(to, [1, 2, 3, 0]);
}

fn dump(v: &IntVector) -> String {
	let mut out = Vec::new();
	let mut h = Hasher::with_dump(&mut out);
	h.field("v", v);
	drop(h);
	String::from_utf8(out).unwrap()
}

#[test]
fn the_hash_sees_the_elements() {
	let mut v = IntVector::new();
	assert_eq!(dump(&v), "v.items = empty buffer (null)\n");
	v.resize(2, 3);
	v.resize(0, 0);
	assert_eq!(dump(&v), "v.items = empty buffer\n");
	v.resize(2, 7);
	assert_eq!(dump(&v), "v.items[0] = 7\nv.items[1] = 7\n");
}
