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

use std::path::{Path, PathBuf};
use std::sync::{Mutex, MutexGuard};

use civ3_base::hash::{FNV_BASIS, fnv1a64};
use civ3_io::vfs;

use crate::scenario::Scenario;
use crate::state::{Cx, GameState};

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

const SCENARIO_FOLDERS: [&[u8]; 3] = [
	b"Scenarios",
	br"C:\Civ3\civ3PTW\Scenarios",
	br"C:\Civ3\Scenarios",
];

fn is_scenario(path: &Path) -> bool {
	path.extension().is_some_and(|ext| {
		["bic", "bix", "biq"]
			.iter()
			.any(|e| ext.eq_ignore_ascii_case(e))
	}) && path.is_file()
}

/// Players can rename scenarios and move them between editions. Match the
/// installed bytes before decompression so decoder failures still show up.
pub(crate) fn scenario_inputs() -> impl Iterator<Item = (PathBuf, Vec<u8>, u64)> {
	let roots = [
		vfs::INSTALL,
		br"C:\Civ3\civ3PTW",
		vfs::GAME_FOLDER,
		b"Conquests",
	];
	roots
		.into_iter()
		.chain(SCENARIO_FOLDERS)
		.map(|folder| vfs::install_path(folder).unwrap())
		.filter(|dir| dir.is_dir())
		.flat_map(|dir| std::fs::read_dir(dir).unwrap())
		.map(|entry| entry.unwrap().path())
		.filter(|path| is_scenario(path))
		.map(|path| {
			let bytes = std::fs::read(&path).unwrap();
			let digest = fnv1a64(&bytes, FNV_BASIS);
			(path, bytes, digest)
		})
}

#[derive(Clone, Copy, Debug)]
pub enum LegacyRules {
	Civ3,
	Ptw,
}

impl LegacyRules {
	/// The rule cases use the original 4.01 and 11.18 tables. Read a copy
	/// outside the picker folders, which another case can hide in the overlay.
	pub fn preview(self, cx: &mut Cx<'_>) {
		let digest = match self {
			Self::Civ3 => 0xe6eb_9c12_d7ae_e64b,
			Self::Ptw => 0xc99f_f5cf_dac2_3e6e,
		};
		let (_, bytes, _) = scenario_inputs()
			.find(|&(_, _, hash)| hash == digest)
			.unwrap_or_else(|| panic!("missing {self:?} rules fixture {digest:016x}"));
		let scratch = load::Scratch::new("legacy-rules");
		let path = scratch.path().join("rules.biq");
		std::fs::write(&path, bytes).unwrap();
		// The mask load_scenario uses to reload only the rules.
		assert_eq!(
			Scenario::preview(cx, &game_path(&path), &[u32::MAX, 0, 0, 0, 0]),
			0
		);
	}
}

/// Keep campaign art and text available to saves loaded later in the same
/// process. Only scenario files should disappear from the picker.
pub fn isolate_scenario_folder(folder: &[u8]) {
	assert!(vfs::overlay_active());
	for entry in vfs::list(folder)
		.into_iter()
		.filter(|e| is_scenario(&e.path))
	{
		vfs::hide(&[folder, br"\", &entry.name].concat());
	}
	std::fs::create_dir_all(vfs::resolve_write(folder, false).unwrap()).unwrap();
	vfs::written(folder);
}

pub fn isolate_scenario_folders() {
	for folder in SCENARIO_FOLDERS {
		isolate_scenario_folder(folder);
	}
}

/// A preview needs the save's map, but no cities or units.
pub fn write_scenario_map(gs: &mut GameState, path: &[u8], title: &[u8]) {
	gs.scenario.version.title.assign(title);
	assert!(Scenario::write_file(gs, path, [0, 0xf0, 0, 0, 0]));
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
