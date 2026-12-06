//! Where the game's files are (`paths`).
//!
//! The resolver tries its candidates in the original's order, and takes the
//! first that `_access` finds. Each candidate is built on the host and
//! written into the scenario's `found` before the test, which takes a guest
//! path: so the buffer holds what the original's string copies leave in it,
//! which the tester compares, and what is past its NUL too. So does the
//! finder's buffer, which is where the original's frame has it, below the
//! entry esp, with the calls below it.
//!
//! The folders of Civilization III and Play the World are where the exe
//! reads the registry that its installer writes: the platform's install root
//! stands for it.

use civ3_base::FixedString;
use civ3_base::crt::fileops::access;
use civ3_base::crt::streams::{fclose, fopen, fread};
use civ3_base::crt::strings::starts_ignoring_case;
use civ3_base::literals::source::str_rb;
use civ3_base::text::{cstr, until_nul};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_io::vfs::INSTALL;

use crate::scenario::Scenario;
use crate::state::Cx;

civ3_base::string!(str_installation_error_civ3 = b"INSTALLATION_ERROR_CIV3");
civ3_base::string!(str_loadnotfound = b"LOADNOTFOUND");

/// The game's buffers of paths: MAX_PATH bytes.
const max_path: usize = 0x104;

/// The error box's keys.
const error_installation: &[u8] = str_installation_error_civ3.get();
const error_not_found: &[u8] = str_loadnotfound.get();
const scenarios: &[u8] = b"Scenarios\\";
/// Play the World's folder under the install root.
const ptw_subfolder: &[u8] = b"\\civ3PTW";
/// The finder's buffer: room for its longest candidate, the Play the World
/// folder, "Scenarios\\" and a file name of up to MAX_PATH - 1 bytes.
const finder_size: usize = INSTALL.len() + ptw_subfolder.len() + 1 + scenarios.len() + max_path;

/// The text of a C string the game passes: to its NUL.
fn text(source: &[u8]) -> Vec<u8> {
	until_nul(source).to_vec()
}

fn joined(parts: &[&[u8]]) -> Vec<u8> {
	parts.concat()
}

/// The resolver's strcpy into found (0x104 bytes), and whether the path
/// fit. One that does not, as a scenario's long file name makes with its
/// art's names, runs the original's on past pad4 into the scenario's
/// sections_loaded and the counts after it, which the game then reads; it
/// is 260 characters or more, which Windows' file calls refuse, so the
/// original's test of it finds nothing. The rewrite cuts the path to found
/// and finds nothing there either.
fn put_found(scenario: &mut Scenario, s: &[u8]) -> bool {
	let s = until_nul(s);
	scenario.found.assign_truncated(s);
	s.len() < max_path
}

/// _access's test for reading, its calls `depth` bytes below c.esp.
fn exists(path: &[u8]) -> bool {
	access(path, 4) != -1
}

/// RegQueryValueExA's of Install_Path into the buffer: nothing written where
/// the value and its NUL do not fit.
fn install_path(buffer: &mut [u8], path: &[u8]) -> bool {
	if buffer.len() < path.len() + 1 {
		return false;
	}
	cstr::copy(buffer, path);
	true
}

/// Which install folder the scenario keeps.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Install {
	civ3,
	ptw,
}

/// A folder of the scenario, set when first asked for, with a '\' at its
/// end: the original tests the byte before the NUL, which for an empty
/// folder is the byte before the field, `before`. The folders are the
/// install root's, far shorter than the field, so the '\' always fits.
fn folder_field(scenario: &mut Scenario, which: Install) -> &mut FixedString<max_path> {
	match which {
		Install::civ3 => &mut scenario.civ3_folder,
		Install::ptw => &mut scenario.ptw_folder,
	}
}

fn folder<'a>(cx: &'a mut Cx<'_>, which: Install, before: u8) -> &'a [u8] {
	if folder_field(&mut cx.gs.scenario, which)[0] == 0 {
		let set = match which {
			Install::civ3 => civ3_folder,
			Install::ptw => ptw_folder,
		};
		if !set(folder_field(&mut cx.gs.scenario, which).data_mut()) {
			cx.ui.error(cx.gs, cx.es, error_installation, 1);
		}
		let field = folder_field(&mut cx.gs.scenario, which);
		let n = field.size();
		let last = if n != 0 { field[n - 1] } else { before };
		if last != b'\\' {
			field.append(b"\\");
		}
	}
	folder_field(&mut cx.gs.scenario, which).view()
}

