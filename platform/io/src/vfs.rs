//! The guest's Windows paths and the host's. The install is presented to
//! the game as C:\Civ3 (short on purpose: the game keeps paths in small fixed
//! buffers); the host's other files are where Wine has them, below Z:\ for
//! the host's root, or on Windows at their own paths. Lookups ignore case, as
//! Windows does. Guest paths are code page 1252, host paths the host's own.
//! With an overlay, the game's writes below the install go to the overlay.

use std::collections::{BTreeMap, HashMap, HashSet};
use std::ffi::OsString;
use std::fs;
use std::path::{Component, Path, PathBuf};
use std::sync::{LazyLock, Mutex};

use civ3_core::log::{Level, fatal, log};

use crate::cp1252::{self, from_utf8, lowercase, to_utf8};
use crate::path::{self, host_bytes};

pub const INSTALL: &[u8] = b"C:\\Civ3";
// The game's folder, the process's current directory, which the game relies
// on. Only the file browser changes it, while it is open.
pub const GAME_FOLDER: &[u8] = b"C:\\Civ3\\Conquests";
pub(crate) static VFS: LazyLock<Mutex<Vfs>> = LazyLock::new(|| Mutex::new(Vfs::default()));

// The install at `install` presented as C:\Civ3, the current directory
// `cwd` (a guest path).
pub fn init(install: PathBuf, cwd: &[u8]) {
	VFS.lock().unwrap().init(install, cwd);
}

// Host path to read a guest path from. Existing components are matched
// without regard to case; components that don't exist are kept as written.
// None for a path that names no host file (a drive other than C: and Z:, or
// C: outside the install, but on Windows).
pub fn to_host(guest: &[u8]) -> Option<PathBuf> {
	VFS.lock().unwrap().host_path(guest)
}

pub fn to_install(guest: &[u8]) -> Option<PathBuf> {
	VFS.lock().unwrap().install_path(guest)
}

// Host path to write a guest path to: with an overlay, the overlay's
// (a copy of the install's file first where `preserve`, so that opening it
// for update keeps its data). written() once the file or directory is there.
pub fn to_host_write(guest: &[u8], preserve: bool) -> Option<PathBuf> {
	VFS.lock().unwrap().write_path(guest, preserve)
}

pub fn written(guest: &[u8]) {
	VFS.lock().unwrap().written(guest);
}

// Guest path for a host path, or none for a path the guest cannot name as it
// is: with a character that code page 1252 lacks, or of MAX_PATH (260) bytes
// or more with its NUL, which the ANSI file dialogs refuse.
pub fn guest_path(host: &Path) -> Option<Vec<u8>> {
	VFS.lock().unwrap().guest_path(host)
}

// Guest path for a host path; characters that code page 1252 lacks become '?'.
pub fn to_guest(host: &Path) -> Vec<u8> {
	VFS.lock().unwrap().to_guest(host)
}

pub fn absolute(guest: &[u8]) -> Vec<u8> {
	VFS.lock().unwrap().absolute(guest)
}

// Deletes a file (with an overlay, hides it from the install's view). False
// where there is no such file or the path is a directory.
pub fn remove(guest: &[u8]) -> bool {
	VFS.lock().unwrap().remove(guest)
}

