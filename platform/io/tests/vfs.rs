//! The guest's paths and the host's (`vfs`): code page 1252 guest names
//! against UTF-8 host names, matching without regard to case, and the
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
fn guest_paths_over_the_install_and_the_overlay() {
	let root = tempfile::tempdir().unwrap();
	let root = root.path();
	let saves = root.join("install/Conquests/Saves");
	let overlay_saves = root.join("overlay/conquests/SAVES");
	fs::create_dir_all(&saves).unwrap();
	fs::write(saves.join("Café €.SAV"), "x").unwrap();

	vfs::init(root.join("install"), b"C:\\Civ3\\Conquests");

	// The guest's CP1252 spelling, in another case, finds the UTF-8 file.
	assert_eq!(
		vfs::to_host(b"Saves\\CAF\xc9 \x80.sav"),
		Some(saves.join("Café €.SAV"))
	);

	// A new file is created under its UTF-8 name.
	let created = vfs::to_host_write(b"Saves\\Gr\xfc\xdfe.SAV", false).unwrap();
	assert_eq!(created.file_name().unwrap(), "Grüße.SAV");

	// Listings and host-to-guest paths give CP1252 names back.
	assert_eq!(names(SAVES), [b"Caf\xe9 \x80.SAV".to_vec()]);
	assert_eq!(
		vfs::to_guest(&saves.join("Café €.SAV")),
		b"C:\\Civ3\\Conquests\\Saves\\Caf\xe9 \x80.SAV"
	);

	assert!(vfs::wildcard_match(b"caf\xc9*.sav", b"Caf\xe9 \x80.SAV"));
	assert!(!vfs::wildcard_match(b"caf\xe8*", b"Caf\xe9 \x80.SAV"));

	// Without an overlay, DeleteFile doesn't remove even an empty directory.
	fs::create_dir_all(saves.join("Empty")).unwrap();
	vfs::invalidate(&saves);
	assert!(!vfs::remove(b"Saves\\EMPTY"));
	assert!(saves.join("Empty").is_dir());

	// Overlay entries spelled differently from the install stay visible, and
	// writes reuse the overlay's spelling.
	fs::create_dir_all(&overlay_saves).unwrap();
	fs::write(overlay_saves.join("pre.SAV"), "x").unwrap();
	vfs::set_overlay(root.join("overlay"));
	assert_eq!(
		vfs::to_host(b"Saves\\PRE.sav"),
		Some(overlay_saves.join("pre.SAV"))
	);
	assert!(names(SAVES).contains(&b"pre.SAV".to_vec()));
	assert_eq!(
		vfs::to_host_write(b"Saves\\\xc9t\xe9.SAV", false),
		Some(overlay_saves.join("Été.SAV"))
	);

	// Recreating a deleted install file under another case takes the new
	// name's case, as on Windows, and the install's copy stays hidden.
	fs::write(saves.join("Game.SAV"), "install").unwrap();
	vfs::invalidate(&saves);
	assert!(vfs::remove(b"Saves\\Game.SAV"));
	assert!(saves.join("Game.SAV").exists());
	assert!(!vfs::to_host(b"Saves\\game.sav").unwrap().exists());
	// Even under the install's spelling, it is gone: not deleted twice, and
	// opening it for update doesn't bring back its data.
	assert!(!vfs::remove(b"Saves\\Game.SAV"));
	assert!(
		!vfs::to_host_write(b"Saves\\Game.SAV", true)
			.unwrap()
			.exists()
	);
	let recreated = vfs::to_host_write(b"Saves\\gAmE.sav", false).unwrap();
	assert_eq!(recreated, overlay_saves.join("gAmE.sav"));
	fs::write(&recreated, "overlay").unwrap();
	vfs::written(b"Saves\\gAmE.sav");
	assert_eq!(vfs::to_host(b"Saves\\GAME.SAV"), Some(recreated.clone()));
	assert_eq!(
		fs::read(vfs::to_host(b"Saves\\game.SAV").unwrap()).unwrap(),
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
	assert!(!vfs::to_host(b"Saves\\Game.SAV").unwrap().exists());

	// Under an overlay, DeleteFile doesn't hide a directory either.
	assert!(!vfs::remove(b"Saves"));
	assert!(!vfs::remove(b"Saves\\Empty"));
	assert_eq!(vfs::to_host(b"Saves\\EMPTY"), Some(saves.join("Empty")));

	// Outside the install, the host's files are the guest's at their own
	// path, or below Z:\ for the host's root, without the overlay, and the
	// guest's names match them without regard to case.
	let away = root.join("Away");
	fs::create_dir_all(&away).unwrap();
	fs::write(away.join("Mine.SAV"), "x").unwrap();
	let away_guest = vfs::to_guest(&away.join("Mine.SAV"));
	#[cfg(unix)]
	assert!(away_guest.starts_with(b"Z:\\") && away_guest.ends_with(b"\\Away\\Mine.SAV"));
	let away_dir = &away_guest[..away_guest.len() - "Mine.SAV".len()];
	let mine = vfs::to_host(&[away_dir, b"MINE.sav"].concat()).unwrap();
	assert!(same_file(&mine, &away.join("Mine.SAV")));
	let written = vfs::to_host_write(&[away_dir, b"New.SAV"].concat(), false).unwrap();
	assert_eq!(written.parent(), mine.parent());
	assert_eq!(written.file_name().unwrap(), "New.SAV");
	assert_eq!(vfs::list(&away_dir[..away_dir.len() - 1]).len(), 1);
	assert!(vfs::remove(&away_guest));
	assert!(!away.join("Mine.SAV").exists());
	// A path the guest's code page or MAX_PATH cannot hold has no guest path.
	assert!(vfs::guest_path(&away.join("Mine.SAV")).is_some());
	assert!(vfs::guest_path(&away.join("日.SAV")).is_none());
	let long = away
		.join("a".repeat(100))
		.join("b".repeat(100))
		.join("c".repeat(60));
	assert!(vfs::guest_path(&long).is_none());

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
	assert!(!vfs::to_host(b"Saves\\CAF\xc9 \x80.sav").unwrap().exists());
	assert!(!vfs::to_host(b"Saves\\Mine\\Old.SAV").unwrap().exists());
	assert!(!vfs::remove(b"Saves\\Mine\\Old.SAV"));
	assert!(saves.join("Mine/Old.SAV").exists());
	let into_hidden = vfs::to_host_write(b"Saves\\Mine\\New.SAV", false).unwrap();
	assert!(!into_hidden.parent().unwrap().is_dir());
	let beside = vfs::to_host_write(b"Saves\\Caf\xe9 \x80.SAV", true).unwrap();
	assert_eq!(beside.parent(), Some(overlay_saves.as_path()));
	assert!(!beside.exists());
	assert_eq!(
		vfs::to_host(b"Saves\\PRE.sav"),
		Some(overlay_saves.join("pre.SAV"))
	);
}
