//! The serialization base of the save and scenario records (`fourcc, size,
//! bytes`): the base's fields (`DataIOBase`, every record's `io`), the
//! records' virtual slots (the `DataIO` trait), and the blocks they hold.
//!
//! A block is a range of an object's fields (`civ3_base::layout::SavedRange`,
//! made with `saved!`, which fails to compile where it would hold a pointer
//! or a vtable word); the base keeps its bounds as the object that holds
//! them and their original offsets in it (`BlockBound`), as the original's
//! pointers into the object. The records' transfers move the block field
//! by field at the offsets of their save lists (`write_block`, `read_block`).

use std::any::TypeId;

use civ3_base::crt::{Arg, sprintf};
use civ3_base::hash::{Hasher, ObjectKey, Overrides, Reference, Target, Visit};
use civ3_base::layout::{self, OriginalLayout, SavedRange, read_block, write_block};
use civ3_base::raw::{load, store};
use civ3_base::symbols::globals;
use civ3_base::{Fields, Handle, Vtable, fourcc, pointer_layout, saved, vtable};
use civ3_core::log::fatal;

use crate::city::{
	Bitmap, Citizen, City, CityBuildings, bitmap_block, citizen_block, city_buildings_block,
};
use crate::map::{Continent, continent_block};
use crate::net::mp_object::MpObject;
use crate::palace::{Palace, palace_block};
use crate::player::{Culture, Espionage, Player, culture_block, espionage_block};
use crate::state::{Cx, GameState};
use crate::tutorial::{Tutorial, tutorial_block};

mod source_literals {
	civ3_base::string!(pub str_dataio_error = b"DataIO Error");
	civ3_base::string!(pub str_out_of_sync = b"DataIO operation Out of sync: %s");
	civ3_base::string!(pub str_past_end = b"DataIO operation past End of File: %s");
	civ3_base::string!(pub str_system_error = b"DataIO operation System Error: %s");
}

/// What a block bound points into: an object of an arena, an object at an
/// original global (the game, the scenario, one of the players), or an
/// object that no walk of the game names (a function's frame's, or the
/// campaign record's entries in their vector's block).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum BlockOwner {
	/// An object of an arena: its kind, its handle's slot and generation,
	/// and its key in the value hash's walk.
	Object {
		kind: TypeId,
		index: u32,
		generation: u32,
		key: ObjectKey,
	},
	/// The object at an original address: a global, or a part of one with
	/// an address of its own (a player's place among the players).
	Global(u32),
	Frame,
}

impl BlockOwner {
	/// The object of `handle`.
	pub fn object<T: 'static>(handle: Handle<T>) -> Self {
		BlockOwner::Object {
			kind: TypeId::of::<T>(),
			index: handle.index(),
			generation: handle.generation(),
			key: ObjectKey::of(handle),
		}
	}

	/// The handle of a `T` this owner names, or none for another owner.
	pub fn handle<T: 'static>(self) -> Option<Handle<T>> {
		match self {
			BlockOwner::Object {
				kind,
				index,
				generation,
				..
			} if kind == TypeId::of::<T>() => Some(Handle::from_parts(index, generation)),
			_ => None,
		}
	}
}

/// A pointer of the base into the object its block is of: the object and
/// the original offset of the byte it points to.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct BlockBound {
	pub owner: BlockOwner,
	pub offset: u32,
}
pointer_layout!(BlockBound);

/// As the original's pointer hashes: the registered object and the offset, the
/// global's address plus the offset, or a frame's object, which resolves to
/// nothing.
impl Reference for BlockBound {
	fn target(&self) -> Target {
		match self.owner {
			BlockOwner::Object { key, .. } => Target::Object {
				key,
				offset: self.offset,
			},
			BlockOwner::Global(address) => Target::Symbol(address + self.offset),
			BlockOwner::Frame => Target::Unresolved,
		}
	}
}

