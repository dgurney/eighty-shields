//! A unit type's animation's INI (scenario_unit_art_path, 0x00598a90):
//! Art\Units\<folder>\<folder>.INI, its folder the line after its entry in
//! Text\PediaIcons.txt, ANIMNAME_<the type's Civilopedia entry>_<the era's>,
//! else without the era. A king's or a flag unit's on a holiday is the
//! holiday's folder where its INI is there. A unit's (unit_animation_path,
//! 0x00598e60) looks first for a scientific leader's entries (_SCI_<era>,
//! _SCI) and for a unit of another people than its owner's (_SLAVE_<era>,
//! _SLAVE).

use civ3_base::literals::Text;
use civ3_base::literals::source::{STR_BACKSLASH, STR_PEDIA_ICONS, STR_PEDIA_ICONS_MISSING_ENTRY};
use civ3_base::text::cstr;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::text::text_fields::text_close;

use crate::biq::unit_type::UnitPrototype;
use crate::image_strings::{
	STR_HOLIDAY_UNIT_FOLDERS_0, STR_HOLIDAY_UNIT_FOLDERS_1, STR_HOLIDAY_UNIT_FOLDERS_2,
	STR_HOLIDAY_UNIT_FOLDERS_3,
};
use crate::scenario::Scenario;
use crate::source_literals::{STR_PEDIA_SEPARATOR, STR_UNIT_ICON_SCIENTIFIC};
use crate::state::{Cx, scenario};
use crate::unit::{Unit, UnitRef};

const STR_ANIM_NAME: &[u8] = b"ANIMNAME_";
const STR_ANIM_SCIENTIFIC_ERA: &[u8] = b"_SCI_";
const STR_ANIM_SLAVE: &[u8] = b"_SLAVE";
const STR_ANIM_SLAVE_ERA: &[u8] = b"_SLAVE_";
const STR_ART_UNITS: &[u8] = b"Art\\Units\\";
const STR_INI_EXTENSION: &[u8] = b".INI";

/// holiday_unit_folders (0x0072d9d0), which nothing writes.
const HOLIDAY_UNIT_FOLDERS: [Text; 4] = [
	STR_HOLIDAY_UNIT_FOLDERS_0,
	STR_HOLIDAY_UNIT_FOLDERS_1,
	STR_HOLIDAY_UNIT_FOLDERS_2,
	STR_HOLIDAY_UNIT_FOLDERS_3,
];

/// The holidays' folders, by GetLocalTime's month and day: The King on 8
/// January, the Leprechaun on 17 March, the Zombie on 31 October and Santa
/// on 25 December; none on other days.
fn holiday_folder(month: u16, day: u16) -> Option<&'static [u8]> {
	let folder = |k: usize| Some(HOLIDAY_UNIT_FOLDERS[k].get());
	match month {
		1 if day == 8 => folder(0),
		3 if day == 17 => folder(3),
		10 if day == 31 => folder(2),
		12 if day == 25 => folder(1),
		_ => None,
	}
}

/// The holiday folder follows the local date.
fn holiday_today() -> Option<&'static [u8]> {
	let time = civ3_core::timer::local_time();
	holiday_folder((time.month + 1) as u16, time.day as u16)
}

/// Art\Units\<folder>\<folder>.INI.
fn ini_path(out: &mut [u8], folder: &[u8]) {
	cstr::copy(out, STR_ART_UNITS);
	cstr::append(out, folder);
	cstr::append(out, STR_BACKSLASH);
	cstr::append(out, folder);
	cstr::append(out, STR_INI_EXTENSION);
}

