//! The player's constructors and its LEAD record's write, read and size.

use civ3_base::layout::SavedRange;
use civ3_base::raw::{Raw, load, store};
use civ3_base::{record_code, saved, vtable};

use crate::engine::dataio::{BlockBound, DataIO, DataIOBase, copy_saved};
use crate::list_classes::{PLAYER_HASH_VTABLE, TECH_QUEUE_VTABLE};
use crate::object_lifetimes::{
	heap_array, member_place, player_place, read_record_at, save_block, save_load, save_tail,
	set_block_at, write_record_at,
};
use crate::player::{
	CULTURE_BLOCK, Culture, CultureOf, Espionage, EspionageOf, Leader, OfferList, OfferNode,
	PlayerHash, TechQueue,
};
use crate::state::{Cx, GameState};

const STR_CULT: &[u8] = b"Cult";
const STR_LEAD: &[u8] = b"lead";

const LIST_COUNT: usize = 32;

// Save format thresholds that alter the LEAD record layout.
const FIRST_MAJOR_WITH_MINOR: i32 = 0x11;
const FIRST_MAJOR_WITH_FULL_BLOCK: i32 = 0x16;
const FIRST_MAJOR_WITH_WEAKEST_TARGET: i32 = 0xf;
const FIRST_MINOR_WITH_HOTSEAT_THEIR_OFFERS: i32 = 3;
const FIRST_MINOR_WITH_HOTSEAT_OUR_OFFERS: i32 = 6;

// Full block, pre-major-0x16 block, and minor-0 block (18 strategies + two
// raw runs).
const BLOCK: SavedRange = saved!(Leader, "id", "cities_lost");
const SHORT_BLOCK: SavedRange = saved!(Leader, "id", "contact_kind");
const OLDEST_BLOCK: SavedRange = saved!(Leader, "id", "units_by_strategy", 0x24);
const OLDEST_RUNS: [SavedRange; 2] = [
	saved!(Leader, "units_in_production", "units_in_production", 0x24),
	saved!(Leader, "army_count", "score_parts[3]"),
];
const VERSION_SCALE: f32 = 0.01;
const VERSION_THRESHOLD: f32 = 3.0;

fn unit_type_count(gs: &GameState) -> i32 {
	gs.scenario.unit_type_count
}
fn spaceship_part_count(gs: &GameState) -> i32 {
	gs.scenario.rules.spaceship_part_count
}
fn good_count(gs: &GameState) -> i32 {
	gs.scenario.resource_count
}

/// Signed remainder matches original indexing when sum is negative.
fn ring_index(start: i32, i: i32) -> u32 {
	((start + i) % 256) as u32
}

/// A list's nodes deleted (their slot 0 with 1), each one's next read first,
/// and the list emptied.
fn clear_list(list: &mut OfferList) {
	let mut node = list.head;
	while let Some(n) = node {
		let next = list.nodes[n].next;
		OfferNode::delete_with(&mut list.nodes, n, true);
		node = next;
	}
	list.head = None;
	list.tail = None;
	list.count = 0;
}

/// The bytes of a list item in the record: its three values.
const OFFER_RECORD_SIZE: u32 = 12;

fn write_lists(lists: &[OfferList; LIST_COUNT], buffer: &mut [u8], offset: &mut u32) {
	for list in lists {
		let count = list.count;
		let mut node = list.head;
		store(buffer, *offset as usize, count);
		*offset += 4;
		if count <= 0 {
			continue;
		}
		let mut out = *offset;
		*offset += OFFER_RECORD_SIZE.wrapping_mul(count as u32);
		for _ in 0..count {
			// A list's count is its nodes': only its append and remove change
			// either, and they change both.
			let at = &list.nodes[node.expect("a list's node for each of its count")];
			for (k, value) in at.item.iter().enumerate() {
				store(buffer, out as usize + 4 * k, *value);
			}
			out += OFFER_RECORD_SIZE;
			node = at.next;
		}
	}
}

/// Uses unsigned count != 0, unlike write_lists which checks count > 0.
fn lists_size(lists: &[OfferList; LIST_COUNT], mut total: u32) -> u32 {
	for list in lists {
		let count = list.count as u32;
		total = total.wrapping_add(4);
		if count != 0 {
			total = total.wrapping_add(OFFER_RECORD_SIZE.wrapping_mul(count));
		}
	}
	total
}

