//! Check each distinct unit folder once per rule. Multiple eras can share
//! a folder, and the game can select different art for captured units and
//! scientific leaders.
use super::{Art, Gallery, Preview, Scenario, cp1252, vfs};
use civ3_engine::ini_file::IniReader;
use std::collections::HashSet;

pub(super) fn check(
	art: &mut Art<'_>,
	gallery: &Gallery,
	key: &str,
	eras: &[(String, String)],
	base_field: Preview,
	mut report: impl FnMut(Preview, String),
) {
	let mut seen = HashSet::new();
	let base = format!("ANIMNAME_{key}");
	for (suffix, variant) in [
		("", ""),
		("_SLAVE", "Captured · "),
		("_SCI", "Scientific leader · "),
	] {
		let code = format!("{base}{suffix}");
		for (era, entry) in eras {
			let specific = format!("{code}_{entry}");
			let (selected, label) = if gallery.installed(&specific) {
				(&specific, format!("{variant}{era} · "))
			} else if suffix.is_empty() || gallery.installed(&code) {
				(&code, variant.to_string())
			} else {
				continue;
			};
			let field = if selected == &base {
				base_field
			} else {
				Preview::Pedia
			};
			let Some(folder) = gallery.file(selected, 0) else {
				if seen.insert(selected.clone()) {
					report(field, format!("{label}No animation folder for {selected}."));
				}
				continue;
			};
			if seen.insert(folder.to_ascii_lowercase()) {
				check_folder(art, folder, |issue| {
					report(field, format!("{label}{issue}"))
				});
			}
		}
	}
}

fn resolve<'a>(art: &'a mut Art<'_>, name: &str) -> Option<&'a [u8]> {
	let path = Scenario::resolve(&mut art.cx, &cp1252::from_utf8(name.as_bytes()), false);
	vfs::resolve(path)?.is_file().then_some(path)
}

fn check_folder(art: &mut Art<'_>, folder: &str, mut report: impl FnMut(String)) {
	let dir = format!(r"Art\Units\{folder}\");
	let name = format!("{dir}{folder}.INI");
	let Some(path) = resolve(art, &name) else {
		report(format!("Cannot find {name}"));
		return;
	};
	let mut ini = IniReader::new(path);
	let actions = art.cx.es.animation_kind_names.map(|a| a.get());
	ini.select_section(b"Palette");
	let palette = art.unit_file(&mut ini, b"PALETTE");
	if !palette.is_empty() {
		let path = format!("{dir}{}", cp1252::to_utf8(&palette));
		if resolve(art, &path).is_none() {
			report(format!("Palette · Cannot find {path}"));
		}
	}

	ini.select_section(b"Animations");
	for key in actions {
		let file = art.unit_file(&mut ini, key);
		if file.is_empty() {
			if key == b"DEFAULT" {
				report(format!("{name} has no default animation."));
			}
			continue;
		}
		let path = format!("{dir}{}", cp1252::to_utf8(&file));
		if let Some(problem) = super::check::animation_problem(art, &path) {
			report(format!("{} animation · {problem}", cp1252::to_utf8(key)));
		}
	}

	ini.select_section(b"Sound Effects");
	for key in actions {
		let file = art.unit_file(&mut ini, key);
		if file.is_empty() {
			continue;
		}
		let action = cp1252::to_utf8(key);
		let file_name = format!("{dir}{}", cp1252::to_utf8(&file));
		let Some(path) = resolve(art, &file_name) else {
			report(format!("{action} sound · Cannot find {file_name}"));
			continue;
		};
		// The engine tests the INI value for this substring anywhere in the name.
		let amb = file.windows(3).any(|s| s == b"amb");
		match civ3_audio::check_unit_sound(path, amb) {
			Ok(samples) => {
				for sample in samples {
					report(format!(
						"{action} sound · {file_name} · Cannot load sample {}",
						cp1252::to_utf8(&sample)
					));
				}
			}
			Err(_) => report(format!("{action} sound · Cannot load {file_name}")),
		}
	}
	ini.destruct();
}
