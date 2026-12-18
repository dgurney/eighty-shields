//! Game paths and real OS paths. The install is presented to the game as
//! C:\Civ3 (short, ASCII, and dot-free so paths fit the game's fixed buffers
//! and stay portable across machines); files outside the install use native
//! host paths. Lookups ignore case, as Windows does. Game paths are code page
//! 1252, OS paths the host's own. With an overlay, writes below the install go
//! to the overlay.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::ffi::OsString;
use std::fs;
use std::path::{Component, Path, PathBuf};
use std::sync::{LazyLock, Mutex};

use civ3_core::log::{Level, fatal, log};

use crate::cp1252::{self, from_utf8, lowercase, to_utf8};
use crate::path::{self, os_bytes};

pub const INSTALL: &[u8] = b"C:\\Civ3";
// The game's folder, the process's current directory, which the game relies
// on. Only the file browser changes it, while it is open.
pub const GAME_FOLDER: &[u8] = b"C:\\Civ3\\Conquests";
pub(crate) static VFS: LazyLock<Mutex<Vfs>> = LazyLock::new(|| Mutex::new(Vfs::default()));

// The install at `install` presented as C:\Civ3, the current directory
// `cwd` (a game path).
pub fn init(install: PathBuf, cwd: &[u8]) {
	VFS.lock().unwrap().init(install, cwd);
}

// OS path to read a game path from. Existing components are matched without
// regard to case; components that don't exist are kept as written. None for
// a path that names no host file (on Unix, a Windows drive path outside
// C:\Civ3).
pub fn resolve(path: &[u8]) -> Option<PathBuf> {
	VFS.lock().unwrap().resolve(path)
}

pub fn install_path(path: &[u8]) -> Option<PathBuf> {
	VFS.lock().unwrap().install_path(path)
}

// OS path to write a game path to: with an overlay, the overlay's (a copy of
// the install's file first where `preserve`, so that opening it for update
// keeps its data). written() once the file or directory is there.
pub fn resolve_write(path: &[u8], preserve: bool) -> Option<PathBuf> {
	VFS.lock().unwrap().resolve_write(path, preserve)
}

pub fn written(path: &[u8]) {
	VFS.lock().unwrap().written(path);
}

// Game path for an OS path, or none if the game cannot name it (a character
// that code page 1252 lacks in the path passed to the game, or MAX_PATH
// (260) bytes or more with its NUL).
pub fn game_path(path: &Path) -> Option<Vec<u8>> {
	VFS.lock().unwrap().game_path(path)
}

pub fn absolute(path: &[u8]) -> Vec<u8> {
	VFS.lock().unwrap().absolute(path)
}

// Deletes a file (with an overlay, hides it from the install's view). False
// where there is no such file or the path is a directory.
pub fn remove(path: &[u8]) -> bool {
	VFS.lock().unwrap().remove(path)
}

// A directory's contents, the install's and the overlay's merged.
pub fn list(dir: &[u8]) -> Vec<Entry> {
	VFS.lock().unwrap().list(dir)
}

// Redirects every write below the install into `dir`, an existing absolute
// directory, so that the install is never modified and every run starts from
// the same files.
pub fn set_overlay(dir: PathBuf) {
	VFS.lock().unwrap().set_overlay(dir);
}

pub fn overlay_active() -> bool {
	VFS.lock().unwrap().overlay_active()
}

// The overlay's directory, empty without one.
pub fn overlay_dir() -> PathBuf {
	VFS.lock().unwrap().overlay.clone()
}

// Hide an installed file or a folder's contents. The overlay's own
// entries stay visible in either case.
pub fn hide(path: &[u8]) {
	VFS.lock().unwrap().hide(path);
}

// The current directory (GetCurrentDirectoryA's), a game path.
pub fn current_directory() -> Vec<u8> {
	VFS.lock().unwrap().cwd.clone()
}

// Forget cached directory listings below `dir` (after creating, renaming or
// deleting entries).
pub fn invalidate(dir: &Path) {
	VFS.lock().unwrap().invalidate(dir);
}

// Makes a private snapshot's copy of the overlay current, dropping cached
// listings.
pub fn move_overlay(dir: PathBuf) {
	VFS.lock().unwrap().move_overlay(dir);
}

