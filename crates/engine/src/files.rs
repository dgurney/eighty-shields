//! How the engine finds and reads its files: the search path that a file's
//! name is looked for along, the reader of the `#KEY` sections of the text
//! files, through the C runtime's stream, and the file mapped into memory
//! whole.
//!
//! The reader keeps the original's text handling, which players' mods
//! depend on: a section starts at the line that is `#` and the key once
//! trimmed, compared without case; lines are read with fgets into a buffer
//! of 0x1ff bytes, so that a longer line goes on as the next one, then lose
//! their last newline and the white space at both ends (isspace's: space,
//! tab, LF, VT, FF and CR); and a search goes from where the reader is,
//! round to the start only if the file was open already or the key's
//! offset was known.

use std::collections::HashMap;
use std::fmt;

use civ3_base::crt::streams::{CrtFile, at_eof, fclose, fgets, fopen, fseek, ftell, rewind};
use civ3_base::crt::strings::{is_space, same_ignoring_case, starts_ignoring_case};
use civ3_base::raw::copy_forward;
use civ3_base::text::cstr;
use civ3_base::{Fields, FixedString, Handle, Vtable};
use civ3_io::file::{self, View};

use crate::arena::Arena;
use crate::flc::ByteAt;
use crate::source_literals::STR_TXT;
use crate::state::EngineState;
use crate::text::text_index_find;

mod source_literals {
	pub const STR_HASH: &[u8] = b"#";
	pub const STR_RT: &[u8] = b"rt";
}

/// The text reader, 0x21c bytes: a text file open on a stream, read a line
/// at a time into a buffer of its own. The game has one global reader
/// (`EngineState::text_reader`), which the thunks use, and makes others on
/// the stack.
#[derive(Fields, Debug, Default)]
#[save(none)]
pub struct TextReader {
	pub vtable: Vtable,
	/// 0x004, the file's name as open was given it, ".txt" added
	pub name: FixedString<0x104>,
	/// 0x108, where the search path found it
	pub path: FixedString<0x104>,
	/// 0x20c, where the field reader goes on in the line
	#[hash(skip)]
	pub next: Option<ByteAt>,
	/// 0x210, null while no file is open
	#[hash(skip)]
	pub stream: Option<Box<CrtFile>>,
	/// 0x214, the line read, of the size init gave
	#[hash(skip)]
	pub line: Option<Vec<u8>>,
	/// 0x218, the field reader's copy of a field, as large
	#[hash(skip)]
	pub field: Option<Vec<u8>>,
}

impl TextReader {
	/// What fgets is asked for: a line of up to 0x1fe bytes and its NUL.
	pub const LINE_MAX: u32 = 0x1ff;
}

/// One of the text files' key indexes (`EngineState::text_indexes`, four of
/// them), 0x124 bytes: a file's name and the offsets of its keys, each an
/// offset and the key after it in the arena's buffer. Nothing in the game
/// fills them, so their counts stay 0.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct TextIndex {
	pub vtable: Vtable,
	/// 0x004
	pub name: FixedString<0x104>,
	/// 0x108, the keys
	pub count: i32,
	/// 0x10c, its buffer at 0x114
	#[hash(skip)]
	pub arena: Arena,
}

impl TextIndex {
	pub const SIZE: u32 = 0x124;
	pub const COUNT_OF: u32 = 4;
}

/// Unit animations and Civilopedia entries repeatedly search the same two
/// files. A scenario can supply its own and still use the base game's text.
#[derive(Debug, Default)]
pub struct AssetIndexes {
	files: HashMap<Vec<u8>, SectionOffsets>,
	paths: HashMap<Vec<u8>, bool>,
}

/// During a load or turn the same art and text paths are tested for thousands of
/// units. Cache the file tests alone: the search still writes every
/// candidate into its buffer, including bytes after the final NUL.
pub fn asset_exists(indexes: &mut Option<AssetIndexes>, path: &[u8]) -> bool {
	let Some(indexes) = indexes else {
		return exists(path);
	};
	if let Some(&known) = indexes.paths.get(path) {
		return known;
	}
	let found = exists(path);
	indexes.paths.insert(path.to_vec(), found);
	found
}

