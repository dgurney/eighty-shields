use std::fs::File;
use std::ptr;

use crate::config::{self, Config};
use crate::file::{self, Disposition, Error};
use crate::path::{host_bytes, host_path};
use crate::stream::{self, Stream};
use crate::vfs::{self, VFS};
use crate::{cp1252, ini};

use ffi::{Bytes, Entry, FileAttributes, FileOpened, FilePosition, FileSearch, Settings, VfsEntry};

#[cxx::bridge(namespace = "platform::io_bridge")]
pub mod ffi {
	struct Bytes {
		present: bool,
		value: Vec<u8>,
	}

	struct VfsEntry {
		name: Vec<u8>,
		path: Vec<u8>,
	}

	struct FileOpened {
		handle: i32,
		error: u8,
	}

	struct FilePosition {
		offset: i64,
		error: u8,
	}

	struct FileAttributes {
		error: u8,
		directory: bool,
		read_only: bool,
	}

	struct Entry {
		name: Vec<u8>,
		directory: bool,
		read_only: bool,
		size: u64,
		created: i64,
		accessed: i64,
		written: i64,
	}

	struct FileSearch {
		error: u8,
		entries: Vec<Entry>,
	}

	#[derive(Default)]
	struct Settings {
		skip_intro: bool,
		fullscreen: bool,
		high_dpi: bool,
		game_width: i32,
		game_height: i32,
		scale: f64,
		keep_aspect: bool,
		integer_scale: bool,
		backend: u8,
		gpu_driver: Vec<u8>,
		present_mode: u8,
		frames_in_flight: i32,
		allow_uncompared_builds: bool,
		update_rate: i32,
		window_width: i32,
		window_height: i32,
	}

	unsafe extern "C++" {
		include!("io/native.h");
		#[allow(dead_code)]
		fn io_effect(operation: &[u8]);
	}

