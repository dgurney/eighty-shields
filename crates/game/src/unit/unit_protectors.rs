//! A unit's protectors (the record of their ids), its vtable's methods, the
//! protected unit each protector follows, and the unit's destructors, which take
//! the record down with it.
//!
//! The ids are a std::vector<int> whose free slots hold -1.

use civ3_base::layout::SavedRange;
use civ3_base::raw::{load, store};
use civ3_base::saved;
use civ3_base::x86::wrapping_abs;
use civ3_engine::unit_art::UnitArt;

use crate::engine::dataio::{BlockBound, DataIO};
use crate::list_classes::TRASH_ITEM_VTABLE;
use crate::map::Civ3World;
use crate::object_lifetimes::{
	destruct_dataio, member_place, place_of, read_record_at, save_tail, set_block_at,
	write_record_at,
};
use crate::state::{Cx, GameState, find_unit};
use crate::unit::{IdList, Unit, UnitRef};

const FREE_SLOT: i32 = -1;
/// The free slots a reset leaves.
const RESET_SLOTS: u32 = 10;
/// The distance of a new protector that has no unit, against which a farther
/// one is replaced.
const NO_DISTANCE: i32 = 50000;

const ID_LIST_BLOCK: SavedRange = saved!(IdList, "list_header", "count");

fn id_at(e: &IdList, i: u32) -> i32 {
	e.ids.first.as_ref().expect("the protectors' block")[i as usize]
}
/// The count the record saves, the vector's size as it is now.
fn recount(e: &mut IdList) {
	e.count = e.ids.size() as i32;
}

/// The vector grown to n with 0s at its end, or cut to n.
fn resize(e: &mut IdList, n: u32) {
	let size = e.ids.size();
	if size < n {
		let last = e.ids.last;
		e.ids.insert(last, n - size, 0);
	} else if e.ids.first.is_some() && n < size {
		e.ids.last = n;
	}
}

/// The place of a unit's protectors.
fn protector_ids_place(unit: UnitRef) -> BlockBound {
	member_place(
		place_of(unit),
		civ3_base::original_offset!(Unit, "protectors"),
	)
}

impl IdList {
	/// Slot 0: its destructor (the ids' storage freed, then the DataIO's);
	/// the record is freed with its unit, whatever the flags.
	pub fn delete_this(&mut self) {
		self.ids.destruct();
		destruct_dataio(&mut self.io);
	}

