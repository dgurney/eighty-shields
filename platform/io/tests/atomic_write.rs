//! Save replacements through the game's case-insensitive paths.

use std::fs;

use civ3_io::file::{AtomicWrite, Error};
use civ3_io::vfs;

#[test]
fn replace_only_on_commit() {
	let root = tempfile::tempdir().unwrap();
	let saves = root.path().join("Conquests/Saves");
	let save = saves.join("Rome.SAV");
	fs::create_dir_all(&saves).unwrap();
	fs::write(&save, b"old save").unwrap();
	vfs::init(root.path().to_owned(), vfs::GAME_FOLDER);
	let name = br"saves\ROME.sav";

	// Writing in place would also change another name for the old file.
	let original = root.path().join("original");
	fs::hard_link(&save, &original).unwrap();
	let write = AtomicWrite::new(name).unwrap();
	assert_eq!(fs::read(&save).unwrap(), b"old save");
	write.commit(b"new").unwrap();
	assert_eq!(fs::read(original).unwrap(), b"old save");
	assert_eq!(fs::read(&save).unwrap(), b"new");
	assert_eq!(saves.read_dir().unwrap().count(), 1);
	#[cfg(unix)]
	{
		use std::os::unix::fs::{PermissionsExt, symlink};
		let link = root.path().join("link.SAV");
		symlink(&save, &link).unwrap();
		fs::set_permissions(&save, fs::Permissions::from_mode(0o600)).unwrap();
		AtomicWrite::new(br"C:\Civ3\link.SAV")
			.unwrap()
			.commit(b"private")
			.unwrap();
		assert!(link.is_symlink());
		assert_eq!(fs::read(&save).unwrap(), b"private");
		assert_eq!(save.metadata().unwrap().permissions().mode() & 0o777, 0o600);
		fs::set_permissions(&save, fs::Permissions::from_mode(0o660)).unwrap();
		AtomicWrite::new(name).unwrap().commit(b"new").unwrap();
		assert_eq!(save.metadata().unwrap().permissions().mode() & 0o777, 0o660);

		// The last link can be relative to a different directory and
		// point to a save that hasn't been created yet.
		let next = root.path().join("Conquests/next");
		symlink("Saves/Next.SAV", &next).unwrap();
		fs::remove_file(&link).unwrap();
		symlink(&next, &link).unwrap();
		let write = AtomicWrite::new(br"C:\Civ3\link.SAV").unwrap();
		let new = saves.join("Next.SAV");
		assert!(!new.exists());
		write.commit(b"first").unwrap();
		assert!(link.is_symlink() && next.is_symlink());
		assert_eq!(fs::read(&new).unwrap(), b"first");
		fs::remove_file(new).unwrap();
		fs::remove_file(&next).unwrap();
		symlink(&link, next).unwrap();
		assert!(AtomicWrite::new(br"C:\Civ3\link.SAV").is_err());
		assert!(link.is_symlink());
	}

	// Neither cancellation nor a failed rename leaves a new file behind.
	drop(AtomicWrite::new(name).unwrap());
	assert_eq!(fs::read(&save).unwrap(), b"new");
	#[cfg(windows)]
	{
		use std::os::windows::fs::OpenOptionsExt;
		let _reader = fs::File::options()
			.read(true)
			.share_mode(1)
			.open(&save)
			.unwrap();
		assert!(AtomicWrite::new(name).unwrap().commit(b"locked").is_err());
		assert_eq!(fs::read(&save).unwrap(), b"new");
	}
	let other = saves.join("other.sav");
	let write = AtomicWrite::new(br"Saves\other.sav").unwrap();
	assert!(!other.exists());
	fs::create_dir(&other).unwrap();
	assert!(write.commit(b"unfinished").is_err());
	assert!(other.is_dir());
	assert_eq!(saves.read_dir().unwrap().count(), 2);
	assert_eq!(
		AtomicWrite::new(br"Saves\bad?.sav").err(),
		Some(Error::InvalidName)
	);

	// Resolve the target in the overlay, including a previously deleted
	// install file, without copying over or changing the install.
	let overlay = root.path().join("overlay");
	fs::create_dir(&overlay).unwrap();
	vfs::set_overlay(overlay.clone());
	assert_eq!(
		AtomicWrite::new(br"Saves\other.sav").err(),
		Some(Error::IsDirectory)
	);
	let write = AtomicWrite::new(name).unwrap();
	assert_eq!(vfs::resolve(name).unwrap(), save);
	write.commit(b"overlay").unwrap();
	let copy = overlay.join("Conquests/Saves/Rome.SAV");
	assert_eq!(vfs::resolve(name).unwrap(), copy);
	assert_eq!(fs::read(&copy).unwrap(), b"overlay");
	assert!(vfs::remove(name));
	drop(AtomicWrite::new(name).unwrap());
	assert!(!vfs::resolve(name).unwrap().exists());
	AtomicWrite::new(name).unwrap().commit(b"restored").unwrap();
	assert_eq!(fs::read(vfs::resolve(name).unwrap()).unwrap(), b"restored");
	assert_eq!(fs::read(save).unwrap(), b"new");
	assert_eq!(copy.parent().unwrap().read_dir().unwrap().count(), 1);
}
