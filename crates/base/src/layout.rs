//! The original's 32-bit layouts of the game's classes, and their records'
//! blocks written and read field by field.
//!
//! `#[derive(Fields)]` gives each class an `OriginalLayout`: its size,
//! alignment and fields at their offsets in the original's memory, where a
//! pointer or handle is 4 bytes and members align as MSVC's x86 compiler
//! aligns them (each to its own alignment, at most the pack: 8 by default,
//! 1 under `#pragma pack(1)`). A pointer into an object becomes the object's
//! handle and the original offset of the field it points to
//! (`original_offset!`), so a reference hashes as the original's pointer
//! (`unit[17]+0x1c`).
//!
//! A record's block is a range of an object's fields ([`SavedRange`],
//! `saved!`), which DataIO writes and reads a field at a time in file order
//! ([`write_block`], [`read_block`]): each field's bytes go to the file
//! offset its save list gives (`#[save(at =...)]`) or else its original
//! offset, an embedded class's fields recursively, and gaps between them
//! are written as zeros. A range that would hold a pointer or a vtable
//! fails to compile.

use crate::arena::Handle;
use crate::classes::Vtable;
use crate::float::{F32, F64};
use crate::text::FixedString;

/// What a field's bytes are.
#[derive(Clone, Copy, Debug)]
pub enum Shape {
	/// An integer, a float, a flag or text: its bytes are its value.
	Bytes,
	/// A pointer (a handle, an owned allocation, a reference into an
	/// object): 4 bytes in the original, which no record holds.
	Pointer,
	/// A vtable's address, which no record holds either.
	Vtable,
	Array {
		element: &'static Layout,
		count: u32,
	},
	Struct {
		fields: &'static [Field],
		saves: &'static [SaveField],
	},
}

/// A type's layout in the original's memory.
#[derive(Clone, Copy, Debug)]
pub struct Layout {
	pub name: &'static str,
	pub size: u32,
	pub align: u32,
	pub shape: Shape,
}

/// A class's field: its name and its original offset.
#[derive(Clone, Copy, Debug)]
pub struct Field {
	pub name: &'static str,
	pub offset: u32,
	pub layout: &'static Layout,
}

/// A field of a record's file layout: the field (its index in the class's
/// fields), its offset in the record and its width.
#[derive(Clone, Copy, Debug)]
pub struct SaveField {
	pub field: u32,
	pub at: u32,
	pub width: u32,
}

/// A type's original layout.
pub trait OriginalLayout {
	const LAYOUT: Layout;
}

const fn scalar(name: &'static str, size: u32) -> Layout {
	Layout {
		name,
		size,
		align: size,
		shape: Shape::Bytes,
	}
}

/// The layout of a pointer-sized field that no record may hold.
pub const POINTER: Layout = Layout {
	name: "pointer",
	size: 4,
	align: 4,
	shape: Shape::Pointer,
};

macro_rules! scalar_layout {
	($($t:ty),*) => {$(
		impl OriginalLayout for $t {
			const LAYOUT: Layout = scalar(stringify!($t), size_of::<$t>() as u32);
		}
	)*};
}
scalar_layout!(u8, i8, u16, i16, u32, i32, u64, i64, bool);

impl OriginalLayout for F32 {
	const LAYOUT: Layout = scalar("float", 4);
}
impl OriginalLayout for F64 {
	const LAYOUT: Layout = scalar("double", 8);
}
impl<const N: usize> OriginalLayout for FixedString<N> {
	const LAYOUT: Layout = Layout {
		name: "char[]",
		size: N as u32,
		align: 1,
		shape: Shape::Bytes,
	};
}
impl OriginalLayout for Vtable {
	const LAYOUT: Layout = Layout {
		name: "vtable",
		size: 4,
		align: 4,
		shape: Shape::Vtable,
	};
}
impl<T: OriginalLayout, const N: usize> OriginalLayout for [T; N] {
	const LAYOUT: Layout = Layout {
		name: "array",
		size: T::LAYOUT.size * N as u32,
		align: T::LAYOUT.align,
		shape: Shape::Array {
			element: &T::LAYOUT,
			count: N as u32,
		},
	};
}

