//! The original `DTrashArray<T>` stores game objects by ID. Each object embeds
//! a `Trash` base so it can survive removal until deferred deletion runs.
//! A list is a growable array of slots,
//! each free (on a list of the free ones) or holding an object. The cities,
//! the units and each city's citizens are kept in one; an object's id is
//! its slot. The objects derive from a base with only a vptr, whose address
//! the original's slot holds: it is at `ITEM_BASE` in each of them, and a
//! slot here holds the object's handle, which hashes as that address.
//!
//! Deferred deletion takes an object out of its list and puts its handle on
//! the deferred-deletion list; the object stays in its arena until
//! `deferred_deletions_flush` deletes it, so what the original reads after
//! a unit's death still reads it.

use std::ops::{Deref, DerefMut};

use civ3_base::hash::{Hasher, ObjectKey, Target, Visit};
use civ3_base::layout::{Layout, OriginalLayout, PointerLayout, SaveBytes};
use civ3_base::{Fields, Handle, Vtable};

use crate::city::{Citizen, CitizenRef, City, CityRef};
use crate::list_classes;
use crate::map::{Continent, ContinentRef};
use crate::state::Cx;
use crate::tile::{MapBuilding, MapBuildingRef};
use crate::unit::{Unit, UnitRef};

/// The common base's offset in every object a list holds: after its
/// DataIO.
pub const ITEM_BASE: u32 = 0x1c;

/// The capacity a list without slots starts with.
pub const START_CAPACITY: u32 = 100;

/// The common list-item base at `ITEM_BASE` (trash_item_vtable): the
/// item's class, whose vtable's slot 0 is the deleting destructor of the
/// object it is in.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct TrashItem {
	pub vtable: Vtable,
}

/// What a list holds: an object's handle, which its slot points to at the
/// object's list-item base.
pub trait ListItem: Copy + PartialEq + PointerLayout + 'static {
	/// The object's list-item base, which the original's slot points to.
	fn item_target(self) -> Target;
	/// The object as the deferred deletion holds it.
	fn deferred(self) -> Deferred;
}

fn item_base<T: 'static>(handle: Handle<T>) -> Target {
	Target::Object {
		key: ObjectKey::of(handle),
		offset: ITEM_BASE,
	}
}

/// An object that waits in the deferred deletion: any object a list holds.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Deferred {
	Unit(UnitRef),
	City(CityRef),
	Citizen(CitizenRef),
	Continent(ContinentRef),
	MapBuilding(MapBuildingRef),
}
civ3_base::pointer_layout!(Deferred);

impl ListItem for Deferred {
	fn item_target(self) -> Target {
		match self {
			Deferred::Unit(h) => item_base(h),
			Deferred::City(h) => item_base(h),
			Deferred::Citizen(h) => item_base(h),
			Deferred::Continent(h) => item_base(h),
			Deferred::MapBuilding(h) => item_base(h),
		}
	}
	fn deferred(self) -> Deferred {
		self
	}
}

macro_rules! list_item {
	($($kind:ident: $handle:ty),* $(,)?) => {$(
		impl ListItem for $handle {
			fn item_target(self) -> Target {
				item_base(self)
			}
			fn deferred(self) -> Deferred {
				Deferred::$kind(self)
			}
		}
	)*};
}
list_item!(Unit: UnitRef, City: CityRef, Citizen: CitizenRef, Continent: ContinentRef, MapBuilding: MapBuildingRef);

/// A slot: in use with next_free -1, else the next free slot or -1.
#[derive(Clone, Copy, Fields)]
#[save(none)]
pub struct TrashSlot<H: ListItem> {
	/// 0x0
	pub next_free: i32,
	/// 0x4, the object (its list-item base in the original), or none
	#[hash(custom)]
	pub item: Option<H>,
}

impl<H: ListItem> TrashSlot<H> {
	/// Free and empty, as the list's makers leave a slot.
	pub const EMPTY: Self = Self {
		next_free: -1,
		item: None,
	};
}

impl<H: ListItem> Default for TrashSlot<H> {
	fn default() -> Self {
		Self {
			next_free: 0,
			item: None,
		}
	}
}

// A slot's item is its object's list-item base, which resolves to the
// object, hashed apart.
impl<H: ListItem> Visit for TrashSlot<H> {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.reference(
			"item",
			self.item.map_or(Target::Null, ListItem::item_target),
		);
	}
}

