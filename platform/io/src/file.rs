use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::fs::{self, File, Metadata, OpenOptions};
use std::io::{self, ErrorKind, Seek, SeekFrom};
use std::path::Path;
use std::sync::{LazyLock, Mutex};

use civ3_core::log::{Level, fatal, log};

use crate::cp1252;
use crate::vfs::{VFS, Vfs, wildcard_match};

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(u8)]
pub enum Error {
	None,
	NotFound,
	PathNotFound,
	Exists,
	AccessDenied,
	IsDirectory,
	InvalidName,
	DiskFull,
	NegativeSeek,
	TooManyOpen,
	InvalidHandle,
	InvalidParameter,
	Other,
}

impl From<io::Error> for Error {
	fn from(error: io::Error) -> Self {
		if let Some(raw) = error.raw_os_error() {
			#[cfg(unix)]
			{
				use rustix::io::Errno;
				match Errno::from_raw_os_error(raw) {
					Errno::BADF => return Self::InvalidHandle,
					Errno::MFILE | Errno::NFILE => return Self::TooManyOpen,
					_ => {}
				}
			}
			#[cfg(windows)]
			match raw {
				3 | 267 => return Self::PathNotFound, // ERROR_PATH_NOT_FOUND, ERROR_DIRECTORY
				4 => return Self::TooManyOpen,        // ERROR_TOO_MANY_OPEN_FILES
				6 => return Self::InvalidHandle,      // ERROR_INVALID_HANDLE
				131 => return Self::NegativeSeek,     // ERROR_NEGATIVE_SEEK
				_ => {}
			}
		}
		match error.kind() {
			ErrorKind::NotFound => Self::NotFound,
			ErrorKind::NotADirectory => Self::PathNotFound,
			ErrorKind::PermissionDenied | ErrorKind::ReadOnlyFilesystem => Self::AccessDenied,
			ErrorKind::IsADirectory => Self::IsDirectory,
			ErrorKind::AlreadyExists => Self::Exists,
			ErrorKind::StorageFull => Self::DiskFull,
			_ => Self::Other,
		}
	}
}

#[derive(Clone, Copy, PartialEq)]
pub enum Disposition {
	OpenExisting,
	OpenOrCreate,
	CreateEmpty,
}

pub const READING: u8 = 1;
pub const WRITING: u8 = 2;

pub type Handle = i32;

pub struct Descriptor(Handle);

static STREAM_DESCRIPTORS: Mutex<BTreeSet<Handle>> = Mutex::new(BTreeSet::new());

impl Descriptor {
	pub fn track(file: &File) -> Self {
		let desc = handle(file);
		STREAM_DESCRIPTORS.lock().unwrap().insert(desc);
		Self(desc)
	}
}

impl Drop for Descriptor {
	fn drop(&mut self) {
		STREAM_DESCRIPTORS.lock().unwrap().remove(&self.0);
	}
}

#[cfg(unix)]
fn handle(file: &File) -> Handle {
	use std::os::fd::AsRawFd;
	file.as_raw_fd()
}

#[cfg(windows)]
fn handle(_file: &File) -> Handle {
	use std::sync::atomic::{AtomicI32, Ordering};
	// A Win32 HANDLE is pointer-sized. Keep the public int handle opaque.
	static NEXT: AtomicI32 = AtomicI32::new(0);
	NEXT.fetch_add(1, Ordering::Relaxed)
}

struct MappedView {
	data: Vec<u8>,
	handle: Option<Handle>,
	writable: bool,
}

#[derive(Default)]
struct Files {
	open: BTreeMap<Handle, File>,
	views: HashMap<usize, MappedView>,
}

static FILES: LazyLock<Mutex<Files>> = LazyLock::new(|| Mutex::new(Files::default()));

fn valid_name(name: &[u8]) -> bool {
	name.iter()
		.enumerate()
		.all(|(i, &ch)| ch >= 0x20 && !b"<>\"|?*".contains(&ch) && (ch != b':' || i == 1))
}

fn missing(vfs: &mut Vfs, name: &[u8]) -> Error {
	let full = vfs.absolute(name);
	let parent = full.iter().rposition(|&b| b == b'\\').unwrap().max(3);
	if vfs.host_path(&full[..parent]).is_some_and(|p| p.is_dir()) {
		Error::NotFound
	} else {
		Error::PathNotFound
	}
}

