//! The city's constructors and its CITY, BINF, POPD and CTPG records.

use civ3_base::layout::SavedRange;
use civ3_base::raw::store;
use civ3_base::{record_code, saved, string, vtable};
use civ3_engine::animation::Animation;
use civ3_engine::state::EngineState;

use crate::biq::unit_type::IntVector;
use crate::city::{
	Bitmap, BitmapAt, BuildingEntry, Citizen, CitizenRef, City, CityBuildings, CityBuildingsOf,
	CityCtpg, CityCtpgOf, CityPopulation, CityPopulationOf, CityRef, bitmap_block, citizen_block,
	city_buildings_block, city_population_block,
};
use crate::engine::dataio::{self, BlockBound, DataIO, DataIOBase};
use crate::engine::saved_fields::SavedFields;
use crate::game::{Date, DateAt, year_to_turn};
use crate::id_list::{CitizensList, IdList};
use crate::list_classes::{
	citizen_item_vtable, city_base_item_vtable, city_item_vtable, list_item_vtable,
};
use crate::object_lifetimes::{
	frame_place, heap_array, heap_limit, member_place, place_of, read_record_at, save_block,
	save_load, save_tail, set_block_at, write_record_at,
};
use crate::source_literals::str_ctzn;
use crate::state::{Cx, GameState};

string!(str_binf = b"BInf");
string!(str_bitm = b"bitm");
string!(str_city = b"CITY");
string!(str_ctpg = b"CTPG");
string!(str_popd = b"PopD");

const animation_unread: u32 = 5;
const list_capacity: u32 = 100;
/// The slots of a citizens' list that its growth can give: it doubles from
/// citizen_list_capacity (8), and the bytes of 2^29 slots of 8 bytes wrap
/// at 32 bits.
const citizen_slots_max: i32 = 1 << 28;
const first_major_with_version: i32 = 0x14;
const first_minor_with_date: i32 = 4;

/// Whether the heap gives the block that the timers' vector grows into for
/// `more` timers, as its resize and insert size it: none where it has room,
/// else its size and the more of its size and `more`.
pub(crate) fn timers_fit(vector: &IntVector, more: u32) -> bool {
	if more <= vector.end - vector.last {
		return true;
	}
	let size = u64::from(vector.size());
	let grow = if vector.first.is_some() && size > u64::from(more) {
		size
	} else {
		u64::from(more)
	};
	(size + grow) * 4 <= heap_limit
}

/// The timers' count, (last - first) / 4, or none without a block.
fn timer_size(city: &City) -> i32 {
	if city.timer_vector.first.is_some() {
		city.timer_vector.last as i32
	} else {
		0
	}
}

const head_blocks: [SavedRange; 5] = [
	saved!(City, "id", "animation_id"),
	saved!(City, "unhappiness", "disease_kind"),
	saved!(City, "hud_icons", "hud_icons", 0x24),
	saved!(City, "culture_income", "rally_y"),
	saved!(City, "name", "yields[9]", 0xc),
];
const version_block: SavedRange = saved!(City, "teleports", "record_version");
const timer_count_block: SavedRange = saved!(City, "timer_count", "timer_count");
const extra_shields_block: SavedRange = saved!(City, "extra_shields", "extra_shields");

/// Each timer is stored as a single-dword CITY record (0x004bc650): its
/// header, then its value.
const timer_record_size: u32 = DataIOBase::header as u32 + 4;

/// The place of a member at `offset` of a city.
fn city_member(city: CityRef, offset: u32) -> BlockBound {
	member_place(place_of(city), offset)
}

/// set_block(city, range) of the city's own record.
fn set_city_block(gs: &mut GameState, city: CityRef, range: &SavedRange) {
	set_block_at(&mut gs.cities[city].io, place_of(city), range);
}

fn write_city_record(
	gs: &mut GameState,
	city: CityRef,
	range: &SavedRange,
	bytes: &mut [u8],
) -> u32 {
	let c = &mut gs.cities[city];
	let mut io = c.io;
	let n = write_record_at(&mut io, place_of(city), &*c, range, bytes);
	c.io = io;
	n
}