// A directory's contents, the install's and the overlay's merged.
pub fn list(guest_dir: &[u8]) -> Vec<Entry> {
	VFS.lock().unwrap().list(guest_dir)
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

// With an overlay, leaves what the install holds in a folder out of the
// guest's view, as if the overlay had deleted it; what the game writes there
// goes to the overlay as ever.
pub fn hide(guest_dir: &[u8]) {
	VFS.lock().unwrap().hide(guest_dir);
}

// The current directory (GetCurrentDirectoryA's), a guest path.
pub fn current_directory() -> Vec<u8> {
	VFS.lock().unwrap().cwd.clone()
}

// Forget cached directory listings below `host_dir` (after creating,
// renaming or deleting entries).
pub fn invalidate(host_dir: &Path) {
	VFS.lock().unwrap().invalidate(host_dir);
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

fn guest_name(name: &std::ffi::OsStr) -> Vec<u8> {
	from_utf8(&host_bytes(name))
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
		let (drive, rest) = absolute.split_at_checked(3)?;
		if !drive.eq_ignore_ascii_case(b"Z:\\") {
			return None;
		}
		let mut path = PathBuf::from("/");
		for component in rest.split(|&b| b == b'\\').filter(|part| !part.is_empty()) {
			let name = to_utf8(component);
			if !path.join(&name).exists() {
				let lower = lowercase(component);
				if let Some(entry) =
					entries(&path).find(|e| lowercase(&guest_name(&e.file_name())) == lower)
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

impl Vfs {
	pub fn init(&mut self, install: PathBuf, cwd: &[u8]) {
		self.install = install;
		self.cwd = cwd.to_vec();
		self.cache.clear();
	}

	pub fn absolute(&self, guest: &[u8]) -> Vec<u8> {
		path::absolute(guest, &self.cwd)
	}

	fn listing(&mut self, dir: &Path) -> &HashMap<Vec<u8>, OsString> {
		self.cache.entry(dir.to_owned()).or_insert_with(|| {
			let mut names = HashMap::new();
			for entry in entries(dir) {
				let name = entry.file_name();
				names.entry(lowercase(&guest_name(&name))).or_insert(name);
			}
			names
		})
	}

	fn resolve<'a>(&mut self, components: impl Iterator<Item = &'a [u8]>) -> Resolved {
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

	pub fn host_path(&mut self, guest: &[u8]) -> Option<PathBuf> {
		let full = self.absolute(guest);
		match components(&full) {
			Some(parts) => Some(self.resolve(parts).visible().to_owned()),
			None => outside(&full),
		}
	}

	pub fn install_path(&mut self, guest: &[u8]) -> Option<PathBuf> {
		let full = self.absolute(guest);
		let mut path = self.install.clone();
		for part in components(&full)? {
			let name = self
				.listing(&path)
				.get(&lowercase(part))
				.cloned()
				.unwrap_or_else(|| to_utf8(part).into());
			path.push(name);
		}
		Some(path)
	}

	pub fn write_path(&mut self, guest: &[u8], preserve: bool) -> Option<PathBuf> {
		let full = self.absolute(guest);
		let Some(parts) = components(&full) else {
			return outside(&full);
		};
		let resolved = self.resolve(parts);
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

	pub fn written(&mut self, guest: &[u8]) {
		let full = self.absolute(guest);
		if let Some(parts) = components(&full) {
			let resolved = self.resolve(parts);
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

	pub fn remove(&mut self, guest: &[u8]) -> bool {
		let full = self.absolute(guest);
		let Some(parts) = components(&full) else {
			return outside(&full)
				.is_some_and(|path| !path.is_dir() && fs::remove_file(path).is_ok());
		};
		let resolved = self.resolve(parts);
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

	pub fn list(&mut self, guest: &[u8]) -> Vec<Entry> {
		let full = self.absolute(guest);
		let mut merged = BTreeMap::new();
		let mut add = |dir: &Path, visible: &dyn Fn(&[u8]) -> bool| {
			for entry in entries(dir) {
				let name = guest_name(&entry.file_name());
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
			let resolved = self.resolve(parts);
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
			Level::Info,
			format_args!("file writes go to the overlay {}", dir.display()),
		);
		self.overlay = dir;
	}

	pub fn overlay_active(&self) -> bool {
		!self.overlay.as_os_str().is_empty()
	}

	pub fn hide(&mut self, guest_dir: &[u8]) {
		let full = self.absolute(guest_dir);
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
		let mut key = Vec::new();
		for part in parts {
			key.push(b'/');
			key.extend(lowercase(part));
		}
		self.hidden.insert(key);
		log(
			Level::Info,
			format_args!(
				"the overlay hides what the install holds in {}",
				to_utf8(&full)
			),
		);
	}

	pub fn to_guest(&self, host: &Path) -> Vec<u8> {
		let canonical = weakly_canonical(host);
		let install = weakly_canonical(&self.install);
		let (prefix, path) = match canonical.strip_prefix(&install) {
			Ok(rest) if !install.as_os_str().is_empty() => {
				let prefix = if rest.as_os_str().is_empty() {
					INSTALL
				} else {
					b"C:\\Civ3\\"
				};
				(prefix, rest)
			}
			_ => (
				if cfg!(windows) {
					b"".as_slice()
				} else {
					b"Z:".as_slice()
				},
				canonical.as_path(),
			),
		};
		let mut guest = prefix.to_vec();
		guest.extend(
			from_utf8(&host_bytes(path.as_os_str()))
				.into_iter()
				.map(|b| if b == b'/' { b'\\' } else { b }),
		);
		guest
	}

	pub fn guest_path(&self, host: &Path) -> Option<Vec<u8>> {
		let bytes = host_bytes(host.as_os_str());
		if to_utf8(&from_utf8(&bytes)).as_bytes() != &*bytes {
			return None;
		}
		let guest = self.to_guest(host);
		(guest.len() < 260).then_some(guest)
	}

	pub fn set_cwd(&mut self, guest: &[u8]) -> bool {
		let full = self.absolute(guest);
		if !self.host_path(&full).is_some_and(|path| path.is_dir()) {
			return false;
		}
		self.cwd = full;
		true
	}

	pub fn invalidate(&mut self, host_dir: &Path) {
		self.cache.retain(|dir, _| !dir.starts_with(host_dir));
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
	let (mut p, mut n) = (0, 0);
	let mut backtrack = None;
	while n < name.len() {
		match pattern.get(p) {
			Some(b'?') => {
				p += 1;
				n += 1;
			}
			Some(&b) if cp1252::lower(b) == cp1252::lower(name[n]) => {
				p += 1;
				n += 1;
			}
			Some(b'*') => {
				p += 1;
				backtrack = Some((p, n + 1));
			}
			_ => {
				let Some((after_star, next)) = backtrack else {
					return false;
				};
				(p, n) = (after_star, next);
				backtrack = Some((p, n + 1));
			}
		}
	}
	let rest = &pattern[p..];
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
		let guest = b"\x9aave.sav";
		assert_eq!(
			vfs.host_path(guest),
			Some(install.join("Conquests/Šave.SAV"))
		);
		let copy = vfs.write_path(guest, true).unwrap();
		assert_eq!(copy, overlay.join("Conquests/Šave.SAV"));
		assert_eq!(fs::read(&copy).unwrap(), b"base");
		vfs.written(guest);
		assert_eq!(vfs.list(b".")[0].path, copy);
		assert!(vfs.remove(guest));
		assert!(!vfs.remove(guest));
		assert!(!vfs.remove(b"."));
		assert!(vfs.list(b".").is_empty());
		assert!(vfs.install_path(guest).unwrap().exists());
		let moved = root.path().join("moved");
		fs::rename(overlay, &moved).unwrap();
		vfs.move_overlay(moved.clone());
		let new = vfs.write_path(guest, true).unwrap();
		assert_eq!(new, moved.join("Conquests/šave.sav"));
		assert!(!new.exists());
		fs::write(&new, "overlay").unwrap();
		vfs.written(guest);
		assert_eq!(vfs.host_path(guest), Some(new));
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
		assert!(vfs.host_path(b"saves").unwrap().is_dir());
		assert!(vfs.list(b"saves").is_empty());
		assert!(
			!vfs.write_path(b"saves/sub/game", true)
				.unwrap()
				.parent()
				.unwrap()
				.exists()
		);
		assert!(
			vfs.write_path(b"saves/game", true)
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
	fn guest_path_round_trip_and_limit() {
		let root = tempfile::tempdir().unwrap();
		let mut vfs = Vfs::default();
		vfs.init(root.path().to_owned(), GAME_FOLDER);
		assert_eq!(
			vfs.guest_path(&root.path().join("Š.sav")),
			Some(b"C:\\Civ3\\\x8a.sav".to_vec())
		);
		assert!(vfs.guest_path(&root.path().join("🐈.sav")).is_none());
		assert_eq!(
			vfs.guest_path(&root.path().join("x".repeat(251)))
				.unwrap()
				.len(),
			259
		);
		assert!(vfs.guest_path(&root.path().join("x".repeat(252))).is_none());
	}
}