/// The header of each record in a saved game or a scenario, before its
/// block.
#[derive(Fields, Clone, Copy, Default, PartialEq, Eq, Debug)]
pub struct RecordHeader {
	/// 0x0
	pub fourcc: u32,
	/// 0x4, the block's bytes after the header
	pub size: i32,
}

/// The DataIO base class's fields, every record's `io` (0x00 to 0x1b).
#[derive(Fields, Clone, Copy, Default, PartialEq, Debug)]
#[hash(custom)]
pub struct DataIOBase {
	/// The original's vtable of the record's class, its identity.
	pub vtable: Vtable,
	/// 0x04, DataIO::Error; the constructor leaves it
	pub last_error: i32,
	/// 0x08, the record's
	pub fourcc: u32,
	/// 0x0c, the block's bytes, without fourcc and size
	pub size: i32,
	/// 0x10, zeroed by the constructor; no function of the base uses it
	pub reserved: i32,
	/// 0x14, the block's first field
	#[hash(reference)]
	pub block_begin: Option<BlockBound>,
	/// 0x18, its last field (not past it)
	#[hash(reference)]
	pub block_end: Option<BlockBound>,
}

/// What `last_error` says went wrong, as the "DataIO Error" message box
/// names it.
#[repr(i32)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
	past_end = 2,
	out_of_sync = 3,
	system = 4,
}

impl DataIOBase {
	// The vtable's slots. The methods return the bytes they wrote or read,
	// and 0 if they failed.
	pub const scalar_deleting_destructor: u32 = 0x00;
	/// (write, bytes): write ? write(bytes): read(bytes)
	pub const serialize: u32 = 0x04;
	/// (bytes)
	pub const write_slot: u32 = 0x08;
	/// (bytes)
	pub const read_slot: u32 = 0x0c;
	pub const record_size_slot: u32 = 0x10;

	/// The bytes of a record's FOURCC and size, before its block's.
	pub const header: i32 = 8;
	/// MMIO_TOUPPER, which the FOURCCs are made with.
	pub const mmio_toupper: u32 = 0x10;

	/// The constructor: no block, and the FOURCC "XXXX", which the derived
	/// classes' constructors replace. It leaves last_error alone, which a
	/// new object has zero.
	pub fn new() -> Self {
		DataIOBase {
			vtable: vtable!(dataio_vtable),
			last_error: 0,
			fourcc: fourcc(b"XXXX"),
			size: 0,
			reserved: 0,
			block_begin: None,
			block_end: None,
		}
	}

	/// set_block(begin, last, last_size): the block from `begin` to the end
	/// of the field at `last`, which is `last_size` bytes. 0, or 1 without a
	/// change when an argument is 0 or `begin` is above `last` (compared
	/// signed). The bounds are of one object, so the offsets order them as
	/// the original's addresses do.
	pub fn set_block(
		&mut self,
		begin: Option<BlockBound>,
		last: Option<BlockBound>,
		last_size: u32,
	) -> u32 {
		let (Some(begin), Some(last)) = (begin, last) else {
			return 1;
		};
		if last_size == 0 || (begin.offset as i32) > (last.offset as i32) {
			return 1;
		}
		self.block_end = Some(last);
		self.block_begin = Some(begin);
		self.size = (last.offset - begin.offset + last_size) as i32;
		0
	}

	/// The block of `range` in the object `owner`, and its size.
	pub fn set_block_of(&mut self, owner: BlockOwner, range: &SavedRange) {
		self.set_block_in(owner, 0, range);
	}

	/// The block of `range` in an object at original offset `at` of `owner`
	/// (a record of an object's member, as a city's founding date or the
	/// game's plague): its bounds are the owner's, at the fields' offsets in
	/// it, as the original's pointers into the owner are.
	pub fn set_block_in(&mut self, owner: BlockOwner, at: u32, range: &SavedRange) {
		self.set_block(
			Some(BlockBound {
				owner,
				offset: at + range.first,
			}),
			Some(BlockBound {
				owner,
				offset: at + range.last,
			}),
			range.last_size,
		);
		self.size = range.size() as i32;
	}

