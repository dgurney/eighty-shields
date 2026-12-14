//! Run a fixed sequence of messages against `rome_multiplayer.SAV` with
//! both RNGs seeded to 1. Comparing the changed lines directly makes field
//! renames and changes to their values visible in the fixture.

use std::collections::BTreeMap;

use civ3_game::testing::assert_lines;

use crate::city::saved_games::{children, load, report};
use crate::state::UiCx;

const SAVE: &str = "rome_multiplayer.SAV";
const VARIABLE: &str = "CIV3R_RECEIVED_CHILD_SAVE";

/// A message of `kind` and `size`, its head's other fields zero, with
/// `fields` at their offsets.
fn message(kind: u32, size: u32, fields: &[(u32, i32)], bytes: &[(u32, u8)]) -> Vec<u8> {
	let mut m = vec![0u8; size as usize];
	m[0..4].copy_from_slice(&size.to_le_bytes());
	m[4..8].copy_from_slice(&kind.to_le_bytes());
	for &(at, value) in fields {
		m[at as usize..at as usize + 4].copy_from_slice(&value.to_le_bytes());
	}
	for &(at, value) in bytes {
		m[at as usize] = value;
	}
	m
}

/// Builds the test sequence of raw network messages.
fn messages() -> Vec<Vec<u8>> {
	vec![
		// Rates: Rome's science up two, luxury down one.
		message(0x18, 0x3c, &[(0x30, 1), (0x34, 2)], &[(0x38, 1)]),
		message(0x18, 0x3c, &[(0x30, 1), (0x34, -1)], &[(0x38, 0)]),
		// Rome's governor.
		message(
			0x59,
			0x44,
			&[(0x30, 0), (0x34, 1), (0x38, 0x15), (0x3c, 3), (0x40, 5)],
			&[],
		),
		// A citizen of Veii made a specialist.
		message(0x1e, 0x3c, &[(0x30, 0), (0x34, 7), (0x38, 2)], &[]),
		// Cumae's production.
		message(
			0x0f,
			0x40,
			&[(0x30, 1), (0x34, 1), (0x38, 9), (0x3c, 2)],
			&[],
		),
		// Antium's queue set twice and emptied, Cumae's set.
		message(
			0x19,
			0x4c,
			&[
				(0x30, 1),
				(0x34, 8),
				(0x38, 2),
				(0x3c, 1),
				(0x40, 0),
				(0x44, 1),
				(0x48, 0),
			],
			&[],
		),
		message(
			0x19,
			0x4c,
			&[
				(0x30, 1),
				(0x34, 8),
				(0x38, 1),
				(0x3c, 2),
				(0x40, 1),
				(0x44, 1),
				(0x48, 0),
			],
			&[],
		),
		message(0x50, 0x34, &[(0x30, 8)], &[]),
		message(
			0x19,
			0x4c,
			&[
				(0x30, 1),
				(0x34, 9),
				(0x38, 2),
				(0x3c, 1),
				(0x40, 0),
				(0x44, 1),
				(0x48, 0),
			],
			&[],
		),
		// Washington rushed.
		message(0x1c, 0x3c, &[(0x30, 3), (0x34, 5), (0x38, 0)], &[]),
		// The Aztecs' government.
		message(0x2b, 0x38, &[(0x30, 2), (0x34, 2)], &[]),
		message(0x2c, 0x34, &[(0x30, 0)], &[]),
		message(0x30, 0x38, &[(0x30, 3), (0x34, 1)], &[]),
		message(
			0x36,
			0x40,
			&[(0x30, 4), (0x34, 5), (0x38, 3), (0x3c, 7)],
			&[],
		),
		message(0x5a, 0x34, &[(0x30, 17)], &[]),
		// Rome's rally: the words sign-extended.
		message(
			0x42,
			0x3c,
			&[(0x30, 0), (0x34, 0x10030), (0x38, 0xffff)],
			&[],
		),
		// A worker of Rome made a specialist.
		message(
			0x2d,
			0x44,
			&[(0x30, 0), (0x34, 2), (0x38, -1), (0x3c, 0)],
			&[(0x40, 0)],
		),
		message(
			0x63,
			0x40,
			&[(0x30, 12), (0x34, 3), (0x38, 48), (0x3c, 56)],
			&[],
		),
		message(0x38, 0x38, &[(0x30, 3), (0x34, 4)], &[]),
		message(0x39, 0x38, &[(0x30, 3), (0x34, 4)], &[]),
		message(0x2a, 0x34, &[(0x30, 6)], &[]),
		message(0x15, 0x3c, &[(0x34, 1), (0x38, 7)], &[]),
		// A barbarian's death.
		message(0x3d, 0x3c, &[(0x30, 19), (0x34, 0)], &[]),
		message(0x3c, 0x34, &[(0x30, 2)], &[]),
	]
}

