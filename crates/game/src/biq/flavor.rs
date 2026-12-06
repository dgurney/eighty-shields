//! The scenario's flavours, its FLAV section: the heap object at the
//! scenario's `flavors`, whose std::vector holds one group of flavours, each
//! with its relations to the others. Laid out flat. The FLAV object's
//! constructor, destructors, reset, reads and write, the affinity of two
//! sets of flavours, and std::vector<Flavor>'s insert and erase (MSVC 6's,
//! with the flavour's copy constructor and assignment they inline), and a
//! flavour's defaults, copy and reader, and the flavours' count. The
//! writer writes the section's tag, and the object the rest: no record's
//! length, so not RecordWriter's shape.
//!
//! The relations are MSVC 6's std::vector<int> (`IntVector`), whose methods
//! are called as the original calls them; an erase of ints moves and
//! destroys nothing, so it only sets `last`. Where the original makes a
//! vector by hand (the object's own, the reader's and the write's default
//! flavour's relations), its allocator byte is a leftover byte of the frame,
//! which the copies take into the flavours' relations; nothing reads an
//! allocator's byte (the class is empty), and the constructors here make it
//! 0.
//!
//! The vector of flavours keeps no room past its flavours: its insert makes
//! the copies the original's makes where it needs a new block, and its
//! erase drops the flavours the original's assigns over and destroys. Where
//! the original has room and assigns a flavour over another (keeping that
//! one's block of relations), the flavours here are copies; their versions,
//! names, counts and relations are the same.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::{fread, fwrite};
use civ3_base::diagnostics::{DiagnosticSite, uncaught_throw_at};
use civ3_base::{Fields, FixedString, Vtable, vtable};
use civ3_engine::state::EngineState;
use civ3_engine::text::text_fields::text_buffer_filled;

use crate::biq::unit_type::IntVector;
use crate::labels::original_pointer_size;
use crate::state::{Cx, GameState, labels};

/// The bytes of a flavour's record: its version, name and count, before
/// its relations.
const flavor_size: u64 = 0x118;
/// The bytes of a flavour's name.
const name_size: usize = 256;
/// The labels of the seven default flavours' names, from the labels'
/// 0x13d.
const first_name_label: u32 = 0x13d;
/// A flavour's relation to itself and to the others, as the reset makes
/// them.
const own_relation: i32 = 100;
const other_relation: i32 = 50;
/// What the affinity answers for no relation between the sets, and its
/// highest, which a relation of it or more answers at once.
const no_affinity: i32 = 50;
const full_affinity: i32 = 100;
/// The most bytes the original's heap gives (_heap_alloc's limit).
const most_bytes: u64 = 0xffff_ffe0;

/// A flavour: the file's record, a version, a name and the relations, which
/// MSVC 6's std::vector<int> holds.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct Flavor {
	/// 0x000, 1: the reader throws on another
	pub version: i32,
	/// 0x004
	pub name: FixedString<256>,
	/// 0x104, the group's count from the reset
	pub relation_count: i32,
	/// 0x108, by flavour: the reset's 100 for itself, 50 for the others
	pub relations: IntVector,
}

impl Flavor {
	/// Its copy, as the vector's insert inlines it: the version, the name's
	/// bytes, the count, and the relations copied into a new block of as
	/// many ints. The allocator, an empty class's byte that nothing reads,
	/// is the copied flavour's: the default flavour that the write, the
	/// reset and the read make in their frames, where the original's is a
	/// byte of the frame that nothing set and the rewrite's is 0.
	pub fn copy(from: &Flavor) -> Self {
		let items = from.relations.items().to_vec();
		let n = items.len() as u32;
		Self {
			version: from.version,
			name: from.name,
			relation_count: from.relation_count,
			relations: IntVector {
				allocator: from.relations.allocator,
				first: Some(items),
				last: n,
				end: n,
			},
		}
	}