/// A type that stands for the original's pointer: 4 bytes, never saved.
/// `Option` of one is the pointer that may be null.
pub trait PointerLayout {}

impl<T> PointerLayout for Handle<T> {}
impl<T: ?Sized> PointerLayout for Box<T> {}
impl<T> PointerLayout for Vec<T> {}

impl<T> OriginalLayout for Handle<T> {
	const LAYOUT: Layout = POINTER;
}
impl<T: ?Sized> OriginalLayout for Box<T> {
	const LAYOUT: Layout = POINTER;
}
impl<T> OriginalLayout for Vec<T> {
	const LAYOUT: Layout = POINTER;
}
impl<T: PointerLayout> OriginalLayout for Option<T> {
	const LAYOUT: Layout = POINTER;
}

/// A game type that stands for the original's pointer (a reference into an
/// object, a callback's identity held where the original held its address): its
/// original layout and its save transfer, which a saved range never
/// reaches. `pointer_layout!(Type)` or `pointer_layout!(<T> Type<T>)`.
#[macro_export]
macro_rules! pointer_layout {
	($(<$($g:ident),*>)? $t:ty) => {
		impl$(<$($g),*>)? $crate::layout::PointerLayout for $t {}
		impl$(<$($g),*>)? $crate::layout::OriginalLayout for $t {
			const LAYOUT: $crate::layout::Layout = $crate::layout::POINTER;
		}
		impl$(<$($g),*>)? $crate::layout::SaveBytes for $t {
			fn save_bytes(&self, _: u32, _: u32, _: &mut [u8]) {
				$crate::layout::not_saved()
			}
			fn load_bytes(&mut self, _: u32, _: u32, _: &[u8]) {
				$crate::layout::not_saved()
			}
		}
	};
}

const fn round_up(at: u32, align: u32) -> u32 {
	at.div_ceil(align) * align
}

const fn min(a: u32, b: u32) -> u32 {
	if a < b { a } else { b }
}

const fn max(a: u32, b: u32) -> u32 {
	if a > b { a } else { b }
}

/// A field's size and alignment as the derive declares it, and any
/// explicit original offset.
#[derive(Clone, Copy)]
pub struct Placement {
	pub size: u32,
	pub align: u32,
	pub offset: Option<u32>,
}

/// The fields' original offsets: each after the one before it, aligned to
/// its own alignment but at most `pack`, unless it gives its offset.
pub const fn place<const N: usize>(fields: [Placement; N], pack: u32) -> [u32; N] {
	let mut offsets = [0; N];
	let mut at = 0;
	let mut i = 0;
	while i < N {
		let field = fields[i];
		offsets[i] = match field.offset {
			Some(offset) => offset,
			None => round_up(at, min(field.align, pack)),
		};
		at = offsets[i] + field.size;
		i += 1;
	}
	offsets
}

/// A class's alignment: its most aligned field's, at most `pack`.
pub const fn struct_align(fields: &[Field], pack: u32) -> u32 {
	let mut align = 1;
	let mut i = 0;
	while i < fields.len() {
		align = max(align, min(fields[i].layout.align, pack));
		i += 1;
	}
	align
}

/// A class's size: its fields' end rounded up to its alignment, or `size`
/// where the class gives one (which may not end before its last field). A
/// save field's width is its field's size.
pub const fn struct_size(
	fields: &[Field],
	saves: &[SaveField],
	pack: u32,
	size: Option<u32>,
) -> u32 {
	let mut end = 0;
	let mut i = 0;
	while i < fields.len() {
		end = max(end, fields[i].offset + fields[i].layout.size);
		i += 1;
	}
	let mut i = 0;
	while i < saves.len() {
		assert!(
			saves[i].width == fields[saves[i].field as usize].layout.size,
			"a saved field's width is not its size"
		);
		i += 1;
	}
	match size {
		Some(size) => {
			assert!(size >= end, "a class's size ends before its last field");
			size
		}
		// An object of an empty class still has a byte.
		None => max(round_up(end, struct_align(fields, pack)), 1),
	}
}

