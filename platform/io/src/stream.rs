//! The C runtime's buffered streams over the game's files. A stream opened
//! in text mode reads and writes as Windows' C runtime does in its text mode:
//! CR LF reads as LF and a CR before any other byte as CR, a Ctrl-Z ends what
//! is read until the next seek, and LF writes as CR LF. A binary stream is
//! the file's bytes.

use std::fs::File;
use std::io::{self, BufRead, BufReader, BufWriter, Read, Seek, SeekFrom, Write};
use std::sync::{Arc, Mutex, Weak};

use crate::file::{self, Descriptor, Disposition, Error, READING, WRITING};

const BLOCK_SIZE: usize = 4096;
const CTRL_Z: u8 = 0x1a;

static WRITERS: Mutex<Vec<Weak<Mutex<State>>>> = Mutex::new(Vec::new());

pub struct Stream {
	state: Arc<Mutex<State>>,
}

struct State {
	// Remove the tracked descriptor before the File releases it to the OS.
	descriptor: Descriptor,
	io: BufferedFile,
	pushed: Vec<u8>,
	eof: bool,
	ctrl_z: bool,
	text: bool,
}

enum BufferedFile {
	Reader(BufReader<File>),
	Writer {
		buffer: BufWriter<Output>,
		append: bool,
		// Update streams don't read ahead except when checking for CRLF.
		lookahead: Option<u8>,
	},
}

struct Output {
	file: File,
	#[cfg(windows)]
	append: bool,
}

impl Write for Output {
	fn write(&mut self, data: &[u8]) -> io::Result<usize> {
		#[cfg(windows)]
		if self.append {
			self.file.seek(SeekFrom::End(0))?;
		}
		self.file.write(data)
	}

	fn flush(&mut self) -> io::Result<()> {
		Ok(())
	}
}

impl Stream {
	// `access` is file::READING, file::WRITING or both; `append` writes at the
	// end whatever the position. A text stream opened for reading and writing
	// loses a Ctrl-Z that ends the file, as Windows' C runtime cuts it off.
	pub fn open(
		name: &[u8],
		access: u8,
		disposition: Disposition,
		append: bool,
		text: bool,
	) -> Result<Self, Error> {
		let stream = Self::open_file(name, access, disposition, append, text)?;
		// The process's exit flushes what the streams have not written yet.
		static FLUSHED_AT_EXIT: std::sync::Once = std::sync::Once::new();
		FLUSHED_AT_EXIT.call_once(|| {
			civ3_core::process::at_exit(|| {
				flush_all();
			});
			civ3_core::process::at_flush(flush_all);
		});
		Ok(stream)
	}

	fn open_file(
		name: &[u8],
		access: u8,
		disposition: Disposition,
		append: bool,
		text: bool,
	) -> Result<Self, Error> {
		let mut file = file::open_file(name, access, disposition, append)?;
		if text && access == READING | WRITING {
			let size = file.metadata()?.len();
			let mut last = [0];
			if size > 0 && file::read_at(&file, &mut last, size - 1)? == 1 && last == [CTRL_Z] {
				crate::effect("file::truncate");
				file.set_len(size - 1)?;
			}
			file.rewind()?;
		}
		Ok(Self::from_file(file, access, append, text))
	}

	fn from_file(file: File, access: u8, append: bool, text: bool) -> Self {
		let descriptor = Descriptor::track(&file);
		let writes = access & WRITING != 0;
		let io = if writes {
			BufferedFile::Writer {
				buffer: BufWriter::with_capacity(
					BLOCK_SIZE,
					Output {
						file,
						#[cfg(windows)]
						append,
					},
				),
				append,
				lookahead: None,
			}
		} else {
			BufferedFile::Reader(BufReader::with_capacity(BLOCK_SIZE, file))
		};
		let state = Arc::new(Mutex::new(State {
			descriptor,
			io,
			pushed: Vec::new(),
			eof: false,
			ctrl_z: false,
			text,
		}));
		if writes {
			WRITERS.lock().unwrap().push(Arc::downgrade(&state));
		}
		Self { state }
	}