	/// The record's payload size from its header at `record`, where its
	/// FOURCC is the base's; else the error out_of_sync. A negative size
	/// ends the game, where the original's copy faults.
	///
	/// A header that the bytes the reader has cut short fails as past their
	/// end (past_end), where the original reads it past the file's view.
	pub fn payload_size(&mut self, record: &[u8]) -> Option<u32> {
		if record.len() < Self::header as usize {
			self.fail(1, 0);
			return None;
		}
		let header_fourcc: u32 = load(record, 0);
		if self.fourcc == header_fourcc {
			let size: i32 = load(record, 4);
			// DataIO::read's signed minimum at 0x004fcbf1 gives rep movsd at
			// 0x004fcbff a near-4 GiB copy for a negative length and faults.
			if size < 0 {
				fatal(format_args!("negative DataIO payload size {size}"));
			}
			return Some(size as u32);
		}
		civ3_core::process::debug_output(civ3_base::literals::source::str_fourcc_mismatch.get());
		self.fail(0, Error::out_of_sync as u32);
		None
	}

	/// The `count` bytes of a record's payload after its header at
	/// `record`; where the bytes the reader has end before them (a save cut
	/// short, a size past its end), none, with the error past_end, where the
	/// original's copy runs past the file's view.
	pub fn payload<'a>(&mut self, record: &'a [u8], count: u32) -> Option<&'a [u8]> {
		let header = Self::header as usize;
		let payload = record.get(header..header + count as usize);
		if payload.is_none() {
			self.fail(1, 0);
		}
		payload
	}

	/// operator=: the other's fields after the vtable.
	pub fn assign(&mut self, other: &DataIOBase) {
		self.last_error = other.last_error;
		self.fourcc = other.fourcc;
		self.size = other.size;
		self.reserved = other.reserved;
		self.block_begin = other.block_begin;
		self.block_end = other.block_end;
	}

	/// fail(has_code, code): sets last_error and shows "DataIO operation
	/// <what>: <FOURCC>" in a message box. Returns MessageBoxA's result.
	///
	/// The error is `code`, or past_end where it is 0; without has_code it is
	/// system. Any error but past_end and out_of_sync is shown as a system
	/// error.
	pub fn fail(&mut self, has_code: u32, code: u32) -> u32 {
		let error = if has_code == 0 {
			Error::system as u32
		} else if code != 0 {
			code
		} else {
			Error::past_end as u32
		};
		// The FOURCC as a string, which a NUL among its bytes ends.
		let mut name = [0u8; 5];
		name[..4].copy_from_slice(&self.fourcc.to_le_bytes());
		let format = if error == Error::past_end as u32 {
			source_literals::str_past_end
		} else if error == Error::out_of_sync as u32 {
			source_literals::str_out_of_sync
		} else {
			source_literals::str_system_error
		};
		let text = sprintf(
			format.get(),
			&[Arg::Text(Some(civ3_base::text::until_nul(&name)))],
		);
		self.last_error = error as i32;
		civ3_window::dialog::message(
			&text,
			source_literals::str_dataio_error.get(),
			civ3_window::dialog::Buttons::Ok,
			civ3_window::dialog::Icon::Information,
		) as u32
	}

	/// The record's size with its header (the vtable's record_size in the
	/// classes with one block).
	pub fn block_record_size(&self) -> u32 {
		(self.size as u32).wrapping_add(Self::header as u32)
	}

	/// The block's size. The linker shares its code with another class's
	/// method, whose vtables hold it.
	pub fn block_size(&self) -> u32 {
		self.size as u32
	}

	/// The walk of a record whose block a copy of another record's may have
	/// set (a function's own record copied into one the game keeps, as the
	/// climate's copies a frame's date into GAME's): where the block does
	/// not start at `own_first` (the game's date's text, for its date), its
	/// bounds name nothing the walk can still read, and only their presence
	/// counts.
	pub fn visit_own_block(&self, h: &mut Hasher<'_>, own_first: BlockBound) {
		if self.block_begin.target() != own_first.target() {
			h.fields_with(
				self,
				&Overrides {
					skip: &["last_error"],
					presence: &["block_begin", "block_end"],
				},
			);
			return;
		}
		self.visit(h);
	}
}

