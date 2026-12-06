//! Heap objects and the handles that stand for the original's pointers to
//! them.
//!
//! Every kind of object the original allocates and points to lives in an
//! `Arena<T>` of its owner state, and a pointer to one is a `Handle<T>`: the
//! object's slot and the slot's generation, so a handle to an object that
//! has since been removed is caught instead of read. A slot freed by a
//! removal is the next one `insert` uses (the most recently freed first),
//! so the same sequence of inserts and removals gives the same handles on
//! every run.

use std::cmp::Ordering;
use std::fmt;
use std::hash::{Hash, Hasher};
use std::marker::PhantomData;
use std::ops::{Index, IndexMut};

/// An object of an `Arena<T>`: its slot and that slot's generation.
pub struct Handle<T> {
	index: u32,
	generation: u32,
	kind: PhantomData<fn() -> T>,
}

impl<T> Handle<T> {
	/// A handle from its parts (for tables kept outside the arena, such as a
	/// save's object order).
	pub const fn from_parts(index: u32, generation: u32) -> Self {
		Self {
			index,
			generation,
			kind: PhantomData,
		}
	}
	pub const fn index(self) -> u32 {
		self.index
	}
	pub const fn generation(self) -> u32 {
		self.generation
	}
	/// The same slot and generation as a handle of another kind, for an
	/// object that the original reaches through a base class's pointer.
	pub const fn cast<U>(self) -> Handle<U> {
		Handle::from_parts(self.index, self.generation)
	}
}

impl<T> Clone for Handle<T> {
	fn clone(&self) -> Self {
		*self
	}
}
impl<T> Copy for Handle<T> {}
impl<T> PartialEq for Handle<T> {
	fn eq(&self, other: &Self) -> bool {
		self.index == other.index && self.generation == other.generation
	}
}
impl<T> Eq for Handle<T> {}
impl<T> PartialOrd for Handle<T> {
	fn partial_cmp(&self, other: &Self) -> Option<Ordering> {
		Some(self.cmp(other))
	}
}
impl<T> Ord for Handle<T> {
	fn cmp(&self, other: &Self) -> Ordering {
		(self.index, self.generation).cmp(&(other.index, other.generation))
	}
}
impl<T> Hash for Handle<T> {
	fn hash<H: Hasher>(&self, state: &mut H) {
		self.index.hash(state);
		self.generation.hash(state);
	}
}
impl<T> fmt::Debug for Handle<T> {
	fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
		write!(
			f,
			"Handle<{}>({}@{})",
			short_type_name::<T>(),
			self.index,
			self.generation
		)
	}
}

fn short_type_name<T>() -> &'static str {
	let name = std::any::type_name::<T>();
	let name = name.split('<').next().unwrap_or(name);
	name.rsplit("::").next().unwrap_or(name)
}

#[derive(Clone)]
struct Slot<T> {
	generation: u32,
	value: Option<T>,
}

/// The objects of one kind, by handle.
#[derive(Clone)]
pub struct Arena<T> {
	slots: Vec<Slot<T>>,
	free: Vec<u32>,
	len: usize,
}

impl<T> Default for Arena<T> {
	fn default() -> Self {
		Self::new()
	}
}

impl<T> Arena<T> {
	pub const fn new() -> Self {
		Self {
			slots: Vec::new(),
			free: Vec::new(),
			len: 0,
		}
	}

	/// The number of objects.
	pub fn len(&self) -> usize {
		self.len
	}
	pub fn is_empty(&self) -> bool {
		self.len == 0
	}

	/// The object's handle: the most recently freed slot, or a new one.
	pub fn insert(&mut self, value: T) -> Handle<T> {
		self.len += 1;
		if let Some(index) = self.free.pop() {
			let slot = &mut self.slots[index as usize];
			slot.value = Some(value);
			return Handle::from_parts(index, slot.generation);
		}
		let index = u32::try_from(self.slots.len()).expect("an arena holds at most 2^32 objects");
		self.slots.push(Slot {
			generation: 0,
			value: Some(value),
		});
		Handle::from_parts(index, 0)
	}

	/// The object taken out, or None for a stale handle. Its slot's
	/// generation moves on, so every handle to it goes stale.
	pub fn remove(&mut self, handle: Handle<T>) -> Option<T> {
		let slot = self.slots.get_mut(handle.index as usize)?;
		if slot.generation != handle.generation {
			return None;
		}
		let value = slot.value.take()?;
		slot.generation = slot.generation.wrapping_add(1);
		self.free.push(handle.index);
		self.len -= 1;
		Some(value)
	}

	pub fn contains(&self, handle: Handle<T>) -> bool {
		self.get(handle).is_some()
	}

	pub fn get(&self, handle: Handle<T>) -> Option<&T> {
		let slot = self.slots.get(handle.index as usize)?;
		if slot.generation != handle.generation {
			return None;
		}
		slot.value.as_ref()
	}

