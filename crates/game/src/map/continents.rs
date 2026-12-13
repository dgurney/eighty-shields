//! Continents (CONT records), landmass lists, and sorting. The map's array
//! of landmasses (`Civ3World::continents`) and the list's items are objects of
//! the game state's arena of continents; the array that the reorder copies
//! them into for a while is the frame's own.

use civ3_base::Arena;
use civ3_base::crt::CrtFile;
use civ3_base::crt::qsort::qsort;
use civ3_base::crt::streams::{fread, fseek};
use civ3_base::{record_code, vtable};

use crate::engine::dataio::BlockBound;
use crate::game::Game;
use crate::list_classes::CONTINENT_ITEM_VTABLE;
use crate::map::{CONTINENT_BLOCK, Civ3World, Continent, ContinentRef};
use crate::object_lifetimes::{construct_dataio, frame_place, place_of, set_block_at};
use crate::state::GameState;
use crate::trash_array::{
	DeferredDeletions, LandmassList, ListItem, TrashArray, TrashSlot, deferred_delete,
};

const STR_CONT: &[u8] = b"CONT";

const FIRST_CAPACITY: i32 = 100;

fn release_slots(deferred: &mut DeferredDeletions, list: &mut TrashArray<ContinentRef>) {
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

fn reset_counts(list: &mut TrashArray<ContinentRef>) {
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
	to.is_land = i32::from(from.is_land != 0);
}

impl LandmassList {
	/// A landmass made in a free slot, or after the last, the list's slots
	/// made at its first use and doubled where it is full. The landmass is
	/// constructed in `continents`, the game's arena of them.
	pub fn add(&mut self, continents: &mut Arena<Continent>) -> ContinentRef {
		let list: &mut TrashArray<ContinentRef> = self;
		if list.slots.is_none() {
			list.capacity = FIRST_CAPACITY;
			list.slots = Some(vec![TrashSlot::EMPTY; FIRST_CAPACITY as usize]);
			reset_counts(list);
		}
		if list.last == list.capacity - 1 && list.free_count == 0 {
			list.capacity *= 2;
			let mut slots = list.slots.take().unwrap_or_default();
			slots.resize(list.capacity.max(0) as usize, TrashSlot::EMPTY);
			list.slots = Some(slots);
		}
		let slots = list.slots.as_mut().expect("the landmasses' slots");
		let id = if list.free_count > 0 {
			let id = list.free_head;
			list.free_count -= 1;
			list.free_head = slots[id as usize].next_free;
			id
		} else {
			list.last += 1;
			list.last
		};
		let item = new_continent(continents);
		slots[id as usize] = TrashSlot {
			next_free: -1,
			item: Some(item),
		};
		item
	}
}

impl Game {
	pub fn init_continents(&mut self, count: i32) {
		self.continent_count = count;
		// operator new's block of a negative count's bytes fails, which
		// leaves none.
		self.cities_per_continent = (count > 0).then(|| vec![0; count as usize]);
	}
}

impl Continent {
	/// A continent at `place`: its DataIO and list-item bases, land, no
	/// tiles, "CONT" and its block.
	pub fn new(place: BlockBound) -> Self {
		let mut continent = Continent {
			item_vtable: CONTINENT_ITEM_VTABLE,
			is_land: 1,
			..Continent::default()
		};
		construct_dataio(&mut continent.io);
		continent.io.vtable = vtable!(CONTINENT_VTABLE);
		continent.io.fourcc = record_code(STR_CONT, true);
		set_block_at(&mut continent.io, place, &CONTINENT_BLOCK);
		continent
	}

	pub fn reset(&mut self, water: i32) {
		self.is_land = i32::from(water == 0);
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

	/// The continent's destructor and, where `free`, its free (slot 0 of both
	/// its vtables, its vector deleting destructor for one continent). The
	/// destructor leaves the fields as they are.
	pub fn delete(gs: &mut GameState, continent: ContinentRef, free: bool) {
		if free {
			gs.continents.remove(continent);
		}
	}

	/// The map's array of landmasses that starts at `first` ended and freed,
	/// from the last (the vector deleting destructor for the array).
	pub fn delete_array(gs: &mut GameState, first: ContinentRef) {
		let array = match &gs.scenario.map.continents {
			Some(array) if array.first() == Some(&first) => array.clone(),
			_ => vec![first],
		};
		for &continent in array.iter().rev() {
			gs.continents.remove(continent);
		}
	}
}

impl Civ3World {
	pub fn add_continent(gs: &mut GameState, from: &Continent) -> ContinentRef {
		if gs.scenario.map.continent_count() == 0 {
			let list: &mut TrashArray<ContinentRef> = &mut gs.scenario.map.landmasses;
			release_slots(&mut gs.deferred_deletions, list);
			list.capacity = 1;
			list.slots = Some(vec![TrashSlot::EMPTY; 1]);
			reset_counts(list);
		}
		let made = gs.scenario.map.landmasses.add(&mut gs.continents);
		copy_landmass(&mut gs.continents[made], from);
		made
	}

	/// The base map's: the landmasses' numbers sorted (compare_continents'
	/// order) and the tiles renumbered.
	pub fn base_sort_continents(gs: &mut GameState) {
		let mut order: Vec<i32> = (0..gs.scenario.map.continent_count().max(0)).collect();
		qsort(&mut order, |a, b| compare_continents(gs, a, b));
		Civ3World::reorder_continents(gs, &order);
		for t in 0..i32::from(gs.scenario.map.tile_count) {
			let tile = gs.scenario.map.tile_unchecked(t);
			let landmass = i32::from(gs.tiles[tile].continent());
			if let Some(j) = order.iter().position(|&number| number == landmass) {
				gs.tiles[tile].set_continent(j as i16);
			}
		}
	}

	pub fn init_continents(gs: &mut GameState) {
		Civ3World::set_num_continents(gs, 0);
		gs.scenario.map.largest_sea = -1;
	}

	/// The map's array of landmasses made anew for the list's landmasses, a
	/// copy of each, and the list emptied, its landmasses handed to the
	/// deferred deletion.
	pub fn create_continent_array(gs: &mut GameState) {
		let count = gs.scenario.map.continent_count();
		Civ3World::set_num_continents(gs, count);
		let list = &gs.scenario.map.landmasses;
		let listed: Vec<ContinentRef> = (0..=list.last).filter_map(|i| list.object(i)).collect();
		for (k, at) in (0..).zip(listed) {
			let from = gs.continents[at].clone();
			let to = gs.scenario.map.continent(k);
			copy_landmass(&mut gs.continents[to], &from);
		}
		let list: &mut TrashArray<ContinentRef> = &mut gs.scenario.map.landmasses;
		reset_counts(list);
		if list.slots.is_some() {
			release_slots(&mut gs.deferred_deletions, list);
		}
	}

	/// The landmasses put in order: the map's slot
	/// finish_sorted_continents_slot, which copies the list's landmasses into
	/// the map's records and empties the list, then the base map's.
	pub fn sort_continents(gs: &mut GameState) {
		Civ3World::create_continent_array(gs);
		Civ3World::base_sort_continents(gs);
	}

	/// The map's array of landmasses ended and made anew for the count it
	/// stores (`count`, or the list's for 0).
	pub fn set_num_continents(gs: &mut GameState, count: i32) {
		if let Some(array) = gs.scenario.map.continents.as_ref() {
			if let Some(&first) = array.first() {
				Continent::delete_array(gs, first);
			}
			gs.scenario.map.continents = None;
		}
		gs.scenario.map.stored_continent_count = count as u16;
		let n = gs.scenario.map.continent_count() as u32;
		if n == 0 {
			return;
		}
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
/// sort_continents sorts (landmass_sort_map, always the game's): -1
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