fn read_city_record(gs: &mut GameState, city: CityRef, range: &SavedRange, bytes: &[u8]) -> u32 {
	let c = &mut gs.cities[city];
	let mut io = c.io;
	let n = read_record_at(&mut io, place_of(city), &mut *c, range, bytes);
	c.io = io;
	n
}

impl City {
	/// Its citizens' list emptied, its citizens handed to the deferred
	/// deletion, and given its starting slots, as the CITY record's read and
	/// the set-up do it.
	pub fn renew_citizens(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &mut *cx.gs;
		let capacity = gs.citizen_list_capacity;
		let list = &mut gs.cities[city].citizens;
		if list.slots.is_some() {
			list.clear(&mut gs.deferred_deletions, true);
			list.slots = None;
		}
		list.capacity = capacity;
		list.slots = Some(vec![
			crate::id_list::IdSlot::EMPTY;
			capacity.max(0) as usize
		]);
		list.free_head = -1;
		list.free_count = 0;
		list.last = -1;
		for slot in list.slots.as_mut().into_iter().flatten() {
			slot.next_free = -1;
			slot.item = None;
		}
	}

	/// Its level by its size (0x00427540): a town (0) up to the RULE's
	/// city_level_max_size[0], a city (1) up to its [1], else a metropolis (2).
	pub fn size_level(gs: &mut GameState, city: CityRef) -> i32 {
		let size = gs.cities[city].population.size;
		let city_max = gs.scenario.rules.city_level_max_size[1];
		if size > city_max {
			return 2;
		}
		let town_max = gs.scenario.rules.city_level_max_size[0];
		if size > town_max { 1 } else { 0 }
	}

	pub fn is_metropolis(gs: &mut GameState, city: CityRef) -> u32 {
		u32::from(City::size_level(gs, city) >= 2)
	}

	pub fn is_city_or_larger(gs: &mut GameState, city: CityRef) -> u32 {
		u32::from(City::size_level(gs, city) >= 1)
	}

	/// The city's base, the city `city` will be: its DataIO and list-item
	/// bases, its records (the buildings', its population's, the two bitmaps
	/// of the scenario's buildings, its founding date and its CTPG), its
	/// citizens' list, its timers' vector and its animation, then the base's
	/// vtables, "CITY" and its fields.
	pub fn new_base(gs: &mut GameState, es: &mut EngineState, city: CityRef) -> Self {
		let buildings = gs.scenario.building_count;
		let mut c = City {
			io: DataIOBase::new(),
			item_vtable: list_item_vtable,
			..City::default()
		};
		c.buildings = CityBuildings::new(
			gs,
			city_member(city, civ3_base::original_offset!(City, "buildings")),
		);
		c.citizens = CitizensList::new();
		c.population = CityPopulation::new();
		c.improvements = Bitmap::new(
			buildings,
			city_member(city, civ3_base::original_offset!(City, "improvements")),
		);
		c.improvements_too = Bitmap::new(
			buildings,
			city_member(city, civ3_base::original_offset!(City, "improvements_too")),
		);
		let founded = city_member(city, civ3_base::original_offset!(City, "founded"));
		c.founded = Date::new(gs, founded.owner, founded.offset);
		c.ctpg = CityCtpg::new(gs);
		c.animation = Animation::new(es);
		c.io.vtable = vtable!(city_base_vtable);
		c.item_vtable = city_base_item_vtable;

		c.io.fourcc = record_code(str_city.get(), true);
		c.queue_row = 0;
		c.extra_shields = 0;
		c.record_version = City::current_record_version;
		let timers = gs.scenario.building_count;
		c.timer_count = timers;
		let initial = 0;
		// A count whose timers' bytes pass the heap's limit (an edited
		// scenario's, which the BIQ's reader keeps) gets no timers, where
		// the original's block wraps or is refused and its fill runs past
		// it; the stores stop at the vector's end.
		if timers_fit(&c.timer_vector, timers as u32) {
			c.timer_vector.resize_entry(timers as u32, initial);
		}
		for timer in c
			.timer_vector
			.items_mut()
			.iter_mut()
			.take(c.timer_count.max(0) as usize)
		{
			*timer = 0;
		}
		c.extra_shields = 0;
		c
	}

	/// The city `city` will be: its base, then the city's vtables.
	pub fn new(gs: &mut GameState, es: &mut EngineState, city: CityRef) -> Self {
		let mut c = City::new_base(gs, es, city);
		c.io.vtable = vtable!(city_vtable);
		c.item_vtable = city_item_vtable;
		c
	}

