//! The game object's GAME record (`game`): its block of fields from 0x1c to
//! 0x36b, the arrays by continent and by the scenario's TECH, BLDG and PRTO
//! records that the object holds, then the date's and the plague's records
//! and two dwords. The game's DataIO slots (vtable 0x0066cb04, and the
//! vtable at 0x0066cb20, which shares them) write and read it through
//! serialize_game_data's calls of DataIO::serialize, and save_size asks its
//! size.
//!
//! The read follows the save's format: before major 21 (0x15) the block
//! ends with is_offline_mp (0x339) and the record version stays 0, so that
//! neither the date nor the plague is read; before major 18 the block is
//! cleared from the read's result on, the record's size with its header,
//! so that the 8 bytes after those it copied keep what the object held; and
//! before major 17 the arrays by PRTO record have as many elements as the
//! scenario's base unit types where its BIQ is of version 3.0 or later. The
//! loader takes any major from 14 (0xe) on (`save::save`'s read_header), so
//! each is a file's.
//!
//! Each array is copied only where it is allocated; the size also asks for
//! its count, the write does not, and the read where the original does.
//! The read frees the arrays it reads and makes them anew, cleared before
//! the copy over them.

use civ3_base::layout::{SavedRange, load_range};
use civ3_base::raw::{load, store};
use civ3_base::symbols::globals;
use civ3_base::{original_offset, saved, vtable};

use crate::engine::dataio::{BlockOwner, DataIO, rest};
use crate::engine::saved_fields::{read_saved_record_in, write_saved_record_in};
use crate::game::{DateAt, Game, PlagueInfo, ThePlagueInfo};
use crate::state::{Cx, GameState};

// The save formats whose GAME record is shorter (the module's comment).
const FIRST_MAJOR_WITH_VERSION: i32 = 0x15;
const FIRST_MAJOR_WITH_CLEARED_BLOCK: i32 = 0x12;
const FIRST_MAJOR_WITH_UNIT_TYPES: i32 = 0x11;
// The BIQ version from which an old save's PRTO arrays are the base unit
// types', as the original compares it: major + minor / 100 in floats.
const BIQ_WITH_BASE_UNIT_TYPES: f32 = 3.0;
const BIQ_MINOR_SCALE: f32 = 0.01;
// The record versions from which the date is read through its DataIO read
// (version 1 through its own), the plague's record follows and the two
// dwords after it.
const VERSION_WITH_DATE_READ: i32 = 2;
const VERSION_WITH_PLAGUE: i32 = 3;
const VERSION_WITH_GOLD_FOR_CAPTURE: i32 = 4;
const VERSION_WITH_AGGRESSION: i32 = 5;

// The block's fields: the whole block, and the block of the records before
// major 21.
const GAME_BLOCK: SavedRange = saved!(Game, "save_id", "victory_conditions[10]");
const SHORT_GAME_BLOCK: SavedRange = saved!(Game, "save_id", "is_offline_mp");

/// The game, the object at its global, which its records' bounds name.
fn game_owner() -> BlockOwner {
	BlockOwner::Global(globals::GAME)
}

fn unit_type_count(gs: &GameState) -> i32 {
	gs.scenario.unit_type_count
}

/// operator new of `count` elements of `element` bytes, which the heap
/// refuses (null) past 0xffffffe0 bytes; its blocks are zero-filled. The
/// bytes are counted without the original's wrap at 32 bits: a count whose
/// bytes wrap makes no block, and the arrays' writes and reads then take
/// the array as absent.
fn allocate<T: Clone + Default>(count: u32, element: u32) -> Option<Vec<T>> {
	let bytes = u64::from(count) * u64::from(element);
	(bytes <= 0xffff_ffe0).then(|| vec![T::default(); count as usize])
}

fn new_ints(count: i32) -> Option<Vec<i32>> {
	allocate(count as u32, 4)
}

/// `n` bytes of an array to the record at `at`, and past them.
fn put_ints(bytes: &mut [u8], at: &mut u32, array: &[i32], n: u32) {
	for (k, value) in array[..(n / 4) as usize].iter().enumerate() {
		store(bytes, *at as usize + 4 * k, *value);
	}
	*at += n;
}
/// The same from the record: as many of the elements as the bytes the
/// reader has hold, the rest as they were, where a save cut short or a
/// count past its end has the original's copy run past the file's view.
fn get_ints(array: &mut [i32], bytes: &[u8], at: &mut u32, n: u32) {
	for (k, value) in array.iter_mut().take((n / 4) as usize).enumerate() {
		let from = (*at as usize).saturating_add(4 * k);
		match bytes.get(from..from.saturating_add(4)) {
			Some(element) => *value = load(element, 0),
			None => break,
		}
	}
	*at = at.wrapping_add(n);
}

