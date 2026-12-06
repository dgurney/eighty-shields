//! The INI file reader (sections and keys), backed by a text reader.
//!
//! The original copies the process's current directory with
//! GetCurrentDirectoryA the first time a file without a folder of its own
//! is read. That is always the game's folder: the game relies on it, the
//! original file browser, the only code that changed it, set it back before
//! anything read a file again, and the hand-written one never changes it.
//! So the copy is of the platform's name for the game's folder, made on the
//! heap as the original's, which the file owns.

use civ3_base::crt::scan;
use civ3_base::crt::streams::{at_eof, rewind};
use civ3_base::crt::strings::read_float;
use civ3_base::text::cstr;
use civ3_base::{F32, Fields, FixedString, Vtable};
use civ3_io::vfs::GAME_FOLDER;

use crate::files::{TextReader, string_trim};
use crate::state::EngineState;

mod source_literals {
	civ3_base::string!(pub str_cini_error = b"CINIError");
}

#[derive(Fields, Debug)]
#[save(none)]
pub struct IniFile {
	pub vtable: Vtable,
	/// 0x004, the file's folder, or null till the path is first asked for
	#[hash(skip)]
	pub folder: Option<Vec<u8>>,
	/// 0x008, the file's name, or null
	#[hash(skip)]
	pub name: Option<Vec<u8>>,
	/// 0x00c, the folder, '\' and the name, as path() made it last
	pub path: FixedString<0x200>,
	/// 0x20c
	pub section: FixedString<0x40>,
	/// 0x24c
	pub reader: TextReader,
}

impl IniFile {
	/// Builds `path` from folder and name (defaulting folder to the game's
	/// folder); returns false if name or section is missing. The folder and
	/// the name come from one path of at most 0x103 characters (the art
	/// loader's resolved name), so the joined path, which the original lets
	/// run one byte into `section`, always fits.
	pub fn build_path(&mut self) -> bool {
		if self.folder.is_none() {
			self.folder = Some(GAME_FOLDER.to_vec());
		}
		let (Some(folder), Some(name)) = (&self.folder, &self.name) else {
			return false;
		};
		if self.section.is_empty() {
			return false;
		}
		self.path.assign(folder);
		if folder.len() + name.len() + 1 > 0x200 {
			return false;
		}
		let mut joined = folder.clone();
		joined.push(b'\\');
		joined.extend_from_slice(name);
		self.path.assign(&joined);
		true
	}

	/// Splits `path` at its last '\' into heap-allocated folder and name
	/// (0x00427590).
	pub fn set_path(&mut self, path: &[u8]) {
		let input = cstr::view(path);
		self.name = None;
		let Some(slash) = input.iter().rposition(|&b| b == b'\\') else {
			self.name = Some(input.to_vec());
			return;
		};
		self.folder = Some(input[..slash].to_vec());
		self.name = Some(input[slash + 1..].to_vec());
	}

	/// The constructor (0x00427a00): its text reader made and given a line
	/// of 0x104, no folder, name, path or section, then its path set.
	pub fn new(path: &[u8]) -> Self {
		let mut file = IniFile {
			vtable: IniFile::class_vtable,
			folder: None,
			name: None,
			path: FixedString::new(),
			section: FixedString::new(),
			reader: TextReader::with_size(0x104),
		};
		file.section[0] = 0;
		file.path[0] = 0;
		file.set_path(path);
		file
	}

	/// The destructor (0x00427a80): its folder and name freed and its
	/// reader's file closed, then the reader's own destructor.
	pub fn destruct(&mut self) {
		self.folder = None;
		self.name = None;
		self.reader.close();
		self.reader.destruct();
	}

	/// 0x004279e0 (the file's place is its owner's)
	pub fn scalar_deleting_destructor(&mut self, flags: u32) {
		self.destruct();
	}

	/// The game's sections are all literals shorter than the 64 characters
	/// the original takes, whose NUL would go into the reader's first byte.
	pub fn set_section(&mut self, name: &[u8]) {
		let name = cstr::view(name);
		if name.len() <= 0x40 {
			self.section.assign(name);
		}
	}