	extern "Rust" {
		fn cp_to_unicode(byte: u8) -> u32;
		fn cp_from_unicode(ch: u32) -> i16;
		fn cp_to_utf8(bytes: &[u8]) -> String;
		fn cp_from_utf8(bytes: &[u8]) -> Vec<u8>;
		fn cp_upper(byte: u8) -> u8;
		fn cp_lower(byte: u8) -> u8;
		fn cp_lowercase(bytes: &[u8]) -> Vec<u8>;
		fn cp_uppercase(bytes: &mut [u8]);
		unsafe fn cp_copy_bounded(dst: *mut u8, src: *const u8, capacity: u32);

		fn vfs_init(install: &[u8], cwd: &[u8]);
		fn vfs_absolute(guest: &[u8]) -> Vec<u8>;
		fn vfs_to_host(guest: &[u8]) -> Bytes;
		fn vfs_to_install(guest: &[u8]) -> Bytes;
		fn vfs_to_host_write(guest: &[u8], preserve: bool) -> Bytes;
		fn vfs_written(guest: &[u8]);
		fn vfs_remove(guest: &[u8]) -> bool;
		fn vfs_list(guest: &[u8]) -> Vec<VfsEntry>;
		fn vfs_set_overlay(dir: &[u8]);
		fn vfs_overlay_active() -> bool;
		fn vfs_overlay_dir() -> Vec<u8>;
		fn vfs_hide(dir: &[u8]);
		fn vfs_to_guest(host: &[u8]) -> Vec<u8>;
		fn vfs_guest_path(host: &[u8]) -> Bytes;
		fn vfs_cwd() -> Vec<u8>;
		fn vfs_set_cwd(guest: &[u8]) -> bool;
		fn vfs_invalidate(dir: &[u8]);
		fn vfs_move_overlay(dir: &[u8]);
		fn vfs_wildcard_match(pattern: &[u8], name: &[u8]) -> bool;

		fn file_open(name: &[u8], access: u8, disposition: u8) -> FileOpened;
		fn file_close(handle: i32) -> u8;
		fn file_seek(handle: i32, offset: i64, origin: u32) -> FilePosition;
		fn file_size(handle: i32) -> FilePosition;
		fn file_truncate(handle: i32) -> u8;
		fn file_attributes(name: &[u8]) -> FileAttributes;
		fn file_set_current_directory(name: &[u8]) -> bool;
		fn file_remove(name: &[u8]) -> u8;
		fn file_rename(from: &[u8], to: &[u8]) -> u8;
		fn file_make_directory(name: &[u8]) -> u8;
		fn file_find(pattern: &[u8]) -> FileSearch;
		fn file_map(handle: i32, writable: bool, error: &mut u8) -> *mut u8;
		unsafe fn file_unmap(view: *mut u8) -> u8;
		fn file_descriptors() -> Vec<i32>;

		type LegacyFile;
		fn legacy_open(
			name: &[u8],
			access: u8,
			disposition: u8,
			append: bool,
			error: &mut u8,
		) -> Box<LegacyFile>;
		fn legacy_clone(file: &LegacyFile, native: &mut usize) -> u8;
		fn legacy_register(file: Box<LegacyFile>, handle: i32);

		#[namespace = "platform::stream"]
		type Stream;
		fn stream_open(
			name: &[u8],
			access: u8,
			disposition: u8,
			append: bool,
			text: bool,
			error: &mut u8,
		) -> *mut Stream;
		unsafe fn stream_close(stream: *mut Stream) -> bool;
		unsafe fn stream_read(stream: &Stream, out: *mut u8, count: u32) -> u32;
		unsafe fn stream_read_line(stream: &Stream, out: *mut u8, count: u32) -> u32;
		fn stream_write(stream: &Stream, bytes: &[u8]) -> u32;
		fn stream_get(stream: &Stream) -> i32;
		fn stream_unget(stream: &Stream, byte: u8);
		fn stream_put(stream: &Stream, byte: u8) -> bool;
		fn stream_seek(stream: &Stream, offset: i64, origin: i32) -> bool;
		fn stream_tell(stream: &Stream) -> i64;
		fn stream_flush(stream: &Stream) -> bool;
		fn stream_flush_all() -> bool;
		fn stream_size(stream: &Stream) -> i64;
		fn stream_eof(stream: &Stream) -> bool;
		fn stream_clear(stream: &Stream);

		fn ini_get(file: &[u8], section: &[u8], key: &[u8]) -> Bytes;
		fn ini_set(file: &[u8], section: &[u8], key: &[u8], value: &[u8]) -> bool;
		fn ini_answer(section: &[u8], key: &[u8], value: &[u8]);

		fn config_load(path: &[u8], settings: &mut Settings) -> bool;
		fn config_text(settings: Settings) -> Vec<u8>;
		fn config_save_remaster(fullscreen: bool, scale: f64, skip_intro: bool) -> bool;
		fn config_save_window(width: i32, height: i32) -> bool;
		fn config_move_path(from: &[u8], to: &[u8]);
		fn config_game_chooses_display() -> bool;
	}
}

fn cp_to_unicode(byte: u8) -> u32 {
	cp1252::to_unicode(byte) as u32
}
fn cp_from_unicode(ch: u32) -> i16 {
	char::from_u32(ch)
		.and_then(cp1252::from_unicode)
		.map_or(-1, i16::from)
}
fn cp_to_utf8(bytes: &[u8]) -> String {
	cp1252::to_utf8(bytes)
}
fn cp_from_utf8(bytes: &[u8]) -> Vec<u8> {
	cp1252::from_utf8(bytes)
}
fn cp_upper(byte: u8) -> u8 {
	cp1252::upper(byte)
}
fn cp_lower(byte: u8) -> u8 {
	cp1252::lower(byte)
}
fn cp_lowercase(bytes: &[u8]) -> Vec<u8> {
	cp1252::lowercase(bytes)
}
fn cp_uppercase(bytes: &mut [u8]) {
	for byte in bytes {
		*byte = cp1252::upper(*byte);
	}
}

unsafe fn cp_copy_bounded(dst: *mut u8, src: *const u8, capacity: u32) {
	if capacity == 0 {
		return;
	}
	// SAFETY: dst holds capacity bytes and src holds a C string, as supplied
	// by lstrcpynA. Raw reads and writes preserve forward overlap behavior.
	unsafe {
		for i in 0..(capacity as usize - 1) {
			let byte = src.add(i).read();
			dst.add(i).write(byte);
			if byte == 0 {
				return;
			}
		}
		dst.add(capacity as usize - 1).write(0);
	}
}

impl From<Option<Vec<u8>>> for Bytes {
	fn from(value: Option<Vec<u8>>) -> Self {
		Self {
			present: value.is_some(),
			value: value.unwrap_or_default(),
		}
	}
}