/// The elements of the PRTO arrays in a save before major 17: the base unit
/// types' where the scenario's BIQ is 3.0 or later.
fn old_unit_type_count(gs: &GameState) -> i32 {
	let minor = gs.scenario.version.minor;
	let major = gs.scenario.version.major as i32;
	let version = f64::from(minor) * f64::from(BIQ_MINOR_SCALE) + f64::from(major);
	if version < f64::from(BIQ_WITH_BASE_UNIT_TYPES) {
		return unit_type_count(gs);
	}
	gs.scenario.base_unit_type_count
}

/// The array's element `i`, which the original writes through its pointer
/// without bounds checking: returns `None` for an unallocated or out-of-bounds
/// index so the write is safely skipped.
fn element<T>(array: &mut Option<Vec<T>>, i: i32) -> Option<&mut T> {
	array.as_mut()?.get_mut(i as u32 as usize)
}

/// An element set, where the array has it.
fn set<T>(array: &mut Option<Vec<T>>, i: i32, value: T) {
	if let Some(e) = element(array, i) {
		*e = value;
	}
}

/// The first `count` elements set to `value`, as the original's loops set
/// them, as far as the array has them.
fn fill<T: Copy>(array: &mut Option<Vec<T>>, count: i32, value: T) {
	if let Some(a) = array {
		let n = (count.max(0) as usize).min(a.len());
		a[..n].fill(value);
	}
}

/// An element or'ed with `bits`, where the array has it.
fn or(array: &mut Option<Vec<i32>>, i: i32, bits: i32) {
	if let Some(e) = element(array, i) {
		*e |= bits;
	}
}

impl PlagueInfo {
	/// Its destructor is its dates' DataIOs', then its own; its deleting
	/// destructor (slot 0). The game's plague is never freed.
	pub fn delete_this(&mut self) {
		self.checked.io.vtable = vtable!(DATAIO_VTABLE);
		self.start.io.vtable = vtable!(DATAIO_VTABLE);
		self.io.vtable = vtable!(DATAIO_VTABLE);
	}

	// The plague's record (PLGI, vtable plague_info_vtable): its two blocks, of
	// the dword at 0x1c and of the two from 0x20, then its two dates'
	// records, which the write and the read reach through their vtables
	// and the size directly. Each returns the record's bytes.

	pub fn write(cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		let at = original_offset!(Game, "plague");
		let p = &mut cx.gs.game.plague;
		let mut io = p.io;
		let mut n = write_saved_record_in(&mut io, game_owner(), at, &*p, &PLAGUE_VERSION, bytes);
		n += write_saved_record_in(
			&mut io,
			game_owner(),
			at,
			&*p,
			&PLAGUE_FIELDS,
			&mut bytes[n as usize..],
		);
		p.io = io;
		n += DataIO::write(&mut DateAt::PlagueStart, cx, &mut bytes[n as usize..]);
		n + DataIO::write(&mut DateAt::PlagueChecked, cx, &mut bytes[n as usize..])
	}

	pub fn read(cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		let at = original_offset!(Game, "plague");
		let p = &mut cx.gs.game.plague;
		let mut io = p.io;
		let mut n = read_saved_record_in(&mut io, game_owner(), at, p, &PLAGUE_VERSION, bytes);
		n += read_saved_record_in(&mut io, game_owner(), at, p, &PLAGUE_FIELDS, rest(bytes, n));
		p.io = io;
		n = n.wrapping_add(DataIO::read(&mut DateAt::PlagueStart, cx, rest(bytes, n)));
		n.wrapping_add(DataIO::read(&mut DateAt::PlagueChecked, cx, rest(bytes, n)))
	}

	pub fn record_size(gs: &mut GameState) -> u32 {
		let at = original_offset!(Game, "plague");
		let p = &mut gs.game.plague;
		p.io.set_block_in(game_owner(), at, &PLAGUE_VERSION);
		let mut record_size = p.io.block_record_size();
		p.io.set_block_in(game_owner(), at, &PLAGUE_FIELDS);
		record_size += p.io.block_record_size();
		record_size += p.start.io.block_record_size();
		record_size + p.checked.io.block_record_size()
	}
}

const PLAGUE_VERSION: SavedRange = saved!(PlagueInfo, "record_version", "record_version");
const PLAGUE_FIELDS: SavedRange = saved!(PlagueInfo, "occurrences", "reserved");

