//! The text reader's fields, the key indexes and the string pool.
//!
//! A field is the text of the line from where the reader is up to a comma
//! or the line's end, copied into the reader's field buffer and trimmed;
//! the reader then goes on after the comma. The string pool is an arena
//! that keeps copies of the label file's lines; `text_buffer` is the game's
//! one. The labels' load and free are the rules'.

use civ3_base::FixedString;
use civ3_base::crt::strings::{same_ignoring_case, starts_ignoring_case};
use civ3_base::raw::load;
use civ3_base::text::cstr;

use crate::arena::{Arena, ArenaAt};
use crate::files::{StringPool, TextIndex, TextReader, string_trim};
use crate::flc::ByteAt;
use crate::graphics::drawing_helpers::{parse_binary, parse_engine_number};
use crate::source_literals::str_txt;
use crate::state::EngineState;

mod source_literals {
	civ3_base::string!(pub str_nil = b"-Nil-");
}

// ------------------------------------------------------------ the reader

impl TextReader {
	/// init(size): the line and field buffers, of `size` bytes each, after
	/// the reader's earlier ones are freed: 0. The original's 4 where the
	/// heap has no room has no counterpart, as a Rust allocation that fails
	/// ends the process. Each holds what fgets reads of a line (0x1ff
	/// bytes) where `size` is smaller: an INI file's reader has buffers of
	/// 0x104, which the original's fgets runs past on a longer line.
	pub fn init(&mut self, size: u32) -> u32 {
		self.release();
		let size = size.max(TextReader::line_max + 1) as usize;
		self.line = Some(vec![0; size]);
		self.field = Some(vec![0; size]);
		0
	}

	/// The reader's release of its file and buffers, which its destructors
	/// call.
	pub fn release(&mut self) -> u32 {
		self.close();
		if self.line.is_some() {
			self.line = None;
		}
		if self.field.is_some() {
			self.field = None;
		}
		0
	}

	/// The destructor: `release`.
	pub fn destruct(&mut self) {
		self.release();
	}

	/// The deleting destructor (slot 0): the reader's release (the reader's
	/// place is its owner's).
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {
		self.destruct();
	}

	/// No file; its line and field buffers made, of `size` bytes (the
	/// global reader's).
	pub fn with_size(size: u32) -> Self {
		let mut reader = TextReader::new();
		reader.init(size);
		reader
	}

	/// read_field(): the line from `next` up to a comma or its end,
	/// trimmed, in the field buffer, which it returns; `next` goes on past
	/// the comma. Only the global reader's fields are read, after the
	/// engine's start-up has read jackal.txt's FILEWIN (which ends the
	/// start-up where it is missing), so `next` is set.
	pub fn read_field(&mut self) -> Option<&[u8]> {
		let next = self.next.expect("the reader has read a line").0 as usize;
		let from = &self.line.as_deref().expect("the reader has a line")[next..];
		let to = self
			.field
			.as_deref_mut()
			.expect("the reader has a field buffer");
		let mut offset = 0;
		let mut character = from[offset];
		while character != 0 && character != b',' {
			to[offset] = character;
			offset += 1;
			character = from[offset];
		}
		to[offset] = 0;
		if from[offset] != 0 {
			offset += 1;
		}
		self.next = Some(ByteAt((next + offset) as u32));
		string_trim(to);
		Some(cstr::view(to))
	}

	/// The labels keep their text as copies in the global string pool:
	/// the next line, copied into `pool`. Past the file's end the copy is of
	/// an empty line, where the original copies through the null line and
	/// faults.
	pub fn read_line_pooled(&mut self, pool: &mut StringPool) -> Option<ArenaAt> {
		let line = self.read_line().unwrap_or_default();
		pool.add(line)
	}

	/// The next field, copied into `pool`.
	pub fn read_field_pooled(&mut self, pool: &mut StringPool) -> Option<ArenaAt> {
		let field = self.read_field().expect("a field");
		pool.add(field)
	}