#[derive(Debug, Default)]
struct SectionOffsets {
	keys: HashMap<Vec<u8>, Vec<i32>>,
	last_line: i32,
}

// Both the index and the search must see the same line breaks, including
// long lines split by fgets and the untrimmed last line at EOF.
fn read_section_line(stream: &mut CrtFile, line: &mut [u8]) -> bool {
	if !fgets(line, TextReader::LINE_MAX as i32, stream) {
		return false;
	}
	if !at_eof(stream) {
		string_strip_newline(line);
		string_trim(line);
	}
	true
}

impl SectionOffsets {
	fn build(stream: &mut CrtFile) -> Option<Self> {
		rewind(stream);
		let mut index = Self::default();
		let mut line = [0; TextReader::LINE_MAX as usize];
		while !at_eof(stream) {
			let offset = ftell(stream);
			if !read_section_line(stream, &mut line) {
				break;
			}
			index.last_line = offset;
			if line[0] == b'#' {
				let key = cstr::view(&line).to_ascii_lowercase();
				index.keys.entry(key).or_default().push(offset);
			}
		}
		// A read error must not turn the rest of the file into cached misses.
		at_eof(stream).then_some(index)
	}
}

impl AssetIndexes {
	/// Seek to the first match from the cursor, wrapping for duplicate
	/// keys. On a miss let the reader process the last line to leave its
	/// buffer and EOF flag as a full scan would.
	fn seek(&mut self, stream: &mut CrtFile, path: &[u8], key: &[u8]) -> bool {
		let name = path.rsplit(|&b| b == b'\\' || b == b'/').next().unwrap();
		if !name.eq_ignore_ascii_case(b"PediaIcons.txt")
			&& !name.eq_ignore_ascii_case(b"Civilopedia.txt")
		{
			return false;
		}
		let pos = if at_eof(stream) { 0 } else { ftell(stream) };
		let index = if let Some(index) = self.files.get(path) {
			index
		} else {
			let Some(index) = SectionOffsets::build(stream) else {
				fseek(stream, pos, 0);
				return false;
			};
			self.files.entry(path.to_vec()).or_insert(index)
		};
		// Just past a final newline, the first failed fgets compares the
		// reader's existing line before it rewinds.
		if pos > index.last_line {
			fseek(stream, pos, 0);
			return false;
		}
		let offset = match index.keys.get(&key.to_ascii_lowercase()) {
			Some(offsets) => offsets
				.iter()
				.copied()
				.find(|&at| at >= pos)
				.unwrap_or(offsets[0]),
			None => index.last_line,
		};
		fseek(stream, offset, 0) == 0
	}
}

/// The string pool, an arena that keeps copies of strings, 0x1c bytes; the
/// game's one is `EngineState::text_buffer`, which holds the labels. A copy
/// is named by its offset in the arena's buffer.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct StringPool {
	/// The arena base: 0x00, a string pool extends the arena.
	#[hash(skip)]
	pub arena: Arena,
	/// 0x18, 1 once reset has given it a buffer
	pub filled: u32,
}

/// The engine's mapped file (0x0062ae90), 0x14 bytes: a file mapped into
/// memory whole, read-only. Its methods are the platform's files': open
/// maps read-only, create a zero-filled writable view flushed on close.
#[derive(Fields, Debug, Default)]
#[save(none)]
pub struct MappedFile {
	pub vtable: Vtable,
	/// 0x04, the file's bytes, or null
	#[hash(skip)]
	pub view: Option<MappedView>,
	/// 0x08, the file's, INVALID_HANDLE_VALUE (-1) while none is open
	pub handle: u32,
	/// 0x10, size at open. The original also keeps a file mapping handle at
	/// 0x0c (CreateFileMappingA in 0x0062aee0). The platform owns the view.
	#[layout(offset = 0x10)]
	pub file_size: u32,
}
pub type MappedFileRef = Handle<MappedFile>;

/// A mapped file's view (the original's `uint8_t* view`): the platform's
/// copy of the file's bytes, written back on close where it was made
/// writable.
pub struct MappedView(pub View);
civ3_base::pointer_layout!(MappedView);

