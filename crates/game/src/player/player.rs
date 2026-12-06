//! The player's constructors and its LEAD record's write, read and size.

use civ3_base::layout::SavedRange;
use civ3_base::raw::{Raw, load, store};
use civ3_base::{F32, record_code, saved, string, vtable};

use crate::engine::dataio::{BlockBound, DataIO, DataIOBase, copy_saved};
use crate::list_classes::{player_hash_vtable, ring_vtable};
use crate::object_lifetimes::{
	heap_array, member_place, player_place, read_record_at, save_block, save_load, save_tail,
	set_block_at, write_record_at,
};
use crate::player::{
	Culture, CultureOf, Espionage, EspionageOf, Player, PlayerHash, Ring, TripleList, TripleNode,
	culture_block,
};
use crate::state::{Cx, GameState};

string!(str_cult = b"Cult");
string!(str_lead = b"lead");

const list_count: usize = 32;

// Save format thresholds that alter the LEAD record layout.
const first_major_with_minor: i32 = 0x11;
const first_major_with_full_block: i32 = 0x16;
const first_major_with_160c: i32 = 0xf;
const first_minor_with_hotseat_offers: i32 = 3;
const first_minor_with_lists_1ed0: i32 = 6;

// Full block, pre-major-0x16 block, and minor-0 block (18 strategies + two
// raw runs).
const block: SavedRange = saved!(Player, "id", "cities_lost");
const short_block: SavedRange = saved!(Player, "id", "contact_kind");
const oldest_block: SavedRange = saved!(Player, "id", "units_by_strategy", 0x24);
const oldest_runs: [SavedRange; 2] = [
	saved!(Player, "units_in_production", "units_in_production", 0x24),
	saved!(Player, "army_count", "score_parts[3]"),
];
const version_scale: f32 = 0.01;
const version_threshold: f32 = 3.0;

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
	let sum = (start as u32).wrapping_add(i as u32) as i32;
	(sum % 256) as u32
}

/// A list's nodes deleted (their slot 0 with 1), each one's next read first,
/// and the list emptied.
fn clear_list(list: &mut TripleList) {
	let mut node = list.head;
	while let Some(n) = node {
		let next = list.nodes[n].next;
		TripleNode::delete_with(&mut list.nodes, n, 1);
		node = next;
	}
	list.head = None;
	list.tail = None;
	list.count = 0;
}

/// The bytes of a list item in the record: its three values.
const triple_record_size: u32 = 12;

fn write_lists(lists: &[TripleList; list_count], buffer: &mut [u8], offset: &mut u32) {
	for list in lists {
		let count = list.count;
		let mut node = list.head;
		store(buffer, *offset as usize, count);
		*offset += 4;
		if count <= 0 {
			continue;
		}
		let mut out = *offset;
		*offset += triple_record_size.wrapping_mul(count as u32);
		for _ in 0..count {
			// A list's count is its nodes': only its append and remove change
			// either, and they change both.
			let at = &list.nodes[node.expect("a list's node for each of its count")];
			for (k, value) in at.item.iter().enumerate() {
				store(buffer, out as usize + 4 * k, *value);
			}
			out += triple_record_size;
			node = at.next;
		}
	}
}

/// Uses unsigned count != 0, unlike write_lists which checks count > 0.
fn lists_size(lists: &[TripleList; list_count], mut total: u32) -> u32 {
	for list in lists {
		let count = list.count as u32;
		total = total.wrapping_add(4);
		if count != 0 {
			total = total.wrapping_add(triple_record_size.wrapping_mul(count));
		}
	}
	total
}

fn read_lists(lists: &mut [TripleList; list_count], buffer: &[u8], offset: &mut u32) {
	for list in lists.iter_mut() {
		let count: i32 = save_load(buffer, *offset);
		*offset = offset.wrapping_add(4);
		if count <= 0 {
			continue;
		}
		let mut item = *offset;
		*offset = offset.wrapping_add(triple_record_size.wrapping_mul(count as u32));
		for _ in 0..count {
			// The items past the save's end are not there to read.
			if u64::from(item) + u64::from(triple_record_size) > buffer.len() as u64 {
				break;
			}
			let value = |k: u32| load::<i32>(buffer, (item + 4 * k) as usize);
			list.append(value(0), value(1), value(2));
			item += triple_record_size;
		}
	}
}

