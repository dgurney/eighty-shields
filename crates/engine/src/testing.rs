//! What the engine's tests share: the install that the platform's file
//! system presents, which one test at a time sets.

use std::path::Path;
use std::sync::{Mutex, MutexGuard};

static INSTALL: Mutex<()> = Mutex::new(());

/// The platform's file system presenting `root` as the install, with the
/// game's folder current, while the guard is held.
pub fn install(root: &Path) -> MutexGuard<'static, ()> {
	let guard = INSTALL
		.lock()
		.unwrap_or_else(|poisoned| poisoned.into_inner());
	civ3_io::vfs::init(root.to_path_buf(), civ3_io::vfs::GAME_FOLDER);
	guard
}

/// A test install in a folder of its own, which its drop removes: its
/// game's folder's files, by their paths below it.
pub struct Tree(std::path::PathBuf);

impl Tree {
	pub fn new(files: &[(&str, &[u8])]) -> Self {
		use std::sync::atomic::{AtomicU32, Ordering};
		static NEXT: AtomicU32 = AtomicU32::new(0);
		let root = std::env::temp_dir().join(format!(
			"civ3-engine-test-{}-{}",
			std::process::id(),
			NEXT.fetch_add(1, Ordering::Relaxed)
		));
		for (path, bytes) in files {
			let path = root.join("Conquests").join(path);
			std::fs::create_dir_all(path.parent().unwrap()).unwrap();
			std::fs::write(path, bytes).unwrap();
		}
		std::fs::create_dir_all(root.join("Conquests")).unwrap();
		Tree(root)
	}

	pub fn root(&self) -> &Path {
		&self.0
	}
}

impl Drop for Tree {
	fn drop(&mut self) {
		let _ = std::fs::remove_dir_all(&self.0);
	}
}

/// Optional text as the comparisons print it.
pub fn shown(text: Option<&[u8]>) -> String {
	text.map_or("<null>".into(), |text| {
		String::from_utf8_lossy(text).into_owned()
	})
}
