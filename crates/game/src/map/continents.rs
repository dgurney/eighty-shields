//! Continents (CONT records), landmass lists, and sorting. The map's array
//! of landmasses (`Map::continents`) and the list's items are objects of
//! the game state's arena of continents; the array that the reorder copies
//! them into for a while is the frame's own.

use civ3_base::Arena;
use civ3_base::crt::CrtFile;
use civ3_base::crt::qsort::qsort;
use civ3_base::crt::streams::{fread, fseek};
use civ3_base::{record_code, vtable};

use crate::engine::dataio::BlockBound;
use crate::game::Game;
use crate::id_list::{DeferredDeletions, IdList, IdSlot, LandmassList, ListItem, deferred_delete};
use crate::list_classes::{continent_item_vtable, list_item_vtable};
use crate::map::{Continent, ContinentRef, Map, continent_block};
use crate::object_lifetimes::{construct_dataio, frame_place, place_of, set_block_at};
use crate::state::GameState;

civ3_base::string!(str_cont = b"CONT");

const first_capacity: i32 = 100;
const delete_array: u32 = 3;

fn clear_slots(list: &mut IdList<ContinentRef>) {
	let capacity = list.capacity.max(0) as usize;
	if let Some(slots) = list.slots.as_mut() {
		for slot in slots.iter_mut().take(capacity) {
			slot.next_free = -1;
			slot.item = None;
		}
	}
}

fn release_slots(deferred: &mut DeferredDeletions, list: &mut IdList<ContinentRef>) {
	let capacity = list.capacity.max(0) as usize;
	if let Some(slots) = list.slots.as_mut() {
		for slot in slots.iter_mut().take(capacity) {
			slot.next_free = -1;
			if let Some(item) = slot.item {
				deferred_delete(deferred, Some(item.deferred()));
			}
			slot.item = None;
		}
	}
}

fn reset_counts(list: &mut IdList<ContinentRef>) {
	list.free_head = -1;
	list.free_count = 0;
	list.last = -1;
}

/// A landmass constructed in the arena, its block its own fields.
fn new_continent(continents: &mut Arena<Continent>) -> ContinentRef {
	let made = continents.insert(Continent::default());
	continents[made] = Continent::new(place_of(made));
	made
}

/// The map's continents, new[]'s array of them, each constructed.
fn new_continents(continents: &mut Arena<Continent>, count: u32) -> Vec<ContinentRef> {
	(0..count).map(|_| new_continent(continents)).collect()
}

fn copy_landmass(to: &mut Continent, from: &Continent) {
	to.tile_count = from.tile_count;
	to.is_land = if from.is_land != 0 { 1 } else { 0 };
}

impl LandmassList {
	/// A landmass made in a free slot, or after the last, the list's slots
	/// made at its first use and doubled where it is full; its id to `id_out`.
	/// The landmass is constructed in `continents`, the game's arena of them.
	pub fn add(
		&mut self,
		continents: &mut Arena<Continent>,
		id_out: Option<&mut i32>,
	) -> Option<ContinentRef> {
		let list: &mut IdList<ContinentRef> = self;
		if list.slots.is_none() {
			list.capacity = first_capacity;
			list.slots = Some(vec![IdSlot::EMPTY; first_capacity as usize]);
			reset_counts(list);
			clear_slots(list);
		}
		let capacity = list.capacity;
		if list.last == capacity - 1 && list.free_count == 0 {
			let old = list.slots.take().unwrap_or_default();
			list.capacity = capacity * 2;
			let slots = (0..list.capacity.max(0) as usize)
				.map(|i| {
					if (i as i32) < capacity {
						old[i]
					} else {
						IdSlot::EMPTY
					}
				})
				.collect();
			list.slots = Some(slots);
		}
		let id;
		let slots = list.slots.as_mut().expect("the landmasses' slots");
		if list.free_count > 0 {
			id = list.free_head;
			list.free_count -= 1;
			list.free_head = slots[id as usize].next_free;
		} else {
			list.last += 1;
			id = list.last;
		}
		let item = new_continent(continents);
		slots[id as usize].item = Some(item);
		slots[id as usize].next_free = -1;
		if let Some(id_out) = id_out {
			*id_out = id;
		}
		slots[id as usize].item
	}
}

