//! The unit's constructors and its UNIT record's write, read and size.

use civ3_base::layout::SavedRange;
use civ3_base::{record_code, saved, string, vtable};
use civ3_engine::animation::Animation;
use civ3_engine::state::EngineState;

use crate::engine::dataio::{DataIOBase, copy_saved};
use crate::list_classes::{list_item_vtable, unit_base_item_vtable, unit_item_vtable};
use crate::map::TileRef;
use crate::object_lifetimes::{
	place_of, read_record_at, save_block, save_tail, set_block_at, write_record_at,
};
use crate::state::{Cx, GameState, find_unit};
use crate::unit::{TileUnitSlot, TileUnits, Unit, UnitEscorters, UnitRef};

string!(str_idls = b"idls");
string!(str_unit = b"unit");

// The save formats of the UNIT record's layouts: from 0x18 the record of
// today, before it shorter ones, and before 0x12 one of the first fields
// with the rest copied without a header after it (from 0x10, with a path of
// 0x80 bytes before).
const first_major_with_escorters: i32 = 0x18;
const first_major_with_unknown_1ed: i32 = 0x13;
const first_major_as_one_record: i32 = 0x12;
const first_major_with_long_path: i32 = 0x10;

// The record of today, and the shorter ones of older saves.
const record: SavedRange = saved!(Unit, "id", "leader_kind");
const record_to_unknown_1ed: SavedRange = saved!(Unit, "id", "unknown_1ed");
const record_to_captive_race: SavedRange = saved!(Unit, "id", "captive_race");
// The first fields of the oldest records (the name's first 0x20 bytes), and
// what is copied after them: the go-to and the path's first 0x80 bytes
// before the save format 0x10, then the path's length on, or from 0x10 the
// go-to on, either to captive_race, or in a save of minor 0, which lacks the
// fields from 0x1dd on, to unknown_1dc.
const oldest_record: SavedRange = saved!(Unit, "id", "name", 0x20);
const oldest_goto_and_short_path: SavedRange = saved!(Unit, "goto_x", "path", 0x80);
const oldest_goto: [SavedRange; 2] = [
	saved!(Unit, "goto_x", "unknown_1dc"),
	saved!(Unit, "goto_x", "captive_race"),
];
const oldest_path_length: [SavedRange; 2] = [
	saved!(Unit, "path_length", "unknown_1dc"),
	saved!(Unit, "path_length", "captive_race"),
];

/// Which of the oldest records' ends a save has.
fn oldest_end(gs: &GameState) -> usize {
	if gs.save_minor != 0 { 1 } else { 0 }
}

fn read_unit_record(gs: &mut GameState, unit: UnitRef, range: &SavedRange, bytes: &[u8]) -> u32 {
	let u = &mut gs.units[unit];
	let mut io = u.io;
	let n = read_record_at(&mut io, place_of(unit), &mut *u, range, bytes);
	u.io = io;
	n
}

impl UnitEscorters {
	/// The escorters' record: no slots, then ten free ones, "IDLS".
	pub fn new() -> Self {
		let mut e = UnitEscorters {
			io: DataIOBase::new(),
			..UnitEscorters::default()
		};
		e.io.vtable = vtable!(unit_escorters_vtable);
		e.io.fourcc = record_code(str_idls.get(), true);
		e.reset();
		e.unknown_1c = 1;
		e
	}
}