fn open_at(host: &Path, access: u8, disposition: Disposition, append: bool) -> io::Result<File> {
	let writes = access & WRITING != 0;
	let reads = access & READING != 0 || !writes;
	let create = disposition != Disposition::OpenExisting;
	let truncate = disposition == Disposition::CreateEmpty;
	let mut options = OpenOptions::new();
	options.read(reads).write(writes);
	#[cfg(unix)]
	{
		use rustix::fs::OFlags;
		use std::os::unix::fs::OpenOptionsExt;
		options.mode(0o644).append(append);
		// POSIX allows O_RDONLY with O_CREAT and O_TRUNC. std's
		// create/truncate setters require write access on all targets.
		let mut flags = OFlags::empty();
		flags.set(OFlags::CREATE, create);
		flags.set(OFlags::TRUNC, truncate);
		options.custom_flags(flags.bits() as i32);
	}
	#[cfg(windows)]
	{
		// Update streams handle append on each physical write. Keeping
		// ordinary write access also lets them truncate a trailing Ctrl-Z.
		let _ = append;
		if writes {
			options.create(create).truncate(truncate);
		} else if truncate || (create && !host.exists()) {
			OpenOptions::new()
				.write(true)
				.create(true)
				.truncate(truncate)
				.open(host)?;
		}
	}
	options.open(host)
}

pub fn open_file(
	name: &[u8],
	access: u8,
	disposition: Disposition,
	append: bool,
) -> Result<File, Error> {
	if !valid_name(name) {
		return Err(Error::InvalidName);
	}
	let mut vfs = VFS.lock().unwrap();
	let mut host = vfs.host_path(name).ok_or(Error::PathNotFound)?;
	let metadata = fs::metadata(&host).ok();
	let modifies = access & WRITING != 0 || disposition != Disposition::OpenExisting;
	if modifies {
		host = vfs
			.write_path(
				name,
				metadata.is_some() && disposition != Disposition::CreateEmpty,
			)
			.ok_or(Error::PathNotFound)?;
	}
	if metadata.as_ref().is_some_and(Metadata::is_dir) {
		return Err(Error::IsDirectory);
	}
	if metadata.is_none() && disposition == Disposition::OpenExisting {
		log(
			Level::Debug,
			format_args!("open({}): not found", String::from_utf8_lossy(name)),
		);
		return Err(missing(&mut vfs, name));
	}
	let file = open_at(&host, access, disposition, append).map_err(|error| {
		log(
			Level::Debug,
			format_args!("open({}): {error}", String::from_utf8_lossy(name)),
		);
		if error.kind() == ErrorKind::NotFound {
			missing(&mut vfs, name)
		} else {
			error.into()
		}
	})?;
	if modifies {
		vfs.written(name);
	}
	Ok(file)
}

pub fn open(name: &[u8], access: u8, disposition: Disposition) -> Result<Handle, Error> {
	let file = open_file(name, access, disposition, false)?;
	let handle = handle(&file);
	log(
		Level::Trace,
		format_args!("open({}) -> fd {handle}", String::from_utf8_lossy(name)),
	);
	FILES.lock().unwrap().open.insert(handle, file);
	Ok(handle)
}

pub fn close(handle: Handle) -> Error {
	let mut files = FILES.lock().unwrap();
	if files.open.remove(&handle).is_none() {
		return Error::InvalidHandle;
	}
	// The OS can reuse a closed descriptor before its view is unmapped.
	for view in files
		.views
		.values_mut()
		.filter(|view| view.handle == Some(handle))
	{
		view.handle = None;
	}
	Error::None
}

fn seek_from(offset: i64, origin: u32) -> Result<SeekFrom, Error> {
	match origin {
		0 if offset < 0 => Err(Error::NegativeSeek),
		0 => Ok(SeekFrom::Start(offset as u64)),
		1 => Ok(SeekFrom::Current(offset)),
		2 => Ok(SeekFrom::End(offset)),
		_ => Err(Error::InvalidParameter),
	}
}

pub fn seek(handle: Handle, offset: i64, origin: u32) -> Result<i64, Error> {
	let from = seek_from(offset, origin)?;
	let files = FILES.lock().unwrap();
	let mut file = files.open.get(&handle).ok_or(Error::InvalidHandle)?;
	file.seek(from).map(|pos| pos as i64).map_err(|error| {
		if error.kind() == ErrorKind::InvalidInput {
			Error::NegativeSeek
		} else {
			error.into()
		}
	})
}

