use super::*;
use civ3_base::hash::Hasher;

fn unit(i: u32) -> UnitRef {
	UnitRef::from_parts(i, 0)
}

fn items(list: &TrashArray<UnitRef>) -> Vec<Option<UnitRef>> {
	(0..=list.last).map(|id| list.object(id)).collect()
}

fn free_list(list: &TrashArray<UnitRef>) -> Vec<i32> {
	let mut free = Vec::new();
	let mut at = list.free_head;
	while at != -1 {
		free.push(at);
		at = list.slots.as_ref().unwrap()[at as usize].next_free;
	}
	free
}

#[test]
fn a_new_list_has_no_slots() {
	let list = UnitList::new();
	assert_eq!(list.vtable, list_classes::UNIT_TRASH_ARRAY_VTABLE);
	assert!(list.slots.is_none());
	assert_eq!(
		(list.free_head, list.free_count, list.last, list.capacity),
		(-1, 0, -1, 0)
	);
	assert_eq!(list.object(0), None);
	assert_eq!(list.object(-1), None);
}

#[test]
fn insert_takes_free_slots_first() {
	let mut deferred = DeferredDeletions::new();
	let mut list = UnitList::new();
	let mut id = -1;
	assert_eq!(
		list.insert(&mut deferred, &mut id, || Some(unit(10))),
		Some(unit(10))
	);
	// The first insert makes 100 slots.
	assert_eq!((id, list.capacity, list.last), (0, 100, 0));
	let mut id = 5;
	assert_eq!(
		list.insert(&mut deferred, &mut id, || Some(unit(15))),
		Some(unit(15))
	);
	// The slots between become free, the highest first.
	assert_eq!(list.last, 5);
	assert_eq!(free_list(&list), [4, 3, 2, 1]);
	assert_eq!(list.free_count, 4);
	// An id already in use gives none, and makes nothing.
	let mut id = 5;
	assert_eq!(list.insert(&mut deferred, &mut id, || panic!("made")), None);
	// -1 takes the first free slot.
	let mut id = -1;
	assert_eq!(
		list.insert(&mut deferred, &mut id, || Some(unit(14))),
		Some(unit(14))
	);
	assert_eq!(id, 4);
	assert_eq!(free_list(&list), [3, 2, 1]);
	// A free slot that is not the first comes off the free list from its
	// middle.
	list.put(&mut deferred, 2, unit(12));
	assert_eq!(free_list(&list), [3, 1]);
	assert_eq!(list.free_count, 2);
	assert_eq!(
		items(&list),
		[
			Some(unit(10)),
			None,
			Some(unit(12)),
			None,
			Some(unit(14)),
			Some(unit(15))
		]
	);
	// A failed make leaves its slot taken and empty.
	let mut id = -1;
	assert_eq!(list.insert(&mut deferred, &mut id, || None), None);
	assert_eq!(id, 3);
	assert_eq!(free_list(&list), [1]);
	assert!(deferred.slots.is_none());
}

#[test]
fn put_over_an_object_defers_its_deletion() {
	let mut deferred = DeferredDeletions::new();
	let mut list = UnitList::new();
	list.put(&mut deferred, 0, unit(1));
	list.put(&mut deferred, 0, unit(2));
	assert_eq!(list.object(0), Some(unit(2)));
	// The deferred deletion's list made at its first use.
	assert_eq!(
		(deferred.capacity, deferred.last, deferred.free_count),
		(100, 0, 0)
	);
	assert_eq!(deferred.object(0), Some(Deferred::Unit(unit(1))));
}

#[test]
fn put_grows_by_doubling() {
	let mut deferred = DeferredDeletions::new();
	let mut list = UnitList::new();
	list.put(&mut deferred, 250, unit(1));
	assert_eq!(list.capacity, 400);
	assert_eq!(list.last, 250);
	assert_eq!(list.free_count, 250);
	assert_eq!(list.free_head, 249);
	assert_eq!(list.object(250), Some(unit(1)));
}

#[test]
fn clear_and_reset_hand_objects_over() {
	let mut deferred = DeferredDeletions::new();
	let mut list = UnitList::new();
	for i in 0..3 {
		list.put(&mut deferred, i, unit(i as u32));
	}
	// Deleted at once: given back in slot order.
	let mut copy = list.clone();
	assert_eq!(
		copy.clear(&mut deferred, false),
		[unit(0), unit(1), unit(2)]
	);
	assert_eq!(
		(copy.free_head, copy.free_count, copy.last, copy.capacity),
		(-1, 0, -1, 100)
	);
	assert!(deferred.slots.is_none());
	// Deferred.
	assert_eq!(list.clear(&mut deferred, true), []);
	assert_eq!(deferred.last, 2);
	assert_eq!(deferred.object(2), Some(Deferred::Unit(unit(2))));
	assert!(items(&list).is_empty());
	// A reset defers what it holds and makes new slots.
	list.put(&mut deferred, 1, unit(7));
	list.reset(&mut deferred, 8);
	assert_eq!((list.capacity, list.last, list.free_head), (8, -1, -1));
	assert_eq!(deferred.object(3), Some(Deferred::Unit(unit(7))));
	// The end of a list that owns its objects.
	list.put(&mut deferred, 0, unit(9));
	assert_eq!(list.delete_items(), [unit(9)]);
	assert!(list.slots.is_none());
}

#[test]
fn the_deferred_deletion_reuses_freed_slots() {
	let mut deferred = DeferredDeletions::new();
	deferred_delete(&mut deferred, None);
	assert!(deferred.slots.is_none());
	for i in 0..100 {
		deferred_delete(&mut deferred, Some(Deferred::Unit(unit(i))));
	}
	assert_eq!(deferred.capacity, 100);
	// Full: grown.
	deferred_delete(
		&mut deferred,
		Some(Deferred::City(CityRef::from_parts(0, 0))),
	);
	assert_eq!((deferred.capacity, deferred.last), (200, 100));
	// A slot freed as the flush frees it is taken first.
	let head = deferred.free_head;
	let slots = deferred.slots.as_mut().unwrap();
	slots[7].item = None;
	slots[7].next_free = head;
	deferred.free_head = 7;
	deferred.free_count += 1;
	deferred_delete(&mut deferred, Some(Deferred::Unit(unit(70))));
	assert_eq!(deferred.object(7), Some(Deferred::Unit(unit(70))));
	assert_eq!((deferred.free_head, deferred.free_count), (-1, 0));
}

#[test]
fn the_hash_sees_slots_as_their_objects_item_bases() {
	let mut deferred = DeferredDeletions::new();
	let mut list = UnitList::new();
	list.reset(&mut deferred, 2);
	list.put(&mut deferred, 1, unit(3));
	let mut out = Vec::new();
	let mut h = Hasher::with_dump(&mut out);
	h.object(civ3_base::hash::ObjectKey::of(unit(3)), "unit", -1, 1);
	h.field("list", &list);
	drop(h);
	assert_eq!(
		String::from_utf8(out).unwrap(),
		"list.vtable = 0x66cae8\n\
		 list.free_head = 0\n\
		 list.free_count = 1\n\
		 list.last = 1\n\
		 list.capacity = 2\n\
		 list.slots[0].next_free = -1\n\
		 list.slots[0].item = null\n\
		 list.slots[1].next_free = -1\n\
		 list.slots[1].item = unit[1]+0x1c\n"
	);
}