/// The constructors leave last_error as the heap or the frame has it, so
/// the walk leaves it out. set_block can choose fields of the record or of
/// the object that holds it, and an assignment copies another record's
/// bounds (a city's improvements can name its sibling's).
impl Visit for DataIOBase {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields_with(
			self,
			&Overrides {
				skip: &["last_error"],
				presence: &[],
			},
		);
	}
}

/// A record of a saved game or a scenario: the original's DataIO vtable's
/// slots, which the game's records and two of the interface's (the main
/// screen's CNSL and the foreign advisor's record) implement. The
/// implementor names the record: an arena's handle, the place of a record
/// the game keeps in one place, or a function's own record by value.
pub trait DataIO {
	/// The record's base fields, where the record keeps them (the original's
	/// `this`, not a slot).
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase;

	/// The original's vtable of the record's class, its identity.
	fn dataio_class(&mut self, cx: &mut Cx<'_>) -> Vtable {
		self.io(cx).vtable
	}

	/// Slot 0, the scalar deleting destructor: the class's destructor, and
	/// with `flags` bit 0 the object freed.
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32);

	/// serialize(write, bytes): the record written at `bytes` if `write`,
	/// else read from there, through the vtable.
	fn serialize_record(&mut self, cx: &mut Cx<'_>, write: bool, bytes: &mut [u8]) -> u32 {
		if write {
			self.write(cx, bytes)
		} else {
			self.read(cx, bytes)
		}
	}

	/// write(bytes): the record at `bytes`, its FOURCC, its size and the
	/// block, and its size with the header; 0 without a block or with a
	/// size below 1.
	fn write(&mut self, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		write(self, cx, bytes)
	}

	/// read(bytes): the record at `bytes` into the block, as much of it as
	/// both have, and the record's size with the header, which can be
	/// larger than what it copied. 0 without a block, with a size below 1
	/// or with another FOURCC.
	fn read(&mut self, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		read(self, cx, bytes)
	}

	/// The record's size with its header: pure in the base.
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32;

	/// The base's write's and read's move of the block (the original's
	/// transfer_object_fields, by the record's class): its object's fields
	/// to or from the payload, a field at a time at its offset in the
	/// record. False for a class without one, whose block the original
	/// copies byte for byte: none of the game's records that the base
	/// writes or reads. The interface's two records give their own.
	fn transfer_object_fields(&mut self, cx: &mut Cx<'_>, transfer: Transfer<'_>) -> bool {
		let io = *self.io(cx);
		transfer_object_fields(cx.gs, &io, transfer)
	}
}

/// What a record's transfer moves: the block's fields into the payload of
/// a record written (zeroed first, so that what no field covers is 0), or
/// from that of a record read, as many bytes as the payload has.
pub enum Transfer<'a> {
	Write(&'a mut [u8]),
	Read(&'a [u8]),
}

impl Transfer<'_> {
	/// The block of `range` of `object` moved.
	pub fn block<V: layout::SavedFields + ?Sized>(self, object: &mut V, range: &SavedRange) {
		match self {
			Transfer::Write(payload) => write_block(object, range, payload),
			Transfer::Read(payload) => read_block(object, range, payload),
		}
	}
}