impl Unit {
	/// The base's constructor of the unit `unit` will be: the DataIO, the
	/// list item, the escorters (reset to ten free slots), the animation,
	/// whose idle wait draws from the C runtime's rand, then the vtables,
	/// the FOURCC "UNIT" and the fields of the base's own. The game's fields
	/// keep what the memory held. The base writes 0 for the escorters'
	/// allocator, which nothing reads, where the original copies a byte of
	/// its frame that nothing writes.
	pub fn new_base(es: &mut EngineState, unit: UnitRef) -> Self {
		let mut u = Unit {
			io: DataIOBase::new(),
			item_vtable: list_item_vtable,
			..Unit::default()
		};
		u.escorters = UnitEscorters::new();
		u.animation = Animation::new(es);
		u.io.vtable = vtable!(unit_base_vtable);
		u.item_vtable = unit_base_item_vtable;

		u.unknown_22c = 0;
		u.unknown_240 = 0;
		u.attack_direction = -1;
		u.unknown_23c = 0;
		u.opponent = -1;
		u.attack_target_x = 0;
		u.attack_target_y = 0;
		u.unknown_244 = 0;
		u.io.fourcc = record_code(str_unit.get(), true);
		// The block of the records of the save formats 0x13 to 0x17, which
		// write and read set again.
		set_block_at(&mut u.io, place_of(unit), &record_to_unknown_1ed);
		u.unknown_1ed = 0;
		u.unknown_24c = 0;
		u.unknown_24d = 0;
		u.unknown_24e = 0;
		u.unknown_24f = 0;
		u.unknown_250 = 0;
		u.group_move = 0;
		u.captive_type = -1;
		u.captive_race = -1;
		u.attack_target_holder = -1;
		u.bombard_x = -1;
		u.bombard_y = -1;
		u.network_ready = 1;
		u.record_version = Unit::current_record_version;
		u.spent = 0;
		u
	}

	/// The record's size: the UNIT record's, and the escorters', through their
	/// vtable.
	pub fn record_size(gs: &mut GameState, unit: UnitRef) -> u32 {
		let u = &mut gs.units[unit];
		set_block_at(&mut u.io, place_of(unit), &record);
		let n = u.io.block_record_size();
		n.wrapping_add(UnitEscorters::record_size(gs, unit))
	}

	/// write(bytes): the UNIT record, of today's version, then the escorters'
	/// after it, even after a failed write. Returns the bytes written.
	pub fn write(gs: &mut GameState, unit: UnitRef, bytes: &mut [u8]) -> u32 {
		let u = &mut gs.units[unit];
		u.record_version = Unit::current_record_version;
		let mut io = u.io;
		let n = write_record_at(&mut io, place_of(unit), &*u, &record, bytes);
		u.io = io;
		n.wrapping_add(UnitEscorters::write(gs, unit, &mut bytes[n as usize..]))
	}

	/// read(bytes): the units it was escorted by are let go and its escorters
	/// reset, then the record of the save's format. Today's has the escorters
	/// after it from the record's version 2 on, and a record of version 1
	/// escorts nothing. The older ones' escorter, old_escorter, is added again.
	/// Returns the bytes read; for the oldest records, their first record's size
	/// and the bytes copied after it, whatever the record's read gives.
	pub fn read(cx: &mut Cx<'_>, unit: UnitRef, bytes: &[u8]) -> u32 {
		let mut i = 0u32;
		loop {
			let e = &cx.gs.units[unit].escorters;
			if e.ids.first.is_none() {
				break;
			}
			let size = e.ids.last;
			if i >= size {
				break;
			}
			let id = e.ids.first.as_ref().expect("the escorters' block")[i as usize];
			if id != -1
				&& let Some(escorter) = find_unit(cx.gs, id)
			{
				Unit::set_escortee(cx, escorter, -1);
			}
			i += 1;
		}
		cx.gs.units[unit].escorters.reset();
		let major = cx.gs.save_major;
		if major >= first_major_with_escorters {
			let n = read_unit_record(cx.gs, unit, &record, bytes);
			let u = &mut cx.gs.units[unit];
			if u.record_version < Unit::current_record_version {
				u.old_escorter = -1;
				u.escortee = -1;
				return n;
			}
			return n.wrapping_add(UnitEscorters::read(cx.gs, unit, save_tail(bytes, n)));
		}
		if major >= first_major_as_one_record {
			let range = if major >= first_major_with_unknown_1ed {
				&record_to_unknown_1ed
			} else {
				&record_to_captive_race
			};
			let n = read_unit_record(cx.gs, unit, range, bytes);
			if major < first_major_with_unknown_1ed {
				cx.gs.units[unit].unknown_1ed = 0;
			}
			let old = cx.gs.units[unit].old_escorter;
			Unit::add_escorter(cx, unit, old);
			return n;
		}
		// The oldest: a record of the first fields, then the rest copied as it
		// is, its size the block's.
		read_unit_record(cx.gs, unit, &oldest_record, bytes);
		let end = oldest_end(cx.gs);
		let u = &mut cx.gs.units[unit];
		let mut n = u.io.block_record_size();
		// Copies the range from bytes + n, by the block's size, and adds that
		// size to n.
		let mut copy = |u: &mut Unit, r: &SavedRange| {
			set_block_at(&mut u.io, place_of(unit), r);
			let size = u.io.block_size();
			copy_saved(u, r, &save_block(bytes, n, size), size);
			n += size;
		};
		if major >= first_major_with_long_path {
			copy(u, &oldest_goto[end]);
		} else {
			copy(u, &oldest_goto_and_short_path);
			copy(u, &oldest_path_length[end]);
		}
		let old = cx.gs.units[unit].old_escorter;
		Unit::add_escorter(cx, unit, old);
		n
	}

