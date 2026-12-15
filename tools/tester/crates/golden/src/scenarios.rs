//! A replay's picker previews files as the selection changes. Even a file
//! that isn't played can change the next game's state. CampaignRecord.hof
//! also depends on the campaign filenames at startup, before any clicks.

use crate::save::sha256;
use std::fs;
use std::os::unix::fs::symlink;
use std::path::{Path, PathBuf};

const CAMPAIGNS: &str = "Conquests/Conquests";
const PICKERS: [&str; 4] = [
	CAMPAIGNS,
	"Scenarios",
	"civ3PTW/Scenarios",
	"Conquests/Scenarios",
];

struct Scenario<'a> {
	key: &'a str,
	hash: &'a str,
	path: &'a Path,
}

fn catalog() -> impl Iterator<Item = Scenario<'static>> {
	include_str!("scenarios.txt")
		.lines()
		.filter(|line| !line.is_empty() && !line.starts_with('#'))
		.map(|line| {
			let mut parts = line.splitn(3, ' ');
			Scenario {
				key: parts.next().unwrap(),
				hash: parts.next().unwrap(),
				path: Path::new(parts.next().unwrap()),
			}
		})
}

impl Scenario<'_> {
	// Civ-Content groups Conquests BIQs first, then the remaining BIQs
	// and BIXs, then BICs. Each group sorts by name without case.
	fn order(&self) -> (u8, std::ffi::OsString) {
		let group = match self.path.extension().unwrap().to_str().unwrap() {
			"biq" if self.path.starts_with("Conquests/Scenarios") => 0,
			"bic" => 2,
			_ => 1,
		};
		(group, self.path.file_name().unwrap().to_ascii_lowercase())
	}
}

/// The catalog fits on one page per picker, with one 30-pixel line per file.
pub fn click(key: &str) -> Result<String, String> {
	let target = catalog()
		.find(|s| s.key == key)
		.ok_or_else(|| format!("unknown scenario {key}"))?;
	let campaign = target.path.starts_with(CAMPAIGNS);
	let order = target.order();
	let row = catalog()
		.filter(|s| s.path.starts_with(CAMPAIGNS) == campaign && s.order() < order)
		.count();
	Ok(format!("click 180 {}", 127 + 30 * row))
}

fn is_scenario(path: &Path) -> bool {
	path.extension().is_some_and(|ext| {
		["biq", "bix", "bic"]
			.iter()
			.any(|e| ext.eq_ignore_ascii_case(e))
	}) && path.is_file()
}

/// Only the edition roots and picker folders need private directories.
/// Link the rest, including scenario art and text, to the real install.
/// Writes still go to each game's own overlay.
pub fn install(game: &Path, view: &Path) -> Result<(), String> {
	fs::create_dir(view).map_err(|e| format!("{}: {e}", view.display()))?;
	let result = populate(game, view, catalog().collect());
	if result.is_err() {
		let _ = fs::remove_dir_all(view);
	}
	result.map_err(|e| format!("{}: {e}", game.display()))
}

fn populate(game: &Path, view: &Path, mut missing: Vec<Scenario>) -> std::io::Result<()> {
	let game = game.canonicalize()?;
	for dir in PICKERS {
		fs::create_dir_all(view.join(dir))?;
	}
	let mut sources = Vec::new();
	link_assets(&game, view, Path::new(""), &mut sources)?;
	// On an unmodified install we needn't read any custom maps. Fall back
	// to scanning the other files when a stock scenario moved or was renamed.
	sources.sort_by_key(|p| !missing.iter().any(|s| p.ends_with(s.path)));
	for path in sources {
		if missing.is_empty() {
			break;
		}
		let hash = sha256(&fs::read(&path)?);
		if let Some(i) = missing.iter().position(|s| s.hash == hash) {
			symlink(&path, view.join(missing.swap_remove(i).path))?;
		}
	}
	if let Some(f) = missing.first() {
		return Err(std::io::Error::new(
			std::io::ErrorKind::NotFound,
			format!(
				"missing scenario for {} (SHA-256 {})",
				f.path.display(),
				f.hash
			),
		));
	}
	Ok(())
}