pub fn size(handle: Handle) -> Result<i64, Error> {
	let files = FILES.lock().unwrap();
	let file = files.open.get(&handle).ok_or(Error::InvalidHandle)?;
	Ok(file.metadata()?.len() as i64)
}

pub fn truncate(handle: Handle) -> Result<(), Error> {
	crate::effect(c"file::truncate");
	let files = FILES.lock().unwrap();
	let mut file = files.open.get(&handle).ok_or(Error::InvalidHandle)?;
	let offset = file.stream_position()?;
	Ok(file.set_len(offset)?)
}

#[cfg(unix)]
fn read_only(path: &Path, _: &Metadata) -> bool {
	use rustix::fs::{Access, access};
	access(path, Access::WRITE_OK).is_err()
}

#[cfg(windows)]
fn read_only(_: &Path, metadata: &Metadata) -> bool {
	windows_read_only(metadata.is_dir(), metadata.permissions().readonly())
}

#[cfg(windows)]
fn windows_read_only(directory: bool, read_only: bool) -> bool {
	// The UCRT's _waccess ignores the read-only attribute on directories.
	!directory && read_only
}

pub struct Attributes {
	pub directory: bool,
	pub read_only: bool,
}

pub fn attributes(name: &[u8]) -> Result<Attributes, Error> {
	if !valid_name(name) {
		return Err(Error::InvalidName);
	}
	let mut vfs = VFS.lock().unwrap();
	let host = vfs.host_path(name).ok_or(Error::PathNotFound)?;
	let metadata = fs::metadata(&host).map_err(|_| missing(&mut vfs, name))?;
	Ok(Attributes {
		directory: metadata.is_dir(),
		read_only: read_only(&host, &metadata),
	})
}

pub fn set_current_directory(name: &[u8]) -> bool {
	let mut vfs = VFS.lock().unwrap();
	let full = vfs.absolute(name);
	// MAX_PATH less the trailing separator and NUL.
	full.len() <= 258 && vfs.set_cwd(&full)
}

pub fn remove(name: &[u8]) -> Result<(), Error> {
	crate::effect(c"file::remove");
	if !valid_name(name) {
		return Err(Error::InvalidName);
	}
	let mut vfs = VFS.lock().unwrap();
	if vfs.remove(name) {
		return Ok(());
	}
	let host = vfs.host_path(name).ok_or(Error::PathNotFound)?;
	Err(if host.is_dir() {
		Error::IsDirectory
	} else {
		missing(&mut vfs, name)
	})
}

pub fn rename(from_name: &[u8], to_name: &[u8]) -> Result<(), Error> {
	crate::effect(c"file::rename");
	if !valid_name(from_name) || !valid_name(to_name) {
		return Err(Error::InvalidName);
	}
	let mut vfs = VFS.lock().unwrap();
	let from = vfs.host_path(from_name).ok_or(Error::PathNotFound)?;
	let to = vfs.host_path(to_name).ok_or(Error::PathNotFound)?;
	if !from.exists() {
		return Err(missing(&mut vfs, from_name));
	}
	if to.exists() {
		return Err(Error::Exists);
	}
	if vfs.overlay_active() {
		let target = vfs.write_path(to_name, false).ok_or(Error::PathNotFound)?;
		if !target.parent().is_some_and(Path::is_dir) {
			return Err(missing(&mut vfs, to_name));
		}
		fs::copy(&from, target).map_err(|_| Error::AccessDenied)?;
		vfs.written(to_name);
		if !vfs.remove(from_name) {
			fatal(format_args!(
				"overlay: cannot hide {} after copying it",
				cp1252::to_utf8(from_name)
			));
		}
		return Ok(());
	}
	if let Err(error) = fs::rename(&from, &to) {
		match error.kind() {
			ErrorKind::CrossesDevices => {
				fs::copy(&from, &to).map_err(|_| Error::AccessDenied)?;
				let _ = fs::remove_file(&from);
			}
			ErrorKind::NotFound => return Err(missing(&mut vfs, to_name)),
			_ => return Err(error.into()),
		}
	}
	if let Some(parent) = from.parent() {
		vfs.invalidate(parent);
	}
	vfs.written(to_name);
	Ok(())
}