/// The list. Each kind of list is a class of its own (the newtypes below),
/// whose vtable's one slot is its scalar deleting destructor.
#[derive(Clone, Fields)]
pub struct TrashArray<H: ListItem> {
	pub vtable: Vtable,
	/// 0x04, `capacity` of them, or none
	#[hash(custom)]
	pub slots: Option<Vec<TrashSlot<H>>>,
	/// 0x08, the first free slot below `last`, or -1
	pub free_head: i32,
	/// 0x0c
	pub free_count: i32,
	/// 0x10, the highest slot in use, or -1
	pub last: i32,
	/// 0x14
	pub capacity: i32,
}

impl<H: ListItem> Default for TrashArray<H> {
	fn default() -> Self {
		Self {
			vtable: Vtable::NONE,
			slots: None,
			free_head: 0,
			free_count: 0,
			last: 0,
			capacity: 0,
		}
	}
}

// TrashArray::clear, Unit::kill and the city reader remove or replace a slot
// when they hand its item to deferred deletion. Occupied slots retain their
// objects through the checkpoint, including a city's citizens.
impl<H: ListItem> Visit for TrashArray<H> {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array("slots", self.slots.as_deref(), i64::from(self.capacity));
	}
}

fn new_slots<H: ListItem>(capacity: i32) -> Vec<TrashSlot<H>> {
	vec![TrashSlot::EMPTY; capacity.max(0) as usize]
}

impl<H: ListItem> TrashArray<H> {
	/// Empty, with no slots, of the kind whose vtable is `vtable` (the base's
	/// constructor, then the kind's vtable).
	pub fn new(vtable: Vtable) -> Self {
		Self {
			vtable,
			slots: None,
			free_head: -1,
			free_count: 0,
			last: -1,
			capacity: 0,
		}
	}

	/// No free slots and none in use.
	fn empty(&mut self) {
		self.free_head = -1;
		self.free_count = 0;
		self.last = -1;
	}

	fn slot(&mut self, id: i32) -> &mut TrashSlot<H> {
		let slots = self.slots.as_mut().expect("a list's slots");
		&mut slots[id as usize]
	}

	/// The object with the id, or none, as the game's lookup does it
	/// (trash_array::object 0x00437870, and inlined at hundreds of places):
	/// none without slots, below 0, above `last` or in an empty slot.
	pub fn object(&self, id: i32) -> Option<H> {
		let slots = self.slots.as_ref()?;
		if id < 0 || id > self.last {
			return None;
		}
		slots[id as usize].item
	}

	/// The end of the lists that own their objects (their destructors):
	/// where it has slots, its last and free ones none and its count 0, each
	/// slot's id none and cleared, and the slots freed. The objects, which
	/// the original deletes as it clears each slot (its slot 0 with 1), are
	/// given back in slot order for the caller to delete.
	pub fn delete_items(&mut self) -> Vec<H> {
		let mut deleted = Vec::new();
		let Some(mut slots) = self.slots.take() else {
			return deleted;
		};
		self.free_head = -1;
		self.free_count = 0;
		self.last = -1;
		for slot in slots.iter_mut().take(self.capacity.max(0) as usize) {
			slot.next_free = -1;
			if let Some(item) = slot.item.take() {
				deleted.push(item);
			}
		}
		deleted
	}

	/// The list made of `capacity` free slots, its objects handed to the
	/// deferred deletion and its old slots given back first.
	pub fn reset(&mut self, deferred: &mut DeferredDeletions, capacity: i32) {
		if let Some(mut slots) = self.slots.take() {
			self.empty();
			for slot in slots.iter_mut().take(self.capacity.max(0) as usize) {
				slot.next_free = -1;
				if let Some(item) = slot.item.take() {
					deferred_delete(deferred, Some(item.deferred()));
				}
			}
		}
		self.capacity = capacity;
		self.slots = Some(new_slots(capacity));
		self.empty();
	}

	/// Its capacity doubled: the slots copied into new ones, the rest free
	/// and empty, the old given back.
	pub fn grow(&mut self) {
		let old = self.capacity;
		self.capacity = old * 2;
		let mut slots = new_slots(self.capacity);
		if let Some(from) = self.slots.as_ref() {
			for (to, from) in slots.iter_mut().zip(from.iter()).take(old.max(0) as usize) {
				*to = *from;
			}
		}
		self.slots = Some(slots);
	}

