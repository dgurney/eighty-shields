//! The campaigns' record's vector of entries (`hall_of_fame`'s
//! CampaignEntries, MSVC 6's std::vector<CampaignEntry>) and the record's
//! and an entry's DataIO slots. The vector's members and the algorithms
//! they use are the library's, an entry 0x348 bytes: its copy assignment
//! (the version, the three names as strcpy copies them and the fields
//! between) and its copy constructor (the DataIO's fields, then the same
//! fields whole). Which of the two an entry gets is what the game sees of
//! them (an assigned name keeps the bytes after its NUL, which the record's
//! file holds), so the vector keeps the original's room (`end`) to take
//! the library's paths.
//!
//! An entry's records name it as an object of no walk (`BlockOwner::Frame`):
//! the vector's block is the heap's, and nothing hashes the record.

use civ3_base::layout::{load_range, save_range};
use civ3_base::text::TextRead;
use civ3_base::{record_code, vtable};

use crate::engine::dataio::{BlockOwner, DataIOBase, rest};
use crate::engine::saved_fields::{read_saved_record, write_saved_record};
use crate::hall_of_fame::{
	CampaignEntries, CampaignEntry, CampaignRecord, campaign_entry_fields, campaign_entry_names,
	campaign_entry_version, campaign_record_count, campaign_record_first,
};
use crate::source_literals::str_gmrc;

// The entries a record's read and reset keep beyond its count.
const spare: i32 = 10;
// The least bytes of an entry's records: its version's and its fields'.
const least_entry_bytes: usize = 8 + 4 + 8 + 0x120;

// The entry's members from the name on, in the original's order, as the
// original's strcpy runs on through them: their bytes from the name's
// offset (0x20) to the entry's end, which no gap interrupts.
const members_first: u32 = 0x20;
const members_end: u32 = CampaignEntry::size;
const name_at: u32 = 0x20;
const civilization_name_at: u32 = 0x140;
const difficulty_name_at: u32 = 0x244;

fn members(e: &CampaignEntry) -> Vec<u8> {
	let mut out = vec![0u8; (members_end - members_first) as usize];
	save_range(e, members_first, members_end, &mut out);
	out
}

fn assign_fields(to: &mut CampaignEntry, from: &CampaignEntry) {
	to.campaign = from.campaign;
	to.score = from.score;
	to.unknown_12c = from.unknown_12c;
	to.civilization = from.civilization;
	to.difficulty = from.difficulty;
	to.victory = from.victory;
	to.race = from.race;
}

/// The assignment strcpys each name. A name that fills its 0x104 bytes
/// without a NUL, as only an edited record file holds, copies on byte by
/// byte from the source's members after it into the destination's, to the
/// first NUL: the bytes the members' own copies write after it. The
/// original's goes on past the entry into the heap beside it; this stops at
/// the entry's end, the last name then the source's, without a NUL.
fn copy_name(dst: &mut CampaignEntry, src: &CampaignEntry, first: u32) {
	let from = members(src);
	let mut to = members(dst);
	for i in (first - members_first) as usize..to.len() {
		let b = from[i];
		to[i] = b;
		if b == 0 {
			break;
		}
	}
	load_range(dst, members_first, members_end, &to);
}

fn assign(dst: &mut CampaignEntry, src: &CampaignEntry) {
	dst.version = src.version;
	copy_name(dst, src, name_at);
	assign_fields(dst, src);
	copy_name(dst, src, civilization_name_at);
	copy_name(dst, src, difficulty_name_at);
}

/// The entries from `first` to `last` of one vector assigned to those from
/// `to` on (std::copy): where the copies end.
fn copy_range(v: &mut [CampaignEntry], first: usize, last: usize, to: usize) -> usize {
	let mut to = to;
	for k in first..last {
		let src = v[k].clone();
		assign(&mut v[to], &src);
		to += 1;
	}
	to
}

/// std::copy_backward within one vector: where the copies start.
fn copy_back(v: &mut [CampaignEntry], first: usize, last: usize, to: usize) -> usize {
	let (mut last, mut to) = (last, to);
	while last != first {
		last -= 1;
		to -= 1;
		let src = v[last].clone();
		assign(&mut v[to], &src);
	}
	to
}