pub fn make_directory(name: &[u8]) -> Result<(), Error> {
	crate::effect(c"file::make_directory");
	if !valid_name(name) {
		return Err(Error::InvalidName);
	}
	let mut vfs = VFS.lock().unwrap();
	if vfs.host_path(name).is_some_and(|p| p.is_dir()) {
		return Err(Error::Exists);
	}
	let path = vfs.write_path(name, false).ok_or(Error::PathNotFound)?;
	#[cfg(unix)]
	let created = {
		use std::os::unix::fs::DirBuilderExt;
		fs::DirBuilder::new().mode(0o755).create(path)
	};
	#[cfg(windows)]
	let created = fs::create_dir(path);
	created.map_err(|error| {
		if error.kind() == ErrorKind::NotFound {
			missing(&mut vfs, name)
		} else {
			error.into()
		}
	})?;
	vfs.written(name);
	Ok(())
}

pub struct Entry {
	pub name: Vec<u8>,
	pub directory: bool,
	pub read_only: bool,
	pub size: u64,
	pub created: i64,
	pub accessed: i64,
	pub written: i64,
}

fn entry(name: Vec<u8>, path: &Path) -> Option<Entry> {
	let metadata = fs::metadata(path).ok()?;
	#[cfg(unix)]
	let (created, accessed, written) = {
		use std::os::unix::fs::MetadataExt;
		let ns = |sec: i64, fraction: i64| sec * 1_000_000_000 + fraction;
		let created = if cfg!(target_vendor = "apple") {
			use std::time::UNIX_EPOCH;
			metadata
				.created()
				.map_or(0, |time| match time.duration_since(UNIX_EPOCH) {
					Ok(duration) => duration.as_nanos() as i64,
					Err(before) => -(before.duration().as_nanos() as i64),
				})
		} else {
			ns(metadata.ctime(), metadata.ctime_nsec())
		};
		(
			created,
			ns(metadata.atime(), metadata.atime_nsec()),
			ns(metadata.mtime(), metadata.mtime_nsec()),
		)
	};
	#[cfg(windows)]
	let (created, accessed, written) = {
		use std::os::windows::fs::MetadataExt;
		// FILETIME counts 100 ns units since 1601.
		let ns = |ticks: u64| ((ticks as i128 - 116_444_736_000_000_000) * 100) as i64;
		(
			ns(metadata.creation_time()),
			ns(metadata.last_access_time()),
			ns(metadata.last_write_time()),
		)
	};
	Some(Entry {
		name,
		directory: metadata.is_dir(),
		read_only: read_only(path, &metadata),
		size: if metadata.is_dir() { 0 } else { metadata.len() },
		created,
		accessed,
		written,
	})
}

pub fn find(pattern: &[u8]) -> Result<Vec<Entry>, Error> {
	let mut vfs = VFS.lock().unwrap();
	let full = vfs.absolute(pattern);
	let slash = full.iter().rposition(|&b| b == b'\\').unwrap();
	let dir = &full[..slash.max(3)];
	let pat = &full[slash + 1..];
	let host = vfs
		.host_path(dir)
		.filter(|p| p.is_dir())
		.ok_or(Error::PathNotFound)?;
	let mut entries = Vec::new();
	if dir.len() > 3 && pat.iter().any(|b| b"*?".contains(b)) {
		for (dot, path) in [
			(b".".as_slice(), Some(host.as_path())),
			(b"..".as_slice(), host.parent()),
		] {
			if wildcard_match(pat, dot) {
				entries.extend(path.and_then(|path| entry(dot.to_vec(), path)));
			}
		}
	}
	let first_file = entries.len();
	entries.extend(vfs.list(dir).into_iter().filter_map(|e| {
		wildcard_match(pat, &e.name)
			.then(|| entry(e.name, &e.path))
			.flatten()
	}));
	// NTFS compares uppercase Unicode code points in the guest's names.
	let key = |b| cp1252::to_unicode(cp1252::upper(b));
	entries[first_file..].sort_by(|a, b| {
		a.name
			.iter()
			.copied()
			.map(key)
			.cmp(b.name.iter().copied().map(key))
	});
	if entries.is_empty() {
		Err(Error::NotFound)
	} else {
		Ok(entries)
	}
}

#[cfg(windows)]
fn with_position<T>(mut file: &File, io: impl FnOnce() -> io::Result<T>) -> io::Result<T> {
	// Windows FileExt's seek_read and seek_write update the shared cursor.
	// Keep the game handle's cursor unchanged even if the transfer fails.
	let position = file.stream_position()?;
	let result = io();
	file.seek(SeekFrom::Start(position))?;
	result
}

