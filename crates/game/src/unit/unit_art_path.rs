//! A unit type's animation's INI (scenario_unit_art_path, 0x00598a90):
//! Art\Units\<folder>\<folder>.INI, its folder the line after its entry in
//! Text\PediaIcons.txt, ANIMNAME_<the type's Civilopedia entry>_<the era's>,
//! else without the era. A king's or a flag unit's on a holiday is the
//! holiday's folder where its INI is there. A unit's (unit_animation_path,
//! 0x00598e60) looks first for a scientific leader's entries (_SCI_<era>,
//! _SCI) and for a unit of another people than its owner's (_SLAVE_<era>,
//! _SLAVE).

use civ3_base::literals::Text;
use civ3_base::literals::source::{str_backslash, str_pedia_icons, str_pedia_icons_missing_entry};
use civ3_base::text::cstr;
use civ3_engine::files::{text_open, text_read_line};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::text::text_fields::text_close;

use crate::biq::unit_type::UnitType;
use crate::image_strings::{
	str_holiday_unit_folders_0, str_holiday_unit_folders_1, str_holiday_unit_folders_2,
	str_holiday_unit_folders_3,
};
use crate::scenario::Scenario;
use crate::source_literals::{str_pedia_separator, str_unit_icon_scientific};
use crate::state::{Cx, scenario};
use crate::unit::{Unit, UnitRef};

civ3_base::string!(str_anim_name = b"ANIMNAME_");
civ3_base::string!(str_anim_scientific_era = b"_SCI_");
civ3_base::string!(str_anim_slave = b"_SLAVE");
civ3_base::string!(str_anim_slave_era = b"_SLAVE_");
civ3_base::string!(str_art_units = b"Art\\Units\\");
civ3_base::string!(str_ini_extension = b".INI");

/// holiday_unit_folders (0x0072d9d0), which nothing writes.
const holiday_unit_folders: [Text; 4] = [
	str_holiday_unit_folders_0,
	str_holiday_unit_folders_1,
	str_holiday_unit_folders_2,
	str_holiday_unit_folders_3,
];

/// The holidays' folders, by GetLocalTime's month and day: The King on 8
/// January, the Leprechaun on 17 March, the Zombie on 31 October and Santa
/// on 25 December; none on other days.
fn holiday_folder(month: u16, day: u16) -> Option<&'static [u8]> {
	let folder = |k: usize| Some(holiday_unit_folders[k].get());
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
	cstr::copy(out, str_art_units.get());
	cstr::append(out, folder);
	cstr::append(out, str_backslash.get());
	cstr::append(out, folder);
	cstr::append(out, str_ini_extension.get());
}

