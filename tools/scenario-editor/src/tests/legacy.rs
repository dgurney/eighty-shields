use super::*;
use crate::{
	biq::{Biq, number},
	catalog::array,
	document, transfer,
};

#[test]
#[ignore = "requires original and Play the World scenarios"]
fn convert_installed_older_scenarios() {
	let root = install();
	let output = tempfile::tempdir().unwrap();
	let mut checked = 0;
	for folder in ["", "Scenarios", "civ3PTW", "civ3PTW/Scenarios"] {
		for entry in fs::read_dir(root.join(folder)).unwrap() {
			let path = entry.unwrap().path();
			if document::is_biq(&path) || !document::supported(&path) {
				continue;
			}
			eprintln!("Converting {}", path.display());
			let before = fs::read(&path).unwrap();
			let source = Biq::read(&before).unwrap();
			let mut view = ScenarioView::load(&root, &path).unwrap();
			let original = &view.document;
			assert!(original.untitled());
			assert_eq!(original.path(), path.with_extension("biq"));
			let converted = original.data();
			assert_eq!(converted.compressed, source.compressed);
			assert_eq!(transfer::inherited(converted), transfer::inherited(&source));
			assert_eq!(view.version, "12.08");
			assert!(!array(converted.row(b"GAME", 0), 8).is_empty());
			for tag in [b"CITY", b"UNIT", b"CLNY", b"TILE", b"LEAD"] {
				assert_eq!(converted.rows(tag).len(), source.rows(tag).len());
			}
			for (r, old) in converted.rows(b"LEAD").iter().zip(source.rows(b"LEAD")) {
				assert_eq!(number(r, 4), number(old, 4));
			}
			for (rows, old) in converted.rows(b"TILE").iter().zip(source.rows(b"TILE")) {
				assert_eq!(&rows[1..6], &old[1..6]);
				assert_eq!(&rows[16..20], &old[16..20]);
			}
			let bytes = converted.bytes();
			assert_eq!(&bytes[..4], b"BICX");
			let saved = output.path().join(original.save_name());
			view.save(&root, &saved).unwrap();
			assert!(!view.document.untitled());
			assert_eq!(fs::read(&path).unwrap(), before);
			assert_eq!(
				ScenarioView::load(&root, &saved)
					.unwrap()
					.document
					.data()
					.bytes(),
				bytes
			);
			checked += 1;
		}
	}
	assert!(checked > 0);
	eprintln!("Converted and reopened {checked} scenarios.");
}

#[test]
#[ignore = "requires a Conquests installation and Earth"]
fn protect_older_sources() {
	let root = install();
	let dir = tempfile::tempdir().unwrap();
	let input = dir.path().join("Earth.bic");
	fs::copy(root.join("Scenarios/Earth (Standard).bic"), &input).unwrap();
	let before = fs::read(&input).unwrap();
	let mut view = ScenarioView::load(&root, &input).unwrap();
	assert!(view.save(&root, &input).is_err());
	assert_eq!(fs::read(&input).unwrap(), before);
	#[cfg(unix)]
	{
		let link = dir.path().join("Earth-link.biq");
		std::os::unix::fs::symlink(&input, &link).unwrap();
		assert!(view.save(&root, &link).is_err());
	}
	let output = input.with_extension("biq");
	view.save(&root, &output).unwrap();
	assert_eq!(fs::read(&input).unwrap(), before);
	assert_eq!(view.document.data().rows(b"SLOC").len(), 10);
	with_game(&root, |session| load_in_game(session, &output));
}