	/// The CITY record's size: its five blocks, its population's, its
	/// citizens', its buildings', its improvements', its founding date's,
	/// its version's, its timers' count's and the timers', its CTPG's and
	/// its extra shields'.
	pub fn record_size(cx: &mut Cx<'_>, city: CityRef) -> u32 {
		let mut total = 0u32;
		for range in &head_blocks {
			set_city_block(cx.gs, city, range);
			total = total.wrapping_add(cx.gs.cities[city].io.block_record_size());
		}
		total = total.wrapping_add(CityPopulationOf(city).record_size(cx));
		let last = cx.gs.cities[city].citizens.last;
		for k in 0..=last {
			if let Some(mut citizen) = cx.gs.cities[city].citizens.object(k) {
				total = total.wrapping_add(citizen.record_size(cx));
			}
		}
		total = total.wrapping_add(CityBuildingsOf(city).record_size(cx));
		total = total.wrapping_add(BitmapAt::improvements(city).record_size(cx));
		total = total.wrapping_add(DateAt::founded(city).record_size(cx));
		set_city_block(cx.gs, city, &version_block);
		total = total.wrapping_add(cx.gs.cities[city].io.block_record_size());
		set_city_block(cx.gs, city, &timer_count_block);
		total = total.wrapping_add(cx.gs.cities[city].io.block_record_size());
		total = total
			.wrapping_add((timer_size(&cx.gs.cities[city]) as u32).wrapping_mul(timer_record_size));
		total = total.wrapping_add(CityCtpgOf(city).record_size(cx));
		set_city_block(cx.gs, city, &extra_shields_block);
		total.wrapping_add(cx.gs.cities[city].io.block_record_size())
	}

	/// The CITY records written at `bytes`: the bytes written, or 0 where a
	/// part's write fails.
	pub fn write(cx: &mut Cx<'_>, city: CityRef, bytes: &mut [u8]) -> u32 {
		let mut written = 0u32;
		for range in &head_blocks {
			let n = write_city_record(cx.gs, city, range, &mut bytes[written as usize..]);
			if n == 0 {
				return 0;
			}
			written += n;
		}
		if part(cx, &mut CityPopulationOf(city), bytes, &mut written) == 0 {
			return 0;
		}
		let last = cx.gs.cities[city].citizens.last;
		for k in 0..=last {
			if let Some(mut citizen) = cx.gs.cities[city].citizens.object(k)
				&& part(cx, &mut citizen, bytes, &mut written) == 0
			{
				return 0;
			}
		}
		if part(cx, &mut CityBuildingsOf(city), bytes, &mut written) == 0
			|| part(cx, &mut BitmapAt::improvements(city), bytes, &mut written) == 0
			|| part(cx, &mut DateAt::founded(city), bytes, &mut written) == 0
		{
			return 0;
		}
		let n = write_city_record(cx.gs, city, &version_block, &mut bytes[written as usize..]);
		if n == 0 {
			return 0;
		}
		written += n;
		let c = &mut cx.gs.cities[city];
		c.timer_count = timer_size(c);
		let n = write_city_record(
			cx.gs,
			city,
			&timer_count_block,
			&mut bytes[written as usize..],
		);
		if n == 0 {
			return 0;
		}
		written += n;
		let c = &cx.gs.cities[city];
		for k in 0..c.timer_count {
			let at = written as usize;
			store(bytes, at, c.io.fourcc);
			store(bytes, at + 4, 4i32);
			store(bytes, at + 8, c.timer_vector.items()[k as usize]);
			written += timer_record_size;
		}
		part(cx, &mut CityCtpgOf(city), bytes, &mut written);
		let n = write_city_record(
			cx.gs,
			city,
			&extra_shields_block,
			&mut bytes[written as usize..],
		);
		if n != 0 { n + written } else { 0 }
	}

