//! INI files (`ini`) over the overlay, as the game's preferences use them.

use std::fs;

use civ3_io::{ini, vfs};

#[test]
fn preferences_over_the_install_and_the_overlay() {
	let root = tempfile::tempdir().unwrap();
	let root = root.path();
	fs::create_dir_all(root.join("install/Conquests")).unwrap();
	fs::create_dir_all(root.join("overlay")).unwrap();
	fs::write(
		root.join("install/Conquests/conquests.ini"),
		b"[Conquests]\r\nKeepRes=0\r\n  Speed = 3 \r\n;Name=x\r\nQuoted=\"a b\"\r\nBare\r\n\r\n[Other]\r\nSpeed=9\r\n",
	)
	.unwrap();
	vfs::init(root.join("install"), b"C:\\Civ3\\Conquests");
	vfs::set_overlay(root.join("overlay"));
	let file = b".\\conquests.ini";
	let get = |file: &[u8], section: &[u8], key: &[u8]| ini::get(file, section, key);

	// Keys and sections without case, values trimmed and unquoted.
	assert_eq!(get(file, b"conquests", b"SPEED"), Some(b"3".to_vec()));
	assert_eq!(get(file, b"Other", b"Speed"), Some(b"9".to_vec()));
	assert_eq!(get(file, b"Conquests", b"Quoted"), Some(b"a b".to_vec()));
	assert_eq!(get(file, b"Conquests", b"Name"), None);
	assert_eq!(get(file, b"Conquests", b"Bare"), None);
	assert_eq!(get(file, b"None", b"Speed"), None);
	assert_eq!(get(b"none.ini", b"Conquests", b"Speed"), None);

	// Writes go to the overlay: a key replaced, a key added after the
	// section's last line, a new section.
	assert!(ini::set(file, b"Conquests", b"speed", b"4"));
	assert!(ini::set(file, b"Conquests", b"New", b"n"));
	assert!(ini::set(file, b"Third", b"K", b"v"));
	assert_eq!(
		fs::read(root.join("overlay/Conquests/conquests.ini")).unwrap(),
		b"[Conquests]\r\nKeepRes=0\r\nspeed=4\r\n;Name=x\r\nQuoted=\"a b\"\r\nBare\r\nNew=n\r\n\r\n[Other]\r\nSpeed=9\r\n[Third]\r\nK=v\r\n"
	);
	let install = fs::read_to_string(root.join("install/Conquests/conquests.ini")).unwrap();
	assert!(install.contains("Speed = 3"));

	// A file made by its first key.
	assert!(ini::set(b"new.ini", b"S", b"K", b"1"));
	assert_eq!(
		fs::read(root.join("overlay/Conquests/new.ini")).unwrap(),
		b"[S]\r\nK=1\r\n"
	);

	// The platform's own answers, whatever the file holds.
	ini::answer(b"Conquests", b"KeepRes", b"1");
	assert_eq!(get(file, b"CONQUESTS", b"keepres"), Some(b"1".to_vec()));
}