fn read_lists(lists: &mut [OfferList; LIST_COUNT], buffer: &[u8], offset: &mut u32) {
	for list in lists.iter_mut() {
		let count: i32 = save_load(buffer, *offset);
		*offset = offset.wrapping_add(4);
		if count <= 0 {
			continue;
		}
		let mut item = *offset;
		*offset = offset.wrapping_add(OFFER_RECORD_SIZE.wrapping_mul(count as u32));
		for _ in 0..count {
			// The items past the save's end are not there to read.
			if u64::from(item) + u64::from(OFFER_RECORD_SIZE) > buffer.len() as u64 {
				break;
			}
			let value = |k: u32| load::<i32>(buffer, (item + 4 * k) as usize);
			list.insert_at_end(value(0), value(1), value(2));
			item += OFFER_RECORD_SIZE;
		}
	}
}

/// `bytes` of an array's elements, as the original's copy of its block, at
/// `offset` of `buffer`; none where the array is. Bytes past the array's
/// elements are zero, where the original reads on past its block.
fn put_array<T: Raw>(buffer: &mut [u8], offset: &mut u32, array: Option<&[T]>, bytes: u32) {
	let Some(items) = array else {
		return;
	};
	let at = *offset as usize;
	let out = &mut buffer[at..at + bytes as usize];
	out.fill(0);
	for (item, to) in items.iter().zip(out.chunks_mut(T::SIZE)) {
		let mut word = [0u8; 8];
		item.store_le(&mut word[..T::SIZE]);
		to.copy_from_slice(&word[..to.len()]);
	}
	*offset += bytes;
}

/// `bytes` of `buffer` at `offset` copied over an array's elements, as the
/// original's copy into its block; none where the array is. The copy stops
/// at the array's end, and reads zeros past the save's.
fn get_array<T: Raw>(buffer: &[u8], offset: &mut u32, array: Option<&mut [T]>, bytes: u32) {
	let Some(items) = array else {
		return;
	};
	let from = save_tail(buffer, *offset);
	let mut at = 0usize;
	for item in items.iter_mut() {
		if at >= bytes as usize {
			break;
		}
		let n = T::SIZE.min(bytes as usize - at);
		let mut word = [0u8; 8];
		item.store_le(&mut word[..T::SIZE]);
		for (k, byte) in word[..n].iter_mut().enumerate() {
			*byte = from.get(at + k).copied().unwrap_or(0);
		}
		*item = T::load_le(&word[..T::SIZE]);
		at += n;
	}
	*offset += bytes;
}

impl Culture {
	/// A player's culture at `place`: none, of no player, "CULT" and its
	/// block.
	pub fn new(place: BlockBound) -> Self {
		let mut c = Culture {
			io: DataIOBase::new(),
			owner: -1,
			..Culture::default()
		};
		c.io.vtable = vtable!(CULTURE_VTABLE);
		c.io.fourcc = record_code(STR_CULT, true);
		set_block_at(&mut c.io, place, &CULTURE_BLOCK);
		c
	}
}

impl TechQueue {
	/// Empty and unchanged (0x0047a960).
	pub fn new() -> Self {
		TechQueue {
			vtable: TECH_QUEUE_VTABLE,
			..TechQueue::default()
		}
	}

	/// Its fields cleared as at its construction.
	pub fn destruct(&mut self) {
		self.start = 0;
		self.count = 0;
		self.changed = 0;
	}
}