/// The Civ3 install folder into `buffer` (its size the slice's).
pub fn civ3_folder(buffer: &mut [u8]) -> bool {
	install_path(buffer, INSTALL)
}

pub fn ptw_folder(buffer: &mut [u8]) -> bool {
	install_path(buffer, &joined(&[INSTALL, ptw_subfolder]))
}

impl Scenario {
	/// The scenario's file, and its folder from it, with path_changed where
	/// it differs.
	pub fn set_folder(&mut self, path: &[u8]) {
		let mut dir = text(path);
		dir.truncate(max_path - 1);
		if dir.last().is_some_and(|&c| c != b'\\') {
			if let Some(dot) = dir.iter().rposition(|&c| c == b'.') {
				dir.truncate(dot);
			}
			if dir.len() < max_path - 1 {
				dir.push(b'\\');
			}
		}
		let changed = !starts_ignoring_case(&dir, self.path.data(), max_path as u32);
		self.path_changed = u8::from(changed);
		if !changed {
			return;
		}
		self.path.assign(&dir);
		self.file.assign_capped(path, max_path);
	}

	/// The Civ3 install folder, found on first use and kept in its field,
	/// with a '\' at the end. The byte before civ3_folder is from_saved_game.
	/// Where the install root is not found it reports the error, which
	/// reaches the interface.
	pub fn get_civ3_folder<'a>(cx: &'a mut Cx<'_>) -> &'a [u8] {
		let before = cx.gs.scenario.from_saved_game;
		folder(cx, Install::civ3, before)
	}

	/// The PTW install folder, the same way. The byte before ptw_folder is
	/// civ3_folder's last.
	pub fn get_ptw_folder<'a>(cx: &'a mut Cx<'_>) -> &'a [u8] {
		let before = cx.gs.scenario.civ3_folder[max_path - 1];
		folder(cx, Install::ptw, before)
	}

	/// Locates a scenario file matching path's Adler-32 across the scenario
	/// search folders. The original's buffer is MAX_PATH bytes, which a
	/// folder, "Scenarios\\" and a long file name overrun; this one holds the
	/// longest of them. It asks for the install folders, which may report
	/// their error to the interface.
	pub fn find_folder(cx: &mut Cx<'_>, path: &[u8]) {
		let mut local = FixedString::<finder_size>::new();
		let sum = file_adler32(path);
		let name = text(path);
		let base = match name.iter().rposition(|&c| c == b'\\') {
			Some(at) => name[at + 1..].to_vec(),
			None => name.clone(),
		};
		let mut same_file = |candidate: &[u8]| {
			local.assign(candidate);
			exists(local.view()) && file_adler32(local.view()) == sum
		};
		let found = same_file(&name)
			|| same_file(&joined(&[scenarios, &base]))
			|| {
				let ptw = text(Scenario::get_ptw_folder(cx));
				same_file(&joined(&[&ptw, scenarios, &base]))
			}
			|| {
				let civ3 = text(Scenario::get_civ3_folder(cx));
				same_file(&joined(&[&civ3, scenarios, &base]))
			};
		if !found {
			local[0] = 0;
		}
		cx.gs.scenario.set_folder(local.view());
	}

