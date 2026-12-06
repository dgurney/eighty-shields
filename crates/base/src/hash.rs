//! The value hash's core: walks the game's classes field by field, so the
//! hash is the game's state and not its memory, and with a dump writes each
//! visited path and value for diffing.
//!
//! The hash is FNV-1a 64 over each value's bytes followed by a tag of its
//! kind and size, so values cannot run into each other. The dump writes
//! `path = text` lines, so two dumps of the same state diff line by line:
//! unsigned integers in `%#x`,
//! signed ones and enums in `%d`, floats in `%.17g`, text quoted with
//! `\xNN` escapes, references as `kind[index]+offset` or the image's
//! `Civ3Conquests.exe+offset`. A float's text is glibc's of its value in
//! arithmetic, so on ARM64 a stored NaN prints with the other sign; its
//! hash is of the stored bits everywhere.
//!
//! A class's walk is its `Visit` impl. `#[derive(Fields)]` writes the
//! default one, every field in declared order, each by its class: hashed by
//! value, skipped (`#[hash(skip)]`), only its presence
//! (`#[hash(presence)]`), the object or global it refers to
//! (`#[hash(reference)]`), or hashed by the class's own walk in its place
//! (`#[hash(custom)]`, with the class's `Visit` written by hand). A
//! hand-written walk calls `h.fields(self)` or `h.fields_with(self,
//! &Overrides {.. })` for the listed fields and then `array`, `vector`,
//! `string`, `group`, `reference` and the rest for what the class's walk
//! hashes after them.
//!
//! References: an object of the walk is registered by its key (its handle,
//! or its place) with its kind and index before anything refers to it
//! (`object`); a reference then hashes as that object with the original
//! offset of the field it points to, or as an unresolved reference where
//! no registered object has the key. A reference to a global hashes as its
//! original address (`Target::Symbol`).

use std::any::{Any, TypeId};
use std::collections::HashMap;
use std::io::Write;

use crate::arena::Handle;
use crate::classes::Vtable;
use crate::float::{F32, F64};
use crate::text::{FixedString, until_nul};

/// FNV-1a 64's offset basis.
pub const FNV_BASIS: u64 = 0xcbf2_9ce4_8422_2325;

/// FNV-1a 64 of `bytes`, continued from `hash`.
pub fn fnv1a64(bytes: &[u8], hash: u64) -> u64 {
	let mut hash = hash;
	for &b in bytes {
		hash = (hash ^ u64::from(b)).wrapping_mul(0x0000_0100_0000_01b3);
	}
	hash
}

/// A class's walk for the value hash.
pub trait Visit {
	fn visit(&self, h: &mut Hasher<'_>);
}

/// A field's class in a walk, where a hand-written walk overrides the one
/// its declaration gives.
#[derive(Clone, Copy, Debug, Default)]
pub struct Overrides<'a> {
	/// Fields left out here, which the walk emits explicitly or not at all.
	pub skip: &'a [&'a str],
	/// Reference fields hashed only by their presence.
	pub presence: &'a [&'a str],
}

/// What a declared field is, which an override may change.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Class {
	Value,
	Skip,
	Presence,
	Reference,
}

impl Overrides<'_> {
	pub const NONE: Overrides<'static> = Overrides {
		skip: &[],
		presence: &[],
	};

	/// What the walk does with the field `name`, declared as `declared`. An
	/// override that hashes the presence of what is not a reference panics.
	pub fn class(&self, name: &str, declared: Class) -> Class {
		if self.skip.contains(&name) {
			return Class::Skip;
		}
		if self.presence.contains(&name) {
			assert!(
				matches!(declared, Class::Reference | Class::Presence),
				"value-hash field {name} is not a reference"
			);
			return Class::Presence;
		}
		declared
	}

	/// Panics where an override names no field of `fields`, or a field
	/// twice.
	pub fn check(&self, fields: &[&str]) {
		let names = self.skip.iter().chain(self.presence);
		for (i, name) in names.clone().enumerate() {
			assert!(
				fields.contains(name) && !names.clone().skip(i + 1).any(|other| other == name),
				"missing or duplicate value-hash field {name}"
			);
		}
	}
}

