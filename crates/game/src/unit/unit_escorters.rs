//! A unit's escorters (the record of their ids), its vtable's methods, the
//! escortee each escorter follows, and the unit's destructors, which take
//! the record down with it.
//!
//! The ids are a std::vector<int> whose free slots hold -1. Where it grows,
//! the 0 it grows by is a local whose address the vector's insert takes, at
//! the original's place in the frame.

use civ3_base::layout::SavedRange;
use civ3_base::raw::{load, store};
use civ3_base::saved;
use civ3_base::x86::wrapping_abs;
use civ3_engine::timer::Word;
use civ3_engine::unit_art::UnitArt;

use crate::engine::dataio::{BlockBound, DataIO};
use crate::list_classes::list_item_vtable;
use crate::map::Map;
use crate::object_lifetimes::{
	destruct_dataio, member_place, place_of, read_record_at, save_tail, set_block_at,
	write_record_at,
};
use crate::state::{Cx, GameState, find_unit};
use crate::unit::{Unit, UnitEscorters, UnitRef};

const free_slot: i32 = -1;
/// The free slots a reset leaves.
const reset_slots: u32 = 10;
/// The distance of a new escorter that has no unit, against which a farther
/// one is replaced.
const no_distance: i32 = 50000;

const escorter_block: SavedRange = saved!(UnitEscorters, "unknown_1c", "count");

fn size_of(e: &UnitEscorters) -> u32 {
	if e.ids.first.is_some() { e.ids.last } else { 0 }
}
fn id_at(e: &UnitEscorters, i: u32) -> i32 {
	e.ids.first.as_ref().expect("the escorters' block")[i as usize]
}
fn set_id(e: &mut UnitEscorters, i: u32, id: i32) {
	e.ids.first.as_mut().expect("the escorters' block")[i as usize] = id;
}
/// The count the record saves, the vector's size as it is now.
fn recount(e: &mut UnitEscorters) {
	e.count = size_of(e) as i32;
}

/// The vector grown to n with 0s, or cut to n: the elements after n moved
/// down over the ones dropped, by the original's inline copy or, with
/// `by_calls`, its calls of the int copy and the vector's destroy.
fn resize(e: &mut UnitEscorters, n: u32, by_calls: bool) {
	let zero = 0;
	let size = size_of(e);
	if size < n {
		let last = e.ids.last;
		e.ids.insert(last, n - size, zero);
		return;
	}
	if e.ids.first.is_none() || n >= size {
		return;
	}
	let (to, last) = (n, e.ids.last);
	if !by_calls {
		// The tail after n is the empty range [last, last): nothing moves.
		e.ids.last = to;
		return;
	}
	let end = to;
	civ3_engine::game::folded_methods::method_noop_2(Word::Integer(end), Word::Integer(last));
	e.ids.last = end;
}

/// Ten free slots, as the constructor and a read leave them.
fn reset(e: &mut UnitEscorters, by_calls: bool) {
	resize(e, reset_slots, by_calls);
	for i in 0..reset_slots {
		set_id(e, i, free_slot);
	}
	recount(e);
}

/// The place of a unit's escorters.
fn escorters_place(unit: UnitRef) -> BlockBound {
	member_place(
		place_of(unit),
		civ3_base::original_offset!(Unit, "escorters"),
	)
}

impl UnitEscorters {
	/// Slot 0: its destructor (the ids' storage freed, then the DataIO's);
	/// the record is freed with its unit.
	pub fn delete_this(&mut self, a0: u32) {
		self.ids.destruct();
		destruct_dataio(&mut self.io);
	}

	/// The IDLS record: unknown_1c and the count, then that many ids. The
	/// count is the vector's size: each change recounts it, and the read
	/// takes it as the ids it read.
	pub fn write(gs: &mut GameState, unit: UnitRef, bytes: &mut [u8]) -> u32 {
		let e = &mut gs.units[unit].escorters;
		let mut io = e.io;
		let mut n = write_record_at(&mut io, escorters_place(unit), &*e, &escorter_block, bytes);
		e.io = io;
		for i in 0..e.count {
			store(bytes, n as usize, id_at(e, i as u32));
			n += 4;
		}
		n
	}