/// The clock determines how each treasury is split between the key and
/// the remainder. The total is the value the network handlers can change.
fn dump(cx: &mut UiCx<'_>) -> Vec<String> {
	let mut bytes = Vec::new();
	civ3_game::state::value_hash::value_hash(cx.gs, cx.es, Some(&mut bytes));
	normalized(&String::from_utf8(bytes).unwrap())
}

pub(super) fn normalized(text: &str) -> Vec<String> {
	let mut lines = Vec::new();
	let mut totals: BTreeMap<String, i64> = BTreeMap::new();
	for line in text.lines().filter(|line| !line.is_empty()) {
		let half = [".gold_key = ", ".gold_rest = "]
			.iter()
			.find_map(|field| line.split_once(field));
		match half {
			Some((owner, value)) if owner.starts_with("players[") => {
				*totals.entry(owner.to_owned()).or_default() += value.parse::<i64>().unwrap();
			}
			_ => lines.push(line.to_owned()),
		}
	}
	for (owner, total) in totals {
		lines.push(format!("{owner}.gold_total = {total}"));
	}
	lines
}

/// The lines of `from` that `to` lacks, as a multiset, sorted.
fn lines_not_in(from: &[String], to: &[String]) -> Vec<String> {
	let mut left: BTreeMap<&str, i32> = BTreeMap::new();
	for line in to {
		*left.entry(line).or_default() += 1;
	}
	let mut out = Vec::new();
	for line in from {
		let n = left.entry(line).or_default();
		if *n > 0 {
			*n -= 1;
		} else {
			out.push(line.clone());
		}
	}
	out.sort();
	out
}

/// A child's run of the messages on its save.
fn run_child(install: &std::path::Path) {
	let mut loaded = load(install, SAVE, |_| {}, |_| {});
	let mut cx = loaded.cx();
	// The fixture runs in a private overlay. Exercise the same Windows
	// paths and the same handler a received save uses.
	use crate::net::messages::{Message, SaveGameMessage};
	let path = super::save_path(b"Campaign", b"SAV").unwrap();
	let file = civ3_io::vfs::resolve_write(&path, false).unwrap();
	assert!(file.ends_with("Saves/Campaign.SAV"));
	let config = file
		.parent()
		.unwrap()
		.parent()
		.unwrap()
		.join("conquests.ini");
	let original = std::fs::read(&config).unwrap();
	let mut save = SaveGameMessage::default();
	save.head.kind = SaveGameMessage::KIND as u32;
	save.head.size = SaveGameMessage::size();
	for name in [br"..\conquests.ini".as_slice(), b"../conquests.ini"] {
		save.name.assign(name);
		super::execute_command(&mut cx, &save.to_bytes());
		assert_eq!(std::fs::read(&config).unwrap(), original);
	}
	assert!(super::save_path(&[b'a'; 255], b"SAV").is_none());
	cx.gs.game.random.state = 1;
	cx.es.rand.srand(1);
	let before = dump(&mut cx);
	for m in messages() {
		super::execute_command(&mut cx, &m);
	}
	let after = dump(&mut cx);
	for line in lines_not_in(&before, &after) {
		report(&format!("- {line}"));
	}
	for line in lines_not_in(&after, &before) {
		report(&format!("+ {line}"));
	}
}

#[test]
fn handlers_update_saved_game() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::path::PathBuf::from(install);
	if std::env::var_os(VARIABLE).is_some() {
		run_child(&install);
		return;
	}
	let lines = children(
		"net::received::received::save_tests::handlers_update_saved_game",
		VARIABLE,
		&[SAVE],
	);
	let expected = include_str!("save_tests/expected.txt").lines();
	assert_lines("save_tests/expected.txt", lines, expected);
}