impl fmt::Debug for MappedView {
	fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
		write!(f, "MappedView({} bytes)", self.0.bytes().len())
	}
}

/// INVALID_HANDLE_VALUE: no file is open.
const INVALID_HANDLE: u32 = 0xffff_ffff;

impl MappedFile {
	/// open(path, sequential): non-zero for a file read from start to end,
	/// FILE_FLAG_SEQUENTIAL_SCAN, rather than FILE_FLAG_RANDOM_ACCESS, a hint
	/// that the platform has no use for.
	pub const SEQUENTIAL: u32 = 1;
	pub const SIZE: u32 = 0x14;

	/// The constructor: no view, no handle.
	pub fn new() -> Self {
		Self {
			vtable: Self::CLASS_VTABLE,
			view: None,
			handle: INVALID_HANDLE,
			file_size: 0,
		}
	}

	/// The destructor: `close`.
	pub fn destruct(&mut self) {
		self.close();
	}

	/// Destroyed and taken out of the engine state's mapped files (its
	/// deleting destructor, slot 0).
	pub fn delete(es: &mut EngineState, file: MappedFileRef) {
		es.mapped_files[file].destruct();
		es.mapped_files.remove(file);
	}

	/// open(path): what it had closed, the file found along the
	/// search path (`search_paths`, the engine state's), or `path` itself,
	/// opened and mapped: its view, or none.
	pub fn open(&mut self, search_paths: &mut [u8; 0x400], path: &[u8]) -> Option<&mut [u8]> {
		self.close();
		let found = find(search_paths, path, exists).then(|| cstr::view(&search_paths[BUFFER..]));
		let handle = file::open(
			found.unwrap_or(path),
			file::READING,
			file::Disposition::OpenExisting,
		)
		.ok()?;
		self.handle = handle as u32;
		let Ok(view) = file::map_view(handle, false) else {
			self.close();
			return None;
		};
		// The original asks GetFileSize: -1 where it fails.
		self.file_size = file::size(handle).map_or(0xffff_ffff, |size| size as u32);
		Some(self.view.insert(MappedView(view)).0.bytes_mut())
	}

	/// create(path, size): the file made, `size` bytes long, and
	/// mapped for writing, its view zeroed. The size is kept before the file
	/// is made.
	pub fn create(&mut self, path: &[u8], size: u32) -> Option<&mut [u8]> {
		self.close();
		self.file_size = size;
		let handle = file::open(
			path,
			file::READING | file::WRITING,
			file::Disposition::CreateEmpty,
		)
		.ok()?;
		self.handle = handle as u32;
		// The original sets the end of the file at the size, whether that
		// works or not, and maps what the file then holds. SetFilePointer's
		// offset without its high dword is signed.
		if file::seek(handle, i64::from(size as i32), file::FROM_START).is_err() {
			self.close();
			return None;
		}
		let _ = file::truncate(handle);
		if file::seek(handle, 0, file::FROM_START).is_err() {
			self.close();
			return None;
		}
		let Ok(view) = file::map_view(handle, true) else {
			self.close();
			return None;
		};
		let bytes = self.view.insert(MappedView(view)).0.bytes_mut();
		bytes[..size as usize].fill(0);
		Some(bytes)
	}

	/// The view unmapped (and written back, if it was made by create), and
	/// the file closed.
	pub fn close(&mut self) {
		if let Some(MappedView(view)) = self.view.take() {
			let _ = file::unmap_view(view);
		}
		if self.handle == INVALID_HANDLE {
			return;
		}
		file::close(self.handle as file::Handle);
		self.handle = INVALID_HANDLE;
	}
}

impl Drop for MappedFile {
	fn drop(&mut self) {
		// A zero-filled frame has no view and a zero handle it does not own.
		if self.view.is_some() {
			self.close();
		}
	}
}

impl TextReader {
	/// The reader's constructor: no file, its name empty.
	pub fn new() -> Self {
		Self {
			vtable: Self::CLASS_VTABLE,
			..Self::default()
		}
	}