	/// The IDLS record holds the list header, the count, then that many IDs. The
	/// count is the vector's size: each change recounts it, and the read
	/// takes it as the ids it read.
	pub fn write(gs: &mut GameState, unit: UnitRef, bytes: &mut [u8]) -> u32 {
		let e = &mut gs.units[unit].protectors;
		let mut io = e.io;
		let mut n = write_record_at(
			&mut io,
			protector_ids_place(unit),
			&*e,
			&ID_LIST_BLOCK,
			bytes,
		);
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
		let e = &mut gs.units[unit].protectors;
		let mut io = e.io;
		let mut n = read_record_at(
			&mut io,
			protector_ids_place(unit),
			&mut *e,
			&ID_LIST_BLOCK,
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
		resize(e, ids);
		for slot in &mut e.ids.items_mut()[..ids as usize] {
			*slot = load(bytes, n as usize);
			n += 4;
		}
		e.count = ids as i32;
		n
	}

	pub fn record_size(gs: &mut GameState, unit: UnitRef) -> u32 {
		let e = &mut gs.units[unit].protectors;
		set_block_at(&mut e.io, protector_ids_place(unit), &ID_LIST_BLOCK);
		let record_size = e.io.block_record_size();
		let count = e.count;
		if count > 0 {
			record_size.wrapping_add(4u32.wrapping_mul(count as u32))
		} else {
			record_size
		}
	}

	/// The id is not added twice; it takes the first free slot, else one
	/// more.
	pub fn add_id(&mut self, id: i32) -> bool {
		if self.ids.items().contains(&id) {
			return false;
		}
		if let Some(slot) = self
			.ids
			.items_mut()
			.iter_mut()
			.find(|slot| **slot == FREE_SLOT)
		{
			*slot = id;
		} else {
			let size = self.ids.size();
			resize(self, size + 1);
			self.ids.items_mut()[size as usize] = id;
		}
		recount(self);
		true
	}

	/// Ten free slots, as the constructor and a read leave them.
	pub fn clear_all(&mut self) {
		resize(self, RESET_SLOTS);
		self.ids.items_mut()[..RESET_SLOTS as usize].fill(FREE_SLOT);
		recount(self);
	}

	/// The next id after the slot at `cursor` (from the first with
	/// `restart`), its slot left at `cursor`, -1 at the end.
	pub fn next_id(&self, cursor: &mut i32, restart: bool) -> i32 {
		if restart {
			*cursor = -1;
		}
		let from = (*cursor as u32).wrapping_add(1) as usize;
		let next = self
			.ids
			.items()
			.iter()
			.enumerate()
			.skip(from)
			.find(|&(_, &id)| id != FREE_SLOT);
		match next {
			Some((i, &id)) => {
				*cursor = i as i32;
				id
			}
			None => {
				*cursor = -1;
				-1
			}
		}
	}

	/// Whether the unit has a protector (0x005b21b0).
	pub fn any_valid(&self) -> bool {
		self.ids.items().iter().any(|&id| id != FREE_SLOT)
	}
}

impl Unit {
	/// The base's destructor: the animator forgets it and its animation goes,
	/// then its members' (its animation's, its protectors' record's) and the
	/// DataIO's. The unit's own destructor is the base's.
	pub fn destruct_base(cx: &mut Cx<'_>, unit: UnitRef) {
		{
			let unit_data = &mut cx.gs.units[unit];
			unit_data.io.vtable = civ3_base::vtable!(UNIT_BASE_VTABLE);
			unit_data.item_vtable = crate::list_classes::UNIT_BASE_ITEM_VTABLE;
		}
		cx.ui.forget_unit(cx.gs, unit);
		let Cx { gs, es, .. } = cx;
		UnitArt::release_animation(es, &mut gs.units[unit].animation);
		gs.units[unit].animating_action = 0;
		gs.units[unit].animation.destruct(es);
		let unit_data = &mut gs.units[unit];
		unit_data.protectors.delete_this();
		unit_data.item_vtable = TRASH_ITEM_VTABLE;
		destruct_dataio(&mut unit_data.io);
	}

	/// The base item vtable's slot 0, for the list item's place in the unit:
	/// the unit's record's slot 0.
	pub fn delete_with_base(cx: &mut Cx<'_>, unit: UnitRef, free: bool) {
		let mut record = unit;
		DataIO::delete_this(&mut record, cx, free);
	}

	/// The base's slot 0: its destructor, and where `free` the unit freed.
	pub fn delete_this_base(cx: &mut Cx<'_>, unit: UnitRef, free: bool) {
		Unit::destruct_base(cx, unit);
		if free {
			cx.gs.units.remove(unit);
		}
	}

	/// The unit's slot 0, whose destructor is the base's.
	pub fn delete_this(cx: &mut Cx<'_>, unit: UnitRef, free: bool) {
		Unit::delete_this_base(cx, unit, free);
	}

	/// Whether a unit escorts it.
	pub fn has_protectors(&self) -> bool {
		self.protectors.any_valid()
	}