/// The base's write (DataIO::write, the slot of the classes that keep it):
/// the block's fields through the owner's save list. Each field is read
/// again after the writes before it, as the original reads it, for a
/// record that overlaps the object.
pub fn write<R: DataIO + ?Sized>(record: &mut R, cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
	let io = *record.io(cx);
	if io.size <= 0 || io.block_begin.is_none() {
		return 0;
	}
	store(bytes, 0, io.fourcc);
	store(bytes, 4, io.size);
	let n = io.size as u32;
	let header = DataIOBase::header as usize;
	let payload = &mut bytes[header..header + n as usize];
	if !record.transfer_object_fields(cx, Transfer::Write(payload)) {
		no_transfer(io.vtable);
	}
	n + DataIOBase::header as u32
}

/// The base's read (DataIO::read): the record at `bytes` into the block, as
/// much of it as both have, and the record's size with the header, which
/// can be larger than what it copied. A record of another FOURCC fails
/// with an error box (out of sync). 0 without a block, with a size below 1
/// or with another FOURCC. A negative size in the record ends the game,
/// where the original's copy faults.
pub fn read<R: DataIO + ?Sized>(record: &mut R, cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
	let io = record.io(cx);
	let size = io.size;
	if size <= 0 || io.block_begin.is_none() {
		return 0;
	}
	let Some(recorded) = io.payload_size(bytes) else {
		return 0;
	};
	let vtable = io.vtable;
	let Some(payload) = io.payload(bytes, recorded.min(size as u32)) else {
		return 0;
	};
	if !record.transfer_object_fields(cx, Transfer::Read(payload)) {
		no_transfer(vtable);
	}
	recorded.wrapping_add(DataIOBase::header as u32)
}

/// The bytes a reader has from `at` on: none past their end, where a
/// record's size or a save cut short runs past the file's view.
pub fn rest(bytes: &[u8], at: u32) -> &[u8] {
	bytes.get(at as usize..).unwrap_or(&[])
}

pub fn rest_mut(bytes: &mut [u8], at: u32) -> &mut [u8] {
	let at = (at as usize).min(bytes.len());
	&mut bytes[at..]
}

/// Where the original would copy a block byte for byte: no record the game
/// writes or reads through the base is of such a class, so its layout's
/// bytes have no counterpart here.
fn no_transfer(vtable: Vtable) -> ! {
	fatal(format_args!(
		"a DataIO block of the class of vtable {:#010x}, which has no transfer",
		vtable.0
	))
}

/// The base's slot 0 (DataIO::delete_this): delete_object.
pub fn delete_this<R: DataIO + ?Sized>(record: &mut R, cx: &mut Cx<'_>, flags: u32) {
	delete_object(record, cx, flags)
}

/// The scalar deleting destructor of the classes whose slot 0 is no more
/// than their destructor and, for `flags` bit 0, the free (the original's
/// linker folded those of several into one function, e.g. 0x004ac3d0 for
/// the palace's and three other classes'): the destructor, which only puts
/// the base's vtable back. The free is the record's slot's, which knows the
/// arena its object lives in (a record at a fixed place is never freed).
pub fn delete_object<R: DataIO + ?Sized>(record: &mut R, cx: &mut Cx<'_>, flags: u32) {
	let _ = flags;
	record.io(cx).vtable = vtable!(dataio_vtable);
}

/// The network object's block (`crate::net::mp_object`'s mp_object_block):
/// from its step to progress_to.
const mp_object_block: SavedRange = saved!(MpObject, "step", "progress_to");

/// Where a block's first field names its object: the owner and the offset
/// of the object's start in it, the bound's offset less the range's first
/// field's. A record's bounds can be another object's, as an assignment
/// copies them verbatim (a city's improvements_too names its improvements'
/// bits), so the object is found from them, not from the record.
fn block_object(io: &DataIOBase, range: &SavedRange) -> (BlockOwner, u32) {
	let Some(begin) = io.block_begin else {
		fatal(format_args!("a DataIO transfer without a block"))
	};
	(begin.owner, begin.offset.wrapping_sub(range.first))
}