/// `bytes` of an array's elements, as the original's copy of its block, at
/// `offset` of `buffer`; none where the array is. Bytes past the array's
/// elements are zero, where the original reads on past its block.
fn put_array<T: Raw>(buffer: &mut [u8], offset: &mut u32, array: &Option<Vec<T>>, bytes: u32) {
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
fn get_array<T: Raw>(buffer: &[u8], offset: &mut u32, array: &mut Option<Vec<T>>, bytes: u32) {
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
			..Culture::default()
		};
		c.io.vtable = vtable!(culture_vtable);
		c.level = 0;
		c.total = 0;
		c.per_turn = 0;
		c.owner = -1;
		c.io.fourcc = record_code(str_cult.get(), true);
		set_block_at(&mut c.io, place, &culture_block);
		c
	}
}

impl Ring {
	/// Empty and unchanged (0x0047a960).
	pub fn new() -> Self {
		Ring {
			vtable: ring_vtable,
			start: 0,
			count: 0,
			changed: 0,
			..Ring::default()
		}
	}

	/// Its fields cleared as at its construction.
	pub fn destruct(&mut self) {
		self.start = 0;
		self.count = 0;
		self.changed = 0;
	}

	/// The destructor; a ring is freed with its player.
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

impl Player {
	/// The base's constructor of player `player` (its place among the
	/// players, the original's `this`): its members', then its own. Players
	/// live in a static array, so untouched fields remain zero.
	pub fn new_base(player: i32) -> Self {
		let place = player_place(player);
		let at = |offset: u32| member_place(place, offset);
		let mut p = Player {
			io: DataIOBase::new(),
			..Player::default()
		};
		for list in p.lists.iter_mut() {
			*list = TripleList::new();
		}
		p.culture = Culture::new(at(civ3_base::original_offset!(Player, "culture")));
		p.diplomat_espionage = Espionage::new_diplomat(at(civ3_base::original_offset!(
			Player,
			"diplomat_espionage"
		)));
		p.spy_espionage =
			Espionage::new_spy(at(civ3_base::original_offset!(Player, "spy_espionage")));
		p.research_goals = Ring::new();
		for list in p.hotseat_offers.iter_mut() {
			*list = TripleList::new();
		}
		for list in p.lists_1ed0.iter_mut() {
			*list = TripleList::new();
		}
		p.hash = PlayerHash::new_base();
		p.hash.vtable = player_hash_vtable;
		p.io.vtable = vtable!(player_base_vtable);

		p.tech_acquired_pending = 0;
		p.tech_acquired_first_source.data_mut()[0] = 0;
		p.tech_acquired_second_source.data_mut()[0] = 0;
		p.acquired_tech = -1;
		p.io.fourcc = record_code(str_lead.get(), true);
		let ring = &mut p.research_goals;
		ring.start = 0;
		ring.count = 0;
		ring.changed = 1;
		p.age_flags &= !1;
		p.building_counts = None;
		p.improvements_ordered = None;
		p.improvement_weights = None;
		p.small_wonder_cities = None;
		p.small_wonders_announced = None;
		p.unit_type_counts = None;
		p.units_ordered = None;
		p.unit_weights = None;
		p.spaceship_parts = None;
		p.unknown_1614 = None;
		p.spare_resources = None;
		p.unknown_1600 = None;
		p.unknown_1604 = None;
		p.unknown_1608 = None;
		p.unknown_160c = None;
		p.cities_on_landmass = None;
		p.arrays_allocated = 0;
		p.destroyed_by = -1;
		for k in 0..4 {
			p.score_parts[k] = F32::new(0.0);
		}
		p.repeat_unit_production = 0;
		p.password.data_mut()[0] = 0;
		p.capital_loss_turns = 0;
		p.capital_taker = -1;
		for k in 0..list_count {
			p.contact_waiting[k] = 0;
			p.contact_kind[k] = -1;
			p.deal_waiting[k] = 0;
			p.deal_message[k] = -1;
			p.deal_arg[k] = -1;
			p.deal_from[k] = -1;
			p.deal_no_audience[k] = 0;
			p.deal_meeting[k] = 0;
			p.deal_their_proposal[k] = 0;
			clear_list(&mut p.hotseat_offers[k]);
			clear_list(&mut p.lists_1ed0[k]);
			p.hotseat_accepted[k] = 0;
		}
		p
	}

	/// The player's constructor: the base's, then the player's vtable.
	pub fn new(player: i32) -> Self {
		let mut p = Player::new_base(player);
		p.io.vtable = vtable!(player_vtable);
		p
	}