	/// Every slot emptied, its object handed to the deferred deletion where
	/// `defer`, else deleted (its vtable's slot 0, with 1); no free list. The
	/// objects to delete are given back in slot order for the caller to
	/// delete.
	pub fn clear(&mut self, deferred: &mut DeferredDeletions, defer: bool) -> Vec<H> {
		let mut deleted = Vec::new();
		self.empty();
		let capacity = self.capacity.max(0) as usize;
		let Some(slots) = self.slots.as_mut() else {
			return deleted;
		};
		for slot in slots.iter_mut().take(capacity) {
			slot.next_free = -1;
			if let Some(item) = slot.item.take() {
				if defer {
					deferred_delete(deferred, Some(item.deferred()));
				} else {
					deleted.push(item);
				}
			}
		}
		deleted
	}

	/// An object put in the list as the game's makers inline the list's
	/// insert (the airbases', radar towers' and outposts' and a player's new
	/// city): at `id`, or for -1 in the first free slot or a new one, which
	/// `id` then is. None where `id` names an object already or where `make`,
	/// which makes it in its arena, gives none (no memory). A slot at or below
	/// `last` that holds an object has it handed to the deferred deletion.
	pub fn insert(
		&mut self,
		deferred: &mut DeferredDeletions,
		id: &mut i32,
		make: impl FnOnce() -> Option<H>,
	) -> Option<H> {
		if *id < 0 {
			if self.slots.is_none() {
				self.reset(deferred, START_CAPACITY as i32);
			}
			if self.last == self.capacity - 1 && self.free_count == 0 {
				self.grow();
			}
			if self.free_count > 0 {
				*id = self.free_head;
				self.free_head = self.slot(*id).next_free;
				self.free_count -= 1;
			} else {
				self.last += 1;
				*id = self.last;
			}
			let made = make();
			let slot = self.slot(*id);
			slot.item = made;
			slot.next_free = -1;
			return made;
		}
		if self.object(*id).is_some() {
			return None;
		}
		let made = make()?;
		self.put(deferred, *id, made);
		Some(made)
	}

	/// An object put in the list at `id`, as insert does for an id and the
	/// save's reader inlines it for each object it reads: the list's slots
	/// made where it has none; where the slot is at or below `last` and holds
	/// an object, that object handed to the deferred deletion and this one put
	/// in its place; else the list grown to hold `id`, the slots between its
	/// last and `id` made free, and the slot taken off the free list.
	pub fn put(&mut self, deferred: &mut DeferredDeletions, id: i32, object: H) {
		if self.slots.is_none() {
			self.reset(deferred, START_CAPACITY as i32);
		}
		if id <= self.last
			&& let Some(old) = self.slot(id).item
		{
			deferred_delete(deferred, Some(old.deferred()));
			self.slot(id).item = Some(object);
			return;
		}
		while id > self.capacity - 1 {
			self.grow();
		}
		// The slots between the last and this one become free.
		if id > self.last {
			let mut free = self.last + 1;
			while free != id {
				self.last = free;
				let head = self.free_head;
				self.slot(free).next_free = head;
				self.free_count += 1;
				self.free_head = free;
				free += 1;
			}
			self.last = id;
		}
		self.slot(id).item = Some(object);
		// Taken off the free list if it is on it.
		if self.free_head != -1 {
			let next = self.slot(id).next_free;
			if self.free_head == id {
				self.free_head = next;
				self.free_count -= 1;
			} else {
				let mut at = self.free_head;
				while at != -1 {
					let before = self.slot(at);
					if before.next_free == id {
						before.next_free = next;
						self.free_count -= 1;
						break;
					}
					at = before.next_free;
				}
			}
		}
		self.slot(id).next_free = -1;
	}
}

/// An object's list-item base put in the list that deferred_deletions_flush
/// deletes later: in a free slot, else after the last, the list made at its
/// first use and grown where it is full. None for none.
pub fn deferred_delete(list: &mut DeferredDeletions, item: Option<Deferred>) {
	let Some(item) = item else {
		return;
	};
	if list.slots.is_none() {
		list.capacity = START_CAPACITY as i32;
		list.slots = Some(new_slots(list.capacity));
		list.empty();
	}
	if list.last == list.capacity - 1 && list.free_count == 0 {
		list.grow();
	}
	let id = if list.free_count <= 0 {
		list.last += 1;
		list.last
	} else {
		list.free_count -= 1;
		let id = list.free_head;
		list.free_head = list.slot(id).next_free;
		id
	};
	let slot = list.slot(id);
	slot.item = Some(item);
	slot.next_free = -1;
}

