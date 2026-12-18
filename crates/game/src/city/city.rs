//! The city's constructors and its CITY, BINF, POPD and CTPG records.

use civ3_base::layout::SavedRange;
use civ3_base::raw::store;
use civ3_base::{record_code, saved, vtable};
use civ3_engine::animation::Animation;
use civ3_engine::state::EngineState;

use crate::biq::unit_type::IntVector;
use crate::city::{
	BITMAP_BLOCK, Bitmap, BitmapAt, BuildingEntry, BuildingInfo, BuildingInfoOf, CITIZEN_BLOCK,
	CITY_BUILDINGS_BLOCK, CITY_POPULATION_BLOCK, Citizen, CitizenRef, City, CityPlague,
	CityPlagueOf, CityRef, PopulationData, PopulationDataOf,
};
use crate::engine::dataio::{self, BlockBound, DataIO, DataIOBase};
use crate::engine::saved_fields::SavedFields;
use crate::game::{DateAt, GameDate, year_to_turn};
use crate::list_classes::{CITIZEN_ITEM_VTABLE, CITY_BASE_ITEM_VTABLE, CITY_ITEM_VTABLE};
use crate::object_lifetimes::{
	HEAP_LIMIT, frame_place, heap_array, member_place, place_of, read_record_at, save_block,
	save_load, save_tail, set_block_at, write_record_at,
};
use crate::source_literals::STR_CTZN;
use crate::state::{Cx, GameState};
use crate::trash_array::{CitizensList, TrashArray, TrashItem};

const STR_BINF: &[u8] = b"BInf";
const STR_BITM: &[u8] = b"bitm";
const STR_CITY: &[u8] = b"CITY";
const STR_CTPG: &[u8] = b"CTPG";
const STR_POPD: &[u8] = b"PopD";

const LIST_CAPACITY: u32 = 100;
/// The slots of a citizens' list that its growth can give: it doubles from
/// citizen_list_capacity (8), and the bytes of 2^29 slots of 8 bytes wrap
/// at 32 bits.
const CITIZEN_SLOTS_MAX: i32 = 1 << 28;
const FIRST_MAJOR_WITH_VERSION: i32 = 0x14;
const FIRST_MINOR_WITH_DATE: i32 = 4;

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
	(size + grow) * 4 <= HEAP_LIMIT
}

/// The timers' count, (last - first) / 4, or none without a block.
fn timer_size(city: &City) -> i32 {
	if city.timer_vector.first.is_some() {
		city.timer_vector.last as i32
	} else {
		0
	}
}

const HEAD_BLOCKS: [SavedRange; 5] = [
	saved!(City, "id", "animation_id"),
	saved!(City, "unhappiness", "disease_kind"),
	saved!(City, "hud_icons", "hud_icons", 0x24),
	saved!(City, "culture_income", "rally_y"),
	saved!(City, "name", "yields[9]", 0xc),
];
const VERSION_BLOCK: SavedRange = saved!(City, "teleports", "record_version");
const TIMER_COUNT_BLOCK: SavedRange = saved!(City, "timer_count", "timer_count");
const EXTRA_SHIELDS_BLOCK: SavedRange = saved!(City, "extra_shields", "extra_shields");

/// Each timer is stored as a single-dword CITY record (0x004bc650): its
/// header, then its value.
const TIMER_RECORD_SIZE: u32 = DataIOBase::HEADER as u32 + 4;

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
	let city_data = &mut gs.cities[city];
	let mut io = city_data.io;
	let n = write_record_at(&mut io, place_of(city), &*city_data, range, bytes);
	city_data.io = io;
	n
}