impl Leader {
	/// The base's constructor of `player` (its place among the
	/// players, the original's `this`): its members', then its own. The
	/// fields its stores leave zero, empty or none are as
	/// `Leader::default()` has them.
	pub fn new_base(player: i32) -> Self {
		let place = player_place(player);
		let at = |offset: u32| member_place(place, offset);
		let mut p = Leader {
			io: DataIOBase::new(),
			active_deals: std::array::from_fn(|_| OfferList::new()),
			culture: Culture::new(at(civ3_base::original_offset!(Leader, "culture"))),
			diplomat_espionage: Espionage::new_diplomat(at(civ3_base::original_offset!(
				Leader,
				"diplomat_espionage"
			))),
			spy_espionage: Espionage::new_spy(at(civ3_base::original_offset!(
				Leader,
				"spy_espionage"
			))),
			research_goals: TechQueue {
				changed: 1,
				..TechQueue::new()
			},
			hotseat_their_offers: std::array::from_fn(|_| OfferList::new()),
			hotseat_our_offers: std::array::from_fn(|_| OfferList::new()),
			hash: PlayerHash {
				vtable: PLAYER_HASH_VTABLE,
				..PlayerHash::new_base()
			},
			acquired_tech: -1,
			destroyed_by: -1,
			capital_taker: -1,
			contact_kind: [-1; LIST_COUNT],
			deal_message: [-1; LIST_COUNT],
			deal_arg: [-1; LIST_COUNT],
			deal_from: [-1; LIST_COUNT],
			..Leader::default()
		};
		p.io.vtable = vtable!(LEADER_BASE_VTABLE);
		p.io.fourcc = record_code(STR_LEAD, true);
		p
	}

	/// The player's constructor: the base's, then the player's vtable.
	pub fn new(player: i32) -> Self {
		let mut p = Leader::new_base(player);
		p.io.vtable = vtable!(LEADER_VTABLE);
		p
	}

	/// The record's size: its block's, its lists', its arrays' where they
	/// are, its three records' through their vtables, its research goals',
	/// its two more lists' and the nine dwords after them.
	pub fn record_size(cx: &mut Cx<'_>, player: i32) -> u32 {
		let gs = &mut *cx.gs;
		let leader = &mut gs.players[player as usize];
		set_block_at(&mut leader.io, player_place(player), &BLOCK);
		let mut total = leader.io.block_record_size();
		total = lists_size(&leader.active_deals, total);
		let leader = &gs.players[player as usize];
		if leader.arrays_allocated != 0 {
			let n = gs.scenario.building_count as u32;
			if n != 0 {
				if leader.building_counts.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if leader.improvements_ordered.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if leader.improvement_weights.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if leader.small_wonder_cities.is_some() {
					total = total.wrapping_add(4u32.wrapping_mul(n));
				}
				if leader.small_wonders_announced.is_some() {
					total = total.wrapping_add(n);
				}
			}
			let n = unit_type_count(gs) as u32;
			if n != 0 {
				if leader.unit_type_counts.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if leader.units_ordered.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if leader.unit_weights.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
			}
			let n = spaceship_part_count(gs) as u32;
			if n != 0 && leader.spaceship_parts.is_some() {
				total = total.wrapping_add(2u32.wrapping_mul(n));
			}
			let n = good_count(gs) as u32;
			if n != 0 {
				if leader.resource_trades.is_some() {
					total = total.wrapping_add(0x60u32.wrapping_mul(n));
				}
				if leader.spare_resources.is_some() {
					total = total.wrapping_add(n);
				}
			}
		}
		let n = leader.landmass_count as u32;
		if n != 0 {
			let size = 4u32.wrapping_mul(n);
			if leader.landmass_flags.is_some() {
				total = total.wrapping_add(size);
			}
			if leader.exploration_flags.is_some() {
				total = total.wrapping_add(size);
			}
			if leader.target_city_by_landmass.is_some() {
				total = total.wrapping_add(size);
			}
			if gs.save_major >= FIRST_MAJOR_WITH_WEAKEST_TARGET
				&& leader.weakest_target_by_landmass.is_some()
			{
				total = total.wrapping_add(size);
			}
			if leader.cities_on_landmass.is_some() {
				total = total.wrapping_add(size);
			}
		}
		total = total.wrapping_add(CultureOf(player).record_size(cx));
		for slot in 0..2 {
			total = total.wrapping_add(EspionageOf { player, slot }.record_size(cx));
		}
		let leader = &cx.gs.players[player as usize];
		let ring_count = leader.research_goals.count;
		total = total.wrapping_add(4);
		if ring_count > 0 {
			total = total.wrapping_add(4u32.wrapping_mul(ring_count as u32));
		}
		total = lists_size(&leader.hotseat_their_offers, total);
		total = lists_size(&leader.hotseat_our_offers, total);
		total.wrapping_add(9 * 4)
	}