	/// The CITY records read from `bytes`, as the save's format has them:
	/// the bytes read, or 0 where a part's read fails.
	pub fn read(cx: &mut Cx<'_>, city: CityRef, bytes: &[u8]) -> u32 {
		cx.gs.cities[city].record_version = 0;
		let mut read = read_city_record(cx.gs, city, &head_blocks[0], bytes);
		if read == 0 {
			return 0;
		}
		let animation = cx.gs.cities[city].animation_id as u32;
		if animation != 0 {
			City::animation_setup(cx, city, animation as i32, true, animation_unread);
		}
		for range in &head_blocks[1..] {
			let n = read_city_record(cx.gs, city, range, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
		}
		let n = CityPopulationOf(city).read(cx, save_tail(bytes, read));
		if n == 0 {
			return 0;
		}
		read += n;
		if !read_citizens(cx, city, bytes, &mut read) {
			return 0;
		}
		let n = CityBuildingsOf(city).read(cx, save_tail(bytes, read));
		if n == 0 {
			return 0;
		}
		read += n;
		let n = BitmapAt::improvements(city).read(cx, save_tail(bytes, read));
		if n == 0 {
			return 0;
		}
		read += n;
		{
			let c = &mut cx.gs.cities[city];
			let (improvements, too) = (&c.improvements, &mut c.improvements_too);
			too.io.last_error = improvements.io.last_error;
			too.io.fourcc = improvements.io.fourcc;
			too.io.size = improvements.io.size;
			too.io.reserved = improvements.io.reserved;
			too.io.block_begin = improvements.io.block_begin;
			too.io.block_end = improvements.io.block_end;
			for k in 0..32 {
				too.bits[k] = improvements.bits[k];
			}
			too.bit_count = improvements.bit_count;
			too.byte_count = improvements.byte_count;
		}
		if cx.gs.save_minor >= first_minor_with_date {
			let n = DateAt::founded(city).read(cx, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
		} else {
			let gs = &mut *cx.gs;
			let turn = year_to_turn(gs, gs.cities[city].old_founding_year);
			let mut founded = std::mem::take(&mut gs.cities[city].founded);
			founded.set_turn(gs, turn);
			gs.cities[city].founded = founded;
		}
		if cx.gs.save_major >= first_major_with_version {
			let n = read_city_record(cx.gs, city, &version_block, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
		} else {
			cx.gs.cities[city].teleports = 0;
		}
		if cx.gs.cities[city].record_version >= 2 {
			let c = &mut cx.gs.cities[city];
			c.timer_count = timer_size(c);
			let n = read_city_record(cx.gs, city, &timer_count_block, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
			for k in 0..cx.gs.cities[city].timer_count {
				let record = save_tail(bytes, read);
				let c = &mut cx.gs.cities[city];
				let Some(recorded) = c.io.payload_size(record) else {
					return 0;
				};
				c.io.size = 4;
				// A record past the city's timers is read and not kept,
				// where the original writes its value past the vector's
				// block.
				if let Some(timer) = c.timer_vector.items_mut().get_mut(k as usize) {
					*timer = 0;
					let held = recorded.min(4);
					let mut payload = save_block(bytes, read + DataIOBase::header as u32, held);
					SavedFields::new(&mut payload, held, false).scalar(0, timer);
				}
				read = read
					.wrapping_add(DataIOBase::header as u32)
					.wrapping_add(recorded);
			}
		} else {
			let count = cx.gs.scenario.building_count as u32;
			let c = &mut cx.gs.cities[city];
			let vector = &mut c.timer_vector;
			c.timer_count = count as i32;
			let initial = 0;
			let size = if vector.first.is_some() {
				vector.last
			} else {
				0
			};
			// As the constructor's, no timers past the heap's limit.
			if size < count {
				if timers_fit(vector, count - size) {
					vector.insert(vector.last, count - size, initial);
				}
			} else if count < vector.size() {
				vector.erase(count, vector.last);
			}
			for timer in c
				.timer_vector
				.items_mut()
				.iter_mut()
				.take(c.timer_count.max(0) as usize)
			{
				*timer = 0;
			}
		}
		if cx.gs.cities[city].record_version >= 3 {
			read = read.wrapping_add(CityCtpgOf(city).read(cx, save_tail(bytes, read)));
		} else {
			CityCtpg::init(cx.gs, city);
		}
		if cx.gs.cities[city].record_version >= 4 {
			let n = read_city_record(cx.gs, city, &extra_shields_block, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
		} else {
			cx.gs.cities[city].extra_shields = 0;
		}
		cx.gs.cities[city].record_version = City::current_record_version;
		read
	}
}

/// A part's record written at `written`, which moves on by its bytes: its
/// bytes, 0 where its write fails.
fn part(cx: &mut Cx<'_>, record: &mut dyn DataIO, bytes: &mut [u8], written: &mut u32) -> u32 {
	let n = record.write(cx, &mut bytes[*written as usize..]);
	*written = written.wrapping_add(n);
	n
}

/// The city's citizens read after its population: its list emptied (its
/// citizens handed to the deferred deletion) and renewed, then a citizen
/// made and read for each of its size and put in the list at its index, as
/// the list's insert at an id does.
fn read_citizens(cx: &mut Cx<'_>, city: CityRef, bytes: &[u8], read: &mut u32) -> bool {
	{
		let gs = &mut *cx.gs;
		let list = &mut gs.cities[city].citizens;
		list.free_head = -1;
		list.last = -1;
		list.free_count = 0;
		let capacity = list.capacity.max(0) as usize;
		if let Some(slots) = list.slots.as_mut() {
			for slot in slots.iter_mut().take(capacity) {
				slot.next_free = -1;
				if let Some(item) = slot.item {
					crate::id_list::deferred_delete(
						&mut gs.deferred_deletions,
						Some(crate::id_list::ListItem::deferred(item)),
					);
				}
				slot.item = None;
			}
		}
	}
	City::renew_citizens(cx, city);
	for _ in 0..cx.gs.cities[city].population.size {
		let citizen = cx.gs.citizens.insert(Citizen::default());
		cx.gs.citizens[citizen] = Citizen::new(citizen);
		let mut record = citizen;
		let n = record.read(cx, save_tail(bytes, *read));
		if n == 0 {
			return false;
		}
		let index = cx.gs.citizens[citizen].index;
		*read = read.wrapping_add(n);
		// An index the list cannot hold leaves the citizen out of it, and
		// the citizen is not kept, where the original writes its slot
		// before the list's block or past a block whose size wraps.
		if !(0..citizen_slots_max).contains(&index) {
			cx.gs.citizens.remove(citizen);
			continue;
		}
		let gs = &mut *cx.gs;
		let list: &mut IdList<CitizenRef> = &mut gs.cities[city].citizens;
		if list.slots.is_none() {
			list.reset(&mut gs.deferred_deletions, list_capacity as i32);
		}
		list.put(&mut gs.deferred_deletions, index, citizen);
	}
	true
}

// ------------------------------------------------------------ its records

/// The buildings' entries of `count`, each of no year, no player and no
/// culture; none where the heap refuses the block, or where its bytes wrap
/// at 32 bits and the original's block is too small for them.
fn new_entries(count: i32) -> Option<Vec<BuildingEntry>> {
	let mut entries = heap_array::<BuildingEntry>(count as u32, entry_size)?;
	for e in entries.iter_mut().take(count.max(0) as usize) {
		e.year = 0;
		e.civ = -1;
		e.culture = 0;
	}
	Some(entries)
}

const entry_size: u32 = 12;

impl CityBuildings {
	/// The buildings' record at `place`: no entries, then as many as the
	/// scenario's buildings, "BINF".
	pub fn new(gs: &mut GameState, place: BlockBound) -> Self {
		let n = gs.scenario.building_count as u32;
		let mut b = CityBuildings {
			io: DataIOBase::new(),
			..CityBuildings::default()
		};
		b.io.vtable = vtable!(city_buildings_vtable);
		b.entries = None;
		b.resize(n as i32);
		b.io.fourcc = record_code(str_binf.get(), true);
		set_block_at(&mut b.io, place, &city_buildings_block);
		b
	}

	/// Its count's record, then the entries raw after it.
	pub fn write(cx: &mut Cx<'_>, city: CityRef, bytes: &mut [u8]) -> u32 {
		let n = dataio::write(&mut CityBuildingsOf(city), cx, bytes);
		if n == 0 {
			return 0;
		}
		let b = &cx.gs.cities[city].buildings;
		let count = b.count.max(0) as usize;
		let entries = b.entries.as_deref().unwrap_or(&[]);
		for (k, e) in entries.iter().take(count).enumerate() {
			let at = n as usize + k * entry_size as usize;
			store(bytes, at, e.year);
			store(bytes, at + 4, e.civ);
			store(bytes, at + 8, e.culture);
		}
		n.wrapping_add((b.count as u32).wrapping_mul(entry_size))
	}

	/// Its count's record, the entries made anew where the count changed,
	/// then the entries copied from after it, whatever the record's read
	/// gave.
	pub fn read(cx: &mut Cx<'_>, city: CityRef, bytes: &[u8]) -> u32 {
		let was = cx.gs.cities[city].buildings.count;
		let n = dataio::read(&mut CityBuildingsOf(city), cx, bytes);
		let b = &mut cx.gs.cities[city].buildings;
		if was != b.count {
			if b.entries.is_some() {
				b.entries = None;
			}
			if b.count != 0 {
				b.entries = new_entries(b.count);
			}
		}
		// The copy of count * 12 bytes, as the original's, stopped at the
		// entries' end where their block is none, and zeros past the save's
		// end.
		let count = (b.count as u32).wrapping_mul(entry_size) / entry_size;
		if let Some(entries) = b.entries.as_mut() {
			for (k, e) in entries.iter_mut().enumerate().take(count as usize) {
				let at = n.wrapping_add(k as u32 * entry_size);
				e.year = save_load(bytes, at);
				e.civ = save_load(bytes, at.wrapping_add(4));
				e.culture = save_load(bytes, at.wrapping_add(8));
			}
		}
		n.wrapping_add((b.count as u32).wrapping_mul(entry_size))
	}

	/// Its count's record and the entries after it.
	pub fn record_size(gs: &mut GameState, city: CityRef) -> u32 {
		let b = &gs.cities[city].buildings;
		let n = b.io.block_record_size();
		n.wrapping_add((b.count as u32).wrapping_mul(entry_size))
	}

	/// `count` entries, made anew.
	pub fn resize(&mut self, count: i32) {
		let b = self;
		b.count = count;
		if b.entries.is_some() {
			b.entries = None;
		}
		if b.count != 0 {
			b.entries = new_entries(b.count);
		}
	}
}

impl CityPopulation {
	/// None of each, "POPD".
	pub fn new() -> Self {
		let mut p = CityPopulation {
			io: DataIOBase::new(),
			..CityPopulation::default()
		};
		p.io.vtable = vtable!(city_population_vtable);
		p.specialists = 0;
		p.size = 0;
		p.io.fourcc = record_code(str_popd.get(), true);
		p
	}

	/// The record as the save's format has it: two dwords, or before major
	/// 0xb two bytes (0x004bcb00), whose size its own `size` takes first.
	pub fn read(gs: &mut GameState, city: CityRef, bytes: &[u8]) -> u32 {
		const first_major_with_dwords: i32 = 0xb;
		let save_major = gs.save_major;
		let place = member_place(
			place_of(city),
			civ3_base::original_offset!(City, "population"),
		);
		let pop = &mut gs.cities[city].population;
		if save_major >= first_major_with_dwords {
			let mut io = pop.io;
			let n = read_record_at(&mut io, place, &mut *pop, &city_population_block, bytes);
			pop.io = io;
			return n;
		}
		pop.size = 2;
		let count = pop.io.payload_size(bytes);
		let header = DataIOBase::header as usize;
		pop.specialists = match count {
			Some(n) if n >= 1 => i32::from(save_load::<u8>(bytes, header as u32)),
			_ => 0,
		};
		pop.size = match count {
			Some(n) if n >= 2 => i32::from(save_load::<u8>(bytes, header as u32 + 1)),
			_ => 0,
		};
		count.map_or(0, |n| DataIOBase::header as u32 + n)
	}
}

impl Bitmap {
	/// A bitmap at `place` of `bit_count` bits, all clear, "BITM".
	pub fn new(bit_count: i32, place: BlockBound) -> Self {
		let mut b = Bitmap {
			io: DataIOBase::new(),
			..Bitmap::default()
		};
		b.io.vtable = vtable!(bitmap_vtable);
		b.io.fourcc = record_code(str_bitm.get(), true);
		set_block_at(&mut b.io, place, &bitmap_block);
		b.init(bit_count, true);
		b
	}
}

const ctpg_version: SavedRange = saved!(CityCtpg, "unknown_1c", "unknown_1c");
const ctpg_fields: SavedRange = saved!(CityCtpg, "unknown_20", "losses");

/// The place of a city's CTPG.
fn ctpg_place(city: CityRef) -> BlockBound {
	member_place(place_of(city), civ3_base::original_offset!(City, "ctpg"))
}

/// Its fields as a set-up leaves them, by a date at the time scale's start.
fn ctpg_reset(gs: &GameState, p: &mut CityCtpg, d: &mut Date) {
	let frame = frame_place();
	d.reset_to_start(gs, frame.owner, frame.offset);
	p.unknown_20 = 0;
	let year = d.year;
	p.year = if year != 0 { year } else { 1 };
	p.infected = 0;
	p.losses = 0;
	p.unknown_1c = 1;
}

/// The set-up: "CTPG", and the reset by a date of the frame's.
fn ctpg_init(gs: &GameState, p: &mut CityCtpg) {
	let frame = frame_place();
	let mut date = Date::new(gs, frame.owner, frame.offset);
	p.io.fourcc = record_code(str_ctpg.get(), true);
	ctpg_reset(gs, p, &mut date);
}

impl CityCtpg {
	/// The CTPG record, set up.
	pub fn new(gs: &mut GameState) -> Self {
		let mut p = CityCtpg {
			io: DataIOBase::new(),
			..CityCtpg::default()
		};
		p.io.vtable = vtable!(city_ctpg_vtable);
		ctpg_init(gs, &mut p);
		p
	}

	/// Its two records, the version's and the fields'.
	pub fn write(gs: &mut GameState, city: CityRef, bytes: &mut [u8]) -> u32 {
		let place = ctpg_place(city);
		let p = &mut gs.cities[city].ctpg;
		let mut io = p.io;
		let n = write_record_at(&mut io, place, &*p, &ctpg_version, bytes);
		let m = write_record_at(&mut io, place, &*p, &ctpg_fields, &mut bytes[n as usize..]);
		p.io = io;
		n.wrapping_add(m)
	}

	pub fn read(gs: &mut GameState, city: CityRef, bytes: &[u8]) -> u32 {
		let place = ctpg_place(city);
		let p = &mut gs.cities[city].ctpg;
		let mut io = p.io;
		let n = read_record_at(&mut io, place, &mut *p, &ctpg_version, bytes);
		let m = read_record_at(&mut io, place, &mut *p, &ctpg_fields, save_tail(bytes, n));
		p.io = io;
		n.wrapping_add(m)
	}

	pub fn record_size(gs: &mut GameState, city: CityRef) -> u32 {
		let place = ctpg_place(city);
		let p = &mut gs.cities[city].ctpg;
		set_block_at(&mut p.io, place, &ctpg_version);
		let n = p.io.block_record_size();
		set_block_at(&mut p.io, place, &ctpg_fields);
		n.wrapping_add(p.io.block_record_size())
	}

	/// The city's CTPG set up anew (the CITY record's read before its
	/// version 3).
	pub fn init(gs: &mut GameState, city: CityRef) {
		let mut p = std::mem::take(&mut gs.cities[city].ctpg);
		ctpg_init(gs, &mut p);
		gs.cities[city].ctpg = p;
	}
}

impl Citizen {
	/// The citizen `citizen` will be (its constructor, which the city's read
	/// and the citizens' insert inline): its list item, content, of no city,
	/// index, race or tile, "CTZN" and its block.
	pub fn new(citizen: CitizenRef) -> Self {
		let mut c = Citizen {
			io: DataIOBase::new(),
			..Citizen::default()
		};
		c.list_item.vtable = list_item_vtable;
		c.io.vtable = vtable!(citizen_vtable);
		c.list_item.vtable = citizen_item_vtable;
		c.status = 0;
		c.tile = 0;
		c.tip.data_mut()[0] = 0;
		c.mood = Citizen::content;
		c.unknown_12c = 0;
		c.race_turn = 0;
		c.city_id = -1;
		c.index = -1;
		c.worker_type = 0;
		c.race = 0;
		c.owner_race = -1;
		c.owner_turn = -1;
		c.io.fourcc = record_code(str_ctzn.get(), true);
		set_block_at(&mut c.io, place_of(citizen), &citizen_block);
		c
	}
}