fn fill(v: &mut [CampaignEntry], value: &CampaignEntry) {
	for e in v {
		assign(e, value);
	}
}

/// An entry in the original's frame, after its constructor. The
/// original's last_error is the stack's dword there, which no constructor
/// sets and the copies take into each entry; nothing reads an entry's
/// (DataIO's code only sets it, on a failure, and the records keep none of
/// the DataIO), so this one's is no error.
fn temporary() -> CampaignEntry {
	let mut e = CampaignEntry::new();
	e.io.last_error = 0;
	e
}

/// The record's entry `i`, the vector's.
fn entry(record: &mut CampaignRecord, i: i32) -> &mut CampaignEntry {
	&mut record.entries.first[i as usize]
}

impl CampaignEntry {
	/// An entry: "GMRC", cleared.
	pub fn new() -> Self {
		let mut e = CampaignEntry {
			io: DataIOBase::new(),
			..CampaignEntry::default()
		};
		e.io.vtable = vtable!(campaign_entry_vtable);
		e.io.fourcc = record_code(str_gmrc.get(), true);
		e.clear();
		e
	}

	/// Its copy (the vector's): the DataIO's fields after the vtable, then
	/// the entry's own, whole.
	pub fn copy(src: &CampaignEntry) -> Self {
		let mut e = src.clone();
		e.io.vtable = vtable!(campaign_entry_vtable);
		e
	}

	/// An entry's write (DataIO's slot 8): its version's block (the write
	/// sets it 1), its fields' from its name to its race, and its names'.
	pub fn write(&mut self, bytes: &mut [u8]) -> u32 {
		self.version = 1;
		let mut io = self.io;
		let mut n = write_saved_record(
			&mut io,
			BlockOwner::Frame,
			&*self,
			&campaign_entry_version,
			bytes,
		);
		n += write_saved_record(
			&mut io,
			BlockOwner::Frame,
			&*self,
			&campaign_entry_fields,
			&mut bytes[n as usize..],
		);
		n += write_saved_record(
			&mut io,
			BlockOwner::Frame,
			&*self,
			&campaign_entry_names,
			&mut bytes[n as usize..],
		);
		self.io = io;
		n
	}

	/// Its size (slot 0x10): the names' only from version 1.
	pub fn record_size(&mut self) -> u32 {
		self.io
			.set_block_of(BlockOwner::Frame, &campaign_entry_version);
		let mut n = self.io.block_record_size();
		self.io
			.set_block_of(BlockOwner::Frame, &campaign_entry_fields);
		n += self.io.block_record_size();
		if self.version >= 1 {
			self.io
				.set_block_of(BlockOwner::Frame, &campaign_entry_names);
			n += self.io.block_record_size();
		}
		n
	}

	/// Cleared: its names empty, its fields 0, its version 1.
	pub fn clear(&mut self) -> u32 {
		self.name.data_mut().fill(0);
		self.civilization_name.data_mut().fill(0);
		self.difficulty_name.data_mut().fill(0);
		self.campaign = 0;
		self.score = 0;
		self.unknown_12c = 0;
		self.civilization = 0;
		self.difficulty = 0;
		self.victory = 0;
		self.race = 0;
		self.version = 1;
		0
	}

	/// Its copy assignment.
	pub fn assign(&mut self, from: &CampaignEntry) {
		assign(self, from);
	}

	/// Its FOURCC from `text`.
	pub fn set_fourcc(&mut self, text: &[u8]) -> u32 {
		let fourcc = record_code(text, true);
		self.io.fourcc = fourcc;
		fourcc
	}

	/// Each text field read as a C string across the entry's members to its
	/// end, up to the first zero byte (stopping at the entry's end where no
	/// NUL follows).
	pub fn name_text(&self) -> Vec<u8> {
		let mut r = TextRead::new();
		r.from_text(&self.name)
			.from_value(self.campaign)
			.from_value(self.score)
			.from_value(self.unknown_12c)
			.from_value(self.civilization)
			.from_value(self.difficulty)
			.from_value(self.victory)
			.from_value(self.race)
			.from_text(&self.civilization_name)
			.from_text(&self.difficulty_name);
		r.take()
	}