	/// The next field's number (`parse_engine_number`).
	pub fn read_number(&mut self) -> u32 {
		self.read_field();
		parse_engine_number(self.field.as_deref_mut().expect("a field"))
	}

	/// The next field's binary number.
	pub fn read_bits(&mut self) -> u32 {
		let field = self.read_field().expect("a field");
		parse_binary(field)
	}
}

/// The global reader's `close`.
pub fn text_close(es: &mut EngineState) -> i32 {
	es.text_reader.close()
}

/// The global reader's `read_line_pooled`, into the text buffer.
pub fn text_read_line_pooled(es: &mut EngineState) -> Option<ArenaAt> {
	es.text_reader.read_line_pooled(&mut es.text_buffer)
}

/// The global reader's `read_field`.
pub fn text_read_field(es: &mut EngineState) -> Option<&[u8]> {
	es.text_reader.read_field()
}

/// The global reader's `read_field_pooled`, into the text buffer.
pub fn text_read_field_pooled(es: &mut EngineState) -> Option<ArenaAt> {
	es.text_reader.read_field_pooled(&mut es.text_buffer)
}

pub fn text_read_number(es: &mut EngineState) -> u32 {
	es.text_reader.read_number()
}

pub fn text_read_bits(es: &mut EngineState) -> u32 {
	es.text_reader.read_bits()
}

/// The global reader's static constructor, with buffers of 0x200 bytes,
/// and its destructor at exit.
pub fn text_reader_global_init(es: &mut EngineState) -> i32 {
	text_reader_global_construct(es);
	text_reader_global_register(es)
}

/// The global reader constructed in its place, with buffers of 0x200 bytes.
pub fn text_reader_global_construct(es: &mut EngineState) {
	es.text_reader = TextReader::with_size(0x200);
}

pub fn text_reader_global_register(es: &mut EngineState) -> i32 {
	es.on_exit(text_reader_global_destruct) as i32
}

pub fn text_reader_global_destruct(es: &mut EngineState) {
	es.text_reader.destruct();
}

/// The preferences' static initialization at 0x0060e600 captures the line
/// buffer allocated by the global reader's constructor: `prefs_value` at
/// its start.
pub fn prefs_value_init(es: &mut EngineState) -> Option<ByteAt> {
	let line = es.text_reader.line.as_ref().map(|_| ByteAt(0));
	es.prefs_value = line;
	line
}

/// 0x0060e620: `prefs_value2` at the start of the global reader's field
/// buffer.
pub fn prefs_value2_init(es: &mut EngineState) -> Option<ByteAt> {
	let field = es.text_reader.field.as_ref().map(|_| ByteAt(0));
	es.prefs_value2 = field;
	field
}

// ------------------------------------------------------------ the key indexes

impl TextIndex {
	/// The constructor: its arena's, its name empty, no keys.
	pub fn new() -> Self {
		let mut index = TextIndex {
			vtable: Self::class_vtable,
			name: FixedString::new(),
			count: 0,
			arena: Arena::new(),
		};
		index.count = 0;
		index.name[0] = 0;
		index
	}

	/// The destructor: no keys and no name, then its arena's.
	pub fn destruct(&mut self) {
		self.count = 0;
		self.name[0] = 0;
		self.arena.destruct();
	}

	/// The scalar deleting destructor's destruction (the index's place is
	/// the engine state's).
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {
		self.destruct();
	}

	/// lookup(name, key): the offset that the index has for `key` (its `#`
	/// left off), if it is the index of the file `name` (".txt" added to a
	/// name without a dot), compared without case; -1 otherwise. The index
	/// has keys: its caller looks only in those whose count is not 0.
	pub fn lookup(&self, filename: &[u8], key: &[u8]) -> i32 {
		let mut name = cstr::view(filename).to_vec();
		if !name.contains(&b'.') {
			name.extend_from_slice(str_txt.get());
		}
		if !same_ignoring_case(&name, self.name.view()) {
			return -1;
		}
		let key = cstr::view(key);
		let wanted = key.strip_prefix(b"#").unwrap_or(key);
		// Each entry: the key's offset in the file, then the key and its NUL.
		let buffer = self
			.arena
			.buffer
			.as_deref()
			.expect("an index with keys has its buffer");
		let mut entry = 0;
		let mut left = self.count;
		loop {
			let text = cstr::view(&buffer[entry + 4..]);
			if same_ignoring_case(wanted, text) {
				return load::<i32>(buffer, entry);
			}
			entry += 4 + text.len() + 1;
			left -= 1;
			if left == 0 {
				return -1;
			}
		}
	}
}

