//! The C runtime's streams (fopen and the rest) on the platform's streams.
//!
//! The platform's stream (`civ3-io`'s) does the work the game can see:
//! Windows text mode (CR LF to LF and back, Ctrl-Z ending the text) for a
//! mode without `b`, buffering, ungetting and the end-of-file flag. This
//! layer is the runtime's calls on it, with their results as the game reads
//! them. The game only passes a FILE back to these functions and never
//! reads into one, so MSVC 6's FILE layout, buffer counts and handle numbers
//! are not kept.
//!
//! The runtime calls the platform's streams directly: they and the
//! platform's file system are the process's state, not the game's.
//! The formatted reads and writes hold _lock_file's (0x00651194) critical
//! section in the original; here the `&mut CrtFile` they take is exclusive.

use civ3_core::log::fatal;
use civ3_io::file::{Disposition, READING, WRITING};
use civ3_io::stream::{Stream, flush_all};

/// A stream opened through the runtime.
pub struct CrtFile {
	stream: Stream,
}

impl std::fmt::Debug for CrtFile {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		f.write_str("CrtFile")
	}
}

/// What one of the game's modes asks for, as the platform's open takes it:
/// the access, the disposition, append and text. Text mode without a `b`,
/// as the game never changes _fmode.
fn parse_mode(m: &[u8]) -> (u8, Disposition, bool, bool) {
	let text = !m.contains(&b'b');
	let (access, disposition, append) = match m.first() {
		Some(b'w') => (WRITING, Disposition::CreateEmpty, false),
		Some(b'a') => (WRITING, Disposition::OpenOrCreate, true),
		_ => (READING, Disposition::OpenExisting, false),
	};
	let access = if m.contains(&b'+') {
		READING | WRITING
	} else {
		access
	};
	(access, disposition, append, text)
}

/// fopen: the stream, or None.
pub fn fopen(name: &[u8], mode: &[u8]) -> Option<CrtFile> {
	let (access, disposition, append, text) = parse_mode(crate::text::until_nul(mode));
	let stream = Stream::open(
		crate::text::until_nul(name),
		access,
		disposition,
		append,
		text,
	)
	.ok()?;
	Some(CrtFile { stream })
}

/// fclose: 0, or EOF where the flush or the close failed. The FILE ends
/// either way.
pub fn fclose(file: CrtFile) -> i32 {
	if file.stream.close() { 0 } else { -1 }
}

// The bytes of `size * count` elements, the product wrapping at 32 bits.
fn whole(buffer: usize, size: u32, count: u32) -> usize {
	let total = size.wrapping_mul(count) as usize;
	if total > buffer {
		fatal(format_args!(
			"a transfer of {total} bytes with a buffer of {buffer}"
		));
	}
	total
}

/// fread: `count` where all `size * count` bytes are read, else the
/// elements read whole.
pub fn fread(buffer: &mut [u8], size: u32, count: u32, file: &mut CrtFile) -> u32 {
	let total = whole(buffer.len(), size, count);
	if total == 0 {
		return 0;
	}
	let n = file.stream.read(&mut buffer[..total]) as u32;
	if n as usize == total { count } else { n / size }
}

/// fwrite: as fread.
pub fn fwrite(buffer: &[u8], size: u32, count: u32, file: &mut CrtFile) -> u32 {
	let total = whole(buffer.len(), size, count);
	if total == 0 {
		return 0;
	}
	let n = file.stream.write(&buffer[..total]) as u32;
	if n as usize == total { count } else { n / size }
}

/// fseek: 0, or -1 for a position before the start. The end of the file is
/// over whatever the result. The game's origins are SEEK_SET, SEEK_CUR and
/// SEEK_END, constants of its calls.
pub fn fseek(file: &mut CrtFile, offset: i32, origin: i32) -> i32 {
	if file.stream.seek(i64::from(offset), origin) {
		0
	} else {
		-1
	}
}

/// ftell: the position, or -1.
pub fn ftell(file: &mut CrtFile) -> i32 {
	file.stream.tell() as i32
}

/// rewind: to the start, with the end of the file and a failure over.
pub fn rewind(file: &mut CrtFile) {
	file.stream.seek(0, 0);
	file.stream.clear();
}