/// A class's declared fields' walk, which `#[derive(Fields)]` writes.
pub trait Fields {
	/// The fields' names in declared order, which the dump's paths show.
	const NAMES: &'static [&'static str];
	/// Each field in declared order by its class, `overrides` changing
	/// those it names.
	fn visit_fields_with(&self, h: &mut Hasher<'_>, overrides: &Overrides<'_>);
}

/// An object that a reference can name: its handle, or its place (a
/// record of a table, by index).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub struct ObjectKey {
	kind: TypeId,
	slot: u64,
}

impl ObjectKey {
	/// The object of `handle`.
	pub fn of<T: 'static>(handle: Handle<T>) -> Self {
		Self {
			kind: TypeId::of::<T>(),
			slot: u64::from(handle.index()) | u64::from(handle.generation()) << 32,
		}
	}
	/// The `T` at place `index` (a scenario's record, one of the players).
	pub fn place<T: 'static>(index: u64) -> Self {
		Self {
			kind: TypeId::of::<Place<T>>(),
			slot: index,
		}
	}
}

struct Place<T>(std::marker::PhantomData<T>);

/// What a pointer points to.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Target {
	Null,
	/// An original address: a global, a part of one, a literal, a vtable.
	Symbol(u32),
	/// An object of the walk, at the original offset of the field the
	/// pointer points to.
	Object {
		key: ObjectKey,
		offset: u32,
	},
	/// A pointer that names nothing the walk knows.
	Unresolved,
}

impl Target {
	pub fn is_null(&self) -> bool {
		matches!(self, Target::Null)
	}
}

/// A field that refers to an object or a global (`#[hash(reference)]`). A
/// handle refers to its object's start; a field whose original pointer
/// points inside its object (a base, a field) has a type of its own whose target
/// carries that offset.
pub trait Reference {
	fn target(&self) -> Target;
}

impl<T: 'static> Reference for Handle<T> {
	fn target(&self) -> Target {
		Target::Object {
			key: ObjectKey::of(*self),
			offset: 0,
		}
	}
}

impl<R: Reference> Reference for Option<R> {
	fn target(&self) -> Target {
		match self {
			Some(r) => r.target(),
			None => Target::Null,
		}
	}
}

impl Reference for Target {
	fn target(&self) -> Target {
		*self
	}
}

/// A field hashed by whether it holds anything (`#[hash(presence)]`).
pub trait Presence {
	fn present(&self) -> bool;
}

impl<T> Presence for Option<T> {
	fn present(&self) -> bool {
		self.is_some()
	}
}
impl<T> Presence for Handle<T> {
	fn present(&self) -> bool {
		true
	}
}
impl<T: ?Sized> Presence for Box<T> {
	fn present(&self) -> bool {
		true
	}
}

struct Object {
	kind: &'static str,
	outer: i32,
	index: i32,
}

/// The walk's state: the hash, the dump and its path, the objects that
/// references resolve to, and what the game's walks share (`context`).
pub struct Hasher<'a> {
	h: u64,
	elsewhere: u64,
	mixed: u64,
	dump: Option<&'a mut dyn Write>,
	path: Vec<u8>,
	objects: HashMap<ObjectKey, Object>,
	context: HashMap<TypeId, Box<dyn Any>>,
}

impl Default for Hasher<'_> {
	fn default() -> Self {
		Self::new()
	}
}

impl<'a> Hasher<'a> {
	pub fn new() -> Self {
		Self {
			h: FNV_BASIS,
			elsewhere: 0,
			mixed: 0,
			dump: None,
			path: Vec::new(),
			objects: HashMap::new(),
			context: HashMap::new(),
		}
	}