	/// The unit `unit` will be: the base's, then the unit's vtables.
	pub fn new(es: &mut EngineState, unit: UnitRef) -> Self {
		let mut u = Unit::new_base(es, unit);
		u.io.vtable = vtable!(unit_vtable);
		u.item_vtable = unit_item_vtable;
		u
	}

	/// The unit put first on the tile's chain (the tile's get_unit, then `unit`):
	/// in a free slot, or a new one after the last, the list grown where it is
	/// full; a list without slots leaves the tile with none (-1). A move's
	/// arrival and the save's reader inline it.
	pub fn enter(gs: &mut GameState, unit: UnitRef, t: TileRef) {
		let id = gs.units[unit].id;
		let first = gs.tiles[t].get_unit();
		let list = &mut gs.tile_units;
		let Some(slots) = list.slots.as_mut() else {
			gs.tiles[t].unit = -1;
			return;
		};
		if list.last == list.capacity - 1 && list.free_count == 0 {
			let old = list.capacity;
			list.capacity = old * 2;
			let mut grown = vec![TileUnitSlot::default(); list.capacity.max(0) as usize];
			grown[..old as usize].copy_from_slice(&slots[..old as usize]);
			for slot in grown.iter_mut().skip(old as usize) {
				slot.next = -1;
				// Unused tail slots past last() are never read by the game,
				// but the value hash walks all capacity() slots.
				slot.unit = 0;
			}
			*slots = grown;
		}
		let slot;
		if list.free_count > 0 {
			slot = list.free_head;
			list.free_head = slots[slot as usize].next;
			list.free_count -= 1;
		} else {
			slot = if list.last == -1 { 0 } else { list.last + 1 };
			list.last = slot;
		}
		slots[slot as usize].next = first;
		slots[slot as usize].unit = id;
		gs.tiles[t].unit = slot;
	}
}

impl TileUnits {
	/// The unit in a slot, and in `next` the slot of the tile's next unit, or -1
	/// with no_unit for a slot outside the slots. A slot within them is taken as
	/// it is, in use or not. The walks of a tile's units call it for the
	/// tile's `unit` and go on through `next` with copies of it inlined, until
	/// a unit of -1: no_unit's.
	pub fn get(&self, slot: i32, next: &mut i32) -> i32 {
		if let Some(slots) = self.slots.as_ref()
			&& slot >= 0
			&& slot <= self.last
		{
			let s = &slots[slot as usize];
			*next = s.next;
			return s.unit;
		}
		*next = -1;
		self.no_unit
	}
}