impl Game {
	pub fn resize_continents(&mut self, count: i32) {
		if self.per_continent.is_some() {
			self.per_continent = None;
			self.continent_count = 0;
		}
		self.continent_count = count;
		// operator new's block of a negative count's bytes fails, which
		// leaves none.
		if count > 0 {
			self.per_continent = Some(vec![0; count as usize]);
		}
	}
}

impl Continent {
	/// A continent at `place`: its DataIO and list-item bases, land, no
	/// tiles, "CONT" and its block.
	pub fn new(place: BlockBound) -> Self {
		let mut continent = Continent::default();
		construct_dataio(&mut continent.io);
		continent.item_vtable = list_item_vtable;
		continent.io.vtable = vtable!(continent_vtable);
		continent.item_vtable = continent_item_vtable;
		continent.is_land = 1;
		continent.tile_count = 0;
		continent.io.fourcc = record_code(str_cont.get(), true);
		set_block_at(&mut continent.io, place, &continent_block);
		continent
	}

	pub fn reset(&mut self, water: i32) {
		self.is_land = if water == 0 { 1 } else { 0 };
		self.tile_count = 0;
	}

	/// Reads the fields byte by byte; land with 0 tiles where the record is
	/// short. Returns fseek's result.
	pub fn read_biq(&mut self, file: &mut CrtFile) -> i32 {
		let mut length = [0u8; 4];
		fread(&mut length, 4, 1, file);
		self.is_land = 1;
		self.tile_count = 0;
		let mut left = u32::from_le_bytes(length);
		for field in [&mut self.is_land, &mut self.tile_count] {
			if left < 4 {
				break;
			}
			let mut bytes = field.to_le_bytes();
			left -= fread(&mut bytes, 1, 4, file);
			*field = i32::from_le_bytes(bytes);
		}
		fseek(file, left as i32, 1)
	}

	/// The vector deleting destructor of the map's array of landmasses that
	/// starts at `first`, slot 0 of both its vtables: for `flags` bit 1 the
	/// array that it begins ended (each continent's destructor, from the
	/// last) and for bit 0 freed; else the continent's own destructor and for
	/// bit 0 its free. The destructors leave the fields as they are.
	pub fn vector_delete(gs: &mut GameState, first: ContinentRef, flags: u32) {
		if flags & 2 == 0 {
			if flags & 1 != 0 {
				gs.continents.remove(first);
			}
			return;
		}
		let array = match &gs.scenario.map.continents {
			Some(array) if array.first() == Some(&first) => array.clone(),
			_ => vec![first],
		};
		if flags & 1 != 0 {
			for &continent in array.iter().rev() {
				gs.continents.remove(continent);
			}
		}
	}
}

impl Map {
	pub fn add_continent(gs: &mut GameState, from: &Continent) -> ContinentRef {
		if gs.scenario.map.continent_count() as u32 == 0 {
			let list: &mut IdList<ContinentRef> = &mut gs.scenario.map.landmasses;
			if list.slots.is_some() {
				reset_counts(list);
				release_slots(&mut gs.deferred_deletions, list);
				list.slots = None;
			}
			list.capacity = 1;
			list.slots = Some(vec![IdSlot::EMPTY; 1]);
			reset_counts(list);
			clear_slots(list);
		}
		let made = gs
			.scenario
			.map
			.landmasses
			.add(&mut gs.continents, None)
			.expect("a landmass made");
		copy_landmass(&mut gs.continents[made], from);
		made
	}