	/// A flavour's defaults: version 1, no name, and its relations made the
	/// default count of 0s, by the vector's resize (inlined), from a 0 of
	/// the frame. Returns 0.
	pub fn set_defaults(&mut self) -> u32 {
		self.version = Flavors::current_version;
		self.name.assign_padded(b"");
		self.relation_count = Flavors::default_relation_count;
		self.relations
			.resize(Flavors::default_relation_count as u32, 0);
		0
	}

	/// A flavour's record read from `file` (FLAV's reader's, for each
	/// flavour): the defaults first, then the version, which must be 1, the
	/// name, the count, and as many relations, each through the slot, which
	/// a short read leaves as it was: the last relation read, or 0.
	pub fn read(&mut self, file: &mut CrtFile) {
		// The int that the inserts copy and the reads read into.
		let mut slot: i32;
		self.version = Flavors::current_version;
		self.name.assign_padded(b"");
		self.relation_count = Flavors::default_relation_count;
		slot = 0;
		resize_relations(
			&mut self.relations,
			Flavors::default_relation_count as u32,
			slot,
		);
		get(file, &mut self.version);
		// The original throws its argument's slot, which it has made the
		// int.
		if self.version != Flavors::current_version {
			uncaught_throw_at(DiagnosticSite::flavor_version_throw, "int", b"1");
		}
		fread(&mut self.name.chars, name_size as u32, 1, file);
		get(file, &mut self.relation_count);
		slot = 0;
		resize_relations(&mut self.relations, self.relation_count as u32, slot);
		for i in 0..self.relation_count {
			get(file, &mut slot);
			if let Some(relation) = self.relations.items_mut().get_mut(i as usize) {
				*relation = slot;
			}
		}
	}
}

/// MSVC 6's std::vector<Flavor>, as IntVector is std::vector<int>: its
/// allocator, an empty class's byte, and the block of flavours, whose
/// length and capacity are the original's `last` and `end`.
#[derive(Fields, Clone, Default, PartialEq)]
#[layout(size = 0x10)]
pub struct FlavorVector {
	/// 0x00
	pub allocator: u8,
	/// 0x04 to 0x0f
	#[hash(skip)]
	pub first: Vec<Flavor>,
}

impl FlavorVector {
	/// Empty, its allocator 0. At its end each flavour is destroyed, then
	/// its block freed.
	pub fn new() -> Self {
		Self {
			allocator: 0,
			first: Vec::new(),
		}
	}

	/// The flavours' count.
	pub fn size(&self) -> u32 {
		self.first.len() as u32
	}

	/// std::vector<Flavor>'s insert(pos, n, &value): `n` copies of `value`
	/// at the index `pos`, the flavours before and after it copied with
	/// them into a new block of the size and the larger of the size and n,
	/// the old ones destroyed and their block freed. Where the heap would
	/// give no such block, the original goes on with none and loses the
	/// flavours; here the vector is left as it was.
	pub fn vector_insert(&mut self, pos: usize, n: u32, value: &Flavor) {
		if n == 0 {
			return;
		}
		let old = self.first.len() as u64;
		let n64 = u64::from(n);
		let total = if old != 0 && n64 < old { old } else { n64 } + old;
		if total * flavor_size > most_bytes {
			return;
		}
		let pos = pos.min(self.first.len());
		let copies: Vec<Flavor> = (0..n).map(|_| Flavor::copy(value)).collect();
		self.first.splice(pos..pos, copies);
	}

	/// std::vector<Flavor>'s erase(first, last), by index: the flavours
	/// after the range moved down over it, those it leaves at the end
	/// destroyed. Returns `first`.
	pub fn vector_erase(&mut self, first: usize, last: usize) -> usize {
		let last = last.min(self.first.len());
		let from = first.min(last);
		self.first.drain(from..last);
		first
	}
}