	/// profile_int(section, key, default, path) (0x00427b00): the number
	/// after the key's " = ", as sscanf's " = %d" (0x0068421c) reads it
	/// into a local of the original's frame, or `fallback` where the key is
	/// not found. Where sscanf reads no number the original returns whatever
	/// the stack local held; return `fallback` instead, as for a missing
	/// key.
	pub fn profile_int(
		&mut self,
		es: &mut EngineState,
		section: &[u8],
		key: &[u8],
		fallback: i32,
		path: &[u8],
	) -> i32 {
		let name = cstr::view(key);
		let Some(line) = find_key(es, &mut self.reader, section, name, path) else {
			return fallback;
		};
		let mut text = scan::Text::new(&line[name.len()..]);
		let mut value = fallback;
		scan::white(&mut text);
		if scan::literal(&mut text, b'=') {
			scan::white(&mut text);
			scan::decimal(&mut text, &mut value);
		}
		value
	}

	/// profile_string(section, key, default, buffer, size, path)
	/// (0x00427cf0): the key's line after its first '=' (or nothing where
	/// it has none), trimmed, into `output` (whose size it heeds not: a line
	/// is at most what the reader reads, 0x1fe bytes, and the callers'
	/// buffers are 0x200), and its length; else `fallback` copied there,
	/// and 0.
	pub fn profile_string(
		&mut self,
		es: &mut EngineState,
		section: &[u8],
		key: &[u8],
		fallback: &[u8],
		output: &mut [u8],
		unused_size: u32,
		path: &[u8],
	) -> u32 {
		let name = cstr::view(key);
		let Some(text) = find_key(es, &mut self.reader, section, name, path) else {
			cstr::copy(output, fallback);
			return 0;
		};
		let mut at = name.len();
		while at < text.len() {
			at += 1;
			if text[at - 1] == b'=' {
				break;
			}
		}
		cstr::copy(output, &text[at..]);
		string_trim(output);
		cstr::len(output) as u32
	}

	/// read_int(key, out, default) (0x004276a0): the key's number, in `out`
	/// and true; `default` and false where the file has no such key, or its
	/// number is -1 (profile_int's default). The bool in al, over what eax
	/// held.
	pub fn read_int(
		&mut self,
		es: &mut EngineState,
		key: &[u8],
		output: &mut i32,
		fallback: i32,
	) -> u32 {
		if self.build_path() {
			let (section, path) = (self.section, self.path);
			let value = self.profile_int(es, section.view(), key, -1, path.view());
			*output = value;
			if value != -1 {
				return (value as u32 & !0xff) | 1;
			}
		}
		*output = fallback;
		fallback as u32 & !0xff
	}

	/// read_float(key, out, default) (0x00427700): the key's value read by
	/// atof into `out` (the original's from a copy of the string in its
	/// frame, which nothing reads after), as a float, and true; else
	/// `default`, as the x87 loads and stores it, and false.
	pub fn read_float(
		&mut self,
		es: &mut EngineState,
		key: &[u8],
		output: &mut F32,
		fallback_bits: u32,
	) -> u32 {
		let mut buffer = FixedString::<0x200>::new();
		if read_value(self, es, key, &mut buffer).read {
			*output = F32::new(read_float(buffer.data()) as f32);
			return 1;
		}
		*output = F32::from_stored(fallback_bits);
		0
	}

	/// read_string(key, out, default) (0x004277c0): the key's value in
	/// `out`, and true; else `default` copied there (over "CINIError" where
	/// the file gives that), and false. Its callers all pass a default
	/// (str_none).
	pub fn read_string(
		&mut self,
		es: &mut EngineState,
		key: &[u8],
		output: &mut [u8],
		fallback: &[u8],
	) -> u32 {
		let mut buffer = FixedString::<0x200>::new();
		let value = read_value(self, es, key, &mut buffer);
		if value.read {
			cstr::copy(output, buffer.view());
			return 1;
		}
		if value.error {
			cstr::copy(output, source_literals::str_cini_error.get());
		}
		cstr::copy(output, fallback);
		0
	}
}

// ------------------------------------------------------------------ reading

// The file's reads, over its text reader (at 0x24c): a section's header is
// found as a line that starts with "[section]", and a key, after it, as a
// line that starts with the key, in this section or any later one, as the
// original matches them (strncmp of the header's and the key's lengths). A
// stream at its end is read again from its start once while the header is
// looked for.

fn at_end(reader: &TextReader) -> bool {
	at_eof(reader.stream.as_deref().expect("the INI file is open"))
}