	/// A walk that writes its dump to `dump`.
	pub fn with_dump(dump: &'a mut dyn Write) -> Self {
		Self {
			dump: Some(dump),
			..Self::new()
		}
	}

	pub fn value(&self) -> u64 {
		self.h
	}

	/// How many markers stood for something present that the hash does not
	/// see (presence, unresolved references, buffers it could not read).
	pub fn elsewhere(&self) -> u64 {
		self.elsewhere
	}

	/// How many bytes the walk has mixed into the hash.
	pub fn mixed(&self) -> u64 {
		self.mixed
	}

	pub fn dumping(&self) -> bool {
		self.dump.is_some()
	}

	/// A value the game's walks read (the scenario's counts that bound the
	/// game's arrays): one per type, replaced by the next.
	pub fn set_context<T: 'static>(&mut self, value: T) {
		self.context.insert(TypeId::of::<T>(), Box::new(value));
	}
	pub fn context<T: 'static>(&self) -> &T {
		self.context
			.get(&TypeId::of::<T>())
			.and_then(|value| value.downcast_ref())
			.unwrap_or_else(|| panic!("no value-hash context {}", std::any::type_name::<T>()))
	}

	/// An object of the walk, which references to `key` resolve to:
	/// `kind[index]`, or `kind[outer][index]` for one inside another
	/// (`outer` -1 for none).
	pub fn object(&mut self, key: ObjectKey, kind: &'static str, outer: i32, index: i32) {
		self.objects.insert(key, Object { kind, outer, index });
	}

	/// Whether `key` is a registered object of `kind`.
	pub fn is_object(&self, key: ObjectKey, kind: &str) -> bool {
		self.objects.get(&key).is_some_and(|o| o.kind == kind)
	}

	fn named<R>(&mut self, name: &str, f: impl FnOnce(&mut Self) -> R) -> R {
		let size = self.path.len();
		if self.dump.is_some() {
			if !self.path.is_empty() {
				self.path.push(b'.');
			}
			self.path.extend_from_slice(name.as_bytes());
		}
		let result = f(self);
		self.path.truncate(size);
		result
	}

	fn indexed<R>(&mut self, index: i64, f: impl FnOnce(&mut Self) -> R) -> R {
		let size = self.path.len();
		if self.dump.is_some() {
			let _ = write!(self.path, "[{index}]");
		}
		let result = f(self);
		self.path.truncate(size);
		result
	}

	/// A field, or any named value.
	pub fn field<V: Visit + ?Sized>(&mut self, name: &str, value: &V) {
		self.named(name, |h| value.visit(h));
	}

	/// An element.
	pub fn at<V: Visit + ?Sized>(&mut self, index: i64, value: &V) {
		self.indexed(index, |h| value.visit(h));
	}

	/// A group of values that `f` hashes, under `name`.
	pub fn group(&mut self, name: &str, f: impl FnOnce(&mut Self)) {
		self.named(name, f);
	}

	/// A class's declared fields, each by its declared class.
	pub fn fields<V: Fields + ?Sized>(&mut self, value: &V) {
		value.visit_fields_with(self, &Overrides::NONE);
	}

	/// A class's declared fields, with those `overrides` names skipped or
	/// hashed by their presence.
	pub fn fields_with<V: Fields + ?Sized>(&mut self, value: &V, overrides: &Overrides<'_>) {
		value.visit_fields_with(self, overrides);
	}

	/// An owned array of `count` elements at `items` (None for a null
	/// pointer; the slice is the allocation, which bounds the read). An
	/// empty or unreadable buffer is a marker.
	pub fn array<V: Visit>(&mut self, name: &str, items: Option<&[V]>, count: i64) {
		self.named(name, |h| {
			if count == 0 {
				return h.marker(items.is_some(), b"empty buffer", b"empty buffer (null)");
			}
			match items {
				Some(items) if count > 0 && count as u64 <= items.len() as u64 => {
					for (i, item) in items[..count as usize].iter().enumerate() {
						h.at(i as i64, item);
					}
				}
				_ => h.marker(
					items.is_some(),
					b"unreadable buffer",
					b"unreadable buffer (null)",
				),
			}
		});
	}

	/// An MSVC vector's elements (None where it has no allocation).
	pub fn vector<V: Visit>(&mut self, name: &str, items: Option<&[V]>) {
		self.array(name, items, items.map_or(0, |items| items.len() as i64));
	}

	/// An owned C string (None for a null pointer), to its first NUL.
	pub fn string(&mut self, name: &str, text: Option<&[u8]>) {
		self.named(name, |h| match text {
			None => h.marker(false, b"", b"null string"),
			Some(text) => h.text_leaf(until_nul(text)),
		});
	}

	/// An element behind a pointer that may be null.
	pub fn item<V: Visit>(&mut self, index: i64, item: Option<&V>) {
		match item {
			Some(item) => self.at(index, item),
			None => self.indexed(index, |h| h.marker(false, b"unreadable item", b"null item")),
		}
	}

	/// A line of the dump that adds nothing to the hash.
	pub fn note(&mut self, text: &str) {
		if let Some(dump) = self.dump.as_mut() {
			let _ = dump.write_all(&self.path);
			let _ = writeln!(dump, " = {text}");
		}
	}

	/// A host value of 32 bits (the C runtime's rand state), little-endian.
	pub fn host_dword(&mut self, name: &str, v: u32) {
		self.named(name, |h| {
			h.mix(&v.to_le_bytes());
			h.leaf(b'i', 4, |text| hex(text, u64::from(v)));
		});
	}

	/// A large table row as its bytes, dumped as their FNV-1a 64 so diffs
	/// stay readable.
	pub fn bytes(&mut self, index: i64, bytes: &[u8]) {
		self.indexed(index, |h| {
			h.mix(bytes);
			h.leaf(b'b', bytes.len() as u64, |text| {
				let _ = write!(text, "{:016x}", fnv1a64(bytes, FNV_BASIS));
			});
		});
	}

	/// A field that refers to an object or a global.
	pub fn reference(&mut self, name: &str, target: Target) {
		self.named(name, |h| h.pointer(target));
	}

	/// An element of an array of references.
	pub fn reference_at(&mut self, index: i64, target: Target) {
		self.indexed(index, |h| h.pointer(target));
	}

	/// A pointer field hashed only by whether it is set.
	pub fn presence(&mut self, name: &str, present: bool) {
		self.named(name, |h| h.marker(present, b"present", b"absent"));
	}

	/// An element of an array of pointers hashed only by whether it is set.
	pub fn presence_at(&mut self, index: i64, present: bool) {
		self.indexed(index, |h| h.marker(present, b"present", b"absent"));
	}

	/// A pointer that counts only where it is exactly a registered object
	/// of `kind` (the path search's kept unit, which a search compares by
	/// the whole pointer): that object, else a marker `missing` (null where
	/// there is no pointer).
	pub fn exact_object(&mut self, name: &str, key: Option<ObjectKey>, kind: &str, missing: &str) {
		self.named(name, |h| match key {
			Some(key) if h.is_object(key, kind) => h.pointer(Target::Object { key, offset: 0 }),
			_ => h.marker(key.is_some(), missing.as_bytes(), b"null"),
		});
	}

	/// A marker: something present that the hash does not see (`set_text`,
	/// counted in `elsewhere`) or nothing (`empty_text`).
	pub fn marker(&mut self, set: bool, set_text: &[u8], empty_text: &[u8]) {
		if set {
			self.elsewhere += 1;
		}
		self.leaf(b'p', if set { 3 } else { 0 }, |text| {
			text.extend_from_slice(if set { set_text } else { empty_text })
		});
	}

	/// A pointer's target, at the current path.
	pub fn pointer(&mut self, target: Target) {
		match target {
			Target::Null => self.leaf(b'p', 0, |text| text.extend_from_slice(b"null")),
			Target::Symbol(symbol) => {
				self.mix(&symbol.to_le_bytes());
				let jgl = symbol >= 0x1000_0000;
				self.leaf(b'p', 1, |text| {
					text.extend_from_slice(if jgl {
						b"jgl.dll+"
					} else {
						b"Civ3Conquests.exe+"
					});
					hex(
						text,
						u64::from(symbol.wrapping_sub(if jgl { 0x1000_0000 } else { 0x0040_0000 })),
					);
				});
			}
			Target::Object { key, offset } => {
				let Some(object) = self.objects.get(&key) else {
					return self.marker(true, b"unresolved reference", b"null");
				};
				let (kind, outer, index) = (object.kind, object.outer, object.index);
				self.mix(kind.as_bytes());
				self.mix(&outer.to_le_bytes());
				self.mix(&index.to_le_bytes());
				self.mix(&offset.to_le_bytes());
				self.leaf(b'p', 2, |text| {
					text.extend_from_slice(kind.as_bytes());
					if outer >= 0 {
						let _ = write!(text, "[{outer}]");
					}
					let _ = write!(text, "[{index}]+");
					hex(text, u64::from(offset));
				});
			}
			Target::Unresolved => self.marker(true, b"unresolved reference", b"null"),
		}
	}

	/// An unsigned integer of `size` bytes (its low bytes), dumped `%#x`.
	pub fn unsigned_leaf(&mut self, value: u64, size: u32) {
		self.mix(&value.to_le_bytes()[..size as usize]);
		self.leaf(b'i', u64::from(size), |text| hex(text, value));
	}

	/// A signed integer or an enum of `size` bytes, dumped `%d` (an enum of
	/// an unsigned type passes its value, which prints as it is).
	pub fn signed_leaf(&mut self, value: i64, size: u32) {
		self.mix(&value.to_le_bytes()[..size as usize]);
		self.leaf(b'i', u64::from(size), |text| {
			let _ = write!(text, "{value}");
		});
	}

	/// A float or double: its stored bits (`size` bytes), dumped as its
	/// value in `%.17g`.
	pub fn float_leaf(&mut self, stored: u64, size: u32, value: f64) {
		self.mix(&stored.to_le_bytes()[..size as usize]);
		self.leaf(b'i', u64::from(size), |text| g17(text, value));
	}

	/// Text, to its first NUL.
	pub fn text_leaf(&mut self, text: &[u8]) {
		let text = until_nul(text);
		self.mix(text);
		self.leaf(b's', text.len() as u64, |out| quoted(out, text));
	}

	/// An original address held as a word (a vtable, a callback): `%#x`.
	pub fn image_word(&mut self, value: u32) {
		self.unsigned_leaf(u64::from(value), 4);
	}

	fn mix(&mut self, bytes: &[u8]) {
		self.h = fnv1a64(bytes, self.h);
		self.mixed += bytes.len() as u64;
	}

	// A kind and size tag after each value, so that fields cannot run into
	// each other.
	fn leaf(&mut self, kind: u8, size: u64, text: impl FnOnce(&mut Vec<u8>)) {
		let s = (size as u32).to_le_bytes();
		self.mix(&[kind, s[0], s[1], s[2], s[3]]);
		if let Some(dump) = self.dump.as_mut() {
			let mut line = self.path.clone();
			line.extend_from_slice(b" = ");
			text(&mut line);
			line.push(b'\n');
			let _ = dump.write_all(&line);
		}
	}
}