fn path_bytes(path: std::path::PathBuf) -> Vec<u8> {
	host_bytes(path.as_os_str()).into_owned()
}

fn vfs_init(install: &[u8], cwd: &[u8]) {
	VFS.lock().unwrap().init(host_path(install), cwd);
}
fn vfs_absolute(guest: &[u8]) -> Vec<u8> {
	vfs::absolute(guest)
}
fn vfs_to_host(guest: &[u8]) -> Bytes {
	vfs::to_host(guest).map(path_bytes).into()
}
fn vfs_to_install(guest: &[u8]) -> Bytes {
	VFS.lock()
		.unwrap()
		.install_path(guest)
		.map(path_bytes)
		.into()
}
fn vfs_to_host_write(guest: &[u8], preserve: bool) -> Bytes {
	VFS.lock()
		.unwrap()
		.write_path(guest, preserve)
		.map(path_bytes)
		.into()
}
fn vfs_written(guest: &[u8]) {
	VFS.lock().unwrap().written(guest);
}
fn vfs_remove(guest: &[u8]) -> bool {
	VFS.lock().unwrap().remove(guest)
}
fn vfs_list(guest: &[u8]) -> Vec<VfsEntry> {
	VFS.lock()
		.unwrap()
		.list(guest)
		.into_iter()
		.map(|e| VfsEntry {
			name: e.name,
			path: path_bytes(e.path),
		})
		.collect()
}
fn vfs_set_overlay(dir: &[u8]) {
	VFS.lock().unwrap().set_overlay(host_path(dir));
}
fn vfs_overlay_active() -> bool {
	VFS.lock().unwrap().overlay_active()
}
fn vfs_overlay_dir() -> Vec<u8> {
	path_bytes(VFS.lock().unwrap().overlay.clone())
}
fn vfs_hide(dir: &[u8]) {
	VFS.lock().unwrap().hide(dir);
}
fn vfs_to_guest(host: &[u8]) -> Vec<u8> {
	VFS.lock().unwrap().to_guest(&host_path(host))
}
fn vfs_guest_path(host: &[u8]) -> Bytes {
	VFS.lock().unwrap().guest_path(&host_path(host)).into()
}
fn vfs_cwd() -> Vec<u8> {
	VFS.lock().unwrap().cwd.clone()
}
fn vfs_set_cwd(guest: &[u8]) -> bool {
	VFS.lock().unwrap().set_cwd(guest)
}
fn vfs_invalidate(dir: &[u8]) {
	VFS.lock().unwrap().invalidate(&host_path(dir));
}
fn vfs_move_overlay(dir: &[u8]) {
	VFS.lock().unwrap().move_overlay(host_path(dir));
}
fn vfs_wildcard_match(pattern: &[u8], name: &[u8]) -> bool {
	vfs::wildcard_match(pattern, name)
}

fn disposition(value: u8) -> Disposition {
	match value {
		1 => Disposition::OpenOrCreate,
		2 => Disposition::CreateEmpty,
		_ => Disposition::OpenExisting,
	}
}

fn file_open(name: &[u8], access: u8, mode: u8) -> FileOpened {
	match file::open(name, access, disposition(mode)) {
		Ok(handle) => FileOpened {
			handle,
			error: Error::None as u8,
		},
		Err(error) => FileOpened {
			handle: -1,
			error: error as u8,
		},
	}
}

fn file_close(handle: i32) -> u8 {
	file::close(handle) as u8
}

impl From<Result<i64, Error>> for FilePosition {
	fn from(value: Result<i64, Error>) -> Self {
		match value {
			Ok(offset) => Self {
				offset,
				error: Error::None as u8,
			},
			Err(error) => Self {
				offset: 0,
				error: error as u8,
			},
		}
	}
}