fn rewind_stream(reader: &mut TextReader) {
	rewind(reader.stream.as_deref_mut().expect("the INI file is open"));
}

/// The first matching key's line after the section header, or none.
fn find_key<'a>(
	es: &mut EngineState,
	reader: &'a mut TextReader,
	section: &[u8],
	key: &[u8],
	path: &[u8],
) -> Option<&'a [u8]> {
	reader.open(es, Some(path), None);
	// A file that the resolver found but that does not open (a folder of the
	// INI's name, a file the process cannot read) has none of the keys, so
	// that each read takes its default; the original tests its null
	// stream's end flag and faults.
	if reader.stream.is_none() {
		return None;
	}
	let mut header = vec![b'['];
	header.extend_from_slice(cstr::view(section));
	header.push(b']');
	let mut first = true;
	loop {
		let end = at_end(reader);
		if end && !first {
			return None;
		}
		if end {
			first = false;
		}
		match reader.read_line() {
			None => rewind_stream(reader),
			Some(line) if line.starts_with(&header) => break,
			Some(_) => {}
		}
	}
	loop {
		if at_end(reader) {
			return None;
		}
		if reader.read_line().is_none() {
			rewind_stream(reader);
			continue;
		}
		if reader.current_line().starts_with(key) {
			return Some(reader.current_line());
		}
	}
}

/// The value of a key of the section as a string, where the file has it:
/// profile_string's into `buffer`, and whether it is "CINIError",
/// profile_string's default, which the reads take for none.
struct Value {
	read: bool,
	error: bool,
}