const fn same(a: &[u8], from: usize, to: usize, b: &[u8]) -> bool {
	if to - from != b.len() {
		return false;
	}
	let mut i = 0;
	while i < b.len() {
		if a[from + i] != b[i] {
			return false;
		}
		i += 1;
	}
	true
}

/// The original offset and layout of what `path` names in a `layout`:
/// fields by name and elements by index, as offsetof takes them
/// (`"protectors.ids"`, `"yields[9]"`, `"ruler_titles[2][1]"`).
pub const fn locate(layout: &'static Layout, path: &str) -> (u32, &'static Layout) {
	let path = path.as_bytes();
	let mut layout = layout;
	let mut offset = 0;
	let mut at = 0;
	while at < path.len() {
		if path[at] == b'[' {
			let mut index = 0u32;
			at += 1;
			let start = at;
			while at < path.len() && path[at].is_ascii_digit() {
				index = index * 10 + (path[at] - b'0') as u32;
				at += 1;
			}
			assert!(
				at != start && at < path.len() && path[at] == b']',
				"a path's index is digits in brackets"
			);
			at += 1;
			let Shape::Array { element, count } = layout.shape else {
				panic!("a path indexes what is not an array");
			};
			assert!(index < count, "a path's index is past its array");
			offset += index * element.size;
			layout = element;
		} else {
			if path[at] == b'.' {
				at += 1;
			}
			let start = at;
			while at < path.len() && path[at] != b'.' && path[at] != b'[' {
				at += 1;
			}
			let Shape::Struct { fields, .. } = layout.shape else {
				panic!("a path names a field of what is not a class");
			};
			let mut i = 0;
			while i < fields.len() && !same(path, start, at, fields[i].name.as_bytes()) {
				i += 1;
			}
			assert!(
				i < fields.len(),
				"a path names a field the class does not have"
			);
			offset += fields[i].offset;
			layout = fields[i].layout;
		}
	}
	(offset, layout)
}

/// The original offset of what `path` names in a `layout` (`locate`).
pub const fn offset_of(layout: &'static Layout, path: &str) -> u32 {
	locate(layout, path).0
}

/// Looks up an original field or element offset by path, as in
/// `original_offset!(Unit, "protectors.ids")`. Invalid paths fail to compile.
///
/// ```compile_fail,E0080
/// #[derive(civ3_base::Fields)]
/// struct Record {
///     a: [i32; 2],
/// }
/// let _ = civ3_base::original_offset!(Record, "a[2]");
/// ```
#[macro_export]
macro_rules! original_offset {
	($t:ty, $path:expr) => {
		const { $crate::layout::offset_of(&<$t as $crate::layout::OriginalLayout>::LAYOUT, $path) }
	};
}

/// The bytes of an object that one of its records holds: from the field at
/// original offset `first` to the end of the `last_size` bytes at `last`,
/// and the same in the record's file layout. Made by `saved`, which checks
/// the range against the class's fields.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SavedRange {
	pub first: u32,
	pub last: u32,
	pub last_size: u32,
	pub file_first: u32,
	pub file_last: u32,
}

impl SavedRange {
	/// The record's bytes after its header.
	pub const fn size(&self) -> u32 {
		self.file_last - self.file_first + self.last_size
	}
}