	/// The vector is sized to the record's count, then the ids copied from
	/// after it.
	pub fn read(gs: &mut GameState, unit: UnitRef, bytes: &[u8]) -> u32 {
		let e = &mut gs.units[unit].escorters;
		let mut io = e.io;
		let mut n = read_record_at(
			&mut io,
			escorters_place(unit),
			&mut *e,
			&escorter_block,
			bytes,
		);
		e.io = io;
		// The ids that the record's count gives, as many as the save holds
		// after it, and none for a count below 0, which the original's
		// resize takes as 2^32 less a few ids: the vector's insert then
		// fills a block whose size wraps, or writes through the null of a
		// refused one. The count is the ids read.
		let held = (save_tail(bytes, n).len() / 4) as u32;
		let ids = u32::try_from(e.count).map_or(0, |count| count.min(held));
		resize(e, ids, false);
		for i in 0..ids {
			set_id(e, i, load(bytes, n as usize));
			n += 4;
		}
		e.count = ids as i32;
		n
	}

	pub fn record_size(gs: &mut GameState, unit: UnitRef) -> u32 {
		let e = &mut gs.units[unit].escorters;
		set_block_at(&mut e.io, escorters_place(unit), &escorter_block);
		let n = e.io.block_record_size();
		let count = e.count;
		if count > 0 {
			n.wrapping_add(4u32.wrapping_mul(count as u32))
		} else {
			n
		}
	}

	/// The id is not added twice; it takes the first free slot, else one
	/// more.
	pub fn add(&mut self, id: i32) -> bool {
		let e = self;
		let mut i = 0;
		while e.ids.first.is_some() && i < size_of(e) {
			if id_at(e, i) == id {
				return false;
			}
			i += 1;
		}
		let mut k = 0;
		while e.ids.first.is_some() && k < size_of(e) {
			if id_at(e, k) == free_slot {
				set_id(e, k, id);
				recount(e);
				return true;
			}
			k += 1;
		}
		resize(e, size_of(e) + 1, true);
		set_id(e, k, id);
		recount(e);
		true
	}

	/// Ten free slots, as the constructor and a read leave them.
	pub fn reset(&mut self) {
		reset(self, false);
	}

	/// The next id after the slot at `cursor` (from the first with
	/// `restart`), its slot left at `cursor`, -1 at the end.
	pub fn next(&mut self, cursor: &mut i32, restart: bool) -> i32 {
		let e = self;
		if restart {
			*cursor = -1;
		}
		let mut i = (*cursor as u32).wrapping_add(1);
		while e.ids.first.is_some() && i < size_of(e) {
			if id_at(e, i) != free_slot {
				*cursor = i as i32;
				return id_at(e, i);
			}
			i += 1;
		}
		*cursor = -1;
		-1
	}

	/// Whether a slot holds an id: the unit escorts any (0x005b21b0).
	pub fn any(&self) -> bool {
		let e = self;
		let mut i = 0;
		while e.ids.first.is_some() && i < size_of(e) {
			if id_at(e, i) != free_slot {
				return true;
			}
			i += 1;
		}
		false
	}
}

impl Unit {
	/// The base's destructor: the animator forgets it and its animation goes,
	/// then its members' (its animation's, its escorters' record's) and the
	/// DataIO's. The unit's own destructor is the base's.
	pub fn destruct_base(cx: &mut Cx<'_>, unit: UnitRef) {
		{
			let u = &mut cx.gs.units[unit];
			u.io.vtable = civ3_base::vtable!(unit_base_vtable);
			u.item_vtable = crate::list_classes::unit_base_item_vtable;
		}
		cx.ui.forget_unit(cx.gs, unit);
		let Cx { gs, es, .. } = cx;
		UnitArt::release_animation(es, &mut gs.units[unit].animation);
		gs.units[unit].unknown_1dc = 0;
		gs.units[unit].animation.destruct(es);
		let u = &mut gs.units[unit];
		u.escorters.delete_this(0);
		u.item_vtable = list_item_vtable;
		destruct_dataio(&mut u.io);
	}

	/// The base item vtable's slot 0, for the list item's place in the unit:
	/// the unit's record's slot 0.
	pub fn delete_with_base(cx: &mut Cx<'_>, unit: UnitRef, flags: u32) {
		let mut record = unit;
		DataIO::delete_this(&mut record, cx, flags);
	}

	/// The base's slot 0: its destructor, and with bit 0 the unit freed.
	pub fn delete_this_base(cx: &mut Cx<'_>, unit: UnitRef, a0: u32) {
		Unit::destruct_base(cx, unit);
		if a0 & 1 != 0 {
			cx.gs.units.remove(unit);
		}
	}

	/// The unit's slot 0, whose destructor is the base's.
	pub fn delete_this(cx: &mut Cx<'_>, unit: UnitRef, a0: u32) {
		Unit::delete_this_base(cx, unit, a0);
	}