	/// Resolves `name` across the scenario, current, PTW, and base Civ3
	/// folders into the scenario's `found`.
	pub fn resolve<'a>(cx: &'a mut Cx<'_>, name: &[u8], fatal: bool) -> &'a [u8] {
		let file = text(name);
		let try_at = |cx: &mut Cx<'_>, candidate: &[u8]| {
			put_found(&mut cx.gs.scenario, &joined(&[candidate, &file]))
				&& exists(cx.gs.scenario.found.view())
		};
		// A folder and the file: a '\' between them where the folder has
		// none at its end, or, for an empty one, where the byte before the
		// buffer is none. The byte before found is load_path's last.
		let r#in = |cx: &mut Cx<'_>, dir: &[u8]| {
			let before = cx.gs.scenario.load_path[max_path - 1];
			let mut dir = dir.to_vec();
			let last = dir.last().copied().unwrap_or(before);
			if last != b'\\' {
				dir.push(b'\\');
			}
			try_at(cx, &dir)
		};
		let dir = cx.gs.scenario.path.view().to_vec();
		if !dir.is_empty() {
			// The search folders are in the folder's parent: the original
			// copies the folder and cuts it at its last '\' but one, or wholly
			// where it does not end in one, before it adds the search folder.
			let list = cx.gs.scenario.game_setup.search_folders.view().to_vec();
			let mut parent: &[u8] = b"";
			if dir.len() >= 2
				&& dir.last() == Some(&b'\\')
				&& let Some(cut) = dir[..dir.len() - 1].iter().rposition(|&c| c == b'\\')
			{
				parent = &dir[..cut + 1];
			}
			let mut at = 0;
			while at < list.len() {
				let end = list[at..]
					.iter()
					.position(|&c| c == b';')
					.map_or(list.len(), |k| at + k);
				let found = &mut cx.gs.scenario.found;
				found.assign_truncated(&dir);
				if dir.last() == Some(&b'\\') {
					found[dir.len() - 1] = 0;
				}
				found[parent.len()] = 0;
				if r#in(cx, &joined(&[parent, &list[at..end]])) {
					return cx.gs.scenario.found.view();
				}
				at = end + 1;
			}
			if r#in(cx, &dir) {
				return cx.gs.scenario.found.view();
			}
		}
		// The fantasy folder is the scenario's GAME section's too, which the
		// resolver clears before each search that gets this far.
		let search_path = &mut cx.gs.scenario.game_setup.search_path;
		search_path.data_mut().fill(0);
		if cx.gs.scenario.game_setup.fantasy_mode == 1 {
			cx.gs.scenario.game_setup.search_path.assign(b"Fantasy");
			if r#in(cx, b"Fantasy") {
				return cx.gs.scenario.found.view();
			}
		}
		if try_at(cx, b"") {
			return cx.gs.scenario.found.view();
		}
		let ptw = text(Scenario::get_ptw_folder(cx));
		if try_at(cx, &ptw) {
			return cx.gs.scenario.found.view();
		}
		let civ3 = text(Scenario::get_civ3_folder(cx));
		if try_at(cx, &civ3) {
			return cx.gs.scenario.found.view();
		}
		put_found(&mut cx.gs.scenario, &file);
		if fatal {
			text_param_string(cx.es, 0, name, -1, -1);
			cx.ui.error(cx.gs, cx.es, error_not_found, 1);
		}
		cx.gs.scenario.found.view()
	}
}

/// The path `name` resolves to before the scenario is constructed, as the
/// scenario's resolve finds it in the scenario's zero storage (its static
/// constructor runs after the campaign record's, which reads its labels).
///
/// The scenario's storage is zero there: no folder, so no search folders;
/// fantasy mode off; no install folder asked for yet. So the search tries
/// the name as it is, then in Play the World's folder and Civilization
/// III's, and takes the name where none has it. The found path is a buffer
/// of its own: the original's lands in the scenario's `found` and folder
/// fields, which the start-up's resolve of the same file on the constructed
/// scenario (labels_load) writes again with the same paths before anything
/// reads them.
pub fn resolve_before_scenario<'a>(cx: &'a mut Cx<'_>, name: &[u8], fatal: bool) -> &'a [u8] {
	let file = text(name);
	let try_at = |cx: &mut Cx<'_>, candidate: &[u8]| {
		let found = &mut cx.gs.resolved_before_scenario;
		found.assign(&joined(&[candidate, &file]));
		exists(found.view())
	};
	let install_folder = |cx: &mut Cx<'_>, set: fn(&mut [u8]) -> bool| {
		let mut folder = FixedString::<max_path>::new();
		if !set(folder.data_mut()) {
			cx.ui.error(cx.gs, cx.es, error_installation, 1);
		}
		let n = folder.size();
		if n == 0 || folder[n - 1] != b'\\' {
			folder.append(b"\\");
		}
		text(folder.view())
	};
	if try_at(cx, b"") {
		return cx.gs.resolved_before_scenario.view();
	}
	let ptw = install_folder(cx, ptw_folder);
	if try_at(cx, &ptw) {
		return cx.gs.resolved_before_scenario.view();
	}
	let civ3 = install_folder(cx, civ3_folder);
	if try_at(cx, &civ3) {
		return cx.gs.resolved_before_scenario.view();
	}
	cx.gs.resolved_before_scenario.assign(&file);
	if fatal {
		text_param_string(cx.es, 0, name, -1, -1);
		cx.ui.error(cx.gs, cx.es, error_not_found, 1);
	}
	cx.gs.resolved_before_scenario.view()
}