	pub fn get_mut(&mut self, handle: Handle<T>) -> Option<&mut T> {
		let slot = self.slots.get_mut(handle.index as usize)?;
		if slot.generation != handle.generation {
			return None;
		}
		slot.value.as_mut()
	}

	/// Two different objects at once, both live; panics where the handles
	/// name one slot.
	pub fn get_pair_mut(&mut self, a: Handle<T>, b: Handle<T>) -> Option<(&mut T, &mut T)> {
		assert_ne!(a.index, b.index, "{a:?} and {b:?} are one object");
		let (low, high, swapped) = if a.index < b.index {
			(a, b, false)
		} else {
			(b, a, true)
		};
		let (head, tail) = self.slots.split_at_mut(high.index as usize);
		let first = head.get_mut(low.index as usize)?;
		let second = tail.first_mut()?;
		if first.generation != low.generation || second.generation != high.generation {
			return None;
		}
		let (x, y) = (first.value.as_mut()?, second.value.as_mut()?);
		Some(if swapped { (y, x) } else { (x, y) })
	}

	/// The objects with their handles, in slot order.
	pub fn iter(&self) -> impl Iterator<Item = (Handle<T>, &T)> {
		self.slots.iter().enumerate().filter_map(|(i, slot)| {
			let value = slot.value.as_ref()?;
			Some((Handle::from_parts(i as u32, slot.generation), value))
		})
	}

	pub fn iter_mut(&mut self) -> impl Iterator<Item = (Handle<T>, &mut T)> {
		self.slots.iter_mut().enumerate().filter_map(|(i, slot)| {
			let generation = slot.generation;
			let value = slot.value.as_mut()?;
			Some((Handle::from_parts(i as u32, generation), value))
		})
	}

	/// The handles of the objects, in slot order.
	pub fn handles(&self) -> Vec<Handle<T>> {
		self.iter().map(|(handle, _)| handle).collect()
	}

	/// Every object removed, as `remove` of each in slot order would leave
	/// the arena.
	pub fn clear(&mut self) {
		for index in 0..self.slots.len() {
			let slot = &mut self.slots[index];
			if slot.value.take().is_some() {
				slot.generation = slot.generation.wrapping_add(1);
				self.free.push(index as u32);
			}
		}
		self.len = 0;
	}

	#[track_caller]
	fn stale(&self, handle: Handle<T>) -> ! {
		panic!("stale handle {handle:?}: its object has been removed")
	}
}

impl<T> Index<Handle<T>> for Arena<T> {
	type Output = T;
	#[track_caller]
	fn index(&self, handle: Handle<T>) -> &T {
		match self.get(handle) {
			Some(value) => value,
			None => self.stale(handle),
		}
	}
}

impl<T> IndexMut<Handle<T>> for Arena<T> {
	#[track_caller]
	fn index_mut(&mut self, handle: Handle<T>) -> &mut T {
		if self.get(handle).is_none() {
			self.stale(handle);
		}
		self.get_mut(handle).unwrap()
	}
}

impl<T: fmt::Debug> fmt::Debug for Arena<T> {
	fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
		f.debug_map().entries(self.iter()).finish()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn handles_go_stale_and_slots_come_back() {
		let mut arena = Arena::new();
		let a = arena.insert("a");
		let b = arena.insert("b");
		let c = arena.insert("c");
		assert_eq!(arena.len(), 3);
		assert_eq!(arena[b], "b");
		assert_eq!(arena.remove(b), Some("b"));
		assert_eq!(arena.remove(b), None);
		assert!(!arena.contains(b));
		assert_eq!(arena.get(b), None);
		arena.remove(a);
		// The most recently freed first.
		let d = arena.insert("d");
		assert_eq!((d.index(), d.generation()), (0, 1));
		let e = arena.insert("e");
		assert_eq!((e.index(), e.generation()), (1, 1));
		assert_ne!(e, b);
		assert!(b < e);
		assert_eq!(
			arena.iter().map(|(_, v)| *v).collect::<Vec<_>>(),
			["d", "e", "c"]
		);
		*arena.get_mut(c).unwrap() = "C";
		arena[d] = "D";
		let (x, y) = arena.get_pair_mut(c, d).unwrap();
		std::mem::swap(x, y);
		assert_eq!(arena.handles(), [d, e, c]);
		assert_eq!(arena[c], "D");
		assert_eq!(format!("{c:?}"), "Handle<&str>(2@0)");
		arena.clear();
		assert!(arena.is_empty());
		assert_eq!(arena.insert("f"), Handle::from_parts(2, 1));
	}

	#[test]
	#[should_panic(expected = "stale handle Handle<i32>(0@0)")]
	fn indexing_a_stale_handle_panics() {
		let mut arena = Arena::new();
		let a = arena.insert(1i32);
		arena.remove(a);
		let _ = arena[a];
	}
}
