//! The runtime's file operations, on the platform's (`civ3_io::file`): each
//! gives 0 or -1, as the game reads them, whatever the platform's error. The
//! game never reads _errno (0x00651db0) or __doserrno (0x00651db9); the
//! latter is read only inside the runtime after _lseek and _write fail.

use civ3_io::file::{self, Entry, windows_attributes};

use crate::FixedString;
use crate::text::until_nul;

const FILE_ATTRIBUTE_NORMAL: u32 = 0x80;
const ACCESS_WRITE: i32 = 2;

/// What _findfirst and _findnext give of a file, `struct _finddata_t`: its
/// attributes (0 for FILE_ATTRIBUTE_NORMAL), times as time_t (-1 for none
/// that can be one) and size.
#[derive(Clone, Debug, Default, PartialEq, Eq, crate::Fields)]
pub struct FindData {
	pub attrib: u32,
	pub time_create: i32,
	pub time_access: i32,
	pub time_write: i32,
	pub size: u32,
	pub name: FixedString<260>,
}

/// A file time (nanoseconds since 1970) as _findfirst's 32-bit time_t: -1
/// before 1970 and from 2039 on, and wrapped past 2038-01-19. Windows counts
/// file times in 100 ns ticks, so a time less than one tick before 1970
/// still counts as 1970.
pub fn time_t(ns: i64) -> i32 {
	let ticks = ns / 100;
	if ticks < 0 {
		return -1;
	}
	let seconds = ticks / 10_000_000;
	if seconds >= 2_177_452_800 {
		return -1;
	}
	seconds as u32 as i32
}

fn fill(data: &mut FindData, e: &Entry) {
	let attrib = windows_attributes(e.directory, e.read_only);
	data.attrib = if attrib == FILE_ATTRIBUTE_NORMAL {
		0
	} else {
		attrib
	};
	data.time_create = time_t(e.created);
	data.time_access = time_t(e.accessed);
	data.time_write = time_t(e.written);
	data.size = e.size as u32;
	data.name.assign(&e.name);
}

/// remove.
pub fn remove(path: &[u8]) -> i32 {
	if file::remove(until_nul(path)).is_ok() {
		0
	} else {
		-1
	}
}

/// rename: -1 where `to` is there.
pub fn rename(from: &[u8], to: &[u8]) -> i32 {
	if file::rename(until_nul(from), until_nul(to)).is_ok() {
		0
	} else {
		-1
	}
}

/// _access: -1 where the file is not there, or is read-only and `mode`
/// asks for writing (bit 2).
pub fn access(path: &[u8], mode: i32) -> i32 {
	match file::attributes(until_nul(path)) {
		Err(_) => -1,
		Ok(a) if a.read_only && mode & ACCESS_WRITE != 0 => -1,
		Ok(_) => 0,
	}
}

/// _chmod: the platform keeps no read-only attribute to set, so only the
/// file's existence counts.
pub fn chmod(path: &[u8], _mode: i32) -> i32 {
	if file::attributes(until_nul(path)).is_ok() {
		0
	} else {
		-1
	}
}

/// _mkdir.
pub fn mkdir(path: &[u8]) -> i32 {
	if file::make_directory(until_nul(path)).is_ok() {
		0
	} else {
		-1
	}
}

/// The searches _findfirst has begun, by the number it gave the game; a
/// closed search's number is given again. The state that makes the
/// searches owns it.
#[derive(Default)]
pub struct Searches {
	searches: Vec<Option<std::vec::IntoIter<Entry>>>,
}

// The platform's entries have no Debug: a search shows how many it has left.
impl std::fmt::Debug for Searches {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		f.debug_list()
			.entries(
				self.searches
					.iter()
					.map(|s| s.as_ref().map(ExactSizeIterator::len)),
			)
			.finish()
	}
}

impl Searches {
	pub fn new() -> Self {
		Self::default()
	}

	/// _findfirst: the search's number, with its first file in `data`, or
	/// -1 where no file matches or the folder is not there.
	pub fn findfirst(&mut self, pattern: &[u8], data: &mut FindData) -> i32 {
		let Ok(entries) = file::find(until_nul(pattern)) else {
			return -1;
		};
		let mut entries = entries.into_iter();
		let Some(first) = entries.next() else {
			return -1;
		};
		fill(data, &first);
		let slot = match self.searches.iter().position(Option::is_none) {
			Some(slot) => slot,
			None => {
				self.searches.push(None);
				self.searches.len() - 1
			}
		};
		self.searches[slot] = Some(entries);
		slot as i32
	}

	/// _findnext: 0 with the next file in `data`, or -1 at the end or for a
	/// number that is no search under way.
	pub fn findnext(&mut self, search: i32, data: &mut FindData) -> i32 {
		let Some(Some(entries)) = self.searches.get_mut(search as u32 as usize) else {
			return -1;
		};
		match entries.next() {
			Some(e) => {
				fill(data, &e);
				0
			}
			None => -1,
		}
	}

	/// _findclose.
	pub fn findclose(&mut self, search: i32) -> i32 {
		match self.searches.get_mut(search as u32 as usize) {
			Some(slot @ Some(_)) => {
				*slot = None;
				0
			}
			_ => -1,
		}
	}
}