	/// Whether a unit escorts it.
	pub fn has_escorters(&self) -> bool {
		let e = &self.escorters;
		let mut i = 0;
		while e.ids.first.is_some() && i < size_of(e) {
			if id_at(e, i) != free_slot {
				return true;
			}
			i += 1;
		}
		false
	}

	/// Where it has the escorters it wants (the vtable's escorts_needed), the
	/// new one takes the place of the farthest that is farther than the new
	/// one (50000 for an id of no unit), which is let go and fortified; none
	/// such, no place. The distances to its escorters are map_distance's,
	/// inlined. Whether it was added.
	pub fn add_escorter(cx: &mut Cx<'_>, unit: UnitRef, id: i32) -> bool {
		if id == -1 {
			return false;
		}
		let gs = &*cx.gs;
		let map = &gs.scenario.map;
		let u = &gs.units[unit];
		let added = find_unit(gs, id);
		let new_distance = match added {
			Some(a) => map.distance(gs.units[a].x, gs.units[a].y, u.x, u.y),
			None => no_distance,
		};
		let e = &u.escorters;
		let (mut farthest, mut farthest_distance, mut escorters) = (-1i32, 0i32, 0i32);
		let mut i = 0;
		while e.ids.first.is_some() && i < size_of(e) {
			let other = id_at(e, i);
			i += 1;
			if other == free_slot {
				continue;
			}
			let Some(v) = find_unit(gs, other) else {
				continue;
			};
			let v = &gs.units[v];
			escorters += 1;
			let mut dx = wrapping_abs((v.x as u32).wrapping_sub(u.x as u32) as i32);
			if map.wrap_flags & Map::wraps_x != 0 && dx > map.width / 2 {
				dx = (map.width as u32).wrapping_sub(dx as u32) as i32;
			}
			dx = wrapping_abs(dx);
			let dy = wrapping_abs(map.distance_y(v.y, u.y));
			let longer = if dx > dy { dx } else { dy };
			let shorter = if dx < dy { dx } else { dy };
			let half = ((((dy as u32).wrapping_add(dx as u32) as i32 / 2) as u32)
				.wrapping_sub(shorter as u32)
				.wrapping_add(1) as i32)
				/ 2;
			let d = (longer as u32).wrapping_sub(half as u32) as i32;
			if new_distance < d && d > farthest_distance {
				farthest_distance = d;
				farthest = (i - 1) as i32;
			}
		}
		if escorters >= Unit::escorts_needed(cx.gs, unit) {
			if farthest == -1 {
				return false;
			}
			let dropped_id = id_at(&cx.gs.units[unit].escorters, farthest as u32);
			let dropped = find_unit(cx.gs, dropped_id).expect("the farthest escorter");
			Unit::set_escortee(cx, dropped, -1);
			Unit::set_state(cx, dropped, Unit::fortified);
		}
		cx.gs.units[unit].escorters.add(id)
	}

	/// It leaves its escortee's escorters (its slot freed, where it is in
	/// them at all) and escorts the new one where that takes it.
	pub fn set_escortee(cx: &mut Cx<'_>, unit: UnitRef, id: i32) {
		let gs = &mut *cx.gs;
		if gs.units[unit].escortee == id {
			return;
		}
		if let Some(old) = find_unit(gs, gs.units[unit].escortee) {
			let this = gs.units[unit].id;
			let e = &mut gs.units[old].escorters;
			let mut i = 0;
			while e.ids.first.is_some() && i < size_of(e) && id_at(e, i) != this {
				i += 1;
			}
			if e.ids.first.is_some() && i < size_of(e) {
				set_id(e, i, free_slot);
				recount(e);
			}
		}
		gs.units[unit].escortee = -1;
		if let Some(escortee) = find_unit(gs, id) {
			let this = gs.units[unit].id;
			if Unit::add_escorter(cx, escortee, this) {
				cx.gs.units[unit].escortee = id;
			}
		}
	}

	/// Each escorter is let go, then the slots reset as the vector's calls
	/// cut them.
	pub fn release_escorters(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut i = 0;
		loop {
			let e = &cx.gs.units[unit].escorters;
			if e.ids.first.is_none() || i >= size_of(e) {
				break;
			}
			let other = id_at(e, i);
			i += 1;
			if other == free_slot {
				continue;
			}
			if let Some(v) = find_unit(cx.gs, other) {
				Unit::set_escortee(cx, v, -1);
			}
		}
		reset(&mut cx.gs.units[unit].escorters, true);
	}
}
