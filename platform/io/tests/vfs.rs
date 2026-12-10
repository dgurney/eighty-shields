//! Game paths and real OS paths (`vfs`): code page 1252 names against UTF-8
//! host names, case-insensitive matching, native external paths, and the
//! write overlay, through the process's VFS as the game uses it.

use std::fs;
use std::path::Path;

use civ3_io::vfs;

const SAVES: &[u8] = b"C:\\Civ3\\Conquests\\Saves";

fn names(dir: &[u8]) -> Vec<Vec<u8>> {
	vfs::list(dir).into_iter().map(|e| e.name).collect()
}

fn same_file(a: &Path, b: &Path) -> bool {
	fs::canonicalize(a).ok() == Some(fs::canonicalize(b).unwrap())
}

#[test]
fn game_paths_over_the_install_and_the_overlay() {
	let root = tempfile::tempdir().unwrap();
	let root = root.path();
	let saves = root.join("install/Conquests/Saves");
	let overlay_saves = root.join("overlay/conquests/SAVES");
	fs::create_dir_all(&saves).unwrap();
	fs::write(saves.join("Café €.SAV"), "x").unwrap();

	vfs::init(root.join("install"), b"C:\\Civ3\\Conquests");

	// The CP1252 spelling, in another case, finds the UTF-8 file.
	assert_eq!(
		vfs::resolve(b"Saves\\CAF\xc9 \x80.sav"),
		Some(saves.join("Café €.SAV"))
	);

	// A new file is created under its UTF-8 name.
	let created = vfs::resolve_write(b"Saves\\Gr\xfc\xdfe.SAV", false).unwrap();
	assert_eq!(created.file_name().unwrap(), "Grüße.SAV");

	// Listings and OS-to-game paths give CP1252 names back.
	assert_eq!(names(SAVES), [b"Caf\xe9 \x80.SAV".to_vec()]);
	assert_eq!(
		vfs::game_path(&saves.join("Café €.SAV")).as_deref(),
		Some(b"C:\\Civ3\\Conquests\\Saves\\Caf\xe9 \x80.SAV".as_slice())
	);

	assert!(vfs::wildcard_match(b"caf\xc9*.sav", b"Caf\xe9 \x80.SAV"));
	assert!(!vfs::wildcard_match(b"caf\xe8*", b"Caf\xe9 \x80.SAV"));

	// Without an overlay, remove doesn't remove even an empty directory.
	fs::create_dir_all(saves.join("Empty")).unwrap();
	vfs::invalidate(&saves);
	assert!(!vfs::remove(b"Saves\\EMPTY"));
	assert!(saves.join("Empty").is_dir());

	// Overlay entries spelled differently from the install stay visible,
	// writes reuse the overlay's spelling, and game_path maps overlay files
	// back under C:\Civ3\... instead of exposing the overlay's OS path.
	fs::create_dir_all(&overlay_saves).unwrap();
	fs::write(overlay_saves.join("pre.SAV"), "x").unwrap();
	vfs::set_overlay(root.join("overlay"));
	assert_eq!(
		vfs::resolve(b"Saves\\PRE.sav"),
		Some(overlay_saves.join("pre.SAV"))
	);
	assert_eq!(
		vfs::game_path(&overlay_saves.join("pre.SAV")).as_deref(),
		Some(b"C:\\Civ3\\conquests\\SAVES\\pre.SAV".as_slice())
	);
	assert!(names(SAVES).contains(&b"pre.SAV".to_vec()));
	assert_eq!(
		vfs::resolve_write(b"Saves\\\xc9t\xe9.SAV", false),
		Some(overlay_saves.join("Été.SAV"))
	);

	// Recreating a deleted install file under another case takes the new
	// name's case, as on Windows, and the install's copy stays hidden.
	fs::write(saves.join("Game.SAV"), "install").unwrap();
	vfs::invalidate(&saves);
	assert!(vfs::remove(b"Saves\\Game.SAV"));
	assert!(saves.join("Game.SAV").exists());
	assert!(!vfs::resolve(b"Saves\\game.sav").unwrap().exists());
	// Even under the install's spelling, it is gone: not deleted twice, and
	// opening it for update doesn't bring back its data.
	assert!(!vfs::remove(b"Saves\\Game.SAV"));
	assert!(
		!vfs::resolve_write(b"Saves\\Game.SAV", true)
			.unwrap()
			.exists()
	);
	let recreated = vfs::resolve_write(b"Saves\\gAmE.sav", false).unwrap();
	assert_eq!(recreated, overlay_saves.join("gAmE.sav"));
	fs::write(&recreated, "overlay").unwrap();
	vfs::written(b"Saves\\gAmE.sav");
	assert_eq!(vfs::resolve(b"Saves\\GAME.SAV"), Some(recreated.clone()));
	assert_eq!(
		fs::read(vfs::resolve(b"Saves\\game.SAV").unwrap()).unwrap(),
		b"overlay"
	);
	let games: Vec<_> = names(SAVES)
		.into_iter()
		.filter(|name| name == b"gAmE.sav" || name == b"Game.SAV")
		.collect();
	assert_eq!(games, [b"gAmE.sav".to_vec()]);
	// Deleting the recreated file hides the install's copy again.
	assert!(vfs::remove(b"Saves\\GAME.SAV"));
	assert!(!recreated.exists());
	assert!(!vfs::resolve(b"Saves\\Game.SAV").unwrap().exists());

	// Under an overlay, remove doesn't hide a directory either.
	assert!(!vfs::remove(b"Saves"));
	assert!(!vfs::remove(b"Saves\\Empty"));
	assert_eq!(vfs::resolve(b"Saves\\EMPTY"), Some(saves.join("Empty")));

	// Outside the install and overlay, files use their native OS path
	// (no Z:\ drive emulation on Unix), without the overlay, and match
	// without regard to case.
	let away = root.join("Away");
	fs::create_dir_all(&away).unwrap();
	fs::write(away.join("Mine.SAV"), "x").unwrap();
	let away_path = vfs::game_path(&away.join("Mine.SAV")).unwrap();
	#[cfg(unix)]
	{
		assert!(away_path.starts_with(b"/") && away_path.ends_with(b"/Away/Mine.SAV"));
		assert!(vfs::resolve(b"Z:\\tmp").is_none());
	}
	let away_dir = &away_path[..away_path.len() - "Mine.SAV".len()];
	let mine = vfs::resolve(&[away_dir, b"MINE.sav"].concat()).unwrap();
	assert!(same_file(&mine, &away.join("Mine.SAV")));
	let written = vfs::resolve_write(&[away_dir, b"New.SAV"].concat(), false).unwrap();
	assert_eq!(written.parent(), mine.parent());
	assert_eq!(written.file_name().unwrap(), "New.SAV");
	assert_eq!(vfs::list(&away_dir[..away_dir.len() - 1]).len(), 1);
	assert!(vfs::remove(&away_path));
	assert!(!away.join("Mine.SAV").exists());
	// A path the game's code page or MAX_PATH cannot hold has no game path.
	assert!(vfs::game_path(&away.join("Mine.SAV")).is_some());
	assert!(vfs::game_path(&away.join("日.SAV")).is_none());
	let long = away
		.join("a".repeat(100))
		.join("b".repeat(100))
		.join("c".repeat(60));
	assert!(vfs::game_path(&long).is_none());

	// A hidden folder lists only the overlay's entries: the install's files
	// and folders in it, and what is below them, are as if deleted, and
	// writes into it go to the overlay, but into a hidden folder, which is
	// not mirrored.
	fs::create_dir_all(saves.join("Mine")).unwrap();
	fs::write(saves.join("Mine/Old.SAV"), "x").unwrap();
	vfs::invalidate(&saves);
	vfs::hide(SAVES);
	for entry in vfs::list(SAVES) {
		assert_eq!(entry.path.parent(), Some(overlay_saves.as_path()));
	}
	assert!(!vfs::resolve(b"Saves\\CAF\xc9 \x80.sav").unwrap().exists());
	assert!(!vfs::resolve(b"Saves\\Mine\\Old.SAV").unwrap().exists());
	assert!(!vfs::remove(b"Saves\\Mine\\Old.SAV"));
	assert!(saves.join("Mine/Old.SAV").exists());
	let into_hidden = vfs::resolve_write(b"Saves\\Mine\\New.SAV", false).unwrap();
	assert!(!into_hidden.parent().unwrap().is_dir());
	let beside = vfs::resolve_write(b"Saves\\Caf\xe9 \x80.SAV", true).unwrap();
	assert_eq!(beside.parent(), Some(overlay_saves.as_path()));
	assert!(!beside.exists());
	assert_eq!(
		vfs::resolve(b"Saves\\PRE.sav"),
		Some(overlay_saves.join("pre.SAV"))
	);
}