	/// The first failed read yields an empty line. Once EOF is already set
	/// the result is none. Neither case advances the field cursor. A reader
	/// whose file did not open reads as one at its end, where the original
	/// tests the end flag of its null stream and faults.
	pub fn read_line(&mut self) -> Option<&[u8]> {
		let line = self.line.as_deref_mut().expect("the reader has a line");
		let Some(stream) = self.stream.as_deref_mut() else {
			line[0] = 0;
			return None;
		};
		if at_eof(stream) {
			line[0] = 0;
			return None;
		}
		if !fgets(line, TextReader::LINE_MAX as i32, stream) {
			line[0] = 0;
			return Some(&line[..0]);
		}
		string_strip_newline(line);
		string_trim(line);
		self.next = Some(ByteAt(0));
		Some(cstr::view(line))
	}

	/// The line its buffer holds, as the last read left it.
	pub fn current_line(&self) -> &[u8] {
		cstr::view(self.line.as_deref().expect("the reader has a line"))
	}

	/// Its file closed: fclose's result, or 0 for none.
	pub fn close(&mut self) -> i32 {
		let Some(stream) = self.stream.take() else {
			return 0;
		};
		fclose(*stream)
	}

	/// Reuse a reader whose name matches the requested prefix. An already
	/// open file or a known index offset permits one rewind. The last line
	/// at EOF is compared as read, before any trimming. False where the
	/// `#key` line is found (or no key is asked for), true where the file
	/// or the key is not.
	pub fn open(&mut self, es: &mut EngineState, name: Option<&[u8]>, key: Option<&[u8]>) -> bool {
		let mut key_buffer = FixedString::<0x50>::new();
		let other_name = name.is_some_and(|name| {
			let name = cstr::view(name);
			!starts_ignoring_case(name, self.name.view(), name.len() as u32)
		});
		let mut may_rewind = !other_name && self.stream.is_some();
		if !may_rewind {
			if let Some(name) = name.filter(|_| other_name) {
				self.name.assign(name);
				if !self.name.view().contains(&b'.') {
					self.name.append(STR_TXT);
				}
				self.close();
			}
			let own_name = self.name;
			self.stream =
				search_path_fopen(es, own_name.view(), source_literals::STR_RT).map(Box::new);
			if self.stream.is_none() {
				return true;
			}
			// Where it was found, cut to `path`: the original's strcpy of a
			// folder and a name of over 0x103 characters together runs on
			// over the reader's pointers, but Windows opens no file by a path
			// that long, so only the rewrite's platform reaches it.
			self.path
				.assign_truncated(cstr::view(&es.search_paths[BUFFER..]));
		}
		let Some(key) = key else {
			return false;
		};

		key_buffer.assign(source_literals::STR_HASH);
		key_buffer.append(key);
		let own_name = self.name;
		let offset = text_index_find(es, own_name.view(), key);
		let stream = self
			.stream
			.as_deref_mut()
			.expect("the reader's file is open");
		if offset >= 0 {
			fseek(stream, offset, 0);
			may_rewind = true;
		} else if let Some(indexes) = &mut es.asset_indexes
			&& indexes.seek(stream, self.path.view(), key_buffer.view())
		{
			may_rewind = false;
		}
		let line = self.line.as_deref_mut().expect("the reader has a line");
		loop {
			if at_eof(stream) {
				if !may_rewind {
					return true;
				}
				may_rewind = false;
				rewind(stream);
			}
			if !read_section_line(stream, line) && !at_eof(stream) {
				self.close();
				return true;
			}
			if same_ignoring_case(key_buffer.view(), cstr::view(line)) {
				break;
			}
		}
		self.next = Some(ByteAt(0));
		false
	}
}

// ------------------------------------------------------------ the search path

// The search path's four strings, 0x100 bytes apart in one run of memory as
// the original keeps them (`EngineState::search_paths`): a string too long
// for its 0x100 bytes runs on into the next, where the original's inlined
// strcat writes it and its strlen and fopen read it back. They are the last
// folder tried, the scenario's folder, a name tried in a folder, and the
// game's folder.
const LAST: usize = 0x000;
const FOLDER: usize = 0x100;
const BUFFER: usize = 0x200;
const BASE: usize = 0x300;
const STRINGS_END: usize = 0x400;

