//! What the crate's tests share: an interface that asks nothing of the
//! screens, the platform's files with the install and an overlay, a save
//! loaded and saved headlessly as the rules harness does it
//! (`load`), and a resaved game's bytes as the golden round trip compares
//! them (`save_bytes`).

pub mod headless;
pub mod load;
pub mod rules;
pub mod save_bytes;

pub use headless::Headless;

use std::path::Path;
use std::sync::{Mutex, MutexGuard};

use civ3_io::vfs;

/// The platform's files for a test: the install at `install` as C:\Civ3,
/// the game's current folder its Conquests folder, and with `overlay` the
/// game's writes below it going there. The platform's file system is the
/// process's, so a test holds the guard while it uses the files.
pub fn files(install: &Path, overlay: Option<&Path>) -> MutexGuard<'static, ()> {
	static FILES: Mutex<()> = Mutex::new(());
	let guard = FILES.lock().unwrap_or_else(|e| e.into_inner());
	vfs::init(install.to_path_buf(), vfs::GAME_FOLDER);
	vfs::set_overlay(overlay.map(Path::to_path_buf).unwrap_or_default());
	guard
}

/// The game's name of an OS file path.
pub fn game_path(path: &Path) -> Vec<u8> {
	vfs::game_path(path).expect("test path fits the game's CP1252 and MAX_PATH limits")
}