/// The FLAV section's object: a class with a vtable (0x0066c900, its scalar
/// deleting destructor), the section's group version and count, and the
/// flavours. The scenario keeps one (`Scenario::flavors`), which the
/// functions taking `cx` are of.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct Flavors {
	pub vtable: Vtable,
	/// 0x04, 1: the reader throws on another
	pub version: i32,
	/// 0x08, 7 from the reset; the reader and the reset make `flavors` as
	/// many
	pub count: i32,
	/// 0x0c
	pub flavors: FlavorVector,
}

impl Flavors {
	/// What a new flavour is (the reset's and the flavour reader's
	/// defaults).
	pub const current_version: i32 = 1;
	pub const default_relation_count: i32 = 7;

	/// The constructor (the scenario's, which makes the object on the
	/// heap): its vector empty, then the reset.
	pub fn new(cx: &mut Cx<'_>) -> Box<Flavors> {
		let names = default_names(cx.gs, cx.es);
		let mut f = Box::new(Flavors {
			vtable: vtable!(flavors_vtable),
			version: 0,
			count: 0,
			flavors: FlavorVector::new(),
		});
		reset_flavors(&mut f, names);
		f
	}

	/// The vtable's slot 0 of the scenario's: the destructor (the reset
	/// first, which leaves as many flavours as its count, then the
	/// vector's: each flavour destroyed and its block freed), and with
	/// `flags` bit 0 the object freed.
	pub fn delete_with(cx: &mut Cx<'_>, flags: u32) {
		Flavors::reset(cx);
		if let Some(f) = cx.gs.scenario.flavors.as_deref_mut() {
			f.flavors.first = Vec::new();
		}
		if flags & 1 != 0 {
			cx.gs.scenario.flavors = None;
		}
	}

	/// write(file): the version and the count, then the vector made as many
	/// flavours as the count, as the reader makes it: new ones are copies of
	/// a default flavour (version 1, no name, 7 relations of 0), extra ones
	/// erased. The reader and the reset leave it so, and nothing else sets
	/// the count, so the game's writes never change it. Then each flavour:
	/// its version, name and relation_count, and `relation_count` ints from
	/// its vector's start, whatever the vector holds (an int past its block,
	/// which the original reads from the heap after it, as 0), as PRTO's
	/// lists are written (all with `fwrite(x, size, 1)`).
	pub fn write(&mut self, file: &mut CrtFile) {
		put(file, &self.version.to_le_bytes());
		put(file, &self.count.to_le_bytes());
		{
			// The default flavour, in the frame too, made here and ended
			// once the vector is made. Its allocator, an empty class's byte
			// that nothing reads, is 0 (the original copies an uninitialised
			// byte of its frame, which the insert copies to the new
			// flavours).
			let mut value = Flavor::default();
			value.version = Self::current_version;
			value.name.assign_padded(b"");
			value.relation_count = Self::default_relation_count;
			value
				.relations
				.resize_entry(Self::default_relation_count as u32, 0);
			resize_flavors(&mut self.flavors, self.count as u32, &value);
		}
		for i in 0..self.count {
			let Some(flavor) = self.flavors.first.get(i as usize) else {
				break;
			};
			put(file, &flavor.version.to_le_bytes());
			put(file, &flavor.name.chars);
			put(file, &flavor.relation_count.to_le_bytes());
			for j in 0..flavor.relation_count {
				let relation = flavor
					.relations
					.first
					.as_ref()
					.and_then(|block| block.get(j as usize))
					.copied()
					.unwrap_or(0);
				put(file, &relation.to_le_bytes());
			}
		}
	}

	/// The scenario's: the version 1 and seven flavours, copies of a
	/// default one (version 1, no name, seven relations of 0); each
	/// flavour's relations made as many as the count, 100 to itself and 50
	/// to each other; and, once the labels are loaded, the seven names from
	/// them, cut to 254 bytes.
	pub fn reset(cx: &mut Cx<'_>) {
		let names = default_names(cx.gs, cx.es);
		if let Some(f) = cx.gs.scenario.flavors.as_deref_mut() {
			reset_flavors(f, names);
		}
	}