impl Game {
	/// The arrays of the builds' kinds freed.
	pub fn free_governor_memory(&mut self) {
		self.building_governor_flags = None;
		self.building_governor_flags_often = None;
		self.unit_governor_flags = None;
		self.unit_governor_flags_often = None;
		self.tech_governor_flags = None;
	}

	/// The GAME record: the game's DataIO slots (vtable 0x0066cb04), its write,
	/// read and size, which return the record's bytes.
	///
	/// The version written is the current one. The block's write cannot
	/// fail: set_block has just given it 0x350 bytes from the object's
	/// 0x1c, and DataIO's write fails only without a block or with a size
	/// below 1.
	pub fn write(cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		let gs = &mut *cx.gs;
		gs.game.record_version = Game::CURRENT_RECORD_VERSION;
		let techs = (gs.scenario.tech_count as u32).wrapping_mul(4);
		let units = (unit_type_count(gs) as u32).wrapping_mul(4);
		let buildings = gs.scenario.building_count as u32;
		let game = &mut gs.game;
		let mut io = game.io;
		let mut at = write_saved_record_in(&mut io, game_owner(), 0, &*game, &GAME_BLOCK, bytes);
		game.io = io;
		if let Some(a) = &game.cities_per_continent {
			put_ints(bytes, &mut at, a, (game.continent_count as u32) << 2);
		}
		if let Some(a) = &game.players_with_tech {
			put_ints(bytes, &mut at, a, techs);
		}
		if let Some(a) = &game.wonder_cities {
			put_ints(bytes, &mut at, a, buildings.wrapping_mul(4));
		}
		if let Some(a) = &game.wonders_built {
			let n = buildings as usize;
			bytes[at as usize..at as usize + n].copy_from_slice(&a[..n]);
			at += buildings;
		}
		if let Some(a) = &game.building_governor_flags {
			put_ints(bytes, &mut at, a, buildings.wrapping_mul(4));
		}
		if let Some(a) = &game.building_governor_flags_often {
			put_ints(bytes, &mut at, a, buildings.wrapping_mul(4));
		}
		if let Some(a) = &game.unit_governor_flags {
			put_ints(bytes, &mut at, a, units);
		}
		if let Some(a) = &game.unit_governor_flags_often {
			put_ints(bytes, &mut at, a, units);
		}
		if let Some(a) = &game.tech_governor_flags {
			put_ints(bytes, &mut at, a, techs);
		}
		at += DataIO::write(&mut DateAt::Game, cx, &mut bytes[at as usize..]);
		at += DataIO::write(&mut ThePlagueInfo, cx, &mut bytes[at as usize..]);
		store(bytes, at as usize, cx.gs.game.gold_for_capture);
		at += 4;
		store(bytes, at as usize, cx.gs.game.aggression);
		at + 4
	}