	/// The base map's: the landmasses' numbers sorted (compare_continents'
	/// order) and the tiles renumbered.
	pub fn base_finish_sorted_continents(gs: &mut GameState) {
		let count = |gs: &GameState| gs.scenario.map.continent_count();
		let mut order: Vec<i32> = (0..count(gs).max(0)).collect();
		qsort(&mut order, |a, b| compare_continents(gs, a, b));
		Map::reorder_continents(gs, &order);
		for t in 0..i32::from(gs.scenario.map.tile_count) {
			for j in 0..count(gs) {
				let tile = gs.scenario.map.tile_unchecked(t);
				let landmass = gs.tiles[tile].get_landmass();
				if i32::from(landmass) != order[j as usize] {
					continue;
				}
				let again = gs.scenario.map.tile_unchecked(t);
				gs.tiles[again].set_landmass(j as i16);
				break;
			}
		}
	}

	pub fn clear_continents(gs: &mut GameState) {
		Map::make_continents(gs, 0);
		gs.scenario.map.largest_sea = -1;
	}

	/// The map's array of landmasses made anew for the list's landmasses, a
	/// copy of each, and the list emptied, its landmasses handed to the
	/// deferred deletion.
	pub fn finish_continents(gs: &mut GameState) {
		let count = gs.scenario.map.continent_count();
		Map::make_continents(gs, count);
		let last = gs.scenario.map.landmasses.last;
		let mut k = 0usize;
		for i in 0..=last {
			let Some(at) = gs.scenario.map.landmasses.object(i) else {
				continue;
			};
			let from = gs.continents[at].clone();
			let to = gs.scenario.map.continent(k as i32);
			copy_landmass(&mut gs.continents[to], &from);
			k += 1;
		}
		let list: &mut IdList<ContinentRef> = &mut gs.scenario.map.landmasses;
		reset_counts(list);
		if list.slots.is_some() {
			release_slots(&mut gs.deferred_deletions, list);
		}
	}

	/// The landmasses put in order: the map's slot
	/// finish_sorted_continents_slot, which copies the list's landmasses into
	/// the map's records and empties the list, then the base map's.
	pub fn finish_sorted_continents(gs: &mut GameState) {
		Map::finish_continents(gs);
		Map::base_finish_sorted_continents(gs);
	}

	/// The map's array of landmasses ended and made anew for the count it
	/// stores (`count`, or the list's for 0).
	pub fn make_continents(gs: &mut GameState, count: i32) {
		if let Some(array) = gs.scenario.map.continents.as_ref() {
			if let Some(&first) = array.first() {
				Continent::vector_delete(gs, first, delete_array);
			}
			gs.scenario.map.continents = None;
		}
		gs.scenario.map.stored_continent_count = count as u16;
		if gs.scenario.map.continent_count() as u32 == 0 {
			return;
		}
		let n = gs.scenario.map.continent_count() as u32;
		gs.scenario.map.continents = Some(new_continents(&mut gs.continents, n));
	}

	/// The landmasses' records put in that order of their numbers.
	pub fn reorder_continents(gs: &mut GameState, order: &[i32]) {
		let count = gs.scenario.map.continent_count();
		let mut copies: Vec<Continent> = (0..count.max(0))
			.map(|_| Continent::new(frame_place()))
			.collect();
		for i in 0..count {
			let from = gs.scenario.map.continent(i);
			copy_landmass(&mut copies[i as usize], &gs.continents[from]);
		}
		for i in 0..count {
			let to = gs.scenario.map.continent(i);
			copy_landmass(&mut gs.continents[to], &copies[order[i as usize] as usize]);
			if gs.scenario.map.largest_sea == -1 && gs.continents[to].is_land == 0 {
				gs.scenario.map.largest_sea = i;
			}
		}
	}
}

/// qsort's comparison of two landmasses' numbers, of the map that
/// finish_sorted_continents sorts (landmass_sort_map, always the game's): -1
/// where a's comes first (land before water, then the larger), 1 where b's
/// does, else 0.
pub fn compare_continents(gs: &GameState, a: &i32, b: &i32) -> i32 {
	let continent = |number: i32| &gs.continents[gs.scenario.map.continent(number)];
	let x = continent(*a);
	let y = continent(*b);
	if y.is_land < x.is_land || (y.is_land == x.is_land && y.tile_count < x.tile_count) {
		return -1;
	}
	if y.is_land > x.is_land || (y.is_land == x.is_land && y.tile_count > x.tile_count) {
		return 1;
	}
	0
}