#[cfg(test)]
mod tests {
	use std::fs::{self, FileTimes};
	use std::time::{Duration, UNIX_EPOCH};

	use super::*;
	use crate::crt::streams::{fclose, fopen, fwrite, test_folder};
	use crate::layout::OriginalLayout;

	#[test]
	fn find_data_layout() {
		assert_eq!(crate::original_offset!(FindData, "time_create"), 0x004);
		assert_eq!(crate::original_offset!(FindData, "size"), 0x010);
		assert_eq!(crate::original_offset!(FindData, "name"), 0x014);
		assert_eq!(FindData::LAYOUT.size, 0x118);
	}

	#[test]
	fn times() {
		assert_eq!(time_t(-1), 0);
		assert_eq!(time_t(-100), -1);
		assert_eq!(time_t(1_500_000_000_999_999_999), 1_500_000_000);
		assert_eq!(time_t(2_147_483_648_000_000_000), i32::MIN);
		assert_eq!(time_t(2_177_452_800_000_000_000), -1);
	}

	#[test]
	fn operations_and_searches() {
		let (dir, folder) = test_folder();
		let saves = [folder.as_slice(), b"\\Saves"].concat();
		let path = |name: &str| [saves.as_slice(), b"\\", name.as_bytes()].concat();
		assert_eq!(mkdir(&saves), 0);
		assert_eq!(mkdir(&saves), -1);
		assert_eq!(
			mkdir(&[folder.as_slice(), b"\\Nothing\\Saves"].concat()),
			-1
		);
		for name in ["a.sav", "b.sav", "c.ro"] {
			let mut f = fopen(&path(name), b"wb").unwrap();
			fwrite(b"xyz", 1, 3, &mut f);
			fclose(f);
		}
		let host = dir.path().join("Saves");
		let ro = host.join("c.ro");
		let mut permissions = fs::metadata(&ro).unwrap().permissions();
		permissions.set_readonly(true);
		fs::set_permissions(&ro, permissions).unwrap();
		// Root may write any file, so the platform reports no file read-only
		// to it.
		let read_only = file::attributes(&path("c.ro")).unwrap().read_only;
		// Times for the search to give, set after the last read of the file.
		// The platform cannot set a creation time (on Linux the inode's
		// change time stands for it), so that one is not checked.
		let at = |seconds| UNIX_EPOCH + Duration::from_secs(seconds);
		fs::File::options()
			.write(true)
			.open(host.join("a.sav"))
			.unwrap()
			.set_times(
				FileTimes::new()
					.set_accessed(at(1_500_000_000))
					.set_modified(at(1_600_000_000)),
			)
			.unwrap();

		assert_eq!(access(&path("a.sav"), 2), 0);
		assert_eq!(access(&path("c.ro"), 2), if read_only { -1 } else { 0 });
		assert_eq!(access(&path("c.ro"), 4), 0);
		assert_eq!(access(&path("none"), 0), -1);
		assert_eq!(chmod(&path("a.sav"), 0), 0);
		assert_eq!(chmod(&path("none"), 0), -1);
		assert_eq!(rename(&path("c.ro"), &path("a.sav")), -1);
		assert_eq!(rename(&path("c.ro"), &path("c.sav")), 0);
		assert_eq!(mkdir(&path("a.sav")), -1);

		let mut searches = Searches::new();
		let mut data = FindData::default();
		let nowhere = [folder.as_slice(), b"\\Nothing\\*"].concat();
		assert_eq!(searches.findfirst(&nowhere, &mut data), -1);
		assert_eq!(searches.findfirst(&path("*.none"), &mut data), -1);
		let first = searches.findfirst(&path("*.sav"), &mut data);
		assert_eq!(first, 0);
		assert_eq!(data.name.view(), b"a.sav");
		assert_eq!(
			(data.attrib, data.size, data.time_access, data.time_write),
			(0, 3, 1_500_000_000, 1_600_000_000)
		);
		let second = searches.findfirst(&path("c*"), &mut data);
		assert_eq!(second, 1);
		assert_eq!(data.name.view(), b"c.sav");
		assert_eq!(data.attrib, if read_only { 0x21 } else { 0 });
		assert_eq!(searches.findnext(second, &mut data), -1);
		assert_eq!(searches.findnext(first, &mut data), 0);
		assert_eq!(data.name.view(), b"b.sav");
		assert_eq!(searches.findclose(first), 0);
		assert_eq!(searches.findclose(first), -1);
		assert_eq!(searches.findnext(first, &mut data), -1);
		assert_eq!(searches.findnext(-1, &mut data), -1);
		// The closed search's number is given again. A wildcard search in a
		// folder gives its "." and ".." first.
		assert_eq!(searches.findfirst(&path("*"), &mut data), 0);
		assert_eq!(
			(data.name.view(), data.attrib, data.size),
			(&b"."[..], 0x10, 0)
		);
		assert_eq!(searches.findnext(0, &mut data), 0);
		assert_eq!(data.name.view(), b"..");
		assert_eq!(remove(&path("b.sav")), 0);
		assert_eq!(remove(&path("b.sav")), -1);
		assert_eq!(remove(&saves), -1);
	}
}
