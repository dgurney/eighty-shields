//! The unit's constructors and its UNIT record's write, read and size.

use civ3_base::layout::SavedRange;
use civ3_base::{record_code, saved, vtable};
use civ3_engine::animation::Animation;
use civ3_engine::state::EngineState;

use crate::engine::dataio::{DataIOBase, copy_saved};
use crate::list_classes::{UNIT_BASE_ITEM_VTABLE, UNIT_ITEM_VTABLE};
use crate::map::TileRef;
use crate::object_lifetimes::{
	place_of, read_record_at, save_block, save_tail, set_block_at, write_record_at,
};
use crate::state::{Cx, GameState, find_unit};
use crate::unit::{IdList, TileUnitSlot, TileUnits, Unit, UnitBattleState, UnitRef};

const STR_IDLS: &[u8] = b"idls";
const STR_UNIT: &[u8] = b"unit";

// The save formats of the UNIT record's layouts: from 0x18 the record of
// today, before it shorter ones, and before 0x12 one of the first fields
// with the rest copied without a header after it (from 0x10, with a path of
// 0x80 bytes before).
const FIRST_MAJOR_WITH_PROTECTORS: i32 = 0x18;
const FIRST_MAJOR_WITH_CHARM: i32 = 0x13;
const FIRST_MAJOR_AS_ONE_RECORD: i32 = 0x12;
const FIRST_MAJOR_WITH_LONG_PATH: i32 = 0x10;

// The record of today, and the shorter ones of older saves.
const RECORD: SavedRange = saved!(Unit, "id", "leader_kind");
const RECORD_THROUGH_CHARM: SavedRange = saved!(Unit, "id", "charmed");
const RECORD_TO_PRINCESS_RACE: SavedRange = saved!(Unit, "id", "princess_race");
// The first fields of the oldest records (the name's first 0x20 bytes), and
// what is copied after them: the go-to and the path's first 0x80 bytes
// before the save format 0x10, then the path's length on, or from 0x10 the
// go-to on. Minor version 0 ends at animating_action, just before 0x1dd.
// Later versions also include the fields through princess_race.
const OLDEST_RECORD: SavedRange = saved!(Unit, "id", "name", 0x20);
const OLDEST_GOTO_AND_SHORT_PATH: SavedRange = saved!(Unit, "goto_x", "path", 0x80);
const OLDEST_GOTO: [SavedRange; 2] = [
	saved!(Unit, "goto_x", "animating_action"),
	saved!(Unit, "goto_x", "princess_race"),
];
const OLDEST_PATH_LENGTH: [SavedRange; 2] = [
	saved!(Unit, "path_length", "animating_action"),
	saved!(Unit, "path_length", "princess_race"),
];

/// Which of the oldest records' ends a save has.
fn oldest_end(gs: &GameState) -> usize {
	usize::from(gs.save_minor != 0)
}

fn read_unit_record(gs: &mut GameState, unit: UnitRef, range: &SavedRange, bytes: &[u8]) -> u32 {
	let unit_data = &mut gs.units[unit];
	let mut io = unit_data.io;
	let n = read_record_at(&mut io, place_of(unit), &mut *unit_data, range, bytes);
	unit_data.io = io;
	n
}

impl IdList {
	/// The protectors' record: no slots, then ten free ones, "IDLS".
	pub fn new() -> Self {
		let mut e = IdList {
			io: DataIOBase::new(),
			..IdList::default()
		};
		e.io.vtable = vtable!(ID_LIST_VTABLE);
		e.io.fourcc = record_code(STR_IDLS, true);
		e.clear_all();
		e.list_header = 1;
		e
	}
}

impl Unit {
	/// The base's constructor of the unit `unit` will be: the DataIO, the
	/// list item, the protectors (reset to ten free slots), the animation,
	/// whose idle wait draws from the C runtime's rand, then the vtables,
	/// the FOURCC "UNIT" and the fields of the base's own. The game's fields
	/// keep what the memory held. The base writes 0 for the protectors'
	/// allocator, which nothing reads, where the original copies a byte of
	/// its frame that nothing writes.
	pub fn new_base(es: &mut EngineState, unit: UnitRef) -> Self {
		// Of the base's own fields, those not set here it sets to 0, as
		// Default leaves them.
		let mut unit_ref = Unit {
			io: DataIOBase::new(),
			item_vtable: UNIT_BASE_ITEM_VTABLE,
			protectors: IdList::new(),
			animation: Animation::new(es),
			battle: UnitBattleState {
				attack_direction: -1,
				enemy_id: -1,
				..UnitBattleState::default()
			},
			princess_type: -1,
			princess_race: -1,
			attack_target_holder: -1,
			bombard_x: -1,
			bombard_y: -1,
			network_ready: 1,
			record_version: Unit::CURRENT_RECORD_VERSION,
			..Unit::default()
		};
		unit_ref.io.vtable = vtable!(UNIT_BASE_VTABLE);
		unit_ref.io.fourcc = record_code(STR_UNIT, true);
		// The block of the records of the save formats 0x13 to 0x17, which
		// write and read set again.
		set_block_at(&mut unit_ref.io, place_of(unit), &RECORD_THROUGH_CHARM);
		unit_ref
	}

