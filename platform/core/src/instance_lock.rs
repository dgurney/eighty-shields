//! The lock of the game's one instance (the original's named mutex): taken
//! by name, held until released or the process ends. With an overlay the
//! lock is the overlay's, so that tests with overlays of their own run side by
//! side.

use std::io;
use std::path::Path;
use std::sync::Mutex;

use crate::log::{Level, fatal, log};

fn lock_key(name: &str, overlay: &Path) -> String {
	let mut key = String::from("eightyshields-");
	#[cfg(unix)]
	{
		use std::fmt::Write;
		write!(key, "{}-", rustix::process::getuid().as_raw()).unwrap();
	}
	key.extend(
		name.chars()
			.map(|ch| if ch.is_ascii_alphanumeric() { ch } else { '_' }),
	);
	let overlay = overlay.as_os_str().as_encoded_bytes();
	if !overlay.is_empty() {
		use std::fmt::Write;
		let hash = crate::hash::fnv1a64(overlay, crate::hash::FNV_BASIS);
		write!(key, "-{hash:016x}").unwrap();
	}
	key
}

#[cfg(target_os = "linux")]
mod os {
	use super::io;
	use std::os::linux::net::SocketAddrExt;
	use std::os::unix::net::{SocketAddr, UnixDatagram};

	pub(super) type Lock = UnixDatagram;

	pub(super) fn acquire(key: &str) -> (String, io::Result<Lock>) {
		let socket = SocketAddr::from_abstract_name(key)
			.and_then(|address| UnixDatagram::bind_addr(&address));
		(format!("@{key}"), socket)
	}

	pub(super) fn release(lock: Lock) {
		drop(lock);
	}
}

#[cfg(all(unix, not(target_os = "linux")))]
mod os {
	use super::io;
	use std::env;
	use std::fs::{File, OpenOptions, metadata, remove_file};
	use std::os::unix::fs::{MetadataExt, OpenOptionsExt};
	use std::path::{Path, PathBuf};

	use rustix::fs::{FlockOperation, flock};
	use rustix::io::Errno;

	pub(super) struct Lock {
		pub(super) file: File,
		path: PathBuf,
	}

	pub(super) fn acquire(key: &str) -> (String, io::Result<Lock>) {
		let dir = ["XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP", "TEMPDIR"]
			.into_iter()
			.find_map(|key| {
				env::var_os(key)
					.filter(|dir| !dir.is_empty())
					.map(PathBuf::from)
			})
			.unwrap_or_else(env::temp_dir);
		let path = dir.join(format!("{key}.lock"));
		(
			path.display().to_string(),
			lock_file(&path).map(|file| Lock { file, path }),
		)
	}

	fn lock_file(path: &Path) -> io::Result<File> {
		loop {
			let file = OpenOptions::new()
				.read(true)
				.write(true)
				.create(true)
				.truncate(false)
				.mode(0o600)
				.open(path)?;
			match flock(&file, FlockOperation::NonBlockingLockExclusive) {
				Ok(()) => {}
				Err(Errno::WOULDBLOCK) => return Err(io::ErrorKind::AddrInUse.into()),
				Err(error) => return Err(error.into()),
			}
			let held = file.metadata()?;
			match metadata(path) {
				Ok(now) if (now.dev(), now.ino()) == (held.dev(), held.ino()) => return Ok(file),
				Ok(_) => {}
				Err(error) if error.kind() == io::ErrorKind::NotFound => {}
				Err(error) => return Err(error),
			}
			// A prior holder unlinks before unlocking. Retry if we locked a
			// file that has already been removed or replaced at this path.
		}
	}

	pub(super) fn release(Lock { file, path }: Lock) {
		if let Err(error) = remove_file(&path) {
			crate::log::log(
				crate::log::Level::Warn,
				format_args!("cannot delete {}: {error}", path.display()),
			);
		}
		// Drop the descriptor only after unlinking.
		drop(file);
	}
}

#[cfg(windows)]
#[allow(unsafe_code)]
mod os {
	use super::io;
	use std::os::windows::io::{FromRawHandle, OwnedHandle};
	use std::ptr;

	use windows_sys::Win32::Foundation::{ERROR_ALREADY_EXISTS, GetLastError};
	use windows_sys::Win32::System::Threading::CreateMutexW;

	pub(super) type Lock = OwnedHandle;

	pub(super) fn acquire(key: &str) -> (String, io::Result<Lock>) {
		(key.to_string(), hold_name(key))
	}