/// The offset from the first nonempty index that has the key, or -1. The
/// indexes' storage is zero before their static constructor runs (the
/// campaign record's static constructor reads its labels then), and their
/// destructor leaves each count 0: the original's search finds no index
/// with a count there, as it finds none here.
pub fn text_index_find(es: &mut EngineState, name: &[u8], key: &[u8]) -> i32 {
	if !es.text_indexes_live {
		return -1;
	}
	for index in &es.text_indexes {
		if index.count == 0 {
			continue;
		}
		let offset = index.lookup(name, key);
		if offset >= 0 {
			return offset;
		}
	}
	-1
}

/// The indexes' static constructor and their destructor at exit.
pub fn text_indexes_init(es: &mut EngineState) -> i32 {
	text_indexes_construct(es);
	text_indexes_register(es)
}

/// The four text indexes constructed in their places: the constructor
/// iterator's count, which no caller reads.
pub fn text_indexes_construct(es: &mut EngineState) -> u32 {
	es.text_indexes = std::array::from_fn(|_| TextIndex::new());
	es.text_indexes_live = true;
	TextIndex::count_of
}

pub fn text_indexes_register(es: &mut EngineState) -> i32 {
	es.on_exit(text_indexes_destruct) as i32
}

/// The indexes destroyed, the last first.
pub fn text_indexes_destruct(es: &mut EngineState) {
	es.text_indexes_live = false;
	for index in es.text_indexes.iter_mut().rev() {
		index.destruct();
	}
}

// ------------------------------------------------------------ the string pool

impl StringPool {
	/// The constructor: its arena's, not filled.
	pub fn new() -> Self {
		let mut arena = Arena::new();
		arena.vtable = Self::class_vtable;
		StringPool { arena, filled: 0 }
	}

	/// The scalar deleting destructor's destruction, its arena's (the
	/// pool's place is its owner's).
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {
		self.arena.destruct();
	}

	/// Its buffer freed, not filled.
	pub fn clear(&mut self) -> u32 {
		self.arena.reset();
		self.filled = 0;
		0
	}

	/// 0x0060f5f0 reserves "-Nil-" at the start of each newly reset pool: a
	/// buffer of `size` bytes, filled; false.
	pub fn reset(&mut self, size: u32) -> bool {
		if self.filled != 0 {
			self.clear();
		}
		if self.arena.resize(size) != 0 {
			return true;
		}
		self.add(source_literals::str_nil.get());
		self.filled = 1;
		false
	}

	/// A copy of `text` in its buffer: where it is. None where the arena
	/// gives no block, that is where the pool was never reset, which the
	/// original's copy then writes through null.
	pub fn add(&mut self, text: &[u8]) -> Option<ArenaAt> {
		let text = cstr::view(text);
		let size = text.len() + 1;
		let copy = self.arena.alloc(size as i32)?;
		let buffer = self
			.arena
			.buffer
			.as_mut()
			.expect("a block is of the buffer");
		let at = copy.0 as usize;
		buffer[at..at + text.len()].copy_from_slice(text);
		buffer[at + text.len()] = 0;
		Some(copy)
	}