	pub fn close(self) -> bool {
		// flush_all holds this lock while it has temporary owners.
		WRITERS
			.lock()
			.unwrap()
			.retain(|weak| weak.as_ptr() != Arc::as_ptr(&self.state));
		let mut state = Arc::into_inner(self.state).unwrap().into_inner().unwrap();
		let flushed = state.flush().is_ok();
		drop(state.descriptor);
		if let BufferedFile::Writer { buffer, .. } = state.io {
			// A failed close discards pending bytes, as fclose does.
			let _ = buffer.into_parts();
		}
		flushed
	}

	pub fn get(&self) -> Option<u8> {
		self.state.lock().unwrap().next()
	}

	pub fn read(&self, out: &mut [u8]) -> usize {
		self.state.lock().unwrap().transfer(out, false)
	}

	pub fn read_line(&self, out: &mut [u8]) -> usize {
		self.state.lock().unwrap().transfer(out, true)
	}

	pub fn unget(&self, byte: u8) {
		let mut state = self.state.lock().unwrap();
		state.pushed.push(byte);
		state.eof = false;
	}

	pub fn put(&self, byte: u8) -> bool {
		self.state.lock().unwrap().put(byte)
	}

	pub fn write(&self, bytes: &[u8]) -> usize {
		crate::effect("stream::write");
		let mut state = self.state.lock().unwrap();
		if state.text {
			bytes.iter().take_while(|&&byte| state.put(byte)).count()
		} else {
			state.write(bytes)
		}
	}

	pub fn seek(&self, offset: i64, origin: i32) -> bool {
		self.state.lock().unwrap().seek(offset, origin).is_ok()
	}

	pub fn tell(&self) -> i64 {
		self.state.lock().unwrap().tell().unwrap_or(-1)
	}

	pub fn flush(&self) -> bool {
		self.state.lock().unwrap().flush().is_ok()
	}

	pub fn size(&self) -> i64 {
		let state = self.state.lock().unwrap();
		let file = match &state.io {
			BufferedFile::Reader(reader) => reader.get_ref(),
			BufferedFile::Writer { buffer, .. } => &buffer.get_ref().file,
		};
		file.metadata().map_or(-1, |m| m.len() as i64)
	}

	pub fn eof(&self) -> bool {
		self.state.lock().unwrap().eof
	}

	pub fn clear(&self) {
		let mut state = self.state.lock().unwrap();
		state.pushed.clear();
		state.ctrl_z = false;
		state.eof = false;
	}
}

// Flushes every stream that writes, as the process's exit does, which closes
// none: false where one failed.
pub fn flush_all() -> bool {
	let writers = WRITERS.lock().unwrap();
	let mut success = true;
	for writer in writers.iter().filter_map(Weak::upgrade) {
		success &= writer.lock().unwrap().flush().is_ok();
	}
	success
}

impl State {
	fn next(&mut self) -> Option<u8> {
		if let Some(byte) = self.pushed.pop() {
			return Some(byte);
		}
		if self.ctrl_z {
			self.eof = true;
			return None;
		}
		let byte = self.byte(false)?;
		match (self.text, byte) {
			(true, CTRL_Z) => {
				self.ctrl_z = true;
				self.eof = true;
				None
			}
			(true, b'\r') if self.byte(true) == Some(b'\n') => self.byte(false),
			_ => Some(byte),
		}
	}

	fn byte(&mut self, peek: bool) -> Option<u8> {
		let result = match &mut self.io {
			BufferedFile::Reader(reader) => {
				let byte = reader.fill_buf().map(|bytes| bytes.first().copied());
				if matches!(byte, Ok(Some(_))) && !peek {
					reader.consume(1);
				}
				byte
			}
			BufferedFile::Writer {
				buffer, lookahead, ..
			} => {
				if let Some(byte) = *lookahead {
					if !peek {
						*lookahead = None;
					}
					return Some(byte);
				}
				buffer.flush().and_then(|()| {
					let mut byte = [0];
					match buffer.get_mut().file.read(&mut byte)? {
						0 => Ok(None),
						_ => {
							if peek {
								*lookahead = Some(byte[0]);
							}
							Ok(Some(byte[0]))
						}
					}
				})
			}
		};
		match result {
			Ok(None) if !peek => {
				self.eof = true;
				None
			}
			Ok(byte) => byte,
			Err(_) => None,
		}
	}