/// The game's lookup (0x00437870): TrashArray::object.
pub fn object<H: ListItem>(list: &TrashArray<H>, id: i32) -> Option<H> {
	list.object(id)
}

/// deferred_deletions_flush(): each object handed to the deferred deletion
/// deleted (its slot 0 with 1), its slot freed first, as the turns and the
/// saves' loads do between their steps. A deletion may defer more, which
/// the loop's bound, read again each time, takes in.
pub fn deferred_deletions_flush(cx: &mut Cx<'_>) {
	let mut i = 0;
	while i <= cx.gs.deferred_deletions.last {
		let list = &mut cx.gs.deferred_deletions;
		let free_head = list.free_head;
		let Some(slots) = list.slots.as_mut() else {
			i += 1;
			continue;
		};
		let slot = &mut slots[i as usize];
		let Some(item) = slot.item.take() else {
			i += 1;
			continue;
		};
		slot.next_free = free_head;
		list.free_head = i;
		list.free_count += 1;
		delete_object(cx, item);
		i += 1;
	}
}

/// An object deleted as the list's call of its vtable's slot 0 with 1 does
/// it: its class's deleting destructor.
pub fn delete_object(cx: &mut Cx<'_>, item: Deferred) {
	match item {
		Deferred::Unit(unit) => Unit::delete_with(cx, unit, true),
		Deferred::City(city) => City::delete_with(cx, city, true),
		Deferred::Citizen(citizen) => Citizen::delete_with(cx.gs, citizen, true),
		Deferred::Continent(continent) => Continent::delete_with(cx.gs, continent, true),
		Deferred::MapBuilding(building) => MapBuilding::delete_with(cx, building, true),
	}
}

macro_rules! list_kind {
	($(#[$meta:meta])* $kind:ident: $handle:ty, $vtable:ident) => {
		$(#[$meta])*
		#[derive(Clone, Default)]
		pub struct $kind(pub TrashArray<$handle>);

		impl $kind {
			/// Empty, with no slots (the base's constructor, then the kind's
			/// vtable).
			pub fn new() -> Self {
				Self(TrashArray::new(list_classes::$vtable))
			}
		}
		impl Deref for $kind {
			type Target = TrashArray<$handle>;
			fn deref(&self) -> &TrashArray<$handle> {
				&self.0
			}
		}
		impl DerefMut for $kind {
			fn deref_mut(&mut self) -> &mut TrashArray<$handle> {
				&mut self.0
			}
		}
		impl OriginalLayout for $kind {
			const LAYOUT: Layout = <TrashArray<$handle> as OriginalLayout>::LAYOUT;
		}
		impl Visit for $kind {
			fn visit(&self, h: &mut Hasher<'_>) {
				self.0.visit(h);
			}
		}
		impl SaveBytes for $kind {
			fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
				self.0.save_bytes(from, to, out);
			}
			fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
				self.0.load_bytes(from, to, input);
			}
		}
	};
}

list_kind!(
	/// A city's citizens.
	CitizensList: CitizenRef, CITIZEN_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The map's landmasses.
	LandmassList: ContinentRef, CONTINENT_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The game's cities.
	CityIdList: CityRef, CITY_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The game's colonies.
	ColonyIdList: MapBuildingRef, COLONY_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The game's airbases.
	AirbaseIdList: MapBuildingRef, AIRBASE_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The game's radar towers.
	RadarTowerIdList: MapBuildingRef, RADAR_TOWER_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The game's outposts.
	OutpostIdList: MapBuildingRef, OUTPOST_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The game's victory locations.
	VictoryLocationIdList: MapBuildingRef, VICTORY_LOCATION_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The game's units.
	UnitList: UnitRef, UNIT_TRASH_ARRAY_VTABLE
);
list_kind!(
	/// The objects whose deletion waits.
	DeferredDeletions: Deferred, DEFERRED_DELETIONS_VTABLE
);

#[cfg(test)]
mod tests;