pub fn read_at(file: &File, buf: &mut [u8], offset: u64) -> io::Result<usize> {
	#[cfg(unix)]
	use std::os::unix::fs::FileExt;
	#[cfg(windows)]
	use std::os::windows::fs::FileExt;

	let mut transfer = || {
		let mut done = 0;
		while done < buf.len() {
			let position = offset + done as u64;
			#[cfg(unix)]
			let result = file.read_at(&mut buf[done..], position);
			#[cfg(windows)]
			let result = file.seek_read(&mut buf[done..], position);
			match result {
				Ok(0) => break,
				Ok(n) => done += n,
				Err(error) if error.kind() == ErrorKind::Interrupted => {}
				Err(error) => return Err(error),
			}
		}
		Ok(done)
	};
	#[cfg(unix)]
	return transfer();
	#[cfg(windows)]
	return with_position(file, &mut transfer);
}

fn write_at(file: &File, bytes: &[u8]) -> io::Result<()> {
	#[cfg(unix)]
	{
		use std::os::unix::fs::FileExt;
		file.write_all_at(bytes, 0)
	}
	#[cfg(windows)]
	{
		use std::os::windows::fs::FileExt;
		with_position(file, || {
			let mut offset = 0;
			while offset < bytes.len() {
				match file.seek_write(&bytes[offset..], offset as u64) {
					Ok(0) => return Err(ErrorKind::WriteZero.into()),
					Ok(n) => offset += n,
					Err(error) if error.kind() == ErrorKind::Interrupted => {}
					Err(error) => return Err(error),
				}
			}
			Ok(())
		})
	}
}

pub fn map(handle: Handle, writable: bool) -> Result<*mut u8, Error> {
	let mut files = FILES.lock().unwrap();
	let open = files.open.get(&handle).ok_or(Error::InvalidHandle)?;
	let len = open.metadata()?.len();
	if len == 0 || len > u32::MAX as u64 {
		return Err(Error::Other);
	}
	let mut data = Vec::new();
	data.try_reserve_exact(len as usize)
		.map_err(|_| Error::Other)?;
	data.resize(len as usize, 0);
	read_at(open, &mut data, 0)?;
	let pointer = data.as_mut_ptr();
	// The allocation belongs to its view until unmap. Moving the Vec
	// into the registry leaves the returned pointer stable.
	files.views.insert(
		pointer.addr(),
		MappedView {
			data,
			handle: Some(handle),
			writable,
		},
	);
	Ok(pointer)
}

pub fn unmap(pointer: *mut u8) -> Result<(), Error> {
	let mut files = FILES.lock().unwrap();
	let view = files
		.views
		.remove(&pointer.addr())
		.ok_or(Error::InvalidParameter)?;
	if !view.writable {
		return Ok(());
	}
	crate::effect(c"file::write_at");
	let result = view
		.handle
		.and_then(|handle| files.open.get(&handle))
		.ok_or(Error::InvalidHandle)
		.and_then(|file| write_at(file, &view.data).map_err(Error::from));
	if result.is_err() {
		log(
			Level::Warn,
			format_args!("writing back a view of {} bytes failed", view.data.len()),
		);
	}
	result
}

pub fn descriptors() -> Vec<Handle> {
	let files = FILES.lock().unwrap();
	let streams = STREAM_DESCRIPTORS.lock().unwrap();
	streams
		.iter()
		.chain(files.open.keys())
		.copied()
		.collect::<BTreeSet<_>>()
		.into_iter()
		.collect()
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::io::{Read, Write};

	#[test]
	fn positional_io_preserves_the_shared_cursor() {
		let mut file = tempfile::tempfile().unwrap();
		file.write_all(b"old").unwrap();
		file.seek(SeekFrom::Start(2)).unwrap();

		let mut bytes = [0; 3];
		assert_eq!(read_at(&file, &mut bytes, 0).unwrap(), 3);
		assert_eq!(&bytes, b"old");
		assert_eq!(file.stream_position().unwrap(), 2);

		write_at(&file, b"new").unwrap();
		assert_eq!(file.stream_position().unwrap(), 2);
		file.rewind().unwrap();
		file.read_exact(&mut bytes).unwrap();
		assert_eq!(&bytes, b"new");
	}

	#[cfg(windows)]
	#[test]
	fn read_only_attribute_does_not_make_a_directory_read_only() {
		assert!(!windows_read_only(true, true));
		assert!(windows_read_only(false, true));
		assert!(!windows_read_only(false, false));
	}
}