	pub fn civilization_name_text(&self) -> Vec<u8> {
		let mut r = TextRead::new();
		r.from_text(&self.civilization_name)
			.from_text(&self.difficulty_name);
		r.take()
	}

	pub fn difficulty_name_text(&self) -> Vec<u8> {
		let mut r = TextRead::new();
		r.from_text(&self.difficulty_name);
		r.take()
	}
}

impl CampaignEntries {
	/// Empty, as the record's constructor inlines it. The vector's
	/// allocator, an empty class's byte that nothing reads, is 0 (the
	/// original copies a byte of its frame that nothing writes).
	pub fn new() -> Self {
		CampaignEntries {
			allocator: 0,
			first: Vec::new(),
			end: 0,
		}
	}

	/// Each entry destroyed (its slot 0 with 0), then the storage freed.
	pub fn destroy_all(&mut self) {
		let last = self.first.len();
		self.destroy(0, last);
		self.first = Vec::new();
		self.end = 0;
	}

	/// The entries from `first` to `last` destroyed, as the original's call
	/// of their slot 0 with 0 does: their destructor without the free. The
	/// library destroys only the vector's tail, which the vector then ends
	/// before.
	pub fn destroy(&mut self, first: usize, last: usize) {
		self.first.drain(first..last);
	}

	pub fn size(&self) -> i32 {
		self.first.len() as i32
	}

	/// insert(pos, n, value): where the room past the last is short of n, a
	/// new block of the size and the larger of the size and n, the entries
	/// before pos, the n copies and those after it built there, the old ones
	/// destroyed and their block freed; else the entries moved up by n and
	/// the copies assigned and built where the move leaves room.
	pub fn insert(&mut self, pos: usize, n: u32, value: &CampaignEntry) {
		let last = self.first.len();
		let count_n = n as usize;
		if self.end.wrapping_sub(last as u32) < n {
			let old = last as u32;
			// A block of more entries than the heap gives (0xffffffe0
			// bytes), counted without the original's wrap, is not made, and
			// the vector stays as it is.
			let wanted = u64::from(if self.end != 0 && n < old { old } else { n }) + u64::from(old);
			if wanted * u64::from(CampaignEntry::size) > 0xffff_ffe0 {
				return;
			}
			let total = (if self.end != 0 && n < old { old } else { n }).wrapping_add(old) as i32;
			let mut block = Vec::with_capacity(total.max(0) as usize);
			block.extend(self.first[..pos].iter().map(CampaignEntry::copy));
			block.extend((0..count_n).map(|_| CampaignEntry::copy(value)));
			block.extend(self.first[pos..].iter().map(CampaignEntry::copy));
			self.first = block;
			self.end = total as u32;
		} else if ((last - pos) as u32) < n {
			// The entries from pos built past the last, then copies of the
			// value built between, then the old places assigned.
			let moved: Vec<CampaignEntry> =
				self.first[pos..].iter().map(CampaignEntry::copy).collect();
			let built = n - (last - pos) as u32;
			self.first
				.extend((0..built).map(|_| CampaignEntry::copy(value)));
			self.first.extend(moved);
			fill(&mut self.first[pos..last], value);
		} else if n != 0 {
			let built: Vec<CampaignEntry> = self.first[last - count_n..last]
				.iter()
				.map(CampaignEntry::copy)
				.collect();
			self.first.extend(built);
			copy_back(&mut self.first, pos, last - count_n, last);
			fill(&mut self.first[pos..pos + count_n], value);
		}
	}

	/// erase(first, last): the entries after the range moved down over it,
	/// those it leaves at the end destroyed. Returns `first`.
	pub fn erase(&mut self, first: usize, last: usize) -> usize {
		let len = self.first.len();
		let end = copy_range(&mut self.first, last, len, first);
		let len = self.first.len();
		self.destroy(end, len);
		first
	}

	/// resize(n, value): copies of `value` added at the end, as insert's, or
	/// the entries past n erased.
	pub fn resize(&mut self, n: u32, value: &CampaignEntry) {
		let size = self.size() as u32;
		if size < n {
			let last = self.first.len();
			self.insert(last, n - size, value);
		} else if self.end != 0 {
			let last = self.first.len();
			self.erase(n as usize, last);
		}
	}