/// The Adler-32 of the file at `path`, 1 for one that cannot be opened.
pub fn file_adler32(path: &[u8]) -> u32 {
	const block_size: u32 = 0x1000;
	const base: u32 = 65521;
	let mut block = vec![0u8; block_size as usize];
	let mut sum: u32 = 1;
	if let Some(mut stream) = fopen(path, str_rb.get()) {
		loop {
			let n = fread(&mut block, 1, block_size, &mut stream);
			if n == 0 {
				break;
			}
			let mut a = sum & 0xffff;
			let mut b = sum >> 16;
			for &byte in &block[..n as usize] {
				a = (u32::from(byte) + a) % base;
				b = (b + a) % base;
			}
			sum = b << 16 | a;
		}
		fclose(stream);
	}
	sum
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::testing::{files, guest};

	/// Expected results of calling `set_folder` sequentially on one scenario:
	/// resulting folder, file, and whether the folder changed.
	#[test]
	fn set_folder_cuts_the_name_at_its_last_dot() {
		let mut scenario: Box<Scenario> = Box::default();
		let cases: [(&[u8], &[u8], &[u8], u8); 8] = [
			(b"", b"", b"", 0),
			(
				b"Scenarios\\Rome.biq",
				b"Scenarios\\Rome\\",
				b"Scenarios\\Rome.biq",
				1,
			),
			(
				b"C:\\Civ3\\Conquests\\Scenarios\\",
				b"C:\\Civ3\\Conquests\\Scenarios\\",
				b"C:\\Civ3\\Conquests\\Scenarios\\",
				1,
			),
			(b"foo.bar\\baz", b"foo\\", b"foo.bar\\baz", 1),
			(b"noext", b"noext\\", b"noext", 1),
			(b"a.b.c", b"a.b\\", b"a.b.c", 1),
			(b"MiXeD\\Case.BIQ", b"MiXeD\\Case\\", b"MiXeD\\Case.BIQ", 1),
			(b"mixed\\case.biq", b"MiXeD\\Case\\", b"MiXeD\\Case.BIQ", 0),
		];
		for (path, folder, file, changed) in cases {
			scenario.set_folder(path);
			assert_eq!(scenario.path.view(), folder);
			assert_eq!(scenario.file.view(), file);
			assert_eq!(scenario.path_changed, changed);
		}
	}

	#[test]
	fn install_folders_need_room_for_their_nul() {
		let mut buffer = [0xffu8; max_path];
		assert!(civ3_folder(&mut buffer));
		assert_eq!(cstr::view(&buffer), INSTALL);
		assert!(ptw_folder(&mut buffer));
		assert_eq!(cstr::view(&buffer), [INSTALL, b"\\civ3PTW"].concat());
		let mut short = vec![0xffu8; INSTALL.len()];
		assert!(!civ3_folder(&mut short));
		assert!(short.iter().all(|&b| b == 0xff));
	}

	/// The sums zlib's adler32 gives the same bytes, over blocks of the
	/// buffer's 0x1000 and the end of a block.
	#[test]
	fn file_adler32_sums_the_whole_file() {
		let pattern: Vec<u8> = (0..10000u32).map(|i| ((i * 7 + 3) % 251) as u8).collect();
		let install = tempfile::tempdir().unwrap();
		let folder = install.path().join("Conquests");
		std::fs::create_dir_all(&folder).unwrap();
		let contents: [(&str, Vec<u8>); 4] = [
			("wiki", b"Wikipedia".to_vec()),
			("empty", Vec::new()),
			("pattern", pattern),
			("ones", vec![0xff; 5000]),
		];
		for (name, bytes) in &contents {
			std::fs::write(folder.join(name), bytes).unwrap();
		}
		let _files = files(install.path(), None);
		let name = |n: &str| guest(&folder.join(n));
		assert_eq!(file_adler32(&name("wiki")), 0x11e6_0398);
		assert_eq!(file_adler32(&name("empty")), 1);
		assert_eq!(file_adler32(&name("missing")), 1);
		assert_eq!(file_adler32(&name("pattern")), 0x7bcb_1246);
		assert_eq!(file_adler32(&name("ones")), 0x54b2_7596);
		assert!(exists(&name("wiki")) && !exists(&name("missing")));
	}
}