/// Text that a search string is made of: one of the search strings, by
/// where it starts, or text of elsewhere.
#[derive(Clone, Copy)]
enum SearchText<'a> {
	Inside(usize),
	Outside(&'a [u8]),
}

/// strcat as the compiler inlines it, onto the string at `to` in the search
/// strings: the source's length, then the copy, forwards, of it and its NUL,
/// which run on through the strings after `to`'s. Past the last the
/// original writes on into memory at 0x00ccc8f0 that nothing reads; the
/// rewrite stops at their end and answers false, as it does where the
/// source already runs to it. A path that long is over 0x100 bytes from the
/// base folder's start and 0x200 from the buffer's, past the 259 characters
/// Windows' file calls take, so the original's lookup along it finds
/// nothing either.
fn search_append(strings: &mut [u8; 0x400], to: usize, text: SearchText<'_>) -> bool {
	let (length, ended) = match text {
		SearchText::Outside(text) => (cstr::len(text), true),
		SearchText::Inside(at) => {
			let length = cstr::len(&strings[at..]);
			(length, at + length < STRINGS_END)
		}
	};
	let n = length + usize::from(ended);
	let at = to + cstr::len(&strings[to..]);
	let room = STRINGS_END - at;
	let copied = n.min(room);
	match text {
		SearchText::Outside(text) => {
			let mut source = cstr::view(text).to_vec();
			source.push(0);
			strings[at..at + copied].copy_from_slice(&source[..copied]);
		}
		SearchText::Inside(from) => copy_forward(&mut strings[..], at, from, copied as u32),
	}
	ended && n <= room
}

/// FindFirstFileA's wildcards never occur in the names searched here.
fn exists(path: &[u8]) -> bool {
	file::attributes(path).is_ok()
}

/// Drive-qualified and Unix-root names are tried on their own. Other names are
/// looked for in the scenario folder, the base folder and the last folder, in
/// order: whether the buffer string holds one that exists.
fn find(strings: &mut [u8; 0x400], name: &[u8], mut exists: impl FnMut(&[u8]) -> bool) -> bool {
	let filename = cstr::view(name);
	if filename.get(1) == Some(&b':') || filename.first() == Some(&b'/') {
		strings[BUFFER] = 0;
		let fits = search_append(strings, BUFFER, SearchText::Outside(filename));
		return fits && exists(cstr::view(&strings[BUFFER..]));
	}
	let mut found_in = |strings: &mut [u8; 0x400], directory: SearchText<'_>| {
		strings[BUFFER] = 0;
		let fits = search_append(strings, BUFFER, directory);
		let name_fits = search_append(strings, BUFFER, SearchText::Outside(filename));
		fits && name_fits && exists(cstr::view(&strings[BUFFER..]))
	};
	if strings[FOLDER] != 0 && found_in(strings, SearchText::Inside(FOLDER)) {
		return true;
	}
	if found_in(strings, SearchText::Inside(BASE)) {
		return true;
	}
	strings[LAST] != 0 && found_in(strings, SearchText::Inside(LAST))
}

/// The scenario's folder of the search path: `folder`, on the game's
/// folder where it is relative; none for no folder.
pub fn search_path_set_folder(es: &mut EngineState, folder: Option<&[u8]>) {
	let strings = &mut *es.search_paths;
	strings[FOLDER] = 0;
	let Some(folder) = folder else {
		return;
	};
	let source = cstr::view(folder);
	if !source.contains(&b':') && !matches!(source.first(), Some(b'\\' | b'/')) {
		search_append(strings, FOLDER, SearchText::Inside(BASE));
	}
	search_append(strings, FOLDER, SearchText::Outside(source));
}

/// The path of `name` on the search path, in the search's buffer, or none.
/// The original answers its buffer at once where it is given the buffer
/// itself, which a borrowed name cannot be.
pub fn search_path_find<'a>(es: &'a mut EngineState, name: &[u8]) -> Option<&'a [u8]> {
	find(&mut es.search_paths, name, |path| {
		asset_exists(&mut es.asset_indexes, path)
	})
	.then(|| cstr::view(&es.search_paths[BUFFER..]))
}

