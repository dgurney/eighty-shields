//! The players' tables of the improvements their cities have without
//! building them (PlayerHash): allocation, growth and shrinking, and
//! populating from the player's great wonders.

use crate::biq::building::Building;
use crate::object_lifetimes::heap_array;
use crate::player::{Player, PlayerHash, PlayerHashBucket};
use crate::state::{GameState, find_city, scenario};

const none: i32 = -1;
// A new table's buckets, and the least the shrinking leaves.
const first_buckets: i32 = 0x20;
const least_shrunk: i32 = 0x40;

/// Every bucket emptied: its value 0 and its key -1.
fn empty(h: &mut PlayerHash) {
	h.count = 0;
	let count = h.bucket_count;
	let buckets = h.buckets.as_mut().expect("a table's buckets");
	for i in 0..count {
		let entry = &mut buckets[i as usize];
		entry.value = 0;
		entry.key = none;
	}
}

/// A key put in with its value, through the table's slots as the original
/// inlines it: the buckets allocated where there are none, grown where the
/// table is too full, then the key's bucket or the first empty one after
/// it, round to the start; a key there already is left as it is.
fn insert(h: &mut PlayerHash, key: i32, value: u32) {
	if h.buckets.is_none() {
		h.allocate_buckets();
	}
	if h.is_too_full() {
		h.grow_buckets();
	}
	let mut i = h.bucket_for(key);
	let count = h.bucket_count;
	// The table's first buckets are 32 and it grows by doubling while it is
	// at least half full, so the heap never refuses its blocks.
	let Some(buckets) = h.buckets.as_mut() else {
		return;
	};
	loop {
		let k = buckets[i as i32 as usize].key;
		if k == none {
			break;
		}
		if k == key {
			return;
		}
		i = if ((i + 1) as i32) < count { i + 1 } else { 0 };
	}
	let entry = &mut buckets[i as i32 as usize];
	entry.value = value;
	entry.key = key;
	h.count += 1;
}

/// The buckets anew at a size, and the old ones' keys put back and freed.
fn rehash(h: &mut PlayerHash, size: i32) {
	let old_count = h.bucket_count;
	let old = h.buckets.take();
	h.bucket_count = size;
	h.mask = (size - 1) as u32;
	h.buckets = heap_array::<PlayerHashBucket>(size as u32, PlayerHash::bucket_size);
	if h.buckets.is_some() {
		empty(h);
	}
	if let Some(old) = old {
		for i in 0..old_count {
			let entry = old[i as usize];
			if entry.key != none {
				insert(h, entry.key, entry.value);
			}
		}
	}
}

impl PlayerHash {
	/// Its first 32 buckets, empty, the old ones freed.
	pub fn allocate_buckets(&mut self) {
		let h = self;
		h.bucket_count = first_buckets;
		h.mask = (first_buckets - 1) as u32;
		h.buckets = None;
		h.buckets = heap_array::<PlayerHashBucket>(h.bucket_count as u32, PlayerHash::bucket_size);
		if h.buckets.is_some() {
			empty(h);
		}
	}

	/// Its buckets doubled.
	pub fn grow_buckets(&mut self) {
		let size = (self.bucket_count as u32).wrapping_mul(2) as i32;
		rehash(self, size);
	}

	/// Halved where it has 64 buckets or more, of which its keys fill half
	/// or less.
	pub fn shrink(&mut self) {
		let h = self;
		if h.bucket_count < least_shrunk {
			return;
		}
		if (h.count as u32).wrapping_mul(2) as i32 > h.bucket_count {
			return;
		}
		rehash(h, h.bucket_count / 2);
	}
}

impl Player {
	/// Its table of improvements without building them anew, from its great
	/// wonders: for each great wonder of its government that it has and
	/// whose obsolete_by tech it does not know, the improvement it gives
	/// every city, and the one it gives its continent's, keyed by the
	/// landmass.
	pub fn recompute_auto_improvements(gs: &mut GameState, player: i32) {
		let p = player as usize;
		if gs.players[p].hash.buckets.is_some() {
			empty(&mut gs.players[p].hash);
		}
		for b in 0..gs.scenario.building_count {
			let bldg = scenario::building(gs, b);
			if bldg.characteristics & Building::wonder == 0 {
				continue;
			}
			if bldg.gain_in_every_city == -1 && bldg.gain_on_continent == -1 {
				continue;
			}
			let gov = bldg.required_government;
			if gov != -1 && gov != gs.players[p].government {
				continue;
			}
			let obsolete = bldg.obsolete_by;
			if obsolete != -1 && Player::has_tech(gs, player, obsolete) {
				continue;
			}
			let Some(city) = find_city(gs, gs.game.wonder_city(b)) else {
				continue;
			};
			if i32::from(gs.cities[city].owner) != gs.players[p].id {
				continue;
			}
			let bldg = scenario::building(gs, b);
			let (every, continent) = (bldg.gain_in_every_city, bldg.gain_on_continent);
			if every != -1 {
				insert(&mut gs.players[p].hash, every, 0);
			}
			if continent == -1 {
				continue;
			}
			let map = &gs.scenario.map;
			let c = &gs.cities[city];
			let tile = map.tile(gs, map.tile_index(i32::from(c.x), i32::from(c.y)));
			let landmass = i32::from(gs.tiles[tile].get_landmass());
			let key = ((landmass + 1) as u32)
				.wrapping_mul(gs.scenario.building_count as u32)
				.wrapping_add(continent as u32) as i32;
			insert(&mut gs.players[p].hash, key, 0);
		}
	}
}