	/// The record's size: the UNIT record's, and the protectors', through their
	/// vtable.
	pub fn record_size(gs: &mut GameState, unit: UnitRef) -> u32 {
		let unit_data = &mut gs.units[unit];
		set_block_at(&mut unit_data.io, place_of(unit), &RECORD);
		let n = unit_data.io.block_record_size();
		n.wrapping_add(IdList::record_size(gs, unit))
	}

	/// write(bytes): the UNIT record, of today's version, then the protectors'
	/// after it, even after a failed write. Returns the bytes written.
	pub fn write(gs: &mut GameState, unit: UnitRef, bytes: &mut [u8]) -> u32 {
		let unit_data = &mut gs.units[unit];
		unit_data.record_version = Unit::CURRENT_RECORD_VERSION;
		let mut io = unit_data.io;
		let n = write_record_at(&mut io, place_of(unit), &*unit_data, &RECORD, bytes);
		unit_data.io = io;
		n.wrapping_add(IdList::write(gs, unit, &mut bytes[n as usize..]))
	}

	/// read(bytes): the units it was escorted by are let go and its protectors
	/// reset, then the record of the save's format. Today's has the protectors
	/// after it from the record's version 2 on, and a record of version 1
	/// escorts nothing. The older ones' protector, old_protector, is added again.
	/// Returns the bytes read; for the oldest records, their first record's size
	/// and the bytes copied after it, whatever the record's read gives.
	pub fn read(cx: &mut Cx<'_>, unit: UnitRef, bytes: &[u8]) -> u32 {
		// Each escort let go frees its slot, so the slots are read anew.
		let mut i = 0;
		while let Some(&id) = cx.gs.units[unit].protectors.ids.items().get(i) {
			if id != -1
				&& let Some(protector) = find_unit(cx.gs, id)
			{
				Unit::set_protected_unit(cx, protector, -1);
			}
			i += 1;
		}
		cx.gs.units[unit].protectors.clear_all();
		let major = cx.gs.save_major;
		if major >= FIRST_MAJOR_WITH_PROTECTORS {
			let n = read_unit_record(cx.gs, unit, &RECORD, bytes);
			let unit_data = &mut cx.gs.units[unit];
			if unit_data.record_version < Unit::CURRENT_RECORD_VERSION {
				unit_data.old_protector = -1;
				unit_data.protected_unit_id = -1;
				return n;
			}
			return n.wrapping_add(IdList::read(cx.gs, unit, save_tail(bytes, n)));
		}
		if major >= FIRST_MAJOR_AS_ONE_RECORD {
			let range = if major >= FIRST_MAJOR_WITH_CHARM {
				&RECORD_THROUGH_CHARM
			} else {
				&RECORD_TO_PRINCESS_RACE
			};
			let n = read_unit_record(cx.gs, unit, range, bytes);
			if major < FIRST_MAJOR_WITH_CHARM {
				cx.gs.units[unit].charmed = 0;
			}
			let old = cx.gs.units[unit].old_protector;
			Unit::add_protector(cx, unit, old);
			return n;
		}
		// The oldest: a record of the first fields, then the rest copied as it
		// is, its size the block's.
		read_unit_record(cx.gs, unit, &OLDEST_RECORD, bytes);
		let end = oldest_end(cx.gs);
		let unit_data = &mut cx.gs.units[unit];
		let mut record_size = unit_data.io.block_record_size();
		// Copies the range from bytes + n, by the block's size, and adds that
		// size to n.
		let mut copy = |unit_data: &mut Unit, r: &SavedRange| {
			set_block_at(&mut unit_data.io, place_of(unit), r);
			let size = unit_data.io.block_size();
			copy_saved(unit_data, r, &save_block(bytes, record_size, size), size);
			record_size += size;
		};
		if major >= FIRST_MAJOR_WITH_LONG_PATH {
			copy(unit_data, &OLDEST_GOTO[end]);
		} else {
			copy(unit_data, &OLDEST_GOTO_AND_SHORT_PATH);
			copy(unit_data, &OLDEST_PATH_LENGTH[end]);
		}
		let old = cx.gs.units[unit].old_protector;
		Unit::add_protector(cx, unit, old);
		record_size
	}

	/// The unit `unit` will be: the base's, then the unit's vtables.
	pub fn new(es: &mut EngineState, unit: UnitRef) -> Self {
		let mut u = Unit::new_base(es, unit);
		u.io.vtable = vtable!(UNIT_VTABLE);
		u.item_vtable = UNIT_ITEM_VTABLE;
		u
	}

	/// The unit put first on the tile's chain (the tile's unit, then `unit`):
	/// in a free slot, or a new one after the last, the list grown where it is
	/// full; a list without slots leaves the tile with none (-1). A move's
	/// arrival and the save's reader inline it.
	pub fn enter(gs: &mut GameState, unit: UnitRef, tile: TileRef) {
		let id = gs.units[unit].id;
		let first = gs.tiles[tile].stack_index();
		let list = &mut gs.tile_units;
		let Some(slots) = list.slots.as_mut() else {
			gs.tiles[tile].stack_index = -1;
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
		let slot = if list.free_count > 0 {
			let slot = list.free_head;
			list.free_head = slots[slot as usize].next;
			list.free_count -= 1;
			slot
		} else {
			list.last += 1;
			list.last
		};
		slots[slot as usize].next = first;
		slots[slot as usize].unit = id;
		gs.tiles[tile].stack_index = slot;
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