	/// The airbases' and victory locations' counts it clears and the
	/// wonders' arrays it clears after their allocation are the game
	/// global's (the original's absolute addresses). The block's read is
	/// not tested: a failure reads the arrays from the record's start.
	pub fn read(cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		let gs = &mut *cx.gs;
		gs.game.airbase_count = 0;
		gs.game.victory_location_count = 0;
		gs.game.record_version = 0;
		let major = gs.save_major;
		let game = &mut gs.game;
		let mut io = game.io;
		let mut at = if major < FIRST_MAJOR_WITH_VERSION {
			let at = read_saved_record_in(&mut io, game_owner(), 0, game, &SHORT_GAME_BLOCK, bytes);
			let block = io.size as u32;
			if major < FIRST_MAJOR_WITH_CLEARED_BLOCK && at < block {
				// The object's bytes from save_id on cleared, by their
				// offsets, which the block's save list keeps.
				let first = SHORT_GAME_BLOCK.first + at;
				let zeros = vec![0u8; (block - at) as usize];
				load_range(game, first, first + (block - at), &zeros);
			}
			at
		} else {
			read_saved_record_in(&mut io, game_owner(), 0, game, &GAME_BLOCK, bytes)
		};
		game.io = io;

		let continents = gs.game.continent_count;
		gs.game.cities_per_continent = None;
		gs.game.allocate_continents(continents);
		fill(&mut gs.game.cities_per_continent, continents, 0);
		if gs.game.continent_count != 0 {
			let n = (gs.game.continent_count as u32).wrapping_mul(4);
			if let Some(a) = &mut gs.game.cities_per_continent {
				get_ints(a, bytes, &mut at, n);
			}
		}

		gs.game.players_with_tech = None;
		Game::allocate_tech_memory(gs);
		let techs = gs.scenario.tech_count;
		fill(&mut gs.game.players_with_tech, techs, 0);
		if techs != 0
			&& let Some(a) = &mut gs.game.players_with_tech
		{
			get_ints(a, bytes, &mut at, (techs as u32).wrapping_mul(4));
		}

		gs.game.wonder_cities = None;
		gs.game.wonders_built = None;
		Game::allocate_wonder_memory(gs);
		let buildings = gs.scenario.building_count;
		fill(&mut gs.game.wonder_cities, buildings, -1);
		fill(&mut gs.game.wonders_built, buildings, 0);
		if buildings != 0 {
			if let Some(a) = &mut gs.game.wonder_cities {
				get_ints(a, bytes, &mut at, (buildings as u32).wrapping_mul(4));
			}
			if let Some(a) = &mut gs.game.wonders_built {
				let from = rest(bytes, at);
				let n = (buildings as usize).min(from.len()).min(a.len());
				a[..n].copy_from_slice(&from[..n]);
				at = at.wrapping_add(buildings as u32);
			}
		}
		Game::init_governor_flags(gs);
		let buildings = gs.scenario.building_count;
		if buildings != 0 {
			let n = (buildings as u32).wrapping_mul(4);
			if let Some(a) = &mut gs.game.building_governor_flags {
				get_ints(a, bytes, &mut at, n);
			}
			if let Some(a) = &mut gs.game.building_governor_flags_often {
				get_ints(a, bytes, &mut at, n);
			}
		}

		let units = if major < FIRST_MAJOR_WITH_UNIT_TYPES {
			old_unit_type_count(gs)
		} else {
			unit_type_count(gs)
		};
		if units != 0 {
			let n = (units as u32) << 2;
			if let Some(a) = &mut gs.game.unit_governor_flags {
				get_ints(a, bytes, &mut at, n);
			}
			if let Some(a) = &mut gs.game.unit_governor_flags_often {
				get_ints(a, bytes, &mut at, n);
			}
		}
		let techs = gs.scenario.tech_count;
		if techs != 0
			&& let Some(a) = &mut gs.game.tech_governor_flags
		{
			get_ints(a, bytes, &mut at, (techs as u32).wrapping_mul(4));
		}

		let version = gs.game.record_version;
		if version == 1 {
			at = at.wrapping_add(gs.game.date.read_old_record(rest(bytes, at)));
		} else if version >= VERSION_WITH_DATE_READ {
			at = at.wrapping_add(DataIO::read(&mut DateAt::Game, cx, rest(bytes, at)));
		}
		if cx.gs.game.record_version >= VERSION_WITH_PLAGUE {
			at = at.wrapping_add(DataIO::read(&mut ThePlagueInfo, cx, rest(bytes, at)));
		}
		let last = cx.gs.game.record_version;
		// A dword past the bytes the reader has is not read.
		if last >= VERSION_WITH_GOLD_FOR_CAPTURE {
			if let Some(dword) = rest(bytes, at).get(..4) {
				cx.gs.game.gold_for_capture = load(dword, 0);
			}
			at = at.wrapping_add(4);
		}
		if last >= VERSION_WITH_AGGRESSION {
			if let Some(dword) = rest(bytes, at).get(..4) {
				cx.gs.game.aggression = load(dword, 0);
			}
			at = at.wrapping_add(4);
		}
		at
	}

	/// The date's size is its DataIO's as its last block left it, which the
	/// original asks directly rather than through its vtable; the arrays
	/// count where both they and their count are there.
	pub fn record_size(gs: &mut GameState) -> u32 {
		gs.game.io.set_block_in(game_owner(), 0, &GAME_BLOCK);
		let mut record_size = gs.game.io.block_record_size();
		let techs = gs.scenario.tech_count as u32;
		let buildings = gs.scenario.building_count as u32;
		let units = unit_type_count(gs) as u32;
		let game = &gs.game;
		if game.continent_count != 0 && game.cities_per_continent.is_some() {
			record_size = record_size.wrapping_add((game.continent_count as u32).wrapping_mul(4));
		}
		if techs != 0 && game.players_with_tech.is_some() {
			record_size = record_size.wrapping_add(techs.wrapping_mul(4));
		}
		if buildings != 0 {
			if game.wonder_cities.is_some() {
				record_size = record_size.wrapping_add(buildings.wrapping_mul(4));
			}
			if game.wonders_built.is_some() {
				record_size = record_size.wrapping_add(buildings);
			}
			if game.building_governor_flags.is_some() {
				record_size = record_size.wrapping_add(buildings.wrapping_mul(4));
			}
			if game.building_governor_flags_often.is_some() {
				record_size = record_size.wrapping_add(buildings.wrapping_mul(4));
			}
		}
		if units != 0 {
			if game.unit_governor_flags.is_some() {
				record_size = record_size.wrapping_add(units.wrapping_mul(4));
			}
			if game.unit_governor_flags_often.is_some() {
				record_size = record_size.wrapping_add(units.wrapping_mul(4));
			}
		}
		if techs != 0 && game.tech_governor_flags.is_some() {
			record_size = record_size.wrapping_add(techs.wrapping_mul(4));
		}
		record_size = record_size.wrapping_add(game.date.io.block_record_size());
		record_size = record_size.wrapping_add(PlagueInfo::record_size(gs));
		record_size.wrapping_add(8)
	}