/// The file offset of the byte at original offset `original` of a class:
/// by the save field that holds it.
pub const fn saved_offset(layout: &'static Layout, original: u32) -> u32 {
	let Shape::Struct { fields, saves } = layout.shape else {
		panic!("a saved range is of a class");
	};
	let mut i = 0;
	while i < saves.len() {
		let member = fields[saves[i].field as usize].offset;
		if original >= member && original - member < saves[i].width {
			return saves[i].at + (original - member);
		}
		i += 1;
	}
	panic!("a saved range runs past its layout")
}

const fn ends_with(name: &str, suffix: &str) -> bool {
	let (name, suffix) = (name.as_bytes(), suffix.as_bytes());
	name.len() >= suffix.len() && same(name, name.len() - suffix.len(), name.len(), suffix)
}

// The bytes [from, to) of a field of this layout hold no pointer or vtable.
const fn check_saved_bytes(layout: &'static Layout, from: u32, to: u32) {
	match layout.shape {
		Shape::Bytes => {}
		Shape::Pointer => panic!("a saved range holds a pointer"),
		Shape::Vtable => panic!("a saved range holds a vtable word"),
		Shape::Array { element, .. } => {
			let size = element.size;
			let mut k = from / size;
			while k * size < to {
				let at = k * size;
				check_saved_bytes(element, from.saturating_sub(at), min(to, at + size) - at);
				k += 1;
			}
		}
		Shape::Struct { .. } => check_saved(layout, from, to),
	}
}

/// Every field of the class that meets the bytes [begin, end) holds no
/// pointer and no vtable there.
pub const fn check_saved(layout: &'static Layout, begin: u32, end: u32) {
	assert!(end <= layout.size, "a saved range runs past its layout");
	let Shape::Struct { fields, .. } = layout.shape else {
		panic!("a saved range is of a class");
	};
	let mut i = 0;
	while i < fields.len() {
		let field = fields[i];
		let field_end = field.offset + field.layout.size;
		if field_end > begin && field.offset < end {
			assert!(
				!ends_with(field.name, "vtable"),
				"a saved range holds a vtable word"
			);
			check_saved_bytes(
				field.layout,
				begin.saturating_sub(field.offset),
				min(end, field_end) - field.offset,
			);
		}
		i += 1;
	}
}

/// The saved range of a class from its field at original offset `first` to
/// the end of the `last_size` bytes at `last`.
pub const fn saved(layout: &'static Layout, first: u32, last: u32, last_size: u32) -> SavedRange {
	assert!(
		last_size != 0 && first <= last,
		"a saved range is empty or reversed"
	);
	check_saved(layout, first, last + last_size);
	SavedRange {
		first,
		last,
		last_size,
		file_first: saved_offset(layout, first),
		file_last: saved_offset(layout, last),
	}
}

/// Describes the saved bytes from the first field through the last, as in
/// `saved!(City, "id", "animation_id")`. The optional fourth argument supplies
/// the byte count at the last field when the original saves part of it or
/// reads beyond it.
///
/// ```
/// #[derive(civ3_base::Fields)]
/// struct Record {
///     vtable: civ3_base::Vtable,
///     a: i32,
///     b: [u8; 3],
///     #[hash(reference)]
///     owner: Option<civ3_base::Handle<Record>>,
/// }
/// const BLOCK: civ3_base::layout::SavedRange = civ3_base::saved!(Record, "a", "b");
/// assert_eq!((BLOCK.file_first, BLOCK.size()), (4, 7));
/// ```
///
/// A range holding a vtable or a pointer fails to compile.
///
/// ```compile_fail,E0080
/// #[derive(civ3_base::Fields)]
/// struct Record {
///     vtable: civ3_base::Vtable,
///     a: i32,
/// }
/// const BLOCK: civ3_base::layout::SavedRange = civ3_base::saved!(Record, "vtable", "a");
/// ```
///
/// ```compile_fail,E0080
/// #[derive(civ3_base::Fields)]
/// struct Record {
///     a: i32,
///     #[hash(reference)]
///     owner: Option<civ3_base::Handle<Record>>,
/// }
/// const BLOCK: civ3_base::layout::SavedRange = civ3_base::saved!(Record, "a", "owner");
/// ```
#[macro_export]
macro_rules! saved {
	($t:ty, $first:expr, $last:expr) => {
		const {
			let layout = &<$t as $crate::layout::OriginalLayout>::LAYOUT;
			let (last, last_layout) = $crate::layout::locate(layout, $last);
			$crate::layout::saved(
				layout,
				$crate::layout::offset_of(layout, $first),
				last,
				last_layout.size,
			)
		}
	};
	($t:ty, $first:expr, $last:expr, $last_size:expr) => {
		const {
			let layout = &<$t as $crate::layout::OriginalLayout>::LAYOUT;
			$crate::layout::saved(
				layout,
				$crate::layout::offset_of(layout, $first),
				$crate::layout::offset_of(layout, $last),
				$last_size,
			)
		}
	};
}