	/// check_ptr(p): p if it is in the pool's buffer, past its start, the
	/// start for an address up to it (null among them), and null past its
	/// end. With no buffer, its start is null too.
	pub fn check_ptr(&self, text: Option<ArenaAt>) -> Option<ArenaAt> {
		self.arena.buffer.as_ref()?;
		match text {
			None | Some(ArenaAt(0)) => Some(ArenaAt(0)),
			Some(at) if at.0 <= self.arena.size as u32 => Some(at),
			Some(_) => None,
		}
	}

	/// The string at `at` in its buffer, up to its NUL.
	pub fn text(&self, at: ArenaAt) -> &[u8] {
		let buffer = self.arena.buffer.as_deref().unwrap_or_default();
		let rest = buffer.get(at.0 as usize..).unwrap_or_default();
		let end = rest.iter().position(|&b| b == 0).unwrap_or(rest.len());
		&rest[..end]
	}
}

/// The text buffer's static constructor and its destructor at exit.
pub fn text_buffer_init(es: &mut EngineState) -> i32 {
	text_buffer_construct(es);
	text_buffer_register(es)
}

/// The text buffer (`EngineState::text_buffer`) constructed in its place.
pub fn text_buffer_construct(es: &mut EngineState) {
	es.text_buffer = StringPool::new();
	es.text_buffer_live = true;
}

pub fn text_buffer_register(es: &mut EngineState) -> i32 {
	es.on_exit(text_buffer_destruct) as i32
}

pub fn text_buffer_destruct(es: &mut EngineState) {
	es.text_buffer_live = false;
	es.text_buffer.arena.destruct();
}

/// Whether the text buffer holds the labels: its `filled`, and false while
/// the buffer is not constructed. The scenario's static constructor resets
/// its flavours, which ask this, before the start-up constructs the buffer,
/// where the original reads the buffer's zero-filled storage; its exit
/// destructor does after the exit has destroyed the buffer, which the
/// engine's shutdown has cleared (filled 0) before.
pub fn text_buffer_filled(es: &EngineState) -> bool {
	es.text_buffer_live && es.text_buffer.filled != 0
}