// C's %#llx: "0" for 0, else 0x and lowercase hex digits.
fn hex(text: &mut Vec<u8>, value: u64) {
	if value == 0 {
		text.push(b'0');
	} else {
		let _ = write!(text, "{value:#x}");
	}
}

/// Text in the dump: in quotes, with control bytes, bytes from 0x7f, the
/// quote and the backslash as `\xNN`.
fn quoted(out: &mut Vec<u8>, s: &[u8]) {
	out.push(b'"');
	for &ch in s {
		if !(0x20..0x7f).contains(&ch) || ch == b'"' || ch == b'\\' {
			let _ = write!(out, "\\x{ch:02x}");
		} else {
			out.push(ch);
		}
	}
	out.push(b'"');
}

/// glibc's `%.17g`: the value correctly rounded to 17 significant digits,
/// in fixed notation where its decimal exponent is from -4 to 16 and in
/// exponent notation (at least two exponent digits) otherwise, with
/// trailing zeros and a trailing point dropped; "nan" and "inf" with the
/// sign bit's sign.
pub fn g17(out: &mut Vec<u8>, value: f64) {
	if value.is_sign_negative() {
		out.push(b'-');
	}
	if value.is_nan() {
		out.extend_from_slice(b"nan");
		return;
	}
	if value.is_infinite() {
		out.extend_from_slice(b"inf");
		return;
	}
	// Rust's exact formatting rounds the exact binary value half to even,
	// as glibc's printf does in the default rounding mode.
	let text = format!("{:.16e}", value.abs());
	let (mantissa, exponent) = text.split_once('e').unwrap();
	let exponent: i32 = exponent.parse().unwrap();
	let digits: Vec<u8> = mantissa.bytes().filter(u8::is_ascii_digit).collect();
	let mut body = Vec::new();
	if (-4..17).contains(&exponent) {
		if exponent < 0 {
			body.extend_from_slice(b"0.");
			body.extend(std::iter::repeat_n(b'0', (-exponent - 1) as usize));
			body.extend_from_slice(&digits);
		} else {
			let point = exponent as usize + 1;
			body.extend_from_slice(&digits[..point]);
			body.push(b'.');
			body.extend_from_slice(&digits[point..]);
		}
		trim_fraction(&mut body);
	} else {
		body.push(digits[0]);
		body.push(b'.');
		body.extend_from_slice(&digits[1..]);
		trim_fraction(&mut body);
		let _ = write!(
			body,
			"e{}{:02}",
			if exponent < 0 { '-' } else { '+' },
			exponent.abs()
		);
	}
	out.extend_from_slice(&body);
}