fn read_value(
	file: &mut IniFile,
	es: &mut EngineState,
	key: &[u8],
	buffer: &mut FixedString<0x200>,
) -> Value {
	if !file.build_path() {
		return Value {
			read: false,
			error: false,
		};
	}
	let (section, path) = (file.section, file.path);
	if file.profile_string(
		es,
		section.view(),
		key,
		source_literals::str_cini_error.get(),
		buffer.data_mut(),
		0x200,
		path.view(),
	) == 0
	{
		return Value {
			read: false,
			error: false,
		};
	}
	let error = buffer.view() == source_literals::str_cini_error.get();
	Value {
		read: !error,
		error,
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::testing::{Tree, install, shown};
	use civ3_base::layout::OriginalLayout;
	use std::fmt::Write as _;

	/// Verifies reading INI file keys of each supported type.
	#[test]
	fn reads_keys_as_the_cpp() {
		let ini = b"[Speed]\r\nNormal Speed=225\r\nFast Speed = 150 \r\nNeg=-1\r\nBad=abc\r\n\
			[Animations]\r\nDEFAULT=Unit_Default.flc\r\nEMPTY=\r\nERR=CINIError\r\nNoEquals\r\n\
			SPACED =  a b  \r\n[Timing]\r\nDEFAULT=0.500000\r\nWALK=1e3\r\nRUN=-2.25x\r\n\
			[Later]\r\nSpeedy=9\r\n";
		let tree = Tree::new(&[("test.ini", ini)]);
		let _install = install(tree.root());
		let mut es = EngineState::new();
		let mut o = String::new();
		let mut file = IniFile::new(b"test.ini");
		let hex = |v: u32| {
			if v == 0 {
				"0".to_string()
			} else {
				format!("{v:#x}")
			}
		};
		file.set_section(b"Speed");
		for key in [
			&b"Normal Speed"[..],
			b"Fast Speed",
			b"Neg",
			b"Bad",
			b"Missing",
			b"Speedy",
		] {
			let mut out = 77;
			let read = file.read_int(&mut es, key, &mut out, 5);
			writeln!(o, "int {}: {} {out}", shown(Some(key)), hex(read)).unwrap();
		}
		writeln!(o, "path: {}", shown(Some(file.path.view()))).unwrap();
		file.set_section(b"Timing");
		for key in [&b"DEFAULT"[..], b"WALK", b"RUN", b"Missing"] {
			let mut out = F32::new(0.0);
			let read = file.read_float(&mut es, key, &mut out, 0x3f40_0000);
			writeln!(o, "float {}: {read} {:08x}", shown(Some(key)), out.stored()).unwrap();
		}
		file.set_section(b"Animations");
		for key in [
			&b"DEFAULT"[..],
			b"EMPTY",
			b"ERR",
			b"NoEquals",
			b"SPACED",
			b"Missing",
			b"DEFAULT",
		] {
			let mut out = [0u8; 0x200];
			out[..4].copy_from_slice(b"junk");
			let read = file.read_string(&mut es, key, &mut out, b"none");
			writeln!(
				o,
				"string {}: {read} [{}]",
				shown(Some(key)),
				shown(Some(cstr::view(&out)))
			)
			.unwrap();
		}
		file.set_section(b"Nope");
		let mut out = 0;
		let read = file.read_int(&mut es, b"Normal Speed", &mut out, 9);
		writeln!(o, "int Nope: {} {out}", hex(read)).unwrap();
		let path = file.path;
		let read = file.profile_int(&mut es, b"Speed", b"Fast Speed", 4, path.view());
		writeln!(o, "profile_int: {read}").unwrap();
		let mut buffer = [0u8; 0x200];
		let read = file.profile_string(
			&mut es,
			b"Animations",
			b"SPACED",
			b"dflt",
			&mut buffer,
			0x200,
			path.view(),
		);
		writeln!(
			o,
			"profile_string: {read} [{}]",
			shown(Some(cstr::view(&buffer)))
		)
		.unwrap();
		file.destruct();
		assert_eq!(
			o,
			"int Normal Speed: 0x1 225\nint Fast Speed: 0x1 150\nint Neg: 0 5\nint Bad: 0 5\n\
			int Missing: 0 5\nint Speedy: 0x1 9\npath: C:\\Civ3\\Conquests\\test.ini\n\
			float DEFAULT: 1 3f000000\nfloat WALK: 1 447a0000\nfloat RUN: 1 c0100000\n\
			float Missing: 0 3f400000\nstring DEFAULT: 1 [Unit_Default.flc]\nstring EMPTY: 0 [none]\n\
			string ERR: 0 [none]\nstring NoEquals: 0 [none]\nstring SPACED: 1 [a b]\n\
			string Missing: 0 [none]\nstring DEFAULT: 1 [Unit_Default.flc]\nint Nope: 0 9\n\
			profile_int: 150\nprofile_string: 3 [a b]\n"
		);
	}

	/// A line longer than the reader's 0x104 bytes, which the original's
	/// fgets of 0x1ff runs past its buffer to read, is read whole.
	#[test]
	fn a_long_line_is_read_whole() {
		let mut ini = b"[Long]\r\nK=".to_vec();
		ini.extend_from_slice(&[b'y'; 400]);
		ini.extend_from_slice(b"\r\n");
		let tree = Tree::new(&[("long.ini", &ini)]);
		let _install = install(tree.root());
		let mut es = EngineState::new();
		let mut file = IniFile::new(b"long.ini");
		file.set_section(b"Long");
		let mut out = [0u8; 0x200];
		assert_eq!(file.read_string(&mut es, b"K", &mut out, b"none"), 1);
		assert_eq!(cstr::view(&out), &[b'y'; 400][..]);
		file.destruct();
	}

	#[test]
	fn layout() {
		assert_eq!(civ3_base::original_offset!(IniFile, "path"), 0x00c);
		assert_eq!(civ3_base::original_offset!(IniFile, "section"), 0x20c);
		assert_eq!(civ3_base::original_offset!(IniFile, "reader"), 0x24c);
		assert_eq!(IniFile::LAYOUT.size, 0x24c + 0x21c);
	}

	/// An INI path that the resolver finds but that does not open (here a
	/// folder of the INI's name) reads as a file without the keys.
	#[test]
	fn an_ini_that_does_not_open_has_no_keys() {
		let tree = Tree::new(&[("dir.ini/inside.txt", b"")]);
		let _install = install(tree.root());
		let mut es = EngineState::new();
		let mut file = IniFile::new(b"dir.ini");
		file.set_section(b"Speed");
		let mut out = 0;
		assert_eq!(file.read_int(&mut es, b"Normal Speed", &mut out, 100), 0);
		assert_eq!(out, 100);
		let mut text = [0u8; 0x200];
		assert_eq!(file.read_string(&mut es, b"DEFAULT", &mut text, b"none"), 0);
		assert_eq!(cstr::view(&text), b"none");
		file.destruct();
	}
}