	/// The scenario's: FLAV's section read from `file`, after the loader
	/// read its tag: the reset, the version (which must be 1) and the
	/// count; the vector made as many flavours, copies of a default one
	/// (version 1, no name, seven relations of 0); then each flavour's
	/// relations made as many as the count before its read.
	pub fn read(cx: &mut Cx<'_>, file: &mut CrtFile) {
		Flavors::reset(cx);
		let Some(f) = cx.gs.scenario.flavors.as_deref_mut() else {
			return;
		};
		get(file, &mut f.version);
		if f.version != Self::current_version {
			uncaught_throw_at(DiagnosticSite::flavors_version_throw, "int", b"0");
		}
		get(file, &mut f.count);
		{
			// The default flavour, in the frame, made here and ended once
			// the vector is made.
			let mut value = Flavor::default();
			value.version = Self::current_version;
			value.name.assign_padded(b"");
			value.relation_count = Self::default_relation_count;
			value
				.relations
				.resize_entry(Self::default_relation_count as u32, 0);
			resize_flavors(&mut f.flavors, f.count as u32, &value);
		}
		let count = f.count;
		for i in 0..count {
			let Some(flavor) = f.flavors.first.get_mut(i as usize) else {
				break;
			};
			resize_relations(&mut flavor.relations, count as u32, 0);
			flavor.read(file);
		}
	}

	/// The affinity of two sets of flavours, a bit each (of the flavours'
	/// count, the shift's count taken mod 32): the mean of the relations of
	/// each flavour of `ours` to each of `theirs`, 50 where there is none,
	/// and 100 at once for a relation of 100 or more.
	pub fn affinity(&self, ours: u32, theirs: u32) -> i32 {
		let mut sum = no_affinity;
		let mut n = 0;
		for i in 0..self.count {
			if ours & (1u32 << (i as u32 & 31)) == 0 {
				continue;
			}
			for j in 0..self.count {
				if theirs & (1u32 << (j as u32 & 31)) == 0 {
					continue;
				}
				let r = relation(self, i, j);
				if r >= full_affinity {
					return full_affinity;
				}
				sum = if n != 0 { sum + r } else { r };
				n += 1;
			}
		}
		if n != 0 { sum / n } else { no_affinity }
	}
}

/// The relation of flavour `i` to `j`: the int at `j` of its relations'
/// block, which the affinity reads whatever the vector's size; 0 past the
/// block, where the original reads the heap after it.
fn relation(f: &Flavors, i: i32, j: i32) -> i32 {
	f.flavors
		.first
		.get(i as usize)
		.and_then(|flavor| flavor.relations.first.as_ref())
		.and_then(|block| block.get(j as usize))
		.copied()
		.unwrap_or(0)
}

/// The reset of `f`, with the default flavours' names where the labels are
/// loaded (`default_names`).
fn reset_flavors(f: &mut Flavors, names: Option<Vec<Vec<u8>>>) {
	f.version = Flavors::current_version;
	f.count = Flavors::default_relation_count;
	{
		// The default flavour, in the frame, made here and ended once the
		// vector is made. Its relations' constructor takes the allocator, an
		// empty class's byte that nothing reads, from the frame's byte below
		// the 0, which is 0.
		let mut value = Flavor::default();
		value.set_defaults();
		resize_flavors(&mut f.flavors, f.count as u32, &value);
	}
	let count = f.count;
	for i in 0..count {
		let Some(flavor) = f.flavors.first.get_mut(i as usize) else {
			break;
		};
		flavor.relation_count = count;
		flavor.relations.resize_entry(count as u32, 0);
		for (j, relation) in flavor.relations.items_mut().iter_mut().enumerate() {
			*relation = if i as usize == j {
				own_relation
			} else {
				other_relation
			};
		}
	}
	let Some(names) = names else {
		return;
	};
	for (flavor, text) in f.flavors.first.iter_mut().zip(names.iter()) {
		flavor.name.assign_padded(b"");
		flavor.name.assign_n(text, name_size - 2);
	}
}