pub struct Entry {
	pub name: Vec<u8>,
	pub path: PathBuf,
}

pub(crate) struct Vfs {
	install: PathBuf,
	pub cwd: Vec<u8>,
	pub overlay: PathBuf,
	cache: HashMap<PathBuf, HashMap<Vec<u8>, OsString>>,
	whiteouts: HashSet<Vec<u8>>,
	hidden: HashSet<Vec<u8>>,
}

impl Default for Vfs {
	fn default() -> Self {
		Self {
			install: PathBuf::new(),
			cwd: GAME_FOLDER.to_vec(),
			overlay: PathBuf::new(),
			cache: HashMap::new(),
			whiteouts: HashSet::new(),
			hidden: HashSet::new(),
		}
	}
}

struct Resolved {
	install: PathBuf,
	overlay: PathBuf,
	key: Vec<u8>,
	deleted: bool,
	// The folder itself stays visible. Its direct children can still have
	// their parent mirrored into the overlay.
	hidden_depth: usize,
}

impl Resolved {
	fn visible(&self) -> &Path {
		if !self.overlay.as_os_str().is_empty()
			&& (self.deleted || self.hidden_depth != 0 || self.overlay.exists())
		{
			&self.overlay
		} else {
			&self.install
		}
	}
}

fn components(absolute: &[u8]) -> Option<impl Iterator<Item = &[u8]>> {
	let suffix = absolute.get(INSTALL.len()..)?;
	if !absolute[..INSTALL.len()]
		.iter()
		.zip(INSTALL)
		.all(|(&a, &b)| cp1252::lower(a) == cp1252::lower(b))
	{
		return None;
	}
	match suffix {
		[] | [b'\\', ..] => Some(
			suffix
				.split(|&b| b == b'\\')
				.filter(|part| !part.is_empty()),
		),
		_ => None,
	}
}

fn cp1252_name(name: &std::ffi::OsStr) -> Vec<u8> {
	from_utf8(&os_bytes(name))
}

fn entries(dir: &Path) -> impl Iterator<Item = fs::DirEntry> + use<> {
	fs::read_dir(dir)
		.into_iter()
		.flatten()
		.filter_map(Result::ok)
}

fn outside(absolute: &[u8]) -> Option<PathBuf> {
	#[cfg(windows)]
	{
		Some(PathBuf::from(to_utf8(absolute)))
	}
	#[cfg(unix)]
	{
		let rest = absolute.strip_prefix(b"/")?;
		let mut path = PathBuf::from("/");
		for component in rest.split(|&b| b == b'/').filter(|part| !part.is_empty()) {
			let name = to_utf8(component);
			if !path.join(&name).exists() {
				let lower = lowercase(component);
				if let Some(entry) =
					entries(&path).find(|e| lowercase(&cp1252_name(&e.file_name())) == lower)
				{
					path.push(entry.file_name());
					continue;
				}
			}
			path.push(name);
		}
		Some(path)
	}
}

fn weakly_canonical(path: &Path) -> PathBuf {
	#[cfg(windows)]
	use dunce::canonicalize;
	#[cfg(unix)]
	use fs::canonicalize;

	// Canonicalize the longest existing prefix, then normalize the rest
	// lexically. A nonexistent component can still be followed by "..".
	let mut normal = PathBuf::new();
	let mut suffix = path;
	for prefix in path.ancestors() {
		if let Ok(canonical) = canonicalize(prefix) {
			normal = canonical;
			suffix = path.strip_prefix(prefix).unwrap();
			break;
		}
	}
	for part in suffix.components() {
		match part {
			Component::ParentDir if normal.file_name().is_some_and(|name| name != "..") => {
				normal.pop();
			}
			Component::ParentDir if normal.has_root() => {}
			_ => normal.push(part.as_os_str()),
		}
	}
	normal
}

// The browser mounts the directory tree first. Materialise a file before
// handing its path to a reader or copying it into the writable overlay.
#[cfg(target_os = "emscripten")]
#[allow(unsafe_code)]
fn load_asset(path: &Path) {
	unsafe extern "C" {
		fn web_load_asset(path: *const u8, len: usize);
	}
	let bytes = path.as_os_str().as_encoded_bytes();
	// SAFETY: the import reads exactly this slice before it can suspend.
	unsafe { web_load_asset(bytes.as_ptr(), bytes.len()) };
}