/// An object at an original global by the address of its start: the
/// global, the index of the element of an array of them, and the offset in
/// that element.
fn global_object(owner: BlockOwner, at: u32) -> Option<(u32, u32, u32)> {
	let BlockOwner::Global(address) = owner else {
		return None;
	};
	let absolute = address.wrapping_add(at);
	let arrays = [
		(globals::players, Player::LAYOUT.size, Player::count),
		(globals::palaces, Palace::LAYOUT.size, Palace::count),
		(globals::tutorial, Tutorial::LAYOUT.size, 1),
		(globals::mp_object, MpObject::LAYOUT.size, 1),
	];
	arrays.into_iter().find_map(|(base, size, count)| {
		let from = absolute.wrapping_sub(base);
		(from < size * count).then_some((base, from / size, from % size))
	})
}

/// What a block's bounds name that is none of the game's objects of its
/// class: the original reads or writes wild memory there.
fn unknown_object(io: &DataIOBase) -> ! {
	fatal(format_args!(
		"a DataIO block of vtable {:#010x} names no object of its class: {:?}",
		io.vtable.0, io.block_begin
	))
}

/// transfer_object_fields: the block's fields of the game's records that
/// the base writes and reads, by the record's class, the object found from
/// the block's bounds. The map's buildings and the interface's records
/// give theirs as the record's own (`DataIO::transfer_object_fields`).
pub fn transfer_object_fields(gs: &mut GameState, io: &DataIOBase, transfer: Transfer<'_>) -> bool {
	let table = io.vtable;
	if table == vtable!(bitmap_vtable) {
		let (owner, at) = block_object(io, &bitmap_block);
		let Some(city) = owner.handle::<City>() else {
			unknown_object(io)
		};
		let bitmap: &mut Bitmap = match at {
			at if at == civ3_base::original_offset!(City, "improvements") => {
				&mut gs.cities[city].improvements
			}
			at if at == civ3_base::original_offset!(City, "improvements_too") => {
				&mut gs.cities[city].improvements_too
			}
			_ => unknown_object(io),
		};
		transfer.block(bitmap, &bitmap_block);
		return true;
	}
	if table == vtable!(city_buildings_vtable) {
		let (owner, at) = block_object(io, &city_buildings_block);
		match owner.handle::<City>() {
			Some(city) if at == civ3_base::original_offset!(City, "buildings") => {
				let buildings: &mut CityBuildings = &mut gs.cities[city].buildings;
				transfer.block(buildings, &city_buildings_block);
			}
			_ => unknown_object(io),
		}
		return true;
	}
	if table == vtable!(citizen_vtable) {
		let (owner, at) = block_object(io, &citizen_block);
		match owner.handle::<Citizen>() {
			Some(citizen) if at == 0 => transfer.block(&mut gs.citizens[citizen], &citizen_block),
			_ => unknown_object(io),
		}
		return true;
	}
	if table == vtable!(continent_vtable) {
		let (owner, at) = block_object(io, &continent_block);
		match owner.handle::<Continent>() {
			Some(continent) if at == 0 => {
				transfer.block(&mut gs.continents[continent], &continent_block)
			}
			_ => unknown_object(io),
		}
		return true;
	}
	if table == vtable!(culture_vtable) {
		let (owner, at) = block_object(io, &culture_block);
		match global_object(owner, at) {
			Some((globals::players, i, at))
				if at == civ3_base::original_offset!(Player, "culture") =>
			{
				let culture: &mut Culture = &mut gs.players[i as usize].culture;
				transfer.block(culture, &culture_block);
			}
			_ => unknown_object(io),
		}
		return true;
	}
	if table == vtable!(espionage_base_vtable)
		|| table == vtable!(espionage_vtable_1)
		|| table == vtable!(espionage_vtable_2)
	{
		let (owner, at) = block_object(io, &espionage_block);
		let espionage: &mut Espionage = match global_object(owner, at) {
			Some((globals::players, i, at))
				if at == civ3_base::original_offset!(Player, "diplomat_espionage") =>
			{
				&mut gs.players[i as usize].diplomat_espionage
			}
			Some((globals::players, i, at))
				if at == civ3_base::original_offset!(Player, "spy_espionage") =>
			{
				&mut gs.players[i as usize].spy_espionage
			}
			_ => unknown_object(io),
		};
		transfer.block(espionage, &espionage_block);
		return true;
	}
	if table == vtable!(palace_vtable) {
		let (owner, at) = block_object(io, &palace_block);
		match global_object(owner, at) {
			Some((globals::palaces, i, 0)) => {
				transfer.block(&mut gs.palaces[i as usize], &palace_block)
			}
			_ => unknown_object(io),
		}
		return true;
	}
	if table == vtable!(tutorial_vtable) {
		let (owner, at) = block_object(io, &tutorial_block);
		match global_object(owner, at) {
			Some((globals::tutorial, 0, 0)) => transfer.block(&mut gs.tutorial, &tutorial_block),
			_ => unknown_object(io),
		}
		return true;
	}
	if table == vtable!(mp_object_vtable) {
		let (owner, at) = block_object(io, &mp_object_block);
		match global_object(owner, at) {
			Some((globals::mp_object, 0, 0)) => {
				let object: &mut MpObject = &mut gs.mp_object;
				transfer.block(object, &mp_object_block);
			}
			_ => unknown_object(io),
		}
		return true;
	}
	false
}