/// 0x006340b0 jumps to fopen with the resolved path in its own argument
/// slot.
pub fn search_path_fopen(es: &mut EngineState, name: &[u8], mode: &[u8]) -> Option<CrtFile> {
	match search_path_find(es, name) {
		Some(found) => fopen(found, mode),
		None => fopen(name, mode),
	}
}

/// The global reader's `open`.
pub fn text_open(es: &mut EngineState, name: Option<&[u8]>, key: Option<&[u8]>) -> bool {
	let mut reader = std::mem::take(&mut es.text_reader);
	let result = reader.open(es, name, key);
	es.text_reader = reader;
	result
}

/// The global reader's `read_line`.
pub fn text_read_line(es: &mut EngineState) -> Option<&[u8]> {
	es.text_reader.read_line()
}

// ------------------------------------------------------------ strings

/// The last LF, and anything after it, cut off; the original returns where
/// it was, or null.
pub fn string_strip_newline(text: &mut [u8]) {
	if let Some(newline) = cstr::view(text).iter().rposition(|&b| b == b'\n') {
		text[newline] = 0;
	}
}

/// 0x00601d80 walks backwards over trailing spaces (isspace's: space, tab,
/// LF, VT, FF and CR): 0.
pub fn string_trim_end(text: &mut [u8]) {
	let mut end = cstr::len(text);
	while end != 0 && is_space(i32::from(text[end - 1])) {
		end -= 1;
		text[end] = 0;
	}
}

/// The leading white space taken off, the rest copied to the start: how
/// much was taken. MSVC copies forward one byte at a time, including for
/// overlapping strings; the original returns where its copy's source ended,
/// or null where there was none, which no caller reads.
pub fn string_trim_start(text: &mut [u8]) -> usize {
	let mut first = 0;
	while is_space(i32::from(text.get(first).copied().unwrap_or(0))) {
		first += 1;
	}
	if first != 0 {
		let n = cstr::len(&text[first..]) + 1;
		copy_forward(text, 0, first, n as u32);
	}
	first
}