/// A value's original bytes, part of them at a time, as a record's block
/// holds them.
pub trait SaveBytes: OriginalLayout {
	/// The bytes [from, to) of the value into `out` (`to - from` bytes).
	fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]);
	/// The bytes [from, to) of the value from `input`.
	fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]);
}

/// What a pointer's or a vtable's transfer does: nothing reaches it, as a
/// saved range is checked as it is made.
#[track_caller]
pub fn not_saved() -> ! {
	unreachable!("a saved range holds a pointer or a vtable")
}

macro_rules! save_integer {
	($($t:ty),*) => {$(
		impl SaveBytes for $t {
			#[inline]
			fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
				out.copy_from_slice(&self.to_le_bytes()[from as usize..to as usize]);
			}
			fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
				let mut bytes = self.to_le_bytes();
				bytes[from as usize..to as usize].copy_from_slice(input);
				*self = <$t>::from_le_bytes(bytes);
			}
		}
	)*};
}
save_integer!(u8, i8, u16, i16, u32, i32, u64, i64);

/// A flag reads back as set for any byte but 0; a field that a record can
/// set to other values is a `u8`.
impl SaveBytes for bool {
	fn save_bytes(&self, _: u32, _: u32, out: &mut [u8]) {
		out[0] = u8::from(*self);
	}
	fn load_bytes(&mut self, _: u32, _: u32, input: &[u8]) {
		*self = input[0] != 0;
	}
}

impl SaveBytes for F32 {
	fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
		self.stored().save_bytes(from, to, out);
	}
	fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
		let mut stored = self.stored();
		stored.load_bytes(from, to, input);
		*self = F32::from_stored(stored);
	}
}

impl SaveBytes for F64 {
	fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
		self.stored().save_bytes(from, to, out);
	}
	fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
		let mut stored = self.stored();
		stored.load_bytes(from, to, input);
		*self = F64::from_stored(stored);
	}
}

impl<const N: usize> SaveBytes for FixedString<N> {
	fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
		out.copy_from_slice(&self.chars[from as usize..to as usize]);
	}
	fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
		self.chars[from as usize..to as usize].copy_from_slice(input);
	}
}

impl<T: SaveBytes, const N: usize> SaveBytes for [T; N] {
	#[inline]
	fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
		let size = T::LAYOUT.size;
		// Whole arrays, especially each tile's view for all players, have
		// fixed-width elements that the compiler can copy in batches.
		if from == 0 && to == Self::LAYOUT.size {
			for (value, bytes) in self.iter().zip(out.chunks_exact_mut(size as usize)) {
				value.save_bytes(0, size, bytes);
			}
			return;
		}
		for k in from / size..to.div_ceil(size) {
			let at = k * size;
			let (lo, hi) = (from.max(at), to.min(at + size));
			self[k as usize].save_bytes(
				lo - at,
				hi - at,
				&mut out[(lo - from) as usize..(hi - from) as usize],
			);
		}
	}
	fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
		let size = T::LAYOUT.size;
		for k in from / size..to.div_ceil(size) {
			let at = k * size;
			let (lo, hi) = (from.max(at), to.min(at + size));
			self[k as usize].load_bytes(
				lo - at,
				hi - at,
				&input[(lo - from) as usize..(hi - from) as usize],
			);
		}
	}
}