	fn transfer(&mut self, mut out: &mut [u8], line: bool) -> usize {
		let len = out.len();
		while !out.is_empty() {
			if self.pushed.is_empty() && !self.ctrl_z {
				if !self.text && !line {
					match &mut self.io {
						BufferedFile::Reader(reader) => match reader.read(out) {
							Ok(0) => {
								self.eof = true;
								break;
							}
							Ok(n) => {
								out = &mut out[n..];
								continue;
							}
							Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
							Err(_) => break,
						},
						BufferedFile::Writer {
							buffer,
							lookahead: None,
							..
						} => {
							match buffer
								.flush()
								.and_then(|()| buffer.get_mut().file.read(out))
							{
								Ok(0) => {
									self.eof = true;
									break;
								}
								Ok(n) => {
									out = &mut out[n..];
									continue;
								}
								Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
								Err(_) => break,
							}
						}
						_ => {}
					}
				}
				if let BufferedFile::Reader(reader) = &mut self.io
					&& let Ok(bytes) = reader.fill_buf()
				{
					let bytes = &bytes[..out.len().min(bytes.len())];
					let plain = bytes
						.iter()
						.position(|&b| {
							(line && b == b'\n') || (self.text && matches!(b, b'\r' | CTRL_Z))
						})
						.unwrap_or(bytes.len());
					let ends_line = line && bytes.get(plain) == Some(&b'\n');
					let n = plain + usize::from(ends_line);
					out[..n].copy_from_slice(&bytes[..n]);
					reader.consume(n);
					out = &mut out[n..];
					if ends_line || out.is_empty() {
						break;
					}
				}
			}
			let Some(byte) = self.next() else { break };
			out[0] = byte;
			out = &mut out[1..];
			if line && byte == b'\n' {
				break;
			}
		}
		len - out.len()
	}

	fn put(&mut self, byte: u8) -> bool {
		crate::effect("stream::put");
		if self.text && byte == b'\n' && self.write(b"\r") != 1 {
			return false;
		}
		self.write(&[byte]) == 1
	}

	fn write(&mut self, mut data: &[u8]) -> usize {
		let BufferedFile::Writer {
			buffer,
			append,
			lookahead,
		} = &mut self.io
		else {
			return 0;
		};
		if data.is_empty() {
			return 0;
		}
		// An append's logical position includes bytes held in the writer.
		// Before its first write after a seek or read, place it at EOF.
		if *append && buffer.buffer().is_empty() {
			if buffer.get_mut().file.seek(SeekFrom::End(0)).is_err() {
				return 0;
			}
			*lookahead = None;
		} else if lookahead.is_some() {
			if buffer.get_mut().file.seek(SeekFrom::Current(-1)).is_err() {
				return 0;
			}
			*lookahead = None;
		}
		let len = data.len();
		while !data.is_empty() {
			match buffer.write(data) {
				Ok(0) => break,
				Ok(n) => data = &data[n..],
				Err(error) if error.kind() == io::ErrorKind::Interrupted => {}
				Err(_) => break,
			}
		}
		len - data.len()
	}

	fn seek(&mut self, offset: i64, origin: i32) -> io::Result<()> {
		self.eof = false;
		let from = |held: usize| {
			match origin {
				0 => u64::try_from(offset).ok().map(SeekFrom::Start),
				1 => offset
					.checked_sub((self.pushed.len() + held) as i64)
					.map(SeekFrom::Current),
				2 => Some(SeekFrom::End(offset)),
				_ => None,
			}
			.ok_or(io::ErrorKind::InvalidInput)
		};
		match &mut self.io {
			BufferedFile::Reader(reader) => {
				reader.seek(from(0)?)?;
			}
			BufferedFile::Writer {
				buffer, lookahead, ..
			} => {
				buffer.flush()?;
				buffer
					.get_mut()
					.file
					.seek(from(usize::from(lookahead.is_some()))?)?;
				*lookahead = None;
			}
		}
		self.pushed.clear();
		self.ctrl_z = false;
		Ok(())
	}

	fn tell(&mut self) -> io::Result<i64> {
		let position = match &mut self.io {
			BufferedFile::Reader(reader) => reader.stream_position()? as i64,
			BufferedFile::Writer {
				buffer, lookahead, ..
			} => {
				buffer.get_mut().file.stream_position()? as i64 + buffer.buffer().len() as i64
					- i64::from(lookahead.is_some())
			}
		};
		Ok(position - self.pushed.len() as i64)
	}