	/// The record's size: its block's, its lists', its arrays' where they
	/// are, its three records' through their vtables, its research goals',
	/// its two more lists' and the nine dwords after them.
	pub fn record_size(cx: &mut Cx<'_>, player: i32) -> u32 {
		let gs = &mut *cx.gs;
		let p = &mut gs.players[player as usize];
		set_block_at(&mut p.io, player_place(player), &block);
		let mut total = p.io.block_record_size();
		total = lists_size(&p.lists, total);
		let p = &gs.players[player as usize];
		if p.arrays_allocated != 0 {
			let n = gs.scenario.building_count as u32;
			if n != 0 {
				if p.building_counts.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if p.improvements_ordered.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if p.improvement_weights.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if p.small_wonder_cities.is_some() {
					total = total.wrapping_add(4u32.wrapping_mul(n));
				}
				if p.small_wonders_announced.is_some() {
					total = total.wrapping_add(n);
				}
			}
			let n = unit_type_count(gs) as u32;
			if n != 0 {
				if p.unit_type_counts.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if p.units_ordered.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
				if p.unit_weights.is_some() {
					total = total.wrapping_add(2u32.wrapping_mul(n));
				}
			}
			let n = spaceship_part_count(gs) as u32;
			if n != 0 && p.spaceship_parts.is_some() {
				total = total.wrapping_add(2u32.wrapping_mul(n));
			}
			let n = good_count(gs) as u32;
			if n != 0 {
				if p.unknown_1614.is_some() {
					total = total.wrapping_add(0x60u32.wrapping_mul(n));
				}
				if p.spare_resources.is_some() {
					total = total.wrapping_add(n);
				}
			}
		}
		let n = p.landmass_count as u32;
		if n != 0 {
			let size = 4u32.wrapping_mul(n);
			if p.unknown_1600.is_some() {
				total = total.wrapping_add(size);
			}
			if p.unknown_1604.is_some() {
				total = total.wrapping_add(size);
			}
			if p.unknown_1608.is_some() {
				total = total.wrapping_add(size);
			}
			if gs.save_major >= first_major_with_160c && p.unknown_160c.is_some() {
				total = total.wrapping_add(size);
			}
			if p.cities_on_landmass.is_some() {
				total = total.wrapping_add(size);
			}
		}
		total = total.wrapping_add(CultureOf(player).record_size(cx));
		for slot in 0..2 {
			total = total.wrapping_add(EspionageOf { player, slot }.record_size(cx));
		}
		let p = &cx.gs.players[player as usize];
		let ring_count = p.research_goals.count;
		total = total.wrapping_add(4);
		if ring_count > 0 {
			total = total.wrapping_add(4u32.wrapping_mul(ring_count as u32));
		}
		total = lists_size(&p.hotseat_offers, total);
		total = lists_size(&p.lists_1ed0, total);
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
		let p = &mut gs.players[player as usize];
		p.record_version = Player::current_record_version;
		let mut io = p.io;
		let mut offset = write_record_at(&mut io, player_place(player), &*p, &block, bytes);
		p.io = io;
		if offset == 0 {
			return 0;
		}
		write_lists(&p.lists, bytes, &mut offset);
		if p.arrays_allocated != 0 {
			put_array(
				bytes,
				&mut offset,
				&p.building_counts,
				buildings.wrapping_mul(2),
			);
			put_array(
				bytes,
				&mut offset,
				&p.improvements_ordered,
				buildings.wrapping_mul(2),
			);
			put_array(
				bytes,
				&mut offset,
				&p.improvement_weights,
				buildings.wrapping_mul(2),
			);
			put_array(
				bytes,
				&mut offset,
				&p.small_wonder_cities,
				buildings.wrapping_mul(4),
			);
			put_array(bytes, &mut offset, &p.small_wonders_announced, buildings);
			if p.arrays_allocated != 0 {
				put_array(
					bytes,
					&mut offset,
					&p.unit_type_counts,
					units.wrapping_mul(2),
				);
				put_array(bytes, &mut offset, &p.units_ordered, units.wrapping_mul(2));
				put_array(bytes, &mut offset, &p.unit_weights, units.wrapping_mul(2));
				if p.arrays_allocated != 0 {
					put_array(
						bytes,
						&mut offset,
						&p.spaceship_parts,
						parts.wrapping_mul(2),
					);
					if p.arrays_allocated != 0 {
						put_array(
							bytes,
							&mut offset,
							&p.unknown_1614,
							goods.wrapping_mul(0x60),
						);
						put_array(bytes, &mut offset, &p.spare_resources, goods);
					}
				}
			}
		}
		if p.landmass_count != 0 {
			let size = 4u32.wrapping_mul(p.landmass_count as u32);
			put_array(bytes, &mut offset, &p.unknown_1600, size);
			put_array(bytes, &mut offset, &p.unknown_1604, size);
			put_array(bytes, &mut offset, &p.unknown_1608, size);
			put_array(bytes, &mut offset, &p.unknown_160c, size);
			put_array(bytes, &mut offset, &p.cities_on_landmass, size);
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
		let p = &cx.gs.players[player as usize];
		let ring = &p.research_goals;
		let ring_count = ring.count;
		if ring_count != 0 {
			store(bytes, offset as usize, ring_count as u32);
			offset += 4;
			for i in 0..ring_count {
				let item = ring.items[ring_index(ring.start, i) as i32 as usize];
				store(bytes, offset as usize, item as u32);
				offset += 4;
			}
		} else {
			store(bytes, offset as usize, 0u32);
			offset += 4;
		}
		write_lists(&p.hotseat_offers, bytes, &mut offset);
		write_lists(&p.lists_1ed0, bytes, &mut offset);
		for k in 0..4 {
			store(bytes, offset as usize, p.unknown_15b8[k] as u32);
			offset += 4;
		}
		for v in [
			p.capital_loss_turns as u32,
			p.capital_taker as u32,
			p.age_flags,
			p.science_age_end as u32,
			p.next_scientific_leader as u32,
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
		let p = &mut gs.players[player as usize];
		p.record_version = 0;
		let mut offset;
		let mut io = p.io;
		if save_minor == 0 {
			if read_record_at(&mut io, place, &mut *p, &oldest_block, bytes) == 0 {
				p.io = io;
				return 0;
			}
			offset = io.block_record_size();
			for run in &oldest_runs {
				set_block_at(&mut io, place, run);
				let n = io.block_size();
				copy_saved(&mut *p, run, &save_block(bytes, offset, n), n);
				offset += n;
			}
		} else {
			let range = if save_major < first_major_with_full_block {
				&short_block
			} else {
				&block
			};
			offset = read_record_at(&mut io, place, &mut *p, range, bytes);
			if offset == 0 {
				p.io = io;
				return 0;
			}
		}
		p.io = io;
		for list in p.lists.iter_mut() {
			clear_list(list);
		}
		read_lists(&mut p.lists, bytes, &mut offset);
		if p.arrays_allocated != 0 {
			p.free_arrays();
			Player::allocate_arrays(gs, player);
			Player::clear_arrays(gs, player);
			let buildings = gs.scenario.building_count as u32;
			let p = &mut gs.players[player as usize];
			if buildings != 0 {
				get_array(
					bytes,
					&mut offset,
					&mut p.building_counts,
					buildings.wrapping_mul(2),
				);
				get_array(
					bytes,
					&mut offset,
					&mut p.improvements_ordered,
					buildings.wrapping_mul(2),
				);
				get_array(
					bytes,
					&mut offset,
					&mut p.improvement_weights,
					buildings.wrapping_mul(2),
				);
				get_array(
					bytes,
					&mut offset,
					&mut p.small_wonder_cities,
					buildings.wrapping_mul(4),
				);
				get_array(
					bytes,
					&mut offset,
					&mut p.small_wonders_announced,
					buildings,
				);
			}
			let units = if save_major >= first_major_with_minor {
				unit_type_count(gs)
			} else {
				// Match original float-promoted scenario version check (< 3.0f).
				let major = gs.scenario.version.major;
				let minor = gs.scenario.version.minor;
				let version = f64::from(minor) * f64::from(version_scale) + f64::from(major as i32);
				if version < f64::from(version_threshold) {
					unit_type_count(gs)
				} else {
					gs.scenario.base_unit_type_count
				}
			};
			let parts = spaceship_part_count(gs) as u32;
			let goods = good_count(gs) as u32;
			let p = &mut gs.players[player as usize];
			if units != 0 {
				let n = 2u32.wrapping_mul(units as u32);
				get_array(bytes, &mut offset, &mut p.unit_type_counts, n);
				get_array(bytes, &mut offset, &mut p.units_ordered, n);
				get_array(bytes, &mut offset, &mut p.unit_weights, n);
			}
			if parts != 0 {
				get_array(
					bytes,
					&mut offset,
					&mut p.spaceship_parts,
					parts.wrapping_mul(2),
				);
			}
			if goods != 0 {
				get_array(
					bytes,
					&mut offset,
					&mut p.unknown_1614,
					goods.wrapping_mul(0x60),
				);
				get_array(bytes, &mut offset, &mut p.spare_resources, goods);
			}
		}
		let p = &mut gs.players[player as usize];
		let landmasses = p.landmass_count;
		p.free_landmass_arrays();
		p.landmass_count = landmasses;
		if landmasses != 0 {
			// A count from the save whose bytes pass the heap's limit gets
			// no blocks, where the original's wrap or are refused.
			let new_block = || heap_array::<i32>(landmasses as u32, 4);
			p.unknown_1600 = new_block();
			p.unknown_1604 = new_block();
			p.unknown_1608 = new_block();
			p.unknown_160c = new_block();
			p.cities_on_landmass = new_block();
		}
		// The five blocks are of one size, all made or none; the stores stop
		// at their end.
		let held = p.unknown_1600.as_ref().map_or(0, Vec::len);
		for index in 0..(landmasses.max(0) as usize).min(held) {
			let at = |array: &mut Option<Vec<i32>>, v: i32| {
				if let Some(items) = array {
					items[index] = v;
				}
			};
			at(&mut p.unknown_1600, 0);
			at(&mut p.unknown_1608, -1);
			at(&mut p.unknown_160c, -1);
			at(&mut p.cities_on_landmass, 0);
			at(&mut p.unknown_1604, 0);
		}
		let n = p.landmass_count;
		if n != 0 {
			let mut count = n as u32;
			// The offset moves on by the count as it is after the copy.
			let mut read_array =
				|p: &mut Player, which: fn(&mut Player) -> &mut Option<Vec<i32>>| {
					let landmass_count = p.landmass_count as u32;
					let array = which(p);
					if array.is_none() {
						return;
					}
					let mut at = offset;
					get_array(bytes, &mut at, array, 4u32.wrapping_mul(count));
					count = landmass_count;
					offset += 4u32.wrapping_mul(count);
				};
			read_array(p, |p| &mut p.unknown_1600);
			read_array(p, |p| &mut p.unknown_1604);
			read_array(p, |p| &mut p.unknown_1608);
			if save_major >= first_major_with_160c {
				read_array(p, |p| &mut p.unknown_160c);
			}
			read_array(p, |p| &mut p.cities_on_landmass);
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
		let p = &mut cx.gs.players[player as usize];
		let ring = &mut p.research_goals;
		if ring.count != 0 {
			ring.start = 0;
			ring.count = 0;
			ring.changed = 1;
		}
		let mut items: u32 = save_load(bytes, offset);
		offset = offset.wrapping_add(4);
		if items != 0 {
			// The items past the save's end are not there to read, though
			// the offset moves on by them all; so the save's bytes bound
			// the count, and the ring's index stays in its 256.
			let end = offset.wrapping_add(items.wrapping_mul(4));
			loop {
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
				items -= 1;
				if items == 0 {
					break;
				}
			}
		}
		for k in 0..list_count {
			clear_list(&mut p.hotseat_offers[k]);
			clear_list(&mut p.lists_1ed0[k]);
		}
		if save_minor >= first_minor_with_hotseat_offers {
			read_lists(&mut p.hotseat_offers, bytes, &mut offset);
		}
		if save_minor >= first_minor_with_lists_1ed0 {
			read_lists(&mut p.lists_1ed0, bytes, &mut offset);
		}
		let version = p.record_version;
		let field = |f: &mut i32, offset: &mut u32| {
			*f = save_load(bytes, *offset);
			*offset = offset.wrapping_add(4);
		};
		if version >= 1 {
			for k in 0..4 {
				field(&mut p.unknown_15b8[k], &mut offset);
			}
		}
		if version >= 2 {
			field(&mut p.capital_loss_turns, &mut offset);
			field(&mut p.capital_taker, &mut offset);
		}
		if version >= 3 {
			p.age_flags = save_load(bytes, offset);
			offset = offset.wrapping_add(4);
			field(&mut p.science_age_end, &mut offset);
		}
		if version >= 4 {
			field(&mut p.next_scientific_leader, &mut offset);
		}
		offset
	}

	/// Whether its id's bit is among the game's human players: 1 or 0.
	pub fn is_human(gs: &GameState, player: i32) -> u32 {
		let id = gs.players[player as usize].id as u32;
		u32::from(gs.game.human_players & (1u32 << (id & 31)) != 0)
	}

	/// (0x0047a850)
	pub fn set_relation(&mut self, other: u32, kind: u32, value: i32) {
		self.relations[other as i32 as usize][kind as i32 as usize] = value;
	}
}

/// (0x00495f80) Whether its id's bit is among the game's players.
pub fn in_game(gs: &GameState, player: i32) -> bool {
	let id = gs.players[player as usize].id as u32 & 31;
	gs.game.player_bits & (1u32 << id) != 0
}