fn read_city_record(gs: &mut GameState, city: CityRef, range: &SavedRange, bytes: &[u8]) -> u32 {
	let city_data = &mut gs.cities[city];
	let mut io = city_data.io;
	let n = read_record_at(&mut io, place_of(city), &mut *city_data, range, bytes);
	city_data.io = io;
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
			crate::trash_array::TrashSlot::EMPTY;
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
	pub fn size_level(gs: &GameState, city: CityRef) -> i32 {
		let size = gs.cities[city].population.size;
		let city_max = gs.scenario.rules.city_level_max_size[1];
		if size > city_max {
			return 2;
		}
		let town_max = gs.scenario.rules.city_level_max_size[0];
		i32::from(size > town_max)
	}

	pub fn ai_min_artillery(gs: &GameState, city: CityRef) -> bool {
		City::size_level(gs, city) >= 2
	}

	pub fn ai_min_air_defense(gs: &GameState, city: CityRef) -> bool {
		City::size_level(gs, city) >= 1
	}

	/// The city's base, the city `city` will be: its DataIO and list-item
	/// bases, its records (the buildings', its population's, the two bitmaps
	/// of the scenario's buildings, its founding date and its CTPG), its
	/// citizens' list, its timers' vector and its animation, then the base's
	/// vtables, "CITY" and its fields.
	pub fn new_base(gs: &mut GameState, es: &mut EngineState, city: CityRef) -> Self {
		let buildings = gs.scenario.building_count;
		let founded = city_member(city, civ3_base::original_offset!(City, "founded"));
		let mut c = City {
			io: DataIOBase {
				vtable: vtable!(CITY_BASE_VTABLE),
				fourcc: record_code(STR_CITY, true),
				..DataIOBase::new()
			},
			item_vtable: CITY_BASE_ITEM_VTABLE,
			buildings: BuildingInfo::new(
				gs,
				city_member(city, civ3_base::original_offset!(City, "buildings")),
			),
			citizens: CitizensList::new(),
			population: PopulationData::new(),
			improvements: Bitmap::new(
				buildings,
				city_member(city, civ3_base::original_offset!(City, "improvements")),
			),
			improvements_too: Bitmap::new(
				buildings,
				city_member(city, civ3_base::original_offset!(City, "improvements_too")),
			),
			founded: GameDate::new(gs, founded.owner, founded.offset),
			plague: CityPlague::new(gs),
			animation: Animation::new(es),
			record_version: City::CURRENT_RECORD_VERSION,
			timer_count: buildings,
			..City::default()
		};
		// A count whose timers' bytes pass the heap's limit (an edited
		// scenario's, which the BIQ's reader keeps) gets no timers, where
		// the original's block wraps or is refused and its fill runs past
		// it.
		if timers_fit(&c.timer_vector, buildings as u32) {
			c.timer_vector.resize_entry(buildings as u32, 0);
		}
		c
	}

	/// The city `city` will be: its base, then the city's vtables.
	pub fn new(gs: &mut GameState, es: &mut EngineState, city: CityRef) -> Self {
		let mut c = City::new_base(gs, es, city);
		c.io.vtable = vtable!(CITY_VTABLE);
		c.item_vtable = CITY_ITEM_VTABLE;
		c
	}

	/// The CITY record's size: its five blocks, its population's, its
	/// citizens', its buildings', its improvements', its founding date's,
	/// its version's, its timers' count's and the timers', its CTPG's and
	/// its extra shields'.
	pub fn record_size(cx: &mut Cx<'_>, city: CityRef) -> u32 {
		let mut total = 0u32;
		for range in &HEAD_BLOCKS {
			set_city_block(cx.gs, city, range);
			total = total.wrapping_add(cx.gs.cities[city].io.block_record_size());
		}
		total = total.wrapping_add(PopulationDataOf(city).record_size(cx));
		let last = cx.gs.cities[city].citizens.last;
		for k in 0..=last {
			if let Some(mut citizen) = cx.gs.cities[city].citizens.object(k) {
				total = total.wrapping_add(citizen.record_size(cx));
			}
		}
		total = total.wrapping_add(BuildingInfoOf(city).record_size(cx));
		total = total.wrapping_add(BitmapAt::Improvements(city).record_size(cx));
		total = total.wrapping_add(DateAt::Founded(city).record_size(cx));
		set_city_block(cx.gs, city, &VERSION_BLOCK);
		total = total.wrapping_add(cx.gs.cities[city].io.block_record_size());
		set_city_block(cx.gs, city, &TIMER_COUNT_BLOCK);
		total = total.wrapping_add(cx.gs.cities[city].io.block_record_size());
		total = total
			.wrapping_add((timer_size(&cx.gs.cities[city]) as u32).wrapping_mul(TIMER_RECORD_SIZE));
		total = total.wrapping_add(CityPlagueOf(city).record_size(cx));
		set_city_block(cx.gs, city, &EXTRA_SHIELDS_BLOCK);
		total.wrapping_add(cx.gs.cities[city].io.block_record_size())
	}

	/// The CITY records written at `bytes`: the bytes written, or 0 where a
	/// part's write fails.
	pub fn write(cx: &mut Cx<'_>, city: CityRef, bytes: &mut [u8]) -> u32 {
		let mut written = 0u32;
		for range in &HEAD_BLOCKS {
			let n = write_city_record(cx.gs, city, range, &mut bytes[written as usize..]);
			if n == 0 {
				return 0;
			}
			written += n;
		}
		if part(cx, &mut PopulationDataOf(city), bytes, &mut written) == 0 {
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
		if part(cx, &mut BuildingInfoOf(city), bytes, &mut written) == 0
			|| part(cx, &mut BitmapAt::Improvements(city), bytes, &mut written) == 0
			|| part(cx, &mut DateAt::Founded(city), bytes, &mut written) == 0
		{
			return 0;
		}
		let n = write_city_record(cx.gs, city, &VERSION_BLOCK, &mut bytes[written as usize..]);
		if n == 0 {
			return 0;
		}
		written += n;
		let city_data = &mut cx.gs.cities[city];
		city_data.timer_count = timer_size(city_data);
		let n = write_city_record(
			cx.gs,
			city,
			&TIMER_COUNT_BLOCK,
			&mut bytes[written as usize..],
		);
		if n == 0 {
			return 0;
		}
		written += n;
		let city_data = &cx.gs.cities[city];
		for k in 0..city_data.timer_count {
			let at = written as usize;
			store(bytes, at, city_data.io.fourcc);
			store(bytes, at + 4, 4i32);
			store(bytes, at + 8, city_data.timer_vector.items()[k as usize]);
			written += TIMER_RECORD_SIZE;
		}
		part(cx, &mut CityPlagueOf(city), bytes, &mut written);
		let n = write_city_record(
			cx.gs,
			city,
			&EXTRA_SHIELDS_BLOCK,
			&mut bytes[written as usize..],
		);
		if n != 0 { n + written } else { 0 }
	}

	/// The CITY records read from `bytes`, as the save's format has them:
	/// the bytes read, or 0 where a part's read fails.
	pub fn read(cx: &mut Cx<'_>, city: CityRef, bytes: &[u8]) -> u32 {
		cx.gs.cities[city].record_version = 0;
		let mut read = read_city_record(cx.gs, city, &HEAD_BLOCKS[0], bytes);
		if read == 0 {
			return 0;
		}
		let animation = cx.gs.cities[city].animation_id;
		if animation != 0 {
			City::attach_animation(cx, city, animation, true);
		}
		for range in &HEAD_BLOCKS[1..] {
			let n = read_city_record(cx.gs, city, range, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
		}
		let n = PopulationDataOf(city).read(cx, save_tail(bytes, read));
		if n == 0 {
			return 0;
		}
		read += n;
		if !read_citizens(cx, city, bytes, &mut read) {
			return 0;
		}
		let n = BuildingInfoOf(city).read(cx, save_tail(bytes, read));
		if n == 0 {
			return 0;
		}
		read += n;
		let n = BitmapAt::Improvements(city).read(cx, save_tail(bytes, read));
		if n == 0 {
			return 0;
		}
		read += n;
		{
			// The copy keeps its own vtable.
			let city_data = &mut cx.gs.cities[city];
			let (improvements, too) = (&city_data.improvements, &mut city_data.improvements_too);
			too.io = DataIOBase {
				vtable: too.io.vtable,
				..improvements.io
			};
			too.bits = improvements.bits;
			too.bit_count = improvements.bit_count;
			too.byte_count = improvements.byte_count;
		}
		if cx.gs.save_minor >= FIRST_MINOR_WITH_DATE {
			let n = DateAt::Founded(city).read(cx, save_tail(bytes, read));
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
		if cx.gs.save_major >= FIRST_MAJOR_WITH_VERSION {
			let n = read_city_record(cx.gs, city, &VERSION_BLOCK, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
		} else {
			cx.gs.cities[city].teleports = 0;
		}
		if cx.gs.cities[city].record_version >= 2 {
			let city_data = &mut cx.gs.cities[city];
			city_data.timer_count = timer_size(city_data);
			let n = read_city_record(cx.gs, city, &TIMER_COUNT_BLOCK, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
			for k in 0..cx.gs.cities[city].timer_count {
				let record = save_tail(bytes, read);
				let city_data = &mut cx.gs.cities[city];
				let Some(recorded) = city_data.io.payload_size(record) else {
					return 0;
				};
				city_data.io.size = 4;
				// A record past the city's timers is read and not kept,
				// where the original writes its value past the vector's
				// block.
				if let Some(timer) = city_data.timer_vector.items_mut().get_mut(k as usize) {
					*timer = 0;
					let held = recorded.min(4);
					let mut payload = save_block(bytes, read + DataIOBase::HEADER as u32, held);
					SavedFields::new(&mut payload, held, false).scalar(0, timer);
				}
				read = read
					.wrapping_add(DataIOBase::HEADER as u32)
					.wrapping_add(recorded);
			}
		} else {
			let count = cx.gs.scenario.building_count as u32;
			let city_data = &mut cx.gs.cities[city];
			let vector = &mut city_data.timer_vector;
			city_data.timer_count = count as i32;
			let size = if vector.first.is_some() {
				vector.last
			} else {
				0
			};
			// As the constructor's, no timers past the heap's limit.
			if size < count {
				if timers_fit(vector, count - size) {
					vector.insert(vector.last, count - size, 0);
				}
			} else if count < vector.size() {
				vector.erase(count, vector.last);
			}
			for timer in city_data
				.timer_vector
				.items_mut()
				.iter_mut()
				.take(city_data.timer_count.max(0) as usize)
			{
				*timer = 0;
			}
		}
		if cx.gs.cities[city].record_version >= 3 {
			read = read.wrapping_add(CityPlagueOf(city).read(cx, save_tail(bytes, read)));
		} else {
			CityPlague::init(cx.gs, city);
		}
		if cx.gs.cities[city].record_version >= 4 {
			let n = read_city_record(cx.gs, city, &EXTRA_SHIELDS_BLOCK, save_tail(bytes, read));
			if n == 0 {
				return 0;
			}
			read += n;
		} else {
			cx.gs.cities[city].extra_shields = 0;
		}
		cx.gs.cities[city].record_version = City::CURRENT_RECORD_VERSION;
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
					crate::trash_array::deferred_delete(
						&mut gs.deferred_deletions,
						Some(crate::trash_array::ListItem::deferred(item)),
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
		if !(0..CITIZEN_SLOTS_MAX).contains(&index) {
			cx.gs.citizens.remove(citizen);
			continue;
		}
		let gs = &mut *cx.gs;
		let list: &mut TrashArray<CitizenRef> = &mut gs.cities[city].citizens;
		if list.slots.is_none() {
			list.reset(&mut gs.deferred_deletions, LIST_CAPACITY as i32);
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
	let mut entries = heap_array::<BuildingEntry>(count as u32, ENTRY_SIZE)?;
	for e in entries.iter_mut().take(count.max(0) as usize) {
		*e = BuildingEntry {
			civ: -1,
			..BuildingEntry::default()
		};
	}
	Some(entries)
}

const ENTRY_SIZE: u32 = 12;

impl BuildingInfo {
	/// The buildings' record at `place`: no entries, then as many as the
	/// scenario's buildings, "BINF".
	pub fn new(gs: &mut GameState, place: BlockBound) -> Self {
		let mut b = BuildingInfo {
			io: DataIOBase {
				vtable: vtable!(BUILDING_INFO_VTABLE),
				fourcc: record_code(STR_BINF, true),
				..DataIOBase::new()
			},
			..BuildingInfo::default()
		};
		b.resize(gs.scenario.building_count);
		set_block_at(&mut b.io, place, &CITY_BUILDINGS_BLOCK);
		b
	}

	/// Its count's record, then the entries raw after it.
	pub fn write(cx: &mut Cx<'_>, city: CityRef, bytes: &mut [u8]) -> u32 {
		let n = dataio::write(&mut BuildingInfoOf(city), cx, bytes);
		if n == 0 {
			return 0;
		}
		let b = &cx.gs.cities[city].buildings;
		let count = b.count.max(0) as usize;
		let entries = b.entries.as_deref().unwrap_or(&[]);
		for (k, e) in entries.iter().take(count).enumerate() {
			let at = n as usize + k * ENTRY_SIZE as usize;
			store(bytes, at, e.year);
			store(bytes, at + 4, e.civ);
			store(bytes, at + 8, e.culture);
		}
		n.wrapping_add((b.count as u32).wrapping_mul(ENTRY_SIZE))
	}

	/// Its count's record, the entries made anew where the count changed,
	/// then the entries copied from after it, whatever the record's read
	/// gave.
	pub fn read(cx: &mut Cx<'_>, city: CityRef, bytes: &[u8]) -> u32 {
		let was = cx.gs.cities[city].buildings.count;
		let n = dataio::read(&mut BuildingInfoOf(city), cx, bytes);
		let b = &mut cx.gs.cities[city].buildings;
		if was != b.count {
			b.resize(b.count);
		}
		// The copy of count * 12 bytes, as the original's, stopped at the
		// entries' end where their block is none, and zeros past the save's
		// end.
		let count = (b.count as u32).wrapping_mul(ENTRY_SIZE) / ENTRY_SIZE;
		if let Some(entries) = b.entries.as_mut() {
			for (k, e) in entries.iter_mut().enumerate().take(count as usize) {
				let at = n.wrapping_add(k as u32 * ENTRY_SIZE);
				e.year = save_load(bytes, at);
				e.civ = save_load(bytes, at.wrapping_add(4));
				e.culture = save_load(bytes, at.wrapping_add(8));
			}
		}
		n.wrapping_add((b.count as u32).wrapping_mul(ENTRY_SIZE))
	}

	/// Its count's record and the entries after it.
	pub fn record_size(gs: &mut GameState, city: CityRef) -> u32 {
		let b = &gs.cities[city].buildings;
		let n = b.io.block_record_size();
		n.wrapping_add((b.count as u32).wrapping_mul(ENTRY_SIZE))
	}

	/// `count` entries, made anew.
	pub fn resize(&mut self, count: i32) {
		self.count = count;
		self.entries = if count != 0 { new_entries(count) } else { None };
	}
}

impl PopulationData {
	/// None of each, "POPD".
	pub fn new() -> Self {
		PopulationData {
			io: DataIOBase {
				vtable: vtable!(POPULATION_DATA_VTABLE),
				fourcc: record_code(STR_POPD, true),
				..DataIOBase::new()
			},
			..PopulationData::default()
		}
	}

	/// The record as the save's format has it: two dwords, or before major
	/// 0xb two bytes (0x004bcb00), whose size its own `size` takes first.
	pub fn read(gs: &mut GameState, city: CityRef, bytes: &[u8]) -> u32 {
		const FIRST_MAJOR_WITH_DWORDS: i32 = 0xb;
		let save_major = gs.save_major;
		let place = member_place(
			place_of(city),
			civ3_base::original_offset!(City, "population"),
		);
		let pop = &mut gs.cities[city].population;
		if save_major >= FIRST_MAJOR_WITH_DWORDS {
			let mut io = pop.io;
			let n = read_record_at(&mut io, place, &mut *pop, &CITY_POPULATION_BLOCK, bytes);
			pop.io = io;
			return n;
		}
		pop.size = 2;
		let count = pop.io.payload_size(bytes);
		let header = DataIOBase::HEADER as usize;
		pop.specialists = match count {
			Some(n) if n >= 1 => i32::from(save_load::<u8>(bytes, header as u32)),
			_ => 0,
		};
		pop.size = match count {
			Some(n) if n >= 2 => i32::from(save_load::<u8>(bytes, header as u32 + 1)),
			_ => 0,
		};
		count.map_or(0, |n| DataIOBase::HEADER as u32 + n)
	}
}

impl Bitmap {
	/// A bitmap at `place` of `bit_count` bits, all clear, "BITM".
	pub fn new(bit_count: i32, place: BlockBound) -> Self {
		let mut b = Bitmap {
			io: DataIOBase {
				vtable: vtable!(BITMAP_VTABLE),
				fourcc: record_code(STR_BITM, true),
				..DataIOBase::new()
			},
			..Bitmap::default()
		};
		set_block_at(&mut b.io, place, &BITMAP_BLOCK);
		b.init(bit_count, true);
		b
	}
}

const CTPG_VERSION: SavedRange = saved!(CityPlague, "record_version", "record_version");
const CTPG_FIELDS: SavedRange = saved!(CityPlague, "reserved", "losses");

/// The place of a city's CTPG.
fn ctpg_place(city: CityRef) -> BlockBound {
	member_place(place_of(city), civ3_base::original_offset!(City, "plague"))
}

/// The set-up: "CTPG", and its fields as a set-up leaves them, by a date of
/// the frame's reset to the time scale's start.
fn ctpg_init(gs: &GameState, plague: &mut CityPlague) {
	let frame = frame_place();
	let mut date = GameDate::new(gs, frame.owner, frame.offset);
	plague.io.fourcc = record_code(STR_CTPG, true);
	date.reset_to_start(gs, frame.owner, frame.offset);
	plague.reserved = 0;
	plague.year = if date.year != 0 { date.year } else { 1 };
	plague.infected = 0;
	plague.losses = 0;
	plague.record_version = 1;
}

impl CityPlague {
	/// The CTPG record, set up.
	pub fn new(gs: &GameState) -> Self {
		let mut p = CityPlague {
			io: DataIOBase {
				vtable: vtable!(CITY_PLAGUE_VTABLE),
				..DataIOBase::new()
			},
			..CityPlague::default()
		};
		ctpg_init(gs, &mut p);
		p
	}

	/// Its two records, the version's and the fields'.
	pub fn write(gs: &mut GameState, city: CityRef, bytes: &mut [u8]) -> u32 {
		let place = ctpg_place(city);
		let p = &mut gs.cities[city].plague;
		let mut io = p.io;
		let n = write_record_at(&mut io, place, &*p, &CTPG_VERSION, bytes);
		let m = write_record_at(&mut io, place, &*p, &CTPG_FIELDS, &mut bytes[n as usize..]);
		p.io = io;
		n.wrapping_add(m)
	}

	pub fn read(gs: &mut GameState, city: CityRef, bytes: &[u8]) -> u32 {
		let place = ctpg_place(city);
		let p = &mut gs.cities[city].plague;
		let mut io = p.io;
		let n = read_record_at(&mut io, place, &mut *p, &CTPG_VERSION, bytes);
		let m = read_record_at(&mut io, place, &mut *p, &CTPG_FIELDS, save_tail(bytes, n));
		p.io = io;
		n.wrapping_add(m)
	}

	pub fn record_size(gs: &mut GameState, city: CityRef) -> u32 {
		let place = ctpg_place(city);
		let p = &mut gs.cities[city].plague;
		set_block_at(&mut p.io, place, &CTPG_VERSION);
		let n = p.io.block_record_size();
		set_block_at(&mut p.io, place, &CTPG_FIELDS);
		n.wrapping_add(p.io.block_record_size())
	}

	/// The city's CTPG set up anew (the CITY record's read before its
	/// version 3).
	pub fn init(gs: &mut GameState, city: CityRef) {
		let mut p = std::mem::take(&mut gs.cities[city].plague);
		ctpg_init(gs, &mut p);
		gs.cities[city].plague = p;
	}
}

impl Citizen {
	/// The citizen `citizen` will be (its constructor, which the city's read
	/// and the citizens' insert inline): its list item, content, of no city,
	/// index, race or tile, "CTZN" and its block.
	pub fn new(citizen: CitizenRef) -> Self {
		let mut c = Citizen {
			io: DataIOBase {
				vtable: vtable!(CITIZEN_VTABLE),
				fourcc: record_code(STR_CTZN, true),
				..DataIOBase::new()
			},
			list_item: TrashItem {
				vtable: CITIZEN_ITEM_VTABLE,
			},
			mood: Citizen::CONTENT,
			city_id: -1,
			index: -1,
			owner_race: -1,
			owner_turn: -1,
			..Citizen::default()
		};
		set_block_at(&mut c.io, place_of(citizen), &CITIZEN_BLOCK);
		c
	}
}
