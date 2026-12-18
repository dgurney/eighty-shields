//! The players' tables of the improvements their cities have without
//! building them (PlayerHash): allocation, growth and shrinking, and
//! populating from the player's great wonders.

use crate::biq::building::Building;
use crate::object_lifetimes::heap_array;
use crate::player::{Leader, PlayerHash, PlayerHashBucket};
use crate::state::{GameState, find_city, scenario};

const NONE: i32 = -1;
// A new table's buckets, and the least the shrinking leaves.
const FIRST_BUCKETS: i32 = 0x20;
const LEAST_SHRUNK: i32 = 0x40;

/// Every bucket emptied: its value 0 and its key -1.
fn empty(hash: &mut PlayerHash) {
	hash.count = 0;
	let count = usize::try_from(hash.bucket_count).unwrap_or(0);
	let buckets = hash.buckets.as_mut().expect("a table's buckets");
	buckets[..count].fill(PlayerHashBucket {
		key: NONE,
		value: 0,
	});
}

/// A key put in with its value, through the table's slots as the original
/// inlines it: the buckets allocated where there are none, grown where the
/// table is too full, then the key's bucket or the first empty one after
/// it, round to the start; a key there already is left as it is.
fn insert(hash: &mut PlayerHash, key: i32, value: u32) {
	if hash.buckets.is_none() {
		hash.allocate_buckets();
	}
	if hash.too_full() {
		hash.grow_buckets();
	}
	let mut i = hash.bucket_for(key);
	let count = hash.bucket_count;
	// The table's first buckets are 32 and it grows by doubling while it is
	// at least half full, so the heap never refuses its blocks.
	let Some(buckets) = hash.buckets.as_mut() else {
		return;
	};
	loop {
		let k = buckets[i as usize].key;
		if k == NONE {
			break;
		}
		if k == key {
			return;
		}
		i = if ((i + 1) as i32) < count { i + 1 } else { 0 };
	}
	let entry = &mut buckets[i as usize];
	entry.value = value;
	entry.key = key;
	hash.count += 1;
}

/// The buckets anew at a size, and the old ones' keys put back and freed.
fn rehash(hash: &mut PlayerHash, size: i32) {
	let old_count = hash.bucket_count;
	let old = hash.buckets.take();
	hash.bucket_count = size;
	hash.mask = (size - 1) as u32;
	hash.buckets = heap_array::<PlayerHashBucket>(size as u32, PlayerHash::BUCKET_SIZE);
	if hash.buckets.is_some() {
		empty(hash);
	}
	if let Some(old) = old {
		let old_count = usize::try_from(old_count).unwrap_or(0);
		for entry in old[..old_count].iter().filter(|entry| entry.key != NONE) {
			insert(hash, entry.key, entry.value);
		}
	}
}

impl PlayerHash {
	/// Insertion uses the first empty bucket and keys are never removed
	/// individually. A miss can stop there, even after wrapping around.
	pub fn look_up(&self, key: i32, value: Option<&mut i32>) -> bool {
		let Some(buckets) = &self.buckets else {
			return false;
		};
		let mut i = self.bucket_for(key);
		loop {
			let bucket = &buckets[i as usize];
			if bucket.key == key {
				if let Some(value) = value {
					*value = bucket.value as i32;
				}
				return true;
			}
			if bucket.key == NONE {
				return false;
			}
			i = (i + 1) & self.mask;
		}
	}

	/// Its first 32 buckets, empty, the old ones freed.
	pub fn allocate_buckets(&mut self) {
		self.bucket_count = FIRST_BUCKETS;
		self.mask = (FIRST_BUCKETS - 1) as u32;
		self.buckets = heap_array(FIRST_BUCKETS as u32, PlayerHash::BUCKET_SIZE);
		if self.buckets.is_some() {
			empty(self);
		}
	}

	/// Its buckets doubled.
	pub fn grow_buckets(&mut self) {
		rehash(self, self.bucket_count * 2);
	}

	/// Halved where it has 64 buckets or more, of which its keys fill half
	/// or less.
	pub fn shrink(&mut self) {
		if self.bucket_count >= LEAST_SHRUNK && self.count * 2 <= self.bucket_count {
			rehash(self, self.bucket_count / 2);
		}
	}
}

impl Leader {
	/// Its table of improvements without building them anew, from its great
	/// wonders: for each great wonder of its government that it has and
	/// whose obsolete_by tech it does not know, the improvement it gives
	/// every city, and the one it gives its continent's, keyed by the
	/// landmass.
	pub fn update_free_buildings(gs: &mut GameState, player: i32) {
		let player_index = player as usize;
		if gs.players[player_index].hash.buckets.is_some() {
			empty(&mut gs.players[player_index].hash);
		}
		for building_id in 0..gs.scenario.building_count {
			let bldg = scenario::building(gs, building_id);
			let (every, continent) = (bldg.gain_in_every_city, bldg.gain_on_continent);
			if bldg.characteristics & Building::WONDER == 0 || (every == -1 && continent == -1) {
				continue;
			}
			let gov = bldg.required_government;
			if gov != -1 && gov != gs.players[player_index].government {
				continue;
			}
			let obsolete = bldg.obsolete_by;
			if obsolete != -1 && Leader::has_tech(gs, player, obsolete) {
				continue;
			}
			let Some(city) = find_city(gs, gs.game.wonder_location(building_id)) else {
				continue;
			};
			if i32::from(gs.cities[city].owner) != gs.players[player_index].id {
				continue;
			}
			if every != -1 {
				insert(&mut gs.players[player_index].hash, every, 0);
			}
			if continent == -1 {
				continue;
			}
			let map = &gs.scenario.map;
			let city_data = &gs.cities[city];
			let tile = map.tile(
				gs,
				map.tile_index(i32::from(city_data.x), i32::from(city_data.y)),
			);
			let landmass = i32::from(gs.tiles[tile].continent());
			let key = (landmass + 1) * gs.scenario.building_count + continent;
			insert(&mut gs.players[player_index].hash, key, 0);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn lookup_across_wraparound_and_rehash() {
		let mut h = PlayerHash::new_base();
		let mut value = -1;
		assert!(!h.look_up(31, Some(&mut value)));
		// All these keys start at the last bucket even after the first growth.
		for i in 0..18 {
			insert(&mut h, 63 + i * 64, i as u32);
			for j in 0..=i {
				assert!(h.look_up(63 + j * 64, Some(&mut value)));
				assert_eq!(value, j);
			}
			assert!(!h.look_up(63 + (i + 1) * 64, Some(&mut value)));
			assert_eq!(value, i);
		}
		assert_eq!(h.bucket_count, 64);
		empty(&mut h);
		assert!(!h.look_up(63, None));
	}
}