/// The holiday's folder for a king or a flag unit, where its INI is there
/// (the scenario's search, not fatal, and _access's test for reading),
/// with its path in `out`.
fn holiday_for(cx: &mut Cx<'_>, t: i32, out: &mut [u8]) -> Option<&'static [u8]> {
	let r#type = scenario::unit_type(cx.gs, t);
	if !r#type.has_ability(UnitPrototype::KING as i32)
		&& !r#type.has_ability(UnitPrototype::FLAG_UNIT as i32)
	{
		return None;
	}
	let folder = holiday_today()?;
	ini_path(out, folder);
	let path = Scenario::resolve(cx, cstr::view(out), false).to_vec();
	civ3_io::file::attributes(civ3_base::text::until_nul(&path))
		.is_ok()
		.then_some(folder)
}

/// The icons' file's line after the key in `out`, or none where the key's
/// entry is not there; a copy, as the reader's next line overwrites it.
fn open(cx: &mut Cx<'_>, file: &[u8], out: &[u8]) -> bool {
	!text_open(cx.es, Some(file), Some(cstr::view(out)))
}

fn line(cx: &mut Cx<'_>) -> Option<Vec<u8>> {
	text_read_line(cx.es).map(<[u8]>::to_vec)
}

/// The error of an entry not in the icons' file: the file and the key.
fn missing_entry(cx: &mut Cx<'_>, file: &[u8], out: &[u8]) {
	let none = 0xffff_ffffu32 as i32;
	text_param_string(cx.es, 0, file, none, none);
	text_param_string(cx.es, 1, cstr::view(out), none, none);
	cx.ui.error(cx.gs, cx.es, STR_PEDIA_ICONS_MISSING_ENTRY, 1);
}

fn unit_folder(cx: &mut Cx<'_>, file: &[u8], key: &[u8]) -> Option<Vec<u8>> {
	if open(cx, file, key) {
		return line(cx);
	}
	if let Some(folder) = cx.gs.extra_icon(cstr::view(key), 0) {
		return Some(folder.to_vec());
	}
	missing_entry(cx, file, key);
	None
}

/// A player's race as the art's path reads it.
fn race_of(cx: &Cx<'_>, player: i32) -> i32 {
	cx.gs.players[player as usize].race
}

impl Scenario {
	/// (type, era, out): the path into `out`; whether the entry of the
	/// era was found. Where neither entry is, an error says so and `out` keeps
	/// the second key. The text file is closed only where its line was read,
	/// and after a holiday's folder too.
	pub fn type_art_path(cx: &mut Cx<'_>, r#type: i32, era: i32, output: &mut [u8]) -> bool {
		let mut folder: Option<Vec<u8>> = holiday_for(cx, r#type, output).map(<[u8]>::to_vec);
		let mut found = false;
		if folder.is_none() {
			let file = Scenario::resolve(cx, STR_PEDIA_ICONS, true).to_vec();
			let entry = scenario::unit_type(cx.gs, r#type).civilopedia_entry;
			let key = |out: &mut [u8]| {
				cstr::copy(out, STR_ANIM_NAME);
				cstr::append(out, entry.view());
			};
			key(output);
			cstr::append(output, STR_PEDIA_SEPARATOR);
			let era_entry = scenario::record(cx.gs.scenario.eras.as_deref(), era).civilopedia_entry;
			cstr::append(output, era_entry.view());
			if open(cx, &file, output) {
				found = true;
				folder = line(cx);
			} else {
				key(output);
				folder = unit_folder(cx, &file, output);
			}
			if folder.is_none() {
				return found;
			}
		}
		let folder = folder.expect("a folder, from the holiday or the icons' line");
		ini_path(output, &folder);
		text_close(cx.es);
		found
	}

	/// (unit, era, out): the path of the unit's animation's INI into
	/// `out`, as scenario_unit_art_path's of its type, but before its type's
	/// entries a scientific leader's (_SCI_<era>, else _SCI) and, for a unit
	/// whose people is not its owner's, a slave's (_SLAVE_<era>, else _SLAVE),
	/// where their line is there. Whether an entry of the era was found: only
	/// those of the era say so. The icons' file is resolved again for each.
	pub fn animation_path(cx: &mut Cx<'_>, unit: UnitRef, era: i32, output: &mut [u8]) -> bool {
		let r#type = cx.gs.units[unit].r#type;
		let mut folder: Option<Vec<u8>> = holiday_for(cx, r#type, output).map(<[u8]>::to_vec);
		let mut found = false;
		if folder.is_none() {
			let entry = scenario::unit_type(cx.gs, r#type).civilopedia_entry;
			let era_entry = scenario::record(cx.gs.scenario.eras.as_deref(), era).civilopedia_entry;
			let icons = |cx: &mut Cx<'_>| Scenario::resolve(cx, STR_PEDIA_ICONS, true).to_vec();
			let key = |out: &mut [u8], suffix: Option<&[u8]>| {
				cstr::copy(out, STR_ANIM_NAME);
				cstr::append(out, entry.view());
				if let Some(suffix) = suffix {
					cstr::append(out, suffix);
				}
			};
			let with_era = |out: &mut [u8], suffix: &[u8]| {
				key(out, Some(suffix));
				cstr::append(out, era_entry.view());
			};
			// A variant's entries: the era's, else the one without it. Whether
			// the era's was there, and the line after the entry found.
			let variant = |cx: &mut Cx<'_>, out: &mut [u8], era_suffix: &[u8], suffix: &[u8]| {
				let file = icons(cx);
				with_era(out, era_suffix);
				if open(cx, &file, out) {
					return (true, line(cx));
				}
				key(out, Some(suffix));
				(false, if open(cx, &file, out) { line(cx) } else { None })
			};
			if Unit::is_scientific_leader(cx.gs, unit) {
				let (of_era, line) = variant(
					cx,
					output,
					STR_ANIM_SCIENTIFIC_ERA,
					STR_UNIT_ICON_SCIENTIFIC,
				);
				found |= of_era;
				folder = line;
			}
			let (race, owner) = (cx.gs.units[unit].race, cx.gs.units[unit].owner);
			if folder.is_none() && race != race_of(cx, owner) {
				let (of_era, line) = variant(cx, output, STR_ANIM_SLAVE_ERA, STR_ANIM_SLAVE);
				found |= of_era;
				folder = line;
			}
			if folder.is_none() {
				let file = icons(cx);
				with_era(output, STR_PEDIA_SEPARATOR);
				if open(cx, &file, output) {
					found = true;
					folder = line(cx);
				} else {
					key(output, None);
					folder = unit_folder(cx, &file, output);
				}
				if folder.is_none() {
					return found;
				}
			}
		}
		let folder = folder.expect("a folder, from the holiday or the icons' line");
		ini_path(output, &folder);
		text_close(cx.es);
		found
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn holidays() {
		assert_eq!(holiday_folder(1, 8), Some(&b"The King"[..]));
		assert_eq!(holiday_folder(3, 17), Some(&b"Leprechaun"[..]));
		assert_eq!(holiday_folder(10, 31), Some(&b"Zombie"[..]));
		assert_eq!(holiday_folder(12, 25), Some(&b"Santa"[..]));
		assert_eq!(holiday_folder(12, 24), None);
		assert_eq!(holiday_folder(7, 8), None);
	}

	#[test]
	fn ini_paths() {
		let mut out = [0u8; 64];
		ini_path(&mut out, b"Warrior");
		assert_eq!(cstr::view(&out), b"Art\\Units\\Warrior\\Warrior.INI");
	}

	/// A scratch folder of the test's own, removed when it ends.
	struct Scratch(std::path::PathBuf);

	impl Drop for Scratch {
		fn drop(&mut self) {
			let _ = std::fs::remove_dir_all(&self.0);
		}
	}

	/// Checks `type_art_path` across all four eras for every `#ANIMNAME_` unit
	/// entry in the install's Conquests icons file against every
	/// `"type era found path"` line in `unit_type_paths_expected.txt`. Without
	/// `CIV3_DIR` the test does nothing.
	#[test]
	fn install_unit_type_paths_match_expected() {
		use civ3_engine::state::EngineState;

		use crate::biq::era::Era;
		use crate::state::GameState;
		use crate::testing::{Headless, files};

		let Some(install) = std::env::var_os("CIV3_DIR") else {
			return;
		};
		let install = std::fs::canonicalize(install).unwrap();
		let scratch =
			Scratch(std::env::temp_dir().join(format!("civ3-art-path-{}", std::process::id())));
		std::fs::create_dir_all(&scratch.0).unwrap();
		let _files = files(&install, Some(&scratch.0));

		let icons = std::fs::read(install.join("Conquests/Text/PediaIcons.txt")).unwrap();
		let mut entries: Vec<Vec<u8>> = Vec::new();
		for line in icons.split(|&b| b == b'\n') {
			let line = line.strip_suffix(b"\r").unwrap_or(line);
			let Some(mut e) = line.strip_prefix(b"#ANIMNAME_") else {
				continue;
			};
			if let Some(at) = e.windows(6).position(|w| w == b"_ERAS_") {
				e = &e[..at];
			}
			for variant in [&b"_SCI"[..], b"_SLAVE"] {
				if e.len() > variant.len() && e.ends_with(variant) {
					e = &e[..e.len() - variant.len()];
				}
			}
			if !entries.iter().any(|x| x == e) && e.len() < 32 {
				entries.push(e.to_vec());
			}
		}

		let mut es = Box::new(EngineState::new());
		// The global text reader as its static constructor makes it.
		civ3_engine::text::text_fields::text_reader_global_construct(&mut es);
		let mut gs = GameState::new(&mut es);
		let mut ui = Headless::default();
		gs.scenario.unit_types = Some(
			entries
				.iter()
				.map(|e| {
					let mut t = UnitPrototype::default();
					t.civilopedia_entry.assign(e);
					t
				})
				.collect(),
		);
		gs.scenario.unit_type_count = entries.len() as i32;
		gs.scenario.eras = Some(
			[
				&b"ERAS_Ancient_Times"[..],
				b"ERAS_Middle_Ages",
				b"ERAS_Industrial_Age",
				b"ERAS_Modern_Era",
			]
			.iter()
			.map(|name| {
				let mut era = Era::default();
				era.civilopedia_entry.assign(name);
				era
			})
			.collect(),
		);
		let mut cx = Cx {
			gs: &mut gs,
			es: &mut es,
			ui: &mut ui,
		};
		let mut out = Vec::new();
		for t in 0..entries.len() as i32 {
			for era in 0..4 {
				let mut path = [0u8; 0x1000];
				let found = Scenario::type_art_path(&mut cx, t, era, &mut path);
				out.extend_from_slice(format!("{t} {era} {} ", u8::from(found)).as_bytes());
				out.extend_from_slice(cstr::view(&path));
				out.push(b'\n');
			}
		}
		assert!(ui.errors.is_empty(), "every entry is the file's");
		crate::testing::assert_expected(
			"unit_type_paths_expected.txt",
			std::str::from_utf8(&out).unwrap(),
			include_str!("unit_type_paths_expected.txt"),
		);
	}
}