/// fgets: up to n - 1 bytes, through a LF, which it keeps, and a NUL after
/// them. False (the original's null) where the stream ends or fails before
/// a byte, which leaves the buffer as it was. The game's n are 0x104 and
/// 0x1ff.
pub fn fgets(buffer: &mut [u8], n: i32, file: &mut CrtFile) -> bool {
	let room = (n as u32).wrapping_sub(1) as usize;
	if room >= buffer.len() {
		fatal(format_args!(
			"fgets of {n} bytes into a buffer of {}",
			buffer.len()
		));
	}
	let got = file.stream.read_line(&mut buffer[..room]);
	if got == 0 {
		return false;
	}
	buffer[got] = 0;
	true
}

/// fflush: 0, or EOF where the flush failed. No stream flushes every
/// stream open for writing, and gives EOF where one failed.
pub fn fflush(file: Option<&mut CrtFile>) -> i32 {
	let flushed = match file {
		Some(file) => file.stream.flush(),
		None => flush_all(),
	};
	if flushed { 0 } else { -1 }
}

/// A formatted write's byte: false where the stream fails.
pub fn put_byte(file: &mut CrtFile, byte: u8) -> bool {
	file.stream.put(byte)
}

pub fn put_text(file: &mut CrtFile, text: &[u8]) -> bool {
	text.iter().all(|&byte| put_byte(file, byte))
}

/// feof.
pub fn at_eof(file: &CrtFile) -> bool {
	file.stream.eof()
}

/// _filelength of the stream's file.
pub fn file_length(file: &CrtFile) -> u32 {
	file.stream.size() as u32
}

/// fscanf's source.
impl super::scan::Source for CrtFile {
	fn get(&mut self) -> i32 {
		self.stream.get().map_or(super::scan::END, i32::from)
	}
	fn unget(&mut self, byte: i32) {
		if byte != super::scan::END {
			self.stream.unget(byte as u8);
		}
	}
}

/// A host folder for a test's files, and its guest path. The VFS takes a
/// path outside the install (below Z:\ on Unix) to the host's file system
/// whatever install it has, so the tests need not set up the process's VFS,
/// which tests running on other threads share.
#[cfg(test)]
pub(crate) fn test_folder() -> (tempfile::TempDir, Vec<u8>) {
	let dir = tempfile::tempdir().unwrap();
	let guest = civ3_io::vfs::guest_path(dir.path()).unwrap();
	(dir, guest)
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::crt::scan;

	#[test]
	fn modes() {
		assert!(parse_mode(b"rb") == (READING, Disposition::OpenExisting, false, false));
		assert!(parse_mode(b"w") == (WRITING, Disposition::CreateEmpty, false, true));
		assert!(parse_mode(b"r+") == (READING | WRITING, Disposition::OpenExisting, false, true));
		assert!(parse_mode(b"a+b") == (READING | WRITING, Disposition::OpenOrCreate, true, false));
	}

	#[test]
	fn the_runtimes_results() {
		let (_dir, folder) = test_folder();
		let name = [folder.as_slice(), b"\\streams.bin\0"].concat();
		let mut f = fopen(&name, b"w+b\0").unwrap();
		assert_eq!(fwrite(b"hello\nworld", 1, 11, &mut f), 11);
		assert_eq!(fwrite(b"abcdef", 3, 2, &mut f), 2);
		assert_eq!(fwrite(b"", 0, 9, &mut f), 0);
		assert_eq!(ftell(&mut f), 17);
		assert_eq!(fseek(&mut f, -1, 0), -1);
		rewind(&mut f);
		let mut line = [0xffu8; 0x104];
		assert!(fgets(&mut line, 0x104, &mut f));
		assert_eq!(crate::text::cstr::view(&line), b"hello\n");
		let mut four = [0u8; 8];
		// Two elements of four bytes asked with 11 bytes left: both whole;
		// then with 3 left: none.
		assert_eq!(fread(&mut four, 4, 2, &mut f), 2);
		assert_eq!(&four, b"worldabc");
		assert_eq!(fread(&mut four, 4, 2, &mut f), 0);
		assert!(at_eof(&f));
		assert!(!fgets(&mut line, 0x104, &mut f));
		assert_eq!(file_length(&f), 17);
		assert_eq!(fflush(Some(&mut f)), 0);
		assert_eq!(fflush(None), 0);
		fseek(&mut f, 0, 0);
		let mut n = 0;
		assert!(!scan::decimal(&mut f, &mut n).converted);
		let mut word = Vec::new();
		scan::word(&mut f, |b| word.push(b));
		assert_eq!(word, b"hello");
		assert!(put_text(&mut f, b"!"));
		assert_eq!(fclose(f), 0);
		let missing = [folder.as_slice(), b"\\missing"].concat();
		assert!(fopen(&missing, b"r").is_none());
	}
}