	/// The vector emptied and made ten cleared entries long.
	pub fn reset(&mut self) {
		let last = self.first.len();
		self.erase(0, last);
		self.resize(CampaignEntries::least, &temporary());
	}
}

impl CampaignRecord {
	/// The record cleared: its entries reset, its dwords 0.
	pub fn clear(&mut self) -> u32 {
		self.entries.reset();
		self.unknown_1c = 0;
		self.count = 0;
		0
	}

	/// Its two dwords' blocks' records, then its entries' in use, through
	/// their vtables. Each returns the record's bytes.
	pub fn write(&mut self, bytes: &mut [u8]) -> u32 {
		let mut io = self.io;
		let owner = BlockOwner::Global(civ3_base::symbols::globals::campaign_record);
		let mut n = write_saved_record(&mut io, owner, &*self, &campaign_record_first, bytes);
		n += write_saved_record(
			&mut io,
			owner,
			&*self,
			&campaign_record_count,
			&mut bytes[n as usize..],
		);
		self.io = io;
		for i in 0..self.count {
			n += entry(self, i).write(&mut bytes[n as usize..]);
		}
		n
	}

	/// The read makes the vector its count and ten more entries long first,
	/// of cleared ones.
	pub fn read(&mut self, bytes: &[u8]) -> u32 {
		let mut io = self.io;
		let owner = BlockOwner::Global(civ3_base::symbols::globals::campaign_record);
		let mut n = read_saved_record(&mut io, owner, self, &campaign_record_first, bytes);
		n = n.wrapping_add(read_saved_record(
			&mut io,
			owner,
			self,
			&campaign_record_count,
			rest(bytes, n),
		));
		self.io = io;
		// A count of entries that the file's bytes after it cannot hold,
		// each at least its version's and its fields' records, is cut to
		// those the bytes hold, where the original reads on past the file's
		// view.
		let room = (rest(bytes, n).len() / least_entry_bytes) as i32;
		if self.count > room {
			self.count = room;
		}
		{
			let fill = temporary();
			let target = (self.count as u32).wrapping_add(spare as u32);
			let have = self.entries.size() as u32;
			if have < target {
				let last = self.entries.first.len();
				self.entries.insert(last, target - have, &fill);
			} else if self.entries.end != 0 && target < have {
				let last = self.entries.first.len();
				self.entries.erase(target as usize, last);
			}
		}
		// The entries read until one is past the bytes' end, or past the
		// vector that the heap would not grow, the count then theirs.
		for i in 0..self.count {
			if i >= self.entries.size() {
				self.count = i;
				break;
			}
			let read = entry(self, i).read(rest(bytes, n));
			if read == 0 {
				self.count = i;
				break;
			}
			n = n.wrapping_add(read);
		}
		n
	}

	pub fn record_size(&mut self) -> u32 {
		let owner = BlockOwner::Global(civ3_base::symbols::globals::campaign_record);
		self.io.set_block_of(owner, &campaign_record_first);
		let mut n = self.io.block_record_size();
		self.io.set_block_of(owner, &campaign_record_count);
		n += self.io.block_record_size();
		for i in 0..self.count {
			n += entry(self, i).record_size();
		}
		n
	}

	/// Its deleting destructor (slot 0): its entries destroyed and their
	/// block freed, then its DataIO's. The game's record is never freed.
	pub fn delete_this(&mut self, flags: u32) {
		let _ = flags;
		self.entries.destroy_all();
		self.io.vtable = vtable!(dataio_vtable);
	}
}

/// std::fill of the entries.
pub fn campaign_entries_fill(entries: &mut [CampaignEntry], value: &CampaignEntry) {
	fill(entries, value);
}

/// std::copy_backward within one vector's entries, by index: where the copies
/// start.
pub fn campaign_entries_copy_backward(
	entries: &mut [CampaignEntry],
	first: usize,
	last: usize,
	to: usize,
) -> usize {
	copy_back(entries, first, last, to)
}

/// std::copy of the entries `from` to `to`: the entries copied.
pub fn campaign_entries_copy(from: &[CampaignEntry], to: &mut [CampaignEntry]) -> usize {
	for (k, src) in from.iter().enumerate() {
		assign(&mut to[k], src);
	}
	from.len()
}