impl SaveBytes for Vtable {
	fn save_bytes(&self, _: u32, _: u32, _: &mut [u8]) {
		not_saved()
	}
	fn load_bytes(&mut self, _: u32, _: u32, _: &[u8]) {
		not_saved()
	}
}

macro_rules! save_pointer {
	($(<$g:ident $(: ?$sized:ident)?> $t:ty),*) => {$(
		impl<$g $(: ?$sized)?> SaveBytes for $t {
			fn save_bytes(&self, _: u32, _: u32, _: &mut [u8]) {
				not_saved()
			}
			fn load_bytes(&mut self, _: u32, _: u32, _: &[u8]) {
				not_saved()
			}
		}
	)*};
}
save_pointer!(<T> Handle<T>, <T: ?Sized> Box<T>, <T> Vec<T>);

impl<T: PointerLayout> SaveBytes for Option<T> {
	fn save_bytes(&self, _: u32, _: u32, _: &mut [u8]) {
		not_saved()
	}
	fn load_bytes(&mut self, _: u32, _: u32, _: &[u8]) {
		not_saved()
	}
}

/// A class with a generated writer and a reader for each field in its layout.
pub trait SavedFields: SaveBytes {
	fn load_field(&mut self, field: u32, from: u32, to: u32, input: &[u8]);
}

fn saves_of(layout: &Layout) -> &'static [SaveField] {
	match layout.shape {
		Shape::Struct { saves, .. } => saves,
		_ => unreachable!("only a class has save fields"),
	}
}

impl SaveField {
	/// Transfer the intersection with the record. Whole fields have
	/// constant widths at each call site in the generated writer.
	#[inline]
	pub fn write<T: SaveBytes>(&self, value: &T, first: u32, end: u32, out: &mut [u8]) {
		let begin = first.max(self.at);
		let stop = end.min(self.at + self.width);
		if begin < stop {
			value.save_bytes(
				begin - self.at,
				stop - self.at,
				&mut out[(begin - first) as usize..(stop - first) as usize],
			);
		}
	}
}

/// The bytes [first, end) of a class's file layout into `out`, a field at a
/// time in its save list's order. Bytes no field covers are left as they are.
pub fn save_range<V: SavedFields + ?Sized>(object: &V, first: u32, end: u32, out: &mut [u8]) {
	object.save_bytes(first, end, out);
}

/// The bytes [first, end) of a class's file layout from `input`.
pub fn load_range<V: SavedFields + ?Sized>(object: &mut V, first: u32, end: u32, input: &[u8]) {
	for save in saves_of(&V::LAYOUT) {
		let (begin, stop) = (first.max(save.at), end.min(save.at + save.width));
		if begin < stop {
			object.load_field(
				save.field,
				begin - save.at,
				stop - save.at,
				&input[(begin - first) as usize..(stop - first) as usize],
			);
		}
	}
}

/// A record's block written from its object: the payload zeroed, then the
/// range's fields from its start for as many bytes as the payload has.
pub fn write_block<V: SavedFields + ?Sized>(object: &V, range: &SavedRange, payload: &mut [u8]) {
	payload.fill(0);
	let end = range.file_first + payload.len() as u32;
	save_range(object, range.file_first, end, payload);
}

/// A record's block read into its object: as much of the range as the
/// payload has, a truncated prefix included.
pub fn read_block<V: SavedFields + ?Sized>(object: &mut V, range: &SavedRange, payload: &[u8]) {
	let end = range.file_first + payload.len() as u32;
	load_range(object, range.file_first, end, payload);
}

#[cfg(test)]
mod tests;