fn file_seek(handle: i32, offset: i64, origin: u32) -> FilePosition {
	file::seek(handle, offset, origin).into()
}
fn file_size(handle: i32) -> FilePosition {
	file::size(handle).into()
}
fn code(result: Result<(), Error>) -> u8 {
	result.err().unwrap_or(Error::None) as u8
}
fn file_truncate(handle: i32) -> u8 {
	code(file::truncate(handle))
}
fn file_attributes(name: &[u8]) -> FileAttributes {
	match file::attributes(name) {
		Ok(a) => FileAttributes {
			error: Error::None as u8,
			directory: a.directory,
			read_only: a.read_only,
		},
		Err(error) => FileAttributes {
			error: error as u8,
			directory: false,
			read_only: false,
		},
	}
}
fn file_set_current_directory(name: &[u8]) -> bool {
	file::set_current_directory(name)
}
fn file_remove(name: &[u8]) -> u8 {
	code(file::remove(name))
}
fn file_rename(from: &[u8], to: &[u8]) -> u8 {
	code(file::rename(from, to))
}
fn file_make_directory(name: &[u8]) -> u8 {
	code(file::make_directory(name))
}
fn file_find(pattern: &[u8]) -> FileSearch {
	match file::find(pattern) {
		Ok(found) => FileSearch {
			error: Error::None as u8,
			entries: found
				.into_iter()
				.map(|e| Entry {
					name: e.name,
					directory: e.directory,
					read_only: e.read_only,
					size: e.size,
					created: e.created,
					accessed: e.accessed,
					written: e.written,
				})
				.collect(),
		},
		Err(error) => FileSearch {
			error: error as u8,
			entries: Vec::new(),
		},
	}
}

fn pointer<T>(result: Result<*mut T, Error>, error: &mut u8) -> *mut T {
	match result {
		Ok(pointer) => {
			*error = Error::None as u8;
			pointer
		}
		Err(failed) => {
			*error = failed as u8;
			ptr::null_mut()
		}
	}
}

fn file_map(handle: i32, writable: bool, error: &mut u8) -> *mut u8 {
	pointer(file::map(handle, writable), error)
}

unsafe fn file_unmap(view: *mut u8) -> u8 {
	code(file::unmap(view))
}
fn file_descriptors() -> Vec<i32> {
	file::descriptors()
}

pub struct LegacyFile(Option<File>);

fn legacy_open(name: &[u8], access: u8, mode: u8, append: bool, error: &mut u8) -> Box<LegacyFile> {
	let result = file::open_file(name, access, disposition(mode), append);
	*error = result.as_ref().err().copied().unwrap_or(Error::None) as u8;
	Box::new(LegacyFile(result.ok()))
}

fn legacy_clone(file: &LegacyFile, native: &mut usize) -> u8 {
	let cloned = file.0.as_ref().unwrap().try_clone();
	match cloned {
		Ok(file) => {
			#[cfg(unix)]
			{
				use std::os::fd::IntoRawFd;
				*native = file.into_raw_fd() as usize;
			}
			#[cfg(windows)]
			{
				use std::os::windows::io::IntoRawHandle;
				*native = file.into_raw_handle() as usize;
			}
			Error::None as u8
		}
		Err(error) => Error::from(error) as u8,
	}
}

#[allow(clippy::boxed_local)] // CXX transfers ownership of the opaque file.
fn legacy_register(file: Box<LegacyFile>, handle: i32) {
	file::register_legacy(handle, file.0.unwrap());
}

fn stream_open(
	name: &[u8],
	access: u8,
	mode: u8,
	append: bool,
	text: bool,
	error: &mut u8,
) -> *mut Stream {
	pointer(
		Stream::open(name, access, disposition(mode), append, text)
			.map(|stream| Box::into_raw(Box::new(stream))),
		error,
	)
}

unsafe fn stream_close(stream: *mut Stream) -> bool {
	// SAFETY: the C++ owner relinquishes the unique pointer from stream_open.
	unsafe { Box::from_raw(stream).close() }
}

// The guest can pass an uninitialized output buffer. Only copy bytes
// actually read into it, as fread and fgets do.
unsafe fn stream_transfer(stream: &Stream, out: *mut u8, count: u32, line: bool) -> u32 {
	let mut scratch = [0; 4096];
	let mut done = 0;
	while done < count as usize {
		let chunk = scratch.len().min(count as usize - done);
		let bytes = if line {
			stream.read_line(&mut scratch[..chunk])
		} else {
			stream.read(&mut scratch[..chunk])
		};
		// SAFETY: the C++ caller supplies a writable buffer of count bytes.
		unsafe { ptr::copy_nonoverlapping(scratch.as_ptr(), out.add(done), bytes) };
		done += bytes;
		if bytes < chunk || (line && scratch[bytes - 1] == b'\n') {
			break;
		}
	}
	done as u32
}