/// `text` trimmed at both ends, its rest copied to its start: as
/// `string_trim_start`.
pub fn string_trim(text: &mut [u8]) -> usize {
	string_trim_end(text);
	string_trim_start(text)
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::testing::{Tree, install, shown};
	use crate::text::text_fields::{text_close, text_read_field, text_reader_global_construct};
	use std::fmt::Write as _;

	#[test]
	fn indexed_sections_match_scans_at_duplicates_and_eof() {
		let mut icons = b"  #Key \t\r\nfirst\r\n#KEY\nsecond\n".to_vec();
		icons.extend([b'x'; TextReader::LINE_MAX as usize - 1]);
		icons.extend_from_slice(b"#SPLIT\r\nvalue\r\n#END\r\n");
		let tree = Tree::new(&[
			("Text/PediaIcons.txt", &icons),
			(
				"Text/Civilopedia.txt",
				b"#Key\nbase\n#FINAL \x1a\n#hidden\n",
			),
		]);
		let _install = install(tree.root());
		let mut scan = EngineState::new();
		let mut indexed = EngineState::new();
		text_reader_global_construct(&mut scan);
		text_reader_global_construct(&mut indexed);
		indexed.asset_indexes = Some(AssetIndexes::default());
		for (file, keys) in [
			(
				"text\\pediaicons",
				"key Key KEY split missing key end end missing",
			),
			("Text\\Civilopedia.txt", "key hidden final key missing"),
		] {
			for key in keys.split_whitespace() {
				let check = |es: &mut EngineState| {
					let missing = text_open(es, Some(file.as_bytes()), Some(key.as_bytes()));
					let reader = &mut es.text_reader;
					let stream = reader.stream.as_deref_mut().unwrap();
					let pos = ftell(stream);
					let eof = at_eof(stream);
					let line = reader.current_line().to_vec();
					let value = if key == "end" {
						None
					} else {
						reader.read_line().map(<[u8]>::to_vec)
					};
					(missing, pos, eof, line, value)
				};
				assert_eq!(check(&mut indexed), check(&mut scan), "{file} {key}");
			}
		}
		assert_eq!(indexed.asset_indexes.unwrap().files.len(), 2);
	}

	#[test]
	fn pedia_indexes_use_the_resolved_scenario_path() {
		let tree = Tree::new(&[
			("Text/Civilopedia.txt", b"#KEY\nbase\n"),
			(
				"Scenarios/X/Text/Civilopedia.txt",
				b"#OTHER\nscenario\n#KEY\noverride\n",
			),
			("Text/Labels.txt", b"#KEY\nlabel\n"),
		]);
		let _install = install(tree.root());
		let mut es = EngineState::new();
		es.asset_indexes = Some(AssetIndexes::default());
		let mut reader = TextReader::with_size(0x200);
		for (folder, expected) in [
			(None, "base"),
			(Some(b"Scenarios\\X\\".as_slice()), "override"),
			(None, "base"),
		] {
			search_path_set_folder(&mut es, folder);
			assert!(!reader.open(&mut es, Some(b"Text\\Civilopedia.txt"), Some(b"KEY")));
			assert_eq!(reader.read_line(), Some(expected.as_bytes()));
			reader.close();
		}
		assert!(!reader.open(&mut es, Some(b"Text\\Labels.txt"), Some(b"KEY")));
		assert_eq!(es.asset_indexes.unwrap().files.len(), 2);
	}

	#[test]
	fn dropping_mapped_files_closes_and_flushes_them() {
		let tree = Tree::new(&[("read.bin", b"read")]);
		let _install = install(tree.root());
		let mut es = EngineState::new();
		let id = es.mapped_files.insert(MappedFile::new());
		let mapped = &mut es.mapped_files[id];
		assert_eq!(
			mapped.open(&mut es.search_paths, b"read.bin").unwrap(),
			b"read"
		);
		let handle = mapped.handle as file::Handle;
		assert_eq!(file::size(handle), Ok(4));
		drop(es);
		assert_eq!(file::size(handle), Err(file::Error::InvalidHandle));

		let mut mapped = MappedFile::new();
		mapped
			.create(b"made.bin", 4)
			.unwrap()
			.copy_from_slice(b"made");
		let handle = mapped.handle as file::Handle;
		drop(mapped);
		assert_eq!(
			std::fs::read(tree.root().join("Conquests/made.bin")).unwrap(),
			b"made"
		);
		assert_eq!(file::size(handle), Err(file::Error::InvalidHandle));
	}

	/// Verifies text file sections, fields, and ends line by line.
	#[test]
	fn text_reader_reads_sections_and_fields() {
		let long = [[b'x'; 49].as_slice(); 12].join(&b","[..]);
		let mut t1 = b"; comment\r\n#ALPHA\r\n  first line  ,  field two ,3,\r\n\tsecond\t\r\n#beta\r\n0x1F, 101, -7 , abc\r\n".to_vec();
		t1.extend_from_slice(&long);
		t1.extend_from_slice(b"\r\n#GAMMA  \r\nafter gamma\r\n   \r\nlast line without newline");
		let tree = Tree::new(&[
			("t1.txt", &t1),
			("t2.txt", b"#ONE\nline1\n#TWO\nline2 \x1a hidden\n#THREE\n"),
			("Scenarios/X/t3.txt", b"#K\r\nin scenario\r\n"),
		]);
		let _install = install(tree.root());
		let mut es = EngineState::new();
		text_reader_global_construct(&mut es);
		let mut output = String::new();
		macro_rules! open {
			($what:expr, $name:expr, $key:expr) => {{
				let found = u8::from(text_open(&mut es, Some($name), Some($key)));
				writeln!(output, "open {}: {found}", $what).unwrap();
			}};
		}
		macro_rules! line {
			() => {{
				let line = shown(text_read_line(&mut es));
				writeln!(output, "line: {line}").unwrap();
			}};
		}
		macro_rules! field {
			() => {{
				let field = shown(text_read_field(&mut es));
				writeln!(output, "field: {field}").unwrap();
			}};
		}
		open!("t1 ALPHA", b"t1", b"ALPHA");
		let (name, path) = (es.text_reader.name, es.text_reader.path);
		writeln!(
			output,
			"name: {} path: {}",
			shown(Some(name.view())),
			shown(Some(path.view()))
		)
		.unwrap();
		line!();
		for _ in 0..5 {
			field!();
		}
		line!();
		line!();
		open!("t1 BETA", b"t1", b"BETA");
		line!();
		for _ in 0..4 {
			field!();
		}
		for _ in 0..3 {
			line!();
		}
		open!("t1 GAMMA", b"t1", b"GAMMA");
		for _ in 0..6 {
			line!();
		}
		open!("t1 ALPHA again", b"t1.txt", b"alpha");
		line!();
		open!("t1 MISSING", b"t1", b"MISSING");
		open!("t2 TWO", b"t2", b"TWO");
		line!();
		line!();
		open!("t2 ONE", b"t2", b"ONE");
		line!();
		open!("t2 THREE", b"t2", b"THREE");
		open!("nofile X", b"nofile", b"X");
		search_path_set_folder(&mut es, Some(b"Scenarios\\X\\"));
		for (what, name) in [
			("t3", &b"t3.txt"[..]),
			("t1", b"t1.txt"),
			("C:", b"C:\\Civ3\\Conquests\\t2.txt"),
		] {
			let found = shown(search_path_find(&mut es, name));
			writeln!(output, "find {what}: {found}").unwrap();
		}
		open!("t3 K", b"t3", b"K");
		writeln!(output, "path: {}", shown(Some(es.text_reader.path.view()))).unwrap();
		line!();
		search_path_set_folder(&mut es, None);
		let found = shown(search_path_find(&mut es, b"t3.txt"));
		writeln!(output, "find t3 again: {found}").unwrap();
		writeln!(output, "close: {}", text_close(&mut es)).unwrap();

		let mut file = MappedFile::new();
		let first = file.open(&mut es.search_paths, b"t2.txt").map(|v| v[0]);
		writeln!(
			output,
			"mapped: {:?} size {}",
			first.map(char::from),
			file.file_size
		)
		.unwrap();
		file.close();
		writeln!(output, "closed: {}", file.handle == 0xffff_ffff).unwrap();
		writeln!(
			output,
			"missing: {}",
			file.open(&mut es.search_paths, b"nothing.bin").is_none()
		)
		.unwrap();
		let made = file.create(b"made.bin", 16).map(|view| view[3] = 7);
		writeln!(
			output,
			"created: {} size {}",
			made.is_some(),
			file.file_size
		)
		.unwrap();
		file.close();
		let byte = file.open(&mut es.search_paths, b"made.bin").map(|v| v[3]);
		writeln!(output, "reopened: size {} byte3 {byte:?}", file.file_size).unwrap();
		file.close();

		let long_line = String::from_utf8(long.clone()).unwrap();
		let expected = format!(
			"open t1 ALPHA: 0\nname: t1.txt path: t1.txt\nline: first line  ,  field two ,3,\n\
			field: first line\nfield: field two\nfield: 3\nfield: \nfield: \nline: second\n\
			line: #beta\nopen t1 BETA: 0\nline: 0x1F, 101, -7 , abc\nfield: 0x1F\nfield: 101\n\
			field: -7\nfield: abc\nline: {}\nline: {}\nline: #GAMMA\nopen t1 GAMMA: 0\n\
			line: after gamma\nline: \nline: last line without newline\nline: <null>\n\
			line: <null>\nline: <null>\nopen t1 ALPHA again: 0\nline: first line  ,  field two ,3,\n\
			open t1 MISSING: 1\nopen t2 TWO: 0\nline: line2\nline: <null>\nopen t2 ONE: 0\n\
			line: line1\nopen t2 THREE: 1\nopen nofile X: 1\nfind t3: Scenarios\\X\\t3.txt\n\
			find t1: t1.txt\nfind C:: C:\\Civ3\\Conquests\\t2.txt\nopen t3 K: 0\n\
			path: Scenarios\\X\\t3.txt\nline: in scenario\nfind t3 again: <null>\nclose: 0\n\
			mapped: Some('#') size 38\nclosed: true\nmissing: true\ncreated: true size 16\n\
			reopened: size 16 byte3 Some(7)\n",
			&long_line[..0x1fe],
			&long_line[0x1fe..],
		);
		assert_eq!(output, expected);
	}
}
