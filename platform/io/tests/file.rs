//! The game's files (`file`) over the overlay, with the game's paths:
//! positions, dispositions, views, attributes, directories, renames,
//! deletions and searches, with the errors Windows gives them.

use std::fs;

use civ3_io::file::{self, Disposition, Error, FROM_POSITION, FROM_START, READING, WRITING};
use civ3_io::vfs;

#[test]
fn files_over_the_install_and_the_overlay() {
	let root = tempfile::tempdir().unwrap();
	let root = root.path();
	let install = root.join("install/Conquests");
	let overlay = root.join("overlay/Conquests");
	fs::create_dir_all(install.join("Saves/Dir")).unwrap();
	fs::write(install.join("Saves/b.SAV"), "install b").unwrap();
	fs::write(install.join("Saves/a.sav"), "install a").unwrap();
	fs::create_dir_all(root.join("overlay")).unwrap();
	vfs::init(root.join("install"), b"C:\\Civ3\\Conquests");
	vfs::set_overlay(root.join("overlay"));

	// Opening for reading finds the install's file without case; a seek
	// before the start fails and leaves the position, past the end is
	// allowed.
	let f = file::open(b"saves\\A.SAV", READING, Disposition::OpenExisting).unwrap();
	assert_eq!(file::size(f), Ok(9));
	assert_eq!(file::seek(f, 5, FROM_START), Ok(5));
	assert_eq!(file::seek(f, -6, FROM_POSITION), Err(Error::NegativeSeek));
	assert_eq!(file::seek(f, 0, FROM_POSITION), Ok(5));
	assert_eq!(file::seek(f, 20, FROM_START), Ok(20));
	// Only what the file was opened for.
	assert!(file::truncate(f).is_err());
	// A view of the whole file, read-only.
	let view = file::map_view(f, false).unwrap();
	assert_eq!(view.bytes(), b"install a");
	assert_eq!(file::unmap_view(view), Ok(()));
	assert_eq!(file::close(f), Error::None);

	// The dispositions.
	let open = |name: &[u8], access, disposition| file::open(name, access, disposition).err();
	assert_eq!(
		open(b"Saves\\none.sav", READING, Disposition::OpenExisting),
		Some(Error::NotFound)
	);
	assert_eq!(
		open(b"Nowhere\\none.sav", READING, Disposition::OpenExisting),
		Some(Error::PathNotFound)
	);
	assert_eq!(
		open(b"Nowhere\\new.sav", WRITING, Disposition::CreateEmpty),
		Some(Error::PathNotFound)
	);
	assert_eq!(
		file::make_directory(b"Nowhere\\Sub"),
		Err(Error::PathNotFound)
	);
	assert_eq!(
		open(b"Saves\\Dir", READING, Disposition::OpenExisting),
		Some(Error::IsDirectory)
	);
	assert_eq!(
		open(b"Saves\\a?.sav", READING, Disposition::OpenExisting),
		Some(Error::InvalidName)
	);

	// Opening an install file for update copies it into the overlay first;
	// truncating past the end fills the gap with zeros, and a writable
	// view's bytes are written back when it is unmapped.
	let f = file::open(
		b"Saves\\b.sav",
		READING | WRITING,
		Disposition::OpenOrCreate,
	)
	.unwrap();
	assert_eq!(file::seek(f, 12, FROM_START), Ok(12));
	assert_eq!(file::truncate(f), Ok(()));
	assert_eq!(file::size(f), Ok(12));
	let mut view = file::map_view(f, true).unwrap();
	assert_eq!(view.bytes(), b"install b\0\0\0");
	view.bytes_mut()[9] = b'!';
	assert_eq!(file::unmap_view(view), Ok(()));
	assert_eq!(file::seek(f, 10, FROM_START), Ok(10));
	assert_eq!(file::truncate(f), Ok(()));
	assert_eq!(file::close(f), Error::None);
	assert_eq!(
		fs::read(overlay.join("Saves/b.SAV")).unwrap(),
		b"install b!"
	);
	assert_eq!(fs::read(install.join("Saves/b.SAV")).unwrap(), b"install b");

	// A new file, and one emptied by CreateEmpty; an empty file has no
	// view.
	let f = file::open(b"Saves\\New.sav", WRITING, Disposition::OpenOrCreate).unwrap();
	assert_eq!(file::close(f), Error::None);
	fs::write(overlay.join("Saves/New.sav"), "new").unwrap();
	let f = file::open(
		b"Saves\\new.SAV",
		READING | WRITING,
		Disposition::CreateEmpty,
	)
	.unwrap();
	assert_eq!(file::size(f), Ok(0));
	assert_eq!(file::map_view(f, false).err(), Some(Error::Other));
	assert_eq!(file::close(f), Error::None);
	assert!(fs::read(overlay.join("Saves/New.sav")).unwrap().is_empty());

	// The open files are those that are not closed.
	let f = file::open(b"Saves\\b.sav", READING, Disposition::OpenExisting).unwrap();
	assert_eq!(file::descriptors(), [f]);
	assert_eq!(file::close(f), Error::None);
	assert!(file::descriptors().is_empty());
	// Nor can a file be closed twice.
	assert_eq!(file::close(f), Error::InvalidHandle);

	// Attributes, directories, renames and deletions.
	assert!(file::attributes(b"Saves").unwrap().directory);
	assert!(!file::attributes(b"Saves\\new.sav").unwrap().directory);
	assert!(matches!(
		file::attributes(b"Saves\\none"),
		Err(Error::NotFound)
	));
	assert_eq!(file::make_directory(b"Saves\\Dir"), Err(Error::Exists));
	assert_eq!(file::make_directory(b"Saves\\Made"), Ok(()));
	assert!(overlay.join("Saves/Made").is_dir());
	assert_eq!(
		file::rename(b"Saves\\new.sav", b"Saves\\a.sav"),
		Err(Error::Exists)
	);
	assert_eq!(
		file::rename(b"Saves\\none.sav", b"Saves\\c.sav"),
		Err(Error::NotFound)
	);
	assert_eq!(
		file::rename(b"Saves\\a.sav", b"Nowhere\\c.sav"),
		Err(Error::PathNotFound)
	);
	assert_eq!(file::rename(b"Saves\\a.sav", b"Saves\\c.sav"), Ok(()));
	assert!(matches!(
		file::attributes(b"Saves\\a.sav"),
		Err(Error::NotFound)
	));
	assert!(install.join("Saves/a.sav").exists());
	assert_eq!(file::remove(b"Saves\\Dir"), Err(Error::IsDirectory));
	assert_eq!(file::remove(b"Saves\\c.sav"), Ok(()));
	assert_eq!(file::remove(b"Saves\\c.sav"), Err(Error::NotFound));

	// A search: the dot entries, then the names in upper-case order.
	let found = file::find(b"Saves\\*").unwrap();
	let names: Vec<_> = found.iter().map(|e| e.name.as_slice()).collect();
	assert_eq!(
		names,
		[
			b".".as_slice(),
			b"..",
			b"b.SAV",
			b"Dir",
			b"Made",
			b"New.sav"
		]
	);
	let b = found.iter().find(|e| e.name == b"b.SAV").unwrap();
	assert!(b.size == 10 && !b.directory && b.written > 0);
	assert_eq!(file::find(b"Saves\\*.sav").unwrap().len(), 2);
	assert!(matches!(file::find(b"Saves\\*.none"), Err(Error::NotFound)));
	assert!(matches!(
		file::find(b"Nowhere\\*"),
		Err(Error::PathNotFound)
	));

	// The seek origins but no other.
	let f = file::open(b"Saves\\b.sav", READING, Disposition::OpenExisting).unwrap();
	assert_eq!(file::seek(f, 0, 3), Err(Error::InvalidParameter));
	assert_eq!(file::close(f), Error::None);

	// Files outside the install and overlay use native OS paths (including
	// leading '/' on Unix) for open, attributes, missing-parent errors,
	// find, and remove.
	let external = root.join("external.dir");
	fs::create_dir_all(&external).unwrap();
	let ext_file = vfs::game_path(&external.join("Play.SAV")).unwrap();
	let ext_missing = vfs::game_path(&external.join("none.sav")).unwrap();
	let ext_bad_dir = vfs::game_path(&external.join("no_dir/none.sav")).unwrap();
	let ext_glob = vfs::game_path(&external.join("*")).unwrap();
	let f = file::open(&ext_file, WRITING, Disposition::CreateEmpty).unwrap();
	assert_eq!(file::close(f), Error::None);
	assert!(!file::attributes(&ext_file).unwrap().directory);
	assert_eq!(
		file::open(&ext_missing, READING, Disposition::OpenExisting).err(),
		Some(Error::NotFound)
	);
	assert_eq!(
		file::open(&ext_bad_dir, READING, Disposition::OpenExisting).err(),
		Some(Error::PathNotFound)
	);
	let ext_names: Vec<_> = file::find(&ext_glob)
		.unwrap()
		.into_iter()
		.map(|e| e.name)
		.collect();
	assert_eq!(
		ext_names,
		[b".".to_vec(), b"..".to_vec(), b"Play.SAV".to_vec()]
	);
	assert_eq!(file::remove(&ext_file), Ok(()));
}