/// The holiday's folder for a king or a flag unit, where its INI is there
/// (the scenario's search, not fatal, and _access's test for reading),
/// with its path in `out`.
fn holiday_for(cx: &mut Cx<'_>, t: i32, out: &mut [u8]) -> Option<&'static [u8]> {
	let r#type = scenario::unit_type(cx.gs, t);
	if !r#type.has_ability(UnitType::king as i32) && !r#type.has_ability(UnitType::flag_unit as i32)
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
	cx.ui
		.error(cx.gs, cx.es, str_pedia_icons_missing_entry.get(), 1);
}

/// A player's race as the art's path reads it.
fn race_of(cx: &Cx<'_>, player: i32) -> i32 {
	cx.gs.players[player as usize].race
}

impl Scenario {
	/// (type, era, out, player): the path into `out`; whether the entry of the
	/// era was found. Where neither entry is, an error says so and `out` keeps
	/// the second key. The text file is closed only where its line was read,
	/// and after a holiday's folder too.
	pub fn type_art_path(
		cx: &mut Cx<'_>,
		r#type: i32,
		era: i32,
		output: &mut [u8],
		player: i32,
	) -> bool {
		let mut folder: Option<Vec<u8>> = holiday_for(cx, r#type, output).map(<[u8]>::to_vec);
		let mut found = false;
		if folder.is_none() {
			let file = Scenario::resolve(cx, str_pedia_icons.get(), true).to_vec();
			let entry = scenario::unit_type(cx.gs, r#type).civilopedia_entry;
			let key = |out: &mut [u8]| {
				cstr::copy(out, str_anim_name.get());
				cstr::append(out, entry.view());
			};
			key(output);
			cstr::append(output, str_pedia_separator.get());
			let era_entry = scenario::record(&cx.gs.scenario.eras, era).civilopedia_entry;
			cstr::append(output, era_entry.view());
			if open(cx, &file, output) {
				found = true;
				folder = line(cx);
			} else {
				key(output);
				if open(cx, &file, output) {
					folder = line(cx);
				} else {
					missing_entry(cx, &file, output);
				}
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

	/// (unit, era, out, player): the path of the unit's animation's INI into
	/// `out`, as scenario_unit_art_path's of its type, but before its type's
	/// entries a scientific leader's (_SCI_<era>, else _SCI) and, for a unit
	/// whose people is not its owner's, a slave's (_SLAVE_<era>, else _SLAVE),
	/// where their line is there. Whether an entry of the era was found: only
	/// those of the era say so. The icons' file is resolved again for each.
	pub fn animation_path(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		era: i32,
		output: &mut [u8],
		player: i32,
	) -> bool {
		let r#type = cx.gs.units[unit].r#type;
		let mut folder: Option<Vec<u8>> = holiday_for(cx, r#type, output).map(<[u8]>::to_vec);
		let mut found = false;
		if folder.is_none() {
			let entry = scenario::unit_type(cx.gs, r#type).civilopedia_entry;
			let era_entry = scenario::record(&cx.gs.scenario.eras, era).civilopedia_entry;
			let icons =
				|cx: &mut Cx<'_>| Scenario::resolve(cx, str_pedia_icons.get(), true).to_vec();
			let key = |out: &mut [u8], suffix: Option<&[u8]>| {
				cstr::copy(out, str_anim_name.get());
				cstr::append(out, entry.view());
				if let Some(suffix) = suffix {
					cstr::append(out, suffix);
				}
			};
			let with_era = |out: &mut [u8], suffix: &[u8]| {
				key(out, Some(suffix));
				cstr::append(out, era_entry.view());
			};
			// A variant's entries: the era's, else the one without it.
			let variant = |cx: &mut Cx<'_>,
			               out: &mut [u8],
			               era_suffix: &[u8],
			               suffix: &[u8],
			               found: &mut bool,
			               folder: &mut Option<Vec<u8>>| {
				let file = icons(cx);
				with_era(out, era_suffix);
				if open(cx, &file, out) {
					*found = true;
					*folder = line(cx);
					return;
				}
				key(out, Some(suffix));
				if open(cx, &file, out) {
					*folder = line(cx);
				}
			};
			if Unit::is_scientific_leader(cx.gs, unit) {
				variant(
					cx,
					output,
					str_anim_scientific_era.get(),
					str_unit_icon_scientific.get(),
					&mut found,
					&mut folder,
				);
			}
			let (race, owner) = (cx.gs.units[unit].race, cx.gs.units[unit].owner);
			if folder.is_none() && race != race_of(cx, owner) {
				variant(
					cx,
					output,
					str_anim_slave_era.get(),
					str_anim_slave.get(),
					&mut found,
					&mut folder,
				);
			}
			if folder.is_none() {
				let file = icons(cx);
				with_era(output, str_pedia_separator.get());
				if open(cx, &file, output) {
					found = true;
				} else {
					key(output, None);
					if !open(cx, &file, output) {
						missing_entry(cx, &file, output);
						return found;
					}
				}
				folder = line(cx);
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
	/// entry in the install's Conquests icons file (comparing the digest of
	/// `"type era found path"` lines). Without `CIV3_DIR` the test does nothing.
	#[test]
	fn the_installs_type_paths_as_the_cpp() {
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
					let mut t = UnitType::default();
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
				let found = Scenario::type_art_path(&mut cx, t, era, &mut path, 0);
				out.extend_from_slice(format!("{t} {era} {} ", u8::from(found)).as_bytes());
				out.extend_from_slice(cstr::view(&path));
				out.push(b'\n');
			}
		}
		let digest = civ3_base::hash::fnv1a64(&out, civ3_base::hash::FNV_BASIS);
		assert!(ui.errors.is_empty(), "every entry is the file's");
		assert_eq!(
			(entries.len(), out.len(), digest),
			(126, 21900, 0x04ed_728a_eb5a_7e91)
		);
	}
}