fn link_assets(
	game: &Path,
	view: &Path,
	dir: &Path,
	sources: &mut Vec<PathBuf>,
) -> std::io::Result<()> {
	let picker = PICKERS.iter().any(|p| dir == Path::new(p));
	for entry in fs::read_dir(game)? {
		let entry = entry?;
		let path = entry.path();
		let relative = dir.join(entry.file_name());
		// Directory names vary in case across editions, as in the game's VFS.
		if let Some(sub) = ["Conquests", "civ3PTW"]
			.into_iter()
			.chain(PICKERS)
			.find(|p| relative.as_os_str().eq_ignore_ascii_case(p))
		{
			link_assets(&path, view, Path::new(sub), sources)?;
			continue;
		}
		if is_scenario(&path) {
			sources.push(path.clone());
			if picker {
				continue;
			}
		}
		symlink(path, view.join(relative))?;
	}
	Ok(())
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn picker_names_are_unique_and_resolve_in_their_own_list() {
		let mut keys = std::collections::HashSet::new();
		let mut hashes = std::collections::HashSet::new();
		let mut clicks = std::collections::HashSet::new();
		for s in catalog() {
			assert!(keys.insert(s.key));
			assert!(clicks.insert((s.path.starts_with(CAMPAIGNS), click(s.key).unwrap())));
			assert!(hashes.insert(s.hash));
			assert_eq!(s.hash.len(), 64);
			assert!(
				PICKERS
					.iter()
					.any(|p| s.path.parent() == Some(Path::new(p)))
			);
		}
		assert!(click("unknown").is_err());
	}

	#[test]
	fn only_the_requested_bytes_reach_the_picker() {
		let temp = std::env::temp_dir().join(format!("golden-scenarios-{}", std::process::id()));
		let game = temp.join("game");
		let view = temp.join("view");
		let picker = game.join("conquests/SCENARIOS");
		fs::create_dir_all(picker.join("Modern/Art")).unwrap();
		fs::create_dir_all(game.join("Scenarios")).unwrap();
		fs::write(picker.join("A, mod.biq"), b"custom").unwrap();
		fs::write(picker.join("Map.biq"), b"replacement").unwrap();
		fs::write(game.join("Scenarios/renamed.BIQ"), b"stock").unwrap();
		fs::write(game.join("other.biq"), b"stock").unwrap();
		fs::write(game.join("conquests/conquests.biq"), b"rules").unwrap();
		let hash = sha256(b"stock");
		let fixture = || Scenario {
			key: "map",
			hash: &hash,
			path: Path::new("Conquests/Scenarios/Map.biq"),
		};
		fs::create_dir(&view).unwrap();
		populate(&game, &view, vec![fixture()]).unwrap();
		let list = view.join("Conquests/Scenarios");
		assert_eq!(fs::read(list.join("Map.biq")).unwrap(), b"stock");
		assert!(list.join("Modern/Art").is_dir());
		assert_eq!(fs::read_dir(&list).unwrap().count(), 2);
		assert_eq!(fs::read_dir(view.join("Scenarios")).unwrap().count(), 0);
		assert_eq!(
			fs::read(view.join("Conquests/conquests.biq")).unwrap(),
			b"rules"
		);
		assert_eq!(fs::read(picker.join("Map.biq")).unwrap(), b"replacement");
		fs::remove_dir_all(&view).unwrap();
		fs::remove_file(game.join("Scenarios/renamed.BIQ")).unwrap();
		fs::remove_file(game.join("other.biq")).unwrap();
		fs::create_dir(&view).unwrap();
		let error = populate(&game, &view, vec![fixture()])
			.unwrap_err()
			.to_string();
		assert!(error.contains("Map.biq") && error.contains(&hash));
		fs::remove_dir_all(temp).unwrap();
	}
}