/// The seven default flavours' names, the labels' from 0x13d, as the text
/// buffer's check_ptr gives them; none where the text buffer does not hold
/// the labels: before its static constructor, which the scenario's
/// precedes, it does not.
fn default_names(gs: &GameState, es: &EngineState) -> Option<Vec<Vec<u8>>> {
	if !text_buffer_filled(es) {
		return None;
	}
	Some(
		(0..Flavors::default_relation_count as u32)
			.map(|k| {
				let offset = (first_name_label + k) * original_pointer_size;
				labels::get(gs, es, offset).unwrap_or_default().to_vec()
			})
			.collect(),
	)
}

/// The vector made `count` flavours, as the reset and the read make it:
/// copies of `value` added at its end, or those past `count` erased. The
/// count is compared unsigned, as the original's.
fn resize_flavors(v: &mut FlavorVector, count: u32, value: &Flavor) {
	let size = v.size();
	if size < count {
		v.vector_insert(v.first.len(), count - size, value);
	} else if size > count {
		v.vector_erase(count as usize, v.first.len());
	}
}

/// The relations made `n`, new ones copies of `zero`, through the vector's
/// insert where it is short; else its end moved back.
fn resize_relations(v: &mut IntVector, n: u32, zero: i32) {
	let size = v.size();
	if size < n {
		v.insert(v.last, n - size, zero);
	} else if v.first.is_some() && n < size {
		v.last = n;
	}
}

/// `fread(at, 4, 1, file)`: a file that ends inside it leaves the bytes it
/// lacks.
fn get(file: &mut CrtFile, at: &mut i32) {
	let mut bytes = at.to_le_bytes();
	fread(&mut bytes, 4, 1, file);
	*at = i32::from_le_bytes(bytes);
}

/// `fwrite(at, size, 1, file)`.
fn put(file: &mut CrtFile, at: &[u8]) {
	fwrite(at, at.len() as u32, 1, file);
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Flavor>(
			0x118,
			&[
				("version", 0x000),
				("name", 0x004),
				("relation_count", 0x104),
				("relations", 0x108),
			],
		);
		crate::engine::check_layout::<FlavorVector>(0x10, &[("allocator", 0x00), ("first", 0x04)]);
		crate::engine::check_layout::<Flavors>(
			0x1c,
			&[
				("vtable", 0x00),
				("version", 0x04),
				("count", 0x08),
				("flavors", 0x0c),
			],
		);
	}

	#[test]
	fn resets_and_affinities() {
		let mut f = Flavors::default();
		reset_flavors(&mut f, None);
		assert_eq!((f.version, f.count, f.flavors.size()), (1, 7, 7));
		assert_eq!(
			f.flavors.first[2].relations.items(),
			&[50, 50, 100, 50, 50, 50, 50]
		);
		// The same flavour on both sides is 100 at once; none is 50.
		assert_eq!(f.affinity(0b1, 0b1), 100);
		assert_eq!(f.affinity(0, 0b1), 50);
		f.flavors.first[0].relations.items_mut()[1] = 70;
		f.flavors.first[0].relations.items_mut()[2] = 40;
		assert_eq!(f.affinity(0b1, 0b110), 55);
		// The first relation replaces the 50 the sum starts from.
		assert_eq!(f.affinity(0b1, 0b100), 40);
		// Extra flavours are erased, and new ones are the default's copies.
		resize_flavors(&mut f.flavors, 2, &Flavor::default());
		assert_eq!(f.flavors.size(), 2);
		let mut value = Flavor::default();
		value.set_defaults();
		resize_flavors(&mut f.flavors, 3, &value);
		assert_eq!(f.flavors.first[2].relations.items(), &[0; 7]);
	}
}