impl Vfs {
	pub fn init(&mut self, install: PathBuf, cwd: &[u8]) {
		self.install = install;
		self.cwd = cwd.to_vec();
		self.cache.clear();
	}

	pub fn absolute(&self, path: &[u8]) -> Vec<u8> {
		path::absolute(path, &self.cwd)
	}

	fn listing(&mut self, dir: &Path) -> &HashMap<Vec<u8>, OsString> {
		self.cache.entry(dir.to_owned()).or_insert_with(|| {
			let mut names = HashMap::new();
			for entry in entries(dir) {
				let name = entry.file_name();
				names.entry(lowercase(&cp1252_name(&name))).or_insert(name);
			}
			names
		})
	}

	fn resolve_install<'a>(&mut self, components: impl Iterator<Item = &'a [u8]>) -> Resolved {
		let mut resolved = Resolved {
			install: self.install.clone(),
			overlay: self.overlay.clone(),
			key: Vec::new(),
			deleted: false,
			hidden_depth: 0,
		};
		let overlaying = self.overlay_active();
		let (mut in_install, mut in_overlay) = (true, overlaying);
		for component in components {
			if resolved.hidden_depth != 0 || self.hidden.contains(&resolved.key) {
				resolved.hidden_depth += 1;
				in_install = false;
			}
			let lower = lowercase(component);
			resolved.key.push(b'/');
			resolved.key.extend(&lower);
			let mut install = in_install
				.then(|| self.listing(&resolved.install).get(&lower).cloned())
				.flatten();
			resolved.deleted = install.is_some() && self.whiteouts.contains(&resolved.key);
			if resolved.deleted {
				install = None;
			}
			let overlay = in_overlay
				.then(|| self.listing(&resolved.overlay).get(&lower).cloned())
				.flatten();
			in_install = install.is_some();
			in_overlay = overlay.is_some();
			let name = install
				.as_ref()
				.or(overlay.as_ref())
				.cloned()
				.unwrap_or_else(|| to_utf8(component).into());
			resolved.install.push(install.as_ref().unwrap_or(&name));
			if overlaying {
				resolved.overlay.push(overlay.as_ref().unwrap_or(&name));
			}
		}
		resolved
	}

	// File attributes and directory searches need only the index in a browser.
	pub fn lookup(&mut self, path: &[u8]) -> Option<PathBuf> {
		let full = self.absolute(path);
		match components(&full) {
			Some(parts) => Some(self.resolve_install(parts).visible().to_owned()),
			None => outside(&full),
		}
	}

	pub fn resolve(&mut self, path: &[u8]) -> Option<PathBuf> {
		let real = self.lookup(path)?;
		#[cfg(target_os = "emscripten")]
		load_asset(&real);
		Some(real)
	}

	pub fn install_path(&mut self, path: &[u8]) -> Option<PathBuf> {
		let full = self.absolute(path);
		let mut real = self.install.clone();
		for part in components(&full)? {
			let name = self
				.listing(&real)
				.get(&lowercase(part))
				.cloned()
				.unwrap_or_else(|| to_utf8(part).into());
			real.push(name);
		}
		#[cfg(target_os = "emscripten")]
		load_asset(&real);
		Some(real)
	}

	pub fn resolve_write(&mut self, path: &[u8], preserve: bool) -> Option<PathBuf> {
		let full = self.absolute(path);
		let Some(parts) = components(&full) else {
			return outside(&full);
		};
		let resolved = self.resolve_install(parts);
		if !self.overlay_active() {
			return Some(resolved.install);
		}
		if !resolved.overlay.exists() {
			if let Some(parent) = resolved.overlay.parent()
				&& !parent.is_dir()
				&& resolved.hidden_depth < 2
				&& resolved.install.parent().is_some_and(Path::is_dir)
			{
				fs::create_dir_all(parent).unwrap_or_else(|e| {
					fatal(format_args!(
						"overlay: cannot create {}: {e}",
						parent.display()
					))
				});
				self.invalidate(&self.overlay.clone());
			}
			if preserve
				&& !resolved.deleted
				&& resolved.hidden_depth == 0
				&& resolved.install.is_file()
			{
				#[cfg(target_os = "emscripten")]
				load_asset(&resolved.install);
				fs::copy(&resolved.install, &resolved.overlay).unwrap_or_else(|e| {
					fatal(format_args!(
						"overlay: cannot copy {}: {e}",
						resolved.install.display()
					))
				});
			}
		}
		Some(resolved.overlay)
	}

	pub fn written(&mut self, path: &[u8]) {
		let full = self.absolute(path);
		if let Some(parts) = components(&full) {
			let resolved = self.resolve_install(parts);
			self.whiteouts.remove(&resolved.key);
			let target = if self.overlay_active() {
				resolved.overlay
			} else {
				resolved.install
			};
			if let Some(parent) = target.parent() {
				self.invalidate(parent);
			}
		}
	}

	pub fn remove(&mut self, path: &[u8]) -> bool {
		let full = self.absolute(path);
		let Some(parts) = components(&full) else {
			return outside(&full)
				.is_some_and(|path| !path.is_dir() && fs::remove_file(path).is_ok());
		};
		let resolved = self.resolve_install(parts);
		if resolved.visible().is_dir() {
			return false;
		}
		if !self.overlay_active() {
			if fs::remove_file(&resolved.install).is_err() {
				return false;
			}
			if let Some(parent) = resolved.install.parent() {
				self.invalidate(parent);
			}
			return true;
		}
		let removed = fs::remove_file(&resolved.overlay).is_ok();
		let visible_install = !resolved.deleted
			&& resolved.hidden_depth == 0
			&& resolved.install.exists()
			&& !resolved.install.is_dir();
		if visible_install {
			self.whiteouts.insert(resolved.key);
		}
		if let Some(parent) = resolved.overlay.parent() {
			self.invalidate(parent);
		}
		removed || visible_install
	}

	pub fn list(&mut self, dir: &[u8]) -> Vec<Entry> {
		let full = self.absolute(dir);
		let mut merged = BTreeMap::new();
		let mut add = |dir: &Path, visible: &dyn Fn(&[u8]) -> bool| {
			for entry in entries(dir) {
				let name = cp1252_name(&entry.file_name());
				let lower = lowercase(&name);
				if visible(&lower) {
					merged.insert(
						lower,
						Entry {
							name,
							path: entry.path(),
						},
					);
				}
			}
		};
		if let Some(parts) = components(&full) {
			let resolved = self.resolve_install(parts);
			if resolved.hidden_depth == 0 && !self.hidden.contains(&resolved.key) {
				add(&resolved.install, &|name| {
					!self
						.whiteouts
						.contains(&[&resolved.key, b"/".as_slice(), name].concat())
				});
			}
			if self.overlay_active() {
				add(&resolved.overlay, &|_| true);
			}
		} else if let Some(path) = outside(&full) {
			add(&path, &|_| true);
		}
		merged.into_values().collect()
	}

	pub fn set_overlay(&mut self, dir: PathBuf) {
		log(
			Level::Debug,
			format_args!("file writes go to the overlay {}", dir.display()),
		);
		self.overlay = dir;
	}

	pub fn overlay_active(&self) -> bool {
		!self.overlay.as_os_str().is_empty()
	}

	pub fn hide(&mut self, path: &[u8]) {
		let full = self.absolute(path);
		let Some(parts) = components(&full) else {
			fatal(format_args!(
				"overlay: {} is not in the install, so it cannot be hidden",
				to_utf8(&full)
			));
		};
		if !self.overlay_active() {
			fatal(format_args!(
				"overlay: hiding {} needs an overlay",
				to_utf8(&full)
			));
		}
		let resolved = self.resolve_install(parts);
		if resolved.install.is_file() {
			// A file must disappear from its parent's listing. A hidden
			// folder stays in the listing so the game can write into it.
			self.whiteouts.insert(resolved.key);
		} else {
			self.hidden.insert(resolved.key);
		}
		log(
			Level::Info,
			format_args!("the overlay hides install data at {}", to_utf8(&full)),
		);
	}

	pub fn game_path(&self, path: &Path) -> Option<Vec<u8>> {
		let canonical = weakly_canonical(path);
		let inside = |root: &Path| {
			(!root.as_os_str().is_empty())
				.then(|| weakly_canonical(root))
				.and_then(|root| canonical.strip_prefix(&root).ok().map(Path::to_path_buf))
		};
		let (prefix, tail, windows_sep) =
			match inside(&self.overlay).or_else(|| inside(&self.install)) {
				Some(rest) => {
					let prefix = if rest.as_os_str().is_empty() {
						INSTALL
					} else {
						b"C:\\Civ3\\"
					};
					(prefix, rest, true)
				}
				None => (b"".as_slice(), canonical, cfg!(windows)),
			};
		let bytes = os_bytes(tail.as_os_str());
		let cp1252 = from_utf8(&bytes);
		if to_utf8(&cp1252).as_bytes() != &*bytes {
			return None;
		}
		let mut game = prefix.to_vec();
		if windows_sep {
			game.extend(
				cp1252
					.into_iter()
					.map(|b| if b == b'/' { b'\\' } else { b }),
			);
		} else {
			game.extend(cp1252);
		}
		(game.len() < 260).then_some(game)
	}

	pub fn set_cwd(&mut self, path: &[u8]) -> bool {
		let full = self.absolute(path);
		if !self.resolve(&full).is_some_and(|path| path.is_dir()) {
			return false;
		}
		self.cwd = full;
		true
	}

	pub fn invalidate(&mut self, dir: &Path) {
		self.cache.retain(|cached, _| !cached.starts_with(dir));
	}

	pub fn move_overlay(&mut self, dir: PathBuf) {
		self.overlay = dir;
		self.cache.clear();
	}
}