	/// The allocations of the record's arrays that its read makes after
	/// freeing them, of `count` continents (which it sets) and of the TECH and
	/// BLDG records' counts, unfilled.
	pub fn allocate_continents(&mut self, count: i32) {
		self.continent_count = count;
		if count != 0 {
			self.cities_per_continent = new_ints(count);
		}
	}

	pub fn allocate_tech_memory(gs: &mut GameState) {
		let n = gs.scenario.tech_count;
		if n != 0 {
			gs.game.players_with_tech = new_ints(n);
		}
	}

	pub fn allocate_wonder_memory(gs: &mut GameState) {
		let n = gs.scenario.building_count;
		if n == 0 {
			return;
		}
		gs.game.wonder_cities = new_ints(n);
		gs.game.wonders_built = allocate(n as u32, 1);
	}

	/// Each array freed where set, then made for its count where that is
	/// not 0, and cleared: the tech array to none, the wonders' to no city
	/// and not built.
	pub fn reset_techs(gs: &mut GameState) {
		gs.game.players_with_tech = None;
		Game::allocate_tech_memory(gs);
		fill(&mut gs.game.players_with_tech, gs.scenario.tech_count, 0);
	}

	pub fn init_wonders(gs: &mut GameState) {
		gs.game.wonder_cities = None;
		gs.game.wonders_built = None;
		Game::allocate_wonder_memory(gs);
		let n = gs.scenario.building_count;
		fill(&mut gs.game.wonder_cities, n, -1);
		fill(&mut gs.game.wonders_built, n, 0);
	}

	/// The kinds made anew, each record's kinds and its often's or'ed into
	/// its cleared element, as the game's kinds give them.
	pub fn init_governor_flags(gs: &mut GameState) {
		gs.game.free_governor_memory();
		Game::allocate_governor_memory(gs);
		for i in 0..gs.scenario.building_count {
			set(&mut gs.game.building_governor_flags, i, 0);
			set(&mut gs.game.building_governor_flags_often, i, 0);
			let kinds = Game::building_governor_flags(gs, i, false);
			or(&mut gs.game.building_governor_flags, i, kinds);
			let often = Game::building_governor_flags(gs, i, true);
			or(&mut gs.game.building_governor_flags_often, i, often);
		}
		for i in 0..unit_type_count(gs) {
			set(&mut gs.game.unit_governor_flags, i, 0);
			set(&mut gs.game.unit_governor_flags_often, i, 0);
			let kinds = Game::unit_governor_flags(gs, i, false);
			or(&mut gs.game.unit_governor_flags, i, kinds);
			let often = Game::unit_governor_flags(gs, i, true);
			or(&mut gs.game.unit_governor_flags_often, i, often);
		}
		for i in 0..gs.scenario.tech_count {
			set(&mut gs.game.tech_governor_flags, i, 0);
			let kinds = Game::tech_governor_flags(gs, i);
			or(&mut gs.game.tech_governor_flags, i, kinds);
		}
	}

	/// The arrays of the kinds of builds, allocated (two by building, two
	/// by unit type, one by tech) where their counts are not 0.
	pub fn allocate_governor_memory(gs: &mut GameState) {
		let buildings = gs.scenario.building_count;
		if buildings != 0 {
			gs.game.building_governor_flags = new_ints(buildings);
			gs.game.building_governor_flags_often = new_ints(buildings);
		}
		let units = unit_type_count(gs);
		if units != 0 {
			gs.game.unit_governor_flags = new_ints(units);
			gs.game.unit_governor_flags_often = new_ints(units);
		}
		let techs = gs.scenario.tech_count;
		if techs != 0 {
			gs.game.tech_governor_flags = new_ints(techs);
		}
	}
}