/// Match the first keyword prefix in the image table's order (0x0060f6f0):
/// the script keyword at `cursor` in `text`, its index, `cursor` past it
/// and the rest trimmed in place; or -1.
pub fn script_keyword(es: &EngineState, text: &mut [u8], cursor: &mut usize) -> i32 {
	let script = *cursor;
	for (k, word) in es.script_keywords.iter().enumerate() {
		let word = cstr::view(word.get());
		let size = word.len();
		if !starts_ignoring_case(&text[script..], word, size as u32) {
			continue;
		}
		let rest = script + size;
		*cursor = rest;
		string_trim(&mut text[rest..]);
		return k as i32;
	}
	-1
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::arena::ArenaAt;
	use crate::testing::shown;
	use std::fmt::Write as _;

	/// Verifies the string pool and script keyword parsing.
	#[test]
	fn pool_and_keywords_as_the_cpp() {
		let mut es = EngineState::new();
		text_buffer_construct(&mut es);
		let mut o = String::new();
		let pool = &mut es.text_buffer;
		let reset = pool.reset(0x10);
		writeln!(
			o,
			"reset: {reset} filled {} size {} free {}",
			pool.filled, pool.arena.size, pool.arena.free
		)
		.unwrap();
		let a = pool.add(b"hello").unwrap();
		let (start, added) = (
			shown(Some(pool.text(ArenaAt(0)))),
			shown(Some(pool.text(a))),
		);
		writeln!(
			o,
			"add a: {} size {} free {} text {start}|{added}",
			a.0, pool.arena.size, pool.arena.free
		)
		.unwrap();
		let past = ArenaAt(pool.arena.size as u32 + 1);
		writeln!(
			o,
			"check: {:?} {:?} {:?}",
			pool.check_ptr(Some(a)),
			pool.check_ptr(None),
			pool.check_ptr(Some(past))
		)
		.unwrap();
		pool.add(b"a longer string that grows the pool");
		writeln!(
			o,
			"grown: size {} free {}",
			pool.arena.size, pool.arena.free
		)
		.unwrap();
		writeln!(o, "filled: {}", text_buffer_filled(&es)).unwrap();
		let pool = &mut es.text_buffer;
		pool.clear();
		writeln!(
			o,
			"cleared: {} {} {}",
			pool.filled, pool.arena.size, pool.arena.free
		)
		.unwrap();
		for text in [
			&b"xs 320"[..],
			b"caption  WARNING  ",
			b"ys",
			b"textual x",
			b"nothing",
			b"COL 3",
			b"x 5",
			b"Comment hi",
			b"itemindex  2",
		] {
			let mut buffer = [0u8; 64];
			buffer[..text.len()].copy_from_slice(text);
			let mut cursor = 0;
			let k = script_keyword(&es, &mut buffer, &mut cursor);
			writeln!(
				o,
				"keyword {}: {k} at {cursor} [{}]",
				shown(Some(text)),
				shown(Some(cstr::view(&buffer[cursor..])))
			)
			.unwrap();
		}
		assert_eq!(
			o,
			"reset: false filled 1 size 16 free 10\nadd a: 6 size 16 free 4 text -Nil-|hello\n\
			check: Some(ArenaAt(6)) Some(ArenaAt(0)) None\ngrown: size 1040 free 992\nfilled: true\n\
			cleared: 0 0 0\nkeyword xs 320: 0 at 2 [320]\nkeyword caption  WARNING  : 5 at 7 [WARNING]\n\
			keyword ys: 1 at 2 []\nkeyword textual x: 10 at 4 [ual x]\nkeyword nothing: -1 at 0 [nothing]\n\
			keyword COL 3: 4 at 4 [3]\nkeyword x 5: 2 at 2 [5]\nkeyword Comment hi: 21 at 7 [hi]\n\
			keyword itemindex  2: 12 at 9 [2]\n"
				.replace("\\\n", "\n")
		);
	}

	/// Verifies reading the Conquests labels file into the text buffer from
	/// `CIV3_DIR` (skipped if unset), including the remaining pool space after
	/// all 0x362 lines.
	#[test]
	fn the_install_labels_pool_as_the_cpp() {
		let Some(root) = std::env::var_os("CIV3_DIR") else {
			return;
		};
		let _install = crate::testing::install(std::path::Path::new(&root));
		let mut es = EngineState::new();
		text_reader_global_construct(&mut es);
		text_buffer_construct(&mut es);
		assert!(!es.text_buffer.reset(0xc320));
		assert!(!crate::files::text_open(
			&mut es,
			Some(b"Text\\labels.txt"),
			Some(b"labels")
		));
		for _ in 0..0x362 {
			text_read_line_pooled(&mut es).unwrap();
		}
		assert_eq!(es.text_buffer.arena.free, 33339);
		assert_eq!(text_close(&mut es), 0);
		assert!(!crate::files::text_open(
			&mut es,
			Some(b"jackal"),
			Some(b"FILEWIN")
		));
		assert!(crate::files::text_open(
			&mut es,
			Some(b"jackal"),
			Some(b"NO_SUCH_KEY_HERE")
		));
	}

	/// Lines pooled past the file's end are empty.
	#[test]
	fn reads_past_the_end_are_empty() {
		let tree = crate::testing::Tree::new(&[("short.txt", b"#LABELS\r\nfirst\r\nsecond\r\n")]);
		let _install = crate::testing::install(tree.root());
		let mut es = EngineState::new();
		text_reader_global_construct(&mut es);
		text_buffer_construct(&mut es);
		es.text_buffer.reset(0x100);
		assert!(!crate::files::text_open(
			&mut es,
			Some(b"short"),
			Some(b"LABELS")
		));
		let lines: Vec<Vec<u8>> = (0..5)
			.map(|_| {
				let at = text_read_line_pooled(&mut es).unwrap();
				es.text_buffer.text(at).to_vec()
			})
			.collect();
		assert_eq!(lines, [&b"first"[..], b"second", b"", b"", b""]);
		assert_eq!(text_close(&mut es), 0);
	}
}