pub fn wildcard_match(pattern: &[u8], name: &[u8]) -> bool {
	if matches!(pattern, b"*" | b"*.*") {
		return true;
	}
	let (mut pattern_pos, mut name_pos) = (0, 0);
	let mut backtrack = None;
	while name_pos < name.len() {
		match pattern.get(pattern_pos) {
			Some(b'?') => {
				pattern_pos += 1;
				name_pos += 1;
			}
			Some(&b) if cp1252::lower(b) == cp1252::lower(name[name_pos]) => {
				pattern_pos += 1;
				name_pos += 1;
			}
			Some(b'*') => {
				pattern_pos += 1;
				backtrack = Some((pattern_pos, name_pos + 1));
			}
			_ => {
				let Some((after_star, next)) = backtrack else {
					return false;
				};
				(pattern_pos, name_pos) = (after_star, next);
				backtrack = Some((pattern_pos, name_pos + 1));
			}
		}
	}
	let rest = &pattern[pattern_pos..];
	let rest = rest.strip_suffix(b".").unwrap_or(rest);
	rest.iter().all(|&b| b == b'*')
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn overlay_lookup_copy_whiteout_and_move() {
		let root = tempfile::tempdir().unwrap();
		let install = root.path().join("install");
		let overlay = root.path().join("overlay");
		fs::create_dir_all(install.join("Conquests")).unwrap();
		fs::create_dir(&overlay).unwrap();
		fs::write(install.join("Conquests/Šave.SAV"), "base").unwrap();
		let mut vfs = Vfs::default();
		vfs.init(install.clone(), GAME_FOLDER);
		vfs.set_overlay(overlay.clone());
		let path = b"\x9aave.sav";
		assert_eq!(vfs.resolve(path), Some(install.join("Conquests/Šave.SAV")));
		let copy = vfs.resolve_write(path, true).unwrap();
		assert_eq!(copy, overlay.join("Conquests/Šave.SAV"));
		assert_eq!(fs::read(&copy).unwrap(), b"base");
		vfs.written(path);
		assert_eq!(vfs.list(b".")[0].path, copy);
		assert!(vfs.remove(path));
		assert!(!vfs.remove(path));
		assert!(!vfs.remove(b"."));
		assert!(vfs.list(b".").is_empty());
		assert!(vfs.install_path(path).unwrap().exists());
		let moved = root.path().join("moved");
		fs::rename(overlay, &moved).unwrap();
		vfs.move_overlay(moved.clone());
		let new = vfs.resolve_write(path, true).unwrap();
		assert_eq!(new, moved.join("Conquests/šave.sav"));
		assert!(!new.exists());
		fs::write(&new, "overlay").unwrap();
		vfs.written(path);
		assert_eq!(vfs.resolve(path), Some(new));
	}

	#[test]
	fn hiding_one_installed_file_keeps_its_siblings_and_overlay_replacements() {
		let root = tempfile::tempdir().unwrap();
		let install = root.path().join("install");
		let scenarios = install.join("Conquests/Scenarios");
		let overlay = root.path().join("overlay");
		fs::create_dir_all(&scenarios).unwrap();
		fs::create_dir(&overlay).unwrap();
		let austria = scenarios.join("Austria.biq");
		fs::write(&austria, "installed").unwrap();
		fs::write(scenarios.join("No Civ Traits.biq"), "stock").unwrap();
		let mut vfs = Vfs::default();
		vfs.init(install, GAME_FOLDER);
		vfs.set_overlay(overlay);
		let path = b"Scenarios\\Austria.biq";
		assert_eq!(vfs.list(b"Scenarios").len(), 2);
		vfs.hide(b"scenarios\\AUSTRIA.BIQ");
		assert!(!vfs.resolve(path).unwrap().exists());
		let visible = vfs.list(b"Scenarios");
		assert_eq!(visible.len(), 1);
		assert_eq!(visible[0].name, b"No Civ Traits.biq");
		let replacement = vfs.resolve_write(path, true).unwrap();
		assert!(!replacement.exists());
		fs::write(&replacement, "replacement").unwrap();
		vfs.written(path);
		assert_eq!(vfs.resolve(path), Some(replacement));
		assert_eq!(vfs.list(b"Scenarios").len(), 2);
		assert_eq!(fs::read(austria).unwrap(), b"installed");
	}

	#[test]
	fn hidden_contents_and_wildcards() {
		let root = tempfile::tempdir().unwrap();
		let install = root.path().join("install");
		let overlay = root.path().join("overlay");
		fs::create_dir_all(install.join("Conquests/Saves/Sub")).unwrap();
		fs::create_dir(&overlay).unwrap();
		let mut vfs = Vfs::default();
		vfs.init(install, GAME_FOLDER);
		vfs.set_overlay(overlay);
		vfs.hide(b"saves");
		assert!(vfs.resolve(b"saves").unwrap().is_dir());
		assert!(vfs.list(b"saves").is_empty());
		assert!(
			!vfs.resolve_write(b"saves/sub/game", true)
				.unwrap()
				.parent()
				.unwrap()
				.exists()
		);
		assert!(
			vfs.resolve_write(b"saves/game", true)
				.unwrap()
				.parent()
				.unwrap()
				.is_dir()
		);
		assert!(wildcard_match(b"*.*", b"no-dot"));
		assert!(wildcard_match(b"*\x8a?.", b"se\x9a1"));
		assert!(!wildcard_match(b"*?.", b""));
	}

	#[test]
	fn game_path_round_trip_overlay_and_limit() {
		let root = tempfile::tempdir().unwrap();
		let install = root.path().join("日本語_install");
		let overlay = root.path().join("日本語_overlay");
		fs::create_dir_all(install.join("Conquests/Saves")).unwrap();
		fs::create_dir_all(overlay.join("Conquests/Saves")).unwrap();
		let mut vfs = Vfs::default();
		vfs.init(install.clone(), GAME_FOLDER);
		vfs.set_overlay(overlay.clone());

		// Non-CP1252 parent folders in install or overlay are stripped before
		// encoding, so valid game files inside them still produce C:\Civ3\...
		assert_eq!(
			vfs.game_path(&install.join("Š.sav")),
			Some(b"C:\\Civ3\\\x8a.sav".to_vec())
		);
		assert_eq!(
			vfs.game_path(&overlay.join("Conquests/Saves/Š.sav")),
			Some(b"C:\\Civ3\\Conquests\\Saves\\\x8a.sav".to_vec())
		);
		assert!(vfs.game_path(&install.join("🐈.sav")).is_none());
		assert!(vfs.game_path(&overlay.join("🐈.sav")).is_none());
		assert_eq!(
			vfs.game_path(&install.join("x".repeat(251))).unwrap().len(),
			259
		);
		assert!(vfs.game_path(&install.join("x".repeat(252))).is_none());
	}
}