	fn hold_name(key: &str) -> io::Result<Lock> {
		// The name exists as long as a process has a handle open. The
		// mutex itself is never acquired, so release needs only CloseHandle.
		let name = format!("Local\\{key}")
			.encode_utf16()
			.chain([0])
			.collect::<Vec<_>>();
		// SAFETY: name is NUL-terminated UTF-16 and the default security attributes are allowed.
		let handle = unsafe { CreateMutexW(ptr::null(), 0, name.as_ptr()) };
		// An existing mutex can deny access. Keep the same startup refusal
		// for an inaccessible name as for an already open mutex.
		if handle.is_null() {
			return Err(io::ErrorKind::AddrInUse.into());
		}
		// SAFETY: GetLastError is called immediately after CreateMutexW.
		let error = unsafe { GetLastError() };
		// SAFETY: CreateMutexW returned a valid handle owned by this process.
		let lock = unsafe { OwnedHandle::from_raw_handle(handle) };
		if error == ERROR_ALREADY_EXISTS {
			return Err(io::ErrorKind::AddrInUse.into());
		}
		Ok(lock)
	}

	pub(super) fn release(lock: Lock) {
		drop(lock);
	}
}

struct Held {
	#[cfg(unix)]
	name: String,
	lock: os::Lock,
}

struct State {
	held: Option<Held>,
	exiting: bool,
}

static STATE: Mutex<State> = Mutex::new(State {
	held: None,
	exiting: false,
});

// The lock named `name`, of the overlay at the host path `overlay` (empty
// for none), taken: false where another copy of the game holds it.
pub fn acquire(name: &str, overlay: &Path) -> bool {
	use std::sync::Once;
	static HOOK: Once = Once::new();
	// Exit hooks may take STATE, so register before locking it.
	HOOK.call_once(|| crate::process::at_exit(release_for_exit));
	let mut state = STATE.lock().unwrap();
	if state.exiting {
		return false;
	}
	if state.held.is_some() {
		return true;
	}
	let (target, result) = os::acquire(&lock_key(name, overlay));
	match result {
		Ok(lock) => {
			state.held = Some(Held {
				#[cfg(unix)]
				name: name.to_owned(),
				lock,
			});
			true
		}
		Err(error) if error.kind() == io::ErrorKind::AddrInUse => {
			log(
				Level::Warn,
				format_args!("another running copy of the game holds '{name}' ({target})"),
			);
			false
		}
		Err(error) => fatal(format_args!(
			"cannot acquire instance lock {target}: {error}"
		)),
	}
}

// Does nothing where this copy does not hold it.
pub fn release() {
	if let Some(held) = STATE.lock().unwrap().held.take() {
		os::release(held.lock);
	}
}

// The lock let go at an exit that skips the process's cleanup; it cannot be
// taken again.
pub fn release_for_exit() {
	let mut state = STATE.lock().unwrap();
	state.exiting = true;
	if let Some(held) = state.held.take() {
		os::release(held.lock);
	}
}

// The descriptor of the held lock, or -1 where none is held: a prefix
// snapshot's single-threaded child keeps the parent's lock held and takes its
// own in the child's overlay.
#[cfg(unix)]
pub fn descriptor() -> i32 {
	use std::os::fd::AsRawFd;
	STATE.lock().unwrap().held.as_ref().map_or(-1, |held| {
		#[cfg(target_os = "linux")]
		let fd = &held.lock;
		#[cfg(not(target_os = "linux"))]
		let fd = &held.lock.file;
		fd.as_raw_fd()
	})
}

// The lock taken again in the overlay at `overlay`, without releasing the
// parent's.
#[cfg(unix)]
pub fn move_to_overlay(overlay: &Path) {
	let mut state = STATE.lock().unwrap();
	let Some(Held { name, lock }) = state.held.take() else {
		return;
	};
	// Drop only the inherited descriptor. The parent still holds the open
	// file description, and on file-backed hosts its path must stay linked.
	drop(lock);
	let (target, result) = os::acquire(&lock_key(&name, overlay));
	let lock = result.unwrap_or_else(|error| {
		fatal(format_args!(
			"prefix: cannot acquire instance lock {target}: {error}"
		))
	});
	state.held = Some(Held { name, lock });
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn contends_by_name_and_can_reacquire_after_release() {
		let name = format!("core-test-{}", std::process::id());
		let key = lock_key(&name, Path::new("first-overlay"));
		let separate = lock_key(&name, Path::new("second-overlay"));
		let first = os::acquire(&key).1.unwrap();
		assert_eq!(
			os::acquire(&key).1.err().unwrap().kind(),
			io::ErrorKind::AddrInUse
		);
		os::release(os::acquire(&separate).1.unwrap());
		os::release(first);
		os::release(os::acquire(&key).1.unwrap());
	}
}