	fn flush(&mut self) -> io::Result<()> {
		match &mut self.io {
			BufferedFile::Reader(_) => Ok(()),
			BufferedFile::Writer { buffer, .. } => buffer.flush(),
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn text_boundaries_and_raw_positions() {
		let mut file = tempfile::tempfile().unwrap();
		file.write_all(&vec![b'a'; BLOCK_SIZE - 1]).unwrap();
		file.write_all(b"\r\nB\rC\x1aD\r").unwrap();
		file.rewind().unwrap();
		let stream = Stream::from_file(file, READING, false, true);
		let mut line = [0; BLOCK_SIZE];
		assert_eq!(stream.read_line(&mut line), BLOCK_SIZE);
		assert_eq!(line[BLOCK_SIZE - 1], b'\n');
		assert_eq!(stream.tell(), BLOCK_SIZE as i64 + 1);
		stream.unget(b'x');
		stream.unget(b'y');
		assert_eq!(stream.tell(), BLOCK_SIZE as i64 - 1);
		assert_eq!(stream.get(), Some(b'y'));
		assert_eq!(stream.get(), Some(b'x'));
		assert_eq!(stream.read(&mut line), 3);
		assert_eq!(&line[..3], b"B\rC");
		assert!(stream.eof());
		stream.clear();
		assert_eq!(stream.get(), Some(b'D'));
		assert_eq!(stream.get(), Some(b'\r'));
		assert!(!stream.eof());
		assert_eq!(stream.get(), None);
		assert!(stream.eof());
		assert!(stream.seek(-4, 2));
		assert_eq!(stream.get(), Some(b'C'));
		assert_eq!(stream.get(), None);
		assert!(!stream.seek(-10000, 1));
		assert!(!stream.eof());
		assert_eq!(stream.get(), None);
		assert!(stream.close());
	}

	#[test]
	fn update_mode_truncates_the_trailing_ctrl_z_only() {
		let mut file = tempfile::NamedTempFile::new().unwrap();
		file.write_all(b"first\x1asecond\x1a").unwrap();
		let path = file.into_temp_path();
		let game_path = crate::vfs::VFS.lock().unwrap().game_path(&path).unwrap();
		let stream = Stream::open(
			&game_path,
			READING | WRITING,
			Disposition::OpenExisting,
			false,
			true,
		)
		.unwrap();
		assert_eq!(stream.size(), 12);
		assert_eq!(stream.tell(), 0);
		let mut line = [0; 8];
		assert_eq!(stream.read_line(&mut line), 5);
		assert_eq!(&line[..5], b"first");
		assert!(stream.eof());
		assert!(stream.seek(0, 1));
		assert_eq!(stream.read_line(&mut line), 6);
		assert_eq!(&line[..6], b"second");
		assert!(stream.close());
	}

	#[test]
	fn binary_and_text_writes_flush_and_append() {
		let file = tempfile::tempfile().unwrap();
		let stream = Stream::from_file(file, READING | WRITING, true, true);
		assert!(stream.put(b'a'));
		assert_eq!(stream.write(b"\nb"), 2);
		assert_eq!(stream.size(), 0);
		assert_eq!(stream.tell(), 4);
		assert!(flush_all());
		assert_eq!(stream.size(), 4);
		assert!(stream.seek(0, 0));
		assert_eq!(stream.write(b"z"), 1);
		assert_eq!(stream.tell(), 5);
		assert!(stream.seek(0, 0));
		let mut bytes = [0; 8];
		assert_eq!(stream.read(&mut bytes), 4);
		assert_eq!(&bytes[..4], b"a\nbz");
		assert!(stream.close());

		let mut file = tempfile::tempfile().unwrap();
		file.write_all(b"A\r\n\x1aZ").unwrap();
		file.rewind().unwrap();
		let stream = Stream::from_file(file, READING, false, false);
		assert_eq!(stream.get(), Some(b'A'));
		stream.unget(b'B');
		assert!(stream.seek(1, 1));
		assert_eq!(stream.read(&mut bytes[..4]), 4);
		assert_eq!(&bytes[..4], b"\r\n\x1aZ");
		assert!(!stream.eof());
		assert!(stream.close());
	}
}