unsafe fn stream_read(stream: &Stream, out: *mut u8, count: u32) -> u32 {
	unsafe { stream_transfer(stream, out, count, false) }
}

unsafe fn stream_read_line(stream: &Stream, out: *mut u8, count: u32) -> u32 {
	unsafe { stream_transfer(stream, out, count, true) }
}
fn stream_write(stream: &Stream, bytes: &[u8]) -> u32 {
	stream.write(bytes) as u32
}
fn stream_get(stream: &Stream) -> i32 {
	stream.get().map_or(-1, i32::from)
}
fn stream_unget(stream: &Stream, byte: u8) {
	stream.unget(byte);
}
fn stream_put(stream: &Stream, byte: u8) -> bool {
	stream.put(byte)
}
fn stream_seek(stream: &Stream, offset: i64, origin: i32) -> bool {
	stream.seek(offset, origin)
}
fn stream_tell(stream: &Stream) -> i64 {
	stream.tell()
}
fn stream_flush(stream: &Stream) -> bool {
	stream.flush()
}
fn stream_flush_all() -> bool {
	stream::flush_all()
}
fn stream_size(stream: &Stream) -> i64 {
	stream.size()
}
fn stream_eof(stream: &Stream) -> bool {
	stream.eof()
}
fn stream_clear(stream: &Stream) {
	stream.clear();
}

fn ini_get(file: &[u8], section: &[u8], key: &[u8]) -> Bytes {
	ini::get(file, section, key).into()
}
fn ini_set(file: &[u8], section: &[u8], key: &[u8], value: &[u8]) -> bool {
	ini::set(file, section, key, value)
}
fn ini_answer(section: &[u8], key: &[u8], value: &[u8]) {
	ini::answer(section, key, value);
}

impl From<Settings> for Config {
	fn from(s: Settings) -> Self {
		Self {
			skip_intro: s.skip_intro,
			fullscreen: s.fullscreen,
			high_dpi: s.high_dpi,
			game_width: s.game_width,
			game_height: s.game_height,
			scale: s.scale,
			keep_aspect: s.keep_aspect,
			integer_scale: s.integer_scale,
			backend: match s.backend {
				1 => config::Backend::Gpu,
				2 => config::Backend::Renderer,
				_ => config::Backend::Auto,
			},
			gpu_driver: s.gpu_driver,
			present_mode: match s.present_mode {
				1 => config::PresentMode::Vsync,
				2 => config::PresentMode::Mailbox,
				3 => config::PresentMode::Immediate,
				_ => config::PresentMode::Auto,
			},
			frames_in_flight: s.frames_in_flight,
			allow_uncompared_builds: s.allow_uncompared_builds,
			update_rate: s.update_rate,
			window_width: s.window_width,
			window_height: s.window_height,
		}
	}
}

impl From<Config> for Settings {
	fn from(c: Config) -> Self {
		Self {
			skip_intro: c.skip_intro,
			fullscreen: c.fullscreen,
			high_dpi: c.high_dpi,
			game_width: c.game_width,
			game_height: c.game_height,
			scale: c.scale,
			keep_aspect: c.keep_aspect,
			integer_scale: c.integer_scale,
			backend: c.backend as u8,
			gpu_driver: c.gpu_driver,
			present_mode: c.present_mode as u8,
			frames_in_flight: c.frames_in_flight,
			allow_uncompared_builds: c.allow_uncompared_builds,
			update_rate: c.update_rate,
			window_width: c.window_width,
			window_height: c.window_height,
		}
	}
}

fn config_load(path: &[u8], settings: &mut Settings) -> bool {
	let mut config = std::mem::take(settings).into();
	let ok = config::load(host_path(path), &mut config);
	*settings = config.into();
	ok
}
fn config_text(settings: Settings) -> Vec<u8> {
	config::settings_text(&settings.into())
}
fn config_save_remaster(fullscreen: bool, scale: f64, skip_intro: bool) -> bool {
	config::save_remaster_settings(fullscreen, scale, skip_intro)
}
fn config_save_window(width: i32, height: i32) -> bool {
	config::save_window_size(width, height)
}
fn config_move_path(from: &[u8], to: &[u8]) {
	config::move_path(from, to);
}
fn config_game_chooses_display() -> bool {
	config::game_chooses_display()
}
