//! What the crate's tests share: the platform's files, which are the
//! process's, so a test that sets them holds the guard while it uses them.

use std::path::PathBuf;
use std::sync::{Mutex, MutexGuard};

/// The platform's files with `install` as C:\Civ3, `cwd` the game's
/// current folder, and the game's writes going below `overlay` where it
/// is given, while the guard is held.
pub fn files(install: PathBuf, cwd: &[u8], overlay: Option<PathBuf>) -> MutexGuard<'static, ()> {
	static FILES: Mutex<()> = Mutex::new(());
	let guard = FILES.lock().unwrap_or_else(|e| e.into_inner());
	civ3_io::vfs::init(install, cwd);
	civ3_io::vfs::set_overlay(overlay.unwrap_or_default());
	guard
}
