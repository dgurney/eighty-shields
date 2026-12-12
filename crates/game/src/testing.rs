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

/// The recorded scenario lists use the stock installation's row order.
pub fn hide_optional_scenarios() {
	vfs::hide(br"Scenarios\Austria.biq");
}

/// The game's name of an OS file path.
pub fn game_path(path: &Path) -> Vec<u8> {
	vfs::game_path(path).expect("test path fits the game's CP1252 and MAX_PATH limits")
}

/// Compare text fixtures one row at a time so even a large save reports only
/// the first changed, missing, or unexpected row. Git may check out CRLF.
#[track_caller]
pub fn assert_expected(name: &str, actual: &str, expected: &str) {
	assert_lines(name, actual.lines(), expected.lines());
}

#[track_caller]
pub fn assert_lines(
	name: &str,
	actual: impl IntoIterator<Item = impl AsRef<str>>,
	expected: impl IntoIterator<Item = impl AsRef<str>>,
) {
	let mut actual = actual.into_iter();
	let mut expected = expected.into_iter();
	for line in 1.. {
		match (actual.next(), expected.next()) {
			(None, None) => break,
			(Some(got), Some(want)) => {
				assert_eq!(got.as_ref(), want.as_ref(), "{name}, line {line}")
			}
			(None, Some(want)) => panic!("{name}, line {line}: missing {:?}", want.as_ref()),
			(Some(got), None) => panic!("{name}, line {line}: unexpected {:?}", got.as_ref()),
		}
	}
}

/// A reproducible stream for generating input records, independent of the
/// game's own RNG. Each group starts at a fixed seed so running it alone
/// exercises the same inputs.
#[cfg(test)]
pub(crate) struct Lcg {
	state: u32,
	pub draws: usize,
}

#[cfg(test)]
impl Lcg {
	pub fn new(seed: u32) -> Self {
		Self {
			state: seed,
			draws: 0,
		}
	}

	pub fn next(&mut self) -> u32 {
		self.draws += 1;
		self.state = self.state.wrapping_mul(1_103_515_245).wrapping_add(12345);
		self.state >> 8
	}

	pub fn below(&mut self, n: i32) -> i32 {
		(self.next() % n as u32) as i32
	}
}