fn trim_fraction(body: &mut Vec<u8>) {
	if body.contains(&b'.') {
		while body.last() == Some(&b'0') {
			body.pop();
		}
		if body.last() == Some(&b'.') {
			body.pop();
		}
	}
}

macro_rules! visit_unsigned {
	($($t:ty),*) => {$(
		impl Visit for $t {
			fn visit(&self, h: &mut Hasher<'_>) {
				h.unsigned_leaf(u64::from(*self), size_of::<$t>() as u32);
			}
		}
	)*};
}
visit_unsigned!(u8, u16, u32, u64);

macro_rules! visit_signed {
	($($t:ty),*) => {$(
		impl Visit for $t {
			fn visit(&self, h: &mut Hasher<'_>) {
				h.signed_leaf(i64::from(*self), size_of::<$t>() as u32);
			}
		}
	)*};
}
visit_signed!(i8, i16, i32, i64);

/// The original's bool: one byte, unsigned.
impl Visit for bool {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.unsigned_leaf(u64::from(*self), 1);
	}
}

impl Visit for F32 {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.float_leaf(u64::from(self.stored()), 4, f64::from(self.get()));
	}
}

impl Visit for F64 {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.float_leaf(self.stored(), 8, self.get());
	}
}

/// By the original vtable's address.
impl Visit for Vtable {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.image_word(self.0);
	}
}

impl<const N: usize> Visit for FixedString<N> {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.text_leaf(self.view());
	}
}

impl<V: Visit, const N: usize> Visit for [V; N] {
	fn visit(&self, h: &mut Hasher<'_>) {
		for (i, item) in self.iter().enumerate() {
			h.at(i as i64, item);
		}
	}
}

#[cfg(test)]
mod tests;