	/// The record written at `bytes`, of today's version: its block, its
	/// lists, its arrays, its three records, its research goals, its two more
	/// lists and the nine dwords; the bytes written, or 0.
	pub fn write(cx: &mut Cx<'_>, player: i32, bytes: &mut [u8]) -> u32 {
		let gs = &mut *cx.gs;
		let buildings = gs.scenario.building_count as u32;
		let units = unit_type_count(gs) as u32;
		let parts = spaceship_part_count(gs) as u32;
		let goods = good_count(gs) as u32;
		let leader = &mut gs.players[player as usize];
		leader.record_version = Leader::CURRENT_RECORD_VERSION;
		let mut io = leader.io;
		let mut offset = write_record_at(&mut io, player_place(player), &*leader, &BLOCK, bytes);
		leader.io = io;
		if offset == 0 {
			return 0;
		}
		write_lists(&leader.active_deals, bytes, &mut offset);
		if leader.arrays_allocated != 0 {
			let arrays = [
				(leader.building_counts.as_deref(), buildings * 2),
				(leader.improvements_ordered.as_deref(), buildings * 2),
				(leader.improvement_weights.as_deref(), buildings * 2),
			];
			for (array, size) in arrays {
				put_array(bytes, &mut offset, array, size);
			}
			put_array(
				bytes,
				&mut offset,
				leader.small_wonder_cities.as_deref(),
				buildings * 4,
			);
			put_array(
				bytes,
				&mut offset,
				leader.small_wonders_announced.as_deref(),
				buildings,
			);
			let arrays = [
				(leader.unit_type_counts.as_deref(), units * 2),
				(leader.units_ordered.as_deref(), units * 2),
				(leader.unit_weights.as_deref(), units * 2),
				(leader.spaceship_parts.as_deref(), parts * 2),
			];
			for (array, size) in arrays {
				put_array(bytes, &mut offset, array, size);
			}
			put_array(
				bytes,
				&mut offset,
				leader.resource_trades.as_deref(),
				goods * 0x60,
			);
			put_array(bytes, &mut offset, leader.spare_resources.as_deref(), goods);
		}
		if leader.landmass_count != 0 {
			let size = 4 * leader.landmass_count as u32;
			for array in [
				&leader.landmass_flags,
				&leader.exploration_flags,
				&leader.target_city_by_landmass,
				&leader.weakest_target_by_landmass,
				&leader.cities_on_landmass,
			] {
				put_array(bytes, &mut offset, array.as_deref(), size);
			}
		}
		let n = CultureOf(player).write(cx, &mut bytes[offset as usize..]);
		if n == 0 {
			return 0;
		}
		offset += n;
		for slot in 0..2 {
			let n = EspionageOf { player, slot }.write(cx, &mut bytes[offset as usize..]);
			if n == 0 {
				return 0;
			}
			offset += n;
		}
		let leader = &cx.gs.players[player as usize];
		let ring = &leader.research_goals;
		store(bytes, offset as usize, ring.count as u32);
		offset += 4;
		for i in 0..ring.count {
			let item = ring.items[ring_index(ring.start, i) as usize];
			store(bytes, offset as usize, item as u32);
			offset += 4;
		}
		write_lists(&leader.hotseat_their_offers, bytes, &mut offset);
		write_lists(&leader.hotseat_our_offers, bytes, &mut offset);
		for &v in &leader.victory_points_by_source {
			store(bytes, offset as usize, v as u32);
			offset += 4;
		}
		for v in [
			leader.capital_loss_turns as u32,
			leader.capital_taker as u32,
			leader.age_flags,
			leader.science_age_end as u32,
			leader.next_scientific_leader as u32,
		] {
			store(bytes, offset as usize, v);
			offset += 4;
		}
		offset
	}