	/// Where it has the protectors it wants (the vtable's ai_max_num_protectors), the
	/// new one takes the place of the farthest that is farther than the new
	/// one (50000 for an id of no unit), which is let go and fortified; none
	/// such, no place. The distances to its protectors are map_distance's,
	/// inlined. Whether it was added.
	pub fn add_protector(cx: &mut Cx<'_>, unit: UnitRef, id: i32) -> bool {
		if id == -1 {
			return false;
		}
		let gs = &*cx.gs;
		let map = &gs.scenario.map;
		let unit_data = &gs.units[unit];
		let added = find_unit(gs, id);
		let new_distance = match added {
			Some(a) => map.distance(gs.units[a].x, gs.units[a].y, unit_data.x, unit_data.y),
			None => NO_DISTANCE,
		};
		let (mut farthest, mut farthest_distance, mut protectors) = (None, 0i32, 0i32);
		for (i, &other) in unit_data.protectors.ids.items().iter().enumerate() {
			if other == FREE_SLOT {
				continue;
			}
			let Some(other_unit) = find_unit(gs, other) else {
				continue;
			};
			let v = &gs.units[other_unit];
			protectors += 1;
			let mut dx = wrapping_abs((v.x as u32).wrapping_sub(unit_data.x as u32) as i32);
			if map.wrap_flags & Civ3World::WRAPS_X != 0 && dx > map.width / 2 {
				dx = (map.width as u32).wrapping_sub(dx as u32) as i32;
			}
			dx = wrapping_abs(dx);
			let dy = wrapping_abs(map.distance_y(v.y, unit_data.y));
			let longer = dx.max(dy);
			let shorter = dx.min(dy);
			let half = ((((dy as u32).wrapping_add(dx as u32) as i32 / 2) as u32)
				.wrapping_sub(shorter as u32)
				.wrapping_add(1) as i32)
				/ 2;
			let d = (longer as u32).wrapping_sub(half as u32) as i32;
			if new_distance < d && d > farthest_distance {
				farthest_distance = d;
				farthest = Some(i as u32);
			}
		}
		if protectors >= Unit::ai_max_num_protectors(cx.gs, unit) {
			let Some(farthest) = farthest else {
				return false;
			};
			let dropped_id = id_at(&cx.gs.units[unit].protectors, farthest);
			let dropped = find_unit(cx.gs, dropped_id).expect("the farthest protector");
			Unit::set_protected_unit(cx, dropped, -1);
			Unit::set_orders(cx, dropped, Unit::FORTIFIED);
		}
		cx.gs.units[unit].protectors.add_id(id)
	}

	/// It leaves its protected unit's protectors (its slot freed, where it is in
	/// them at all) and escorts the new one where that takes it.
	pub fn set_protected_unit(cx: &mut Cx<'_>, unit: UnitRef, id: i32) {
		let gs = &mut *cx.gs;
		if gs.units[unit].protected_unit_id == id {
			return;
		}
		if let Some(old) = find_unit(gs, gs.units[unit].protected_unit_id) {
			let this = gs.units[unit].id;
			let e = &mut gs.units[old].protectors;
			if let Some(slot) = e.ids.items_mut().iter_mut().find(|slot| **slot == this) {
				*slot = FREE_SLOT;
				recount(e);
			}
		}
		gs.units[unit].protected_unit_id = -1;
		if let Some(protected_unit_id) = find_unit(gs, id) {
			let this = gs.units[unit].id;
			if Unit::add_protector(cx, protected_unit_id, this) {
				cx.gs.units[unit].protected_unit_id = id;
			}
		}
	}

	/// Each protector is let go, then the slots reset as the vector's calls
	/// cut them.
	pub fn clear_protection(cx: &mut Cx<'_>, unit: UnitRef) {
		// Each protector let go frees its slot, so the slots are read anew.
		let mut i = 0;
		while let Some(&other) = cx.gs.units[unit].protectors.ids.items().get(i) {
			i += 1;
			if other != FREE_SLOT
				&& let Some(v) = find_unit(cx.gs, other)
			{
				Unit::set_protected_unit(cx, v, -1);
			}
		}
		cx.gs.units[unit].protectors.clear_all();
	}
}