/// serialize_at(to_bytes, bytes): the record's serialize slot.
pub fn serialize_at<R: DataIO + ?Sized>(
	record: &mut R,
	cx: &mut Cx<'_>,
	to_bytes: bool,
	bytes: &mut [u8],
) -> u32 {
	record.serialize_record(cx, to_bytes, bytes)
}

/// UNIT and LEAD saves before their single-block formats carry additional
/// headerless ranges after the record. Only their declared fields are read:
/// `n` bytes of the range's file layout from `from`.
pub fn copy_saved<V: layout::SavedFields + ?Sized>(
	object: &mut V,
	range: &SavedRange,
	from: &[u8],
	n: u32,
) {
	layout::load_range(
		object,
		range.file_first,
		range.file_first + n,
		&from[..n as usize],
	);
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::original_offset;

	#[test]
	fn base_layout() {
		// The original layout of DataIO.
		assert_eq!(<DataIOBase as layout::OriginalLayout>::LAYOUT.size, 0x1c);
		for (path, at) in [
			("vtable", 0x0),
			("last_error", 0x4),
			("fourcc", 0x8),
			("size", 0xc),
			("reserved", 0x10),
			("block_begin", 0x14),
			("block_end", 0x18),
		] {
			assert_eq!(
				layout::offset_of(&<DataIOBase as layout::OriginalLayout>::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(original_offset!(RecordHeader, "size"), 4);
		assert_eq!(
			<RecordHeader as layout::OriginalLayout>::LAYOUT.size,
			DataIOBase::header as u32
		);
	}

	#[test]
	fn blocks() {
		let mut io = DataIOBase::new();
		assert_eq!(io.fourcc, fourcc(b"XXXX"));
		let at = |offset| {
			Some(BlockBound {
				owner: BlockOwner::Global(0x1000),
				offset,
			})
		};
		assert_eq!(io.set_block(at(0x20), at(0x1c), 4), 1);
		assert_eq!(io.set_block(None, at(0x1c), 4), 1);
		assert_eq!(io.set_block(at(0x1c), at(0x24), 4), 0);
		assert_eq!((io.size, io.block_record_size()), (0xc, 0x14));
		assert_eq!(io.block_begin.target(), Target::Symbol(0x101c));
		let handle = Handle::<u8>::from_parts(3, 1);
		assert_eq!(BlockOwner::object(handle).handle::<u8>(), Some(handle));
		assert_eq!(BlockOwner::object(handle).handle::<u16>(), None);
	}
}