	/// The record read from `bytes` as the save's format has it: the block
	/// (and the oldest records' runs), the lists, the arrays allocated anew
	/// and read, those by landmass, the three records, the research goals,
	/// the two more lists by the save's minor and the dwords by the record's
	/// version; the bytes read, or 0.
	pub fn read(cx: &mut Cx<'_>, player: i32, bytes: &[u8]) -> u32 {
		let place = player_place(player);
		let gs = &mut *cx.gs;
		let save_minor = gs.save_minor;
		let save_major = gs.save_major;
		let leader = &mut gs.players[player as usize];
		leader.record_version = 0;
		let mut io = leader.io;
		let mut offset = if save_minor == 0 {
			if read_record_at(&mut io, place, &mut *leader, &OLDEST_BLOCK, bytes) == 0 {
				leader.io = io;
				return 0;
			}
			let mut offset = io.block_record_size();
			for run in &OLDEST_RUNS {
				set_block_at(&mut io, place, run);
				let n = io.block_size();
				copy_saved(&mut *leader, run, &save_block(bytes, offset, n), n);
				offset += n;
			}
			offset
		} else {
			let range = if save_major < FIRST_MAJOR_WITH_FULL_BLOCK {
				&SHORT_BLOCK
			} else {
				&BLOCK
			};
			let offset = read_record_at(&mut io, place, &mut *leader, range, bytes);
			if offset == 0 {
				leader.io = io;
				return 0;
			}
			offset
		};
		leader.io = io;
		for list in &mut leader.active_deals {
			clear_list(list);
		}
		read_lists(&mut leader.active_deals, bytes, &mut offset);
		if leader.arrays_allocated != 0 {
			leader.free_arrays();
			Leader::allocate_arrays(gs, player);
			Leader::clear_arrays(gs, player);
			let buildings = gs.scenario.building_count as u32;
			let leader = &mut gs.players[player as usize];
			if buildings != 0 {
				for array in [
					&mut leader.building_counts,
					&mut leader.improvements_ordered,
					&mut leader.improvement_weights,
				] {
					get_array(bytes, &mut offset, array.as_deref_mut(), buildings * 2);
				}
				get_array(
					bytes,
					&mut offset,
					leader.small_wonder_cities.as_deref_mut(),
					buildings * 4,
				);
				get_array(
					bytes,
					&mut offset,
					leader.small_wonders_announced.as_deref_mut(),
					buildings,
				);
			}
			let units = if save_major >= FIRST_MAJOR_WITH_MINOR {
				unit_type_count(gs)
			} else {
				// Match original float-promoted scenario version check (< 3.0f).
				let major = gs.scenario.version.major;
				let minor = gs.scenario.version.minor;
				let version = f64::from(minor) * f64::from(VERSION_SCALE) + f64::from(major as i32);
				if version < f64::from(VERSION_THRESHOLD) {
					unit_type_count(gs)
				} else {
					gs.scenario.base_unit_type_count
				}
			};
			let parts = spaceship_part_count(gs) as u32;
			let goods = good_count(gs) as u32;
			let leader = &mut gs.players[player as usize];
			if units != 0 {
				let n = 2 * units as u32;
				for array in [
					&mut leader.unit_type_counts,
					&mut leader.units_ordered,
					&mut leader.unit_weights,
				] {
					get_array(bytes, &mut offset, array.as_deref_mut(), n);
				}
			}
			if parts != 0 {
				get_array(
					bytes,
					&mut offset,
					leader.spaceship_parts.as_deref_mut(),
					parts * 2,
				);
			}
			if goods != 0 {
				get_array(
					bytes,
					&mut offset,
					leader.resource_trades.as_deref_mut(),
					goods * 0x60,
				);
				get_array(
					bytes,
					&mut offset,
					leader.spare_resources.as_deref_mut(),
					goods,
				);
			}
		}
		let leader = &mut gs.players[player as usize];
		let landmasses = leader.landmass_count;
		leader.free_landmass_arrays();
		leader.landmass_count = landmasses;
		if landmasses != 0 {
			// A count from the save whose bytes pass the heap's limit gets
			// no blocks, where the original's wrap or are refused.
			let new_block = || heap_array::<i32>(landmasses as u32, 4);
			leader.landmass_flags = new_block();
			leader.exploration_flags = new_block();
			leader.target_city_by_landmass = new_block();
			leader.weakest_target_by_landmass = new_block();
			leader.cities_on_landmass = new_block();
		}
		// The five blocks are of one size, all made or none; the stores stop
		// at their end.
		let held = leader.landmass_flags.as_ref().map_or(0, Vec::len);
		for index in 0..(landmasses.max(0) as usize).min(held) {
			let at = |array: &mut Option<Vec<i32>>, v: i32| {
				if let Some(items) = array {
					items[index] = v;
				}
			};
			at(&mut leader.landmass_flags, 0);
			at(&mut leader.target_city_by_landmass, -1);
			at(&mut leader.weakest_target_by_landmass, -1);
			at(&mut leader.cities_on_landmass, 0);
			at(&mut leader.exploration_flags, 0);
		}
		let n = leader.landmass_count;
		if n != 0 {
			let mut count = n as u32;
			// The offset moves on by the count as it is after the copy.
			let mut read_array =
				|leader: &mut Leader, which: fn(&mut Leader) -> &mut Option<Vec<i32>>| {
					let landmass_count = leader.landmass_count as u32;
					let Some(array) = which(leader) else {
						return;
					};
					let mut at = offset;
					get_array(bytes, &mut at, Some(array.as_mut_slice()), 4 * count);
					count = landmass_count;
					offset += 4 * count;
				};
			read_array(leader, |p| &mut p.landmass_flags);
			read_array(leader, |p| &mut p.exploration_flags);
			read_array(leader, |p| &mut p.target_city_by_landmass);
			if save_major >= FIRST_MAJOR_WITH_WEAKEST_TARGET {
				read_array(leader, |p| &mut p.weakest_target_by_landmass);
			}
			read_array(leader, |p| &mut p.cities_on_landmass);
		}
		let n = CultureOf(player).read(cx, save_tail(bytes, offset));
		if n == 0 {
			return 0;
		}
		offset += n;
		for slot in 0..2 {
			let n = EspionageOf { player, slot }.read(cx, save_tail(bytes, offset));
			if n == 0 {
				return 0;
			}
			offset += n;
		}
		let leader = &mut cx.gs.players[player as usize];
		let ring = &mut leader.research_goals;
		if ring.count != 0 {
			ring.start = 0;
			ring.count = 0;
			ring.changed = 1;
		}
		let items: u32 = save_load(bytes, offset);
		offset = offset.wrapping_add(4);
		// The items past the save's end are not there to read, though the
		// offset moves on by them all; so the save's bytes bound the count,
		// and the ring's index stays in its 256.
		let end = offset.wrapping_add(items.wrapping_mul(4));
		for _ in 0..items {
			if u64::from(offset) + 4 > bytes.len() as u64 {
				offset = end;
				break;
			}
			let item: u32 = load(bytes, offset as usize);
			let index = ring_index(ring.start, ring.count);
			offset += 4;
			ring.items[index as usize] = item as i32;
			ring.count += 1;
			ring.changed = 1;
		}
		for list in leader
			.hotseat_their_offers
			.iter_mut()
			.chain(&mut leader.hotseat_our_offers)
		{
			clear_list(list);
		}
		if save_minor >= FIRST_MINOR_WITH_HOTSEAT_THEIR_OFFERS {
			read_lists(&mut leader.hotseat_their_offers, bytes, &mut offset);
		}
		if save_minor >= FIRST_MINOR_WITH_HOTSEAT_OUR_OFFERS {
			read_lists(&mut leader.hotseat_our_offers, bytes, &mut offset);
		}
		let version = leader.record_version;
		let field = |f: &mut i32, offset: &mut u32| {
			*f = save_load(bytes, *offset);
			*offset = offset.wrapping_add(4);
		};
		if version >= 1 {
			for v in &mut leader.victory_points_by_source {
				field(v, &mut offset);
			}
		}
		if version >= 2 {
			field(&mut leader.capital_loss_turns, &mut offset);
			field(&mut leader.capital_taker, &mut offset);
		}
		if version >= 3 {
			leader.age_flags = save_load(bytes, offset);
			offset = offset.wrapping_add(4);
			field(&mut leader.science_age_end, &mut offset);
		}
		if version >= 4 {
			field(&mut leader.next_scientific_leader, &mut offset);
		}
		offset
	}

	/// Whether its id's bit is among the game's human players: 1 or 0.
	pub fn is_human(gs: &GameState, player: i32) -> bool {
		let id = gs.players[player as usize].id as u32;
		gs.game.human_players & (1u32 << (id & 31)) != 0
	}

	/// (0x0047a850)
	pub fn set_relation(&mut self, other: u32, kind: u32, value: i32) {
		self.relations[other as usize][kind as usize] = value;
	}
}

/// (0x00495f80) Whether its id's bit is among the game's players.
pub fn in_game(gs: &GameState, player: i32) -> bool {
	let id = gs.players[player as usize].id as u32 & 31;
	gs.game.active_players & (1u32 << id) != 0
}
