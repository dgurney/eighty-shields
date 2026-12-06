//! Checks `handle_message` dispatch on `rome_multiplayer.SAV` against
//! `expected.txt`: loads the save with RNG seeds fixed to 1, feeds a fixed
//! sequence of network messages through `handle_message`, and compares the
//! sorted value-dump diff counts and FNV-1a 64 digests of removed and added
//! lines.

use std::collections::BTreeMap;

use civ3_core::hash::{FNV_BASIS, fnv1a64};

use crate::city::saved_games::{children, load, report};
use crate::state::UiCx;

const save: &str = "rome_multiplayer.SAV";
const variable: &str = "CIV3R_RECEIVED_CHILD_SAVE";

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

/// The dump's lines, of the game's walk: the interface adds nothing here,
/// as no chat, Summary Replay or lobby's Filters is open. A player's
/// treasury is split into a key and a rest by the clock's reading
/// (`split_treasury`), which the two ports' loads leave apart, so each
/// player's pair is one line of its total instead.
fn dump(cx: &mut UiCx<'_>) -> Vec<Vec<u8>> {
	let mut bytes = Vec::new();
	civ3_game::state::value_hash::value_hash(cx.gs, cx.es, Some(&mut bytes));
	normalized(&bytes)
}

pub(super) fn normalized(bytes: &[u8]) -> Vec<Vec<u8>> {
	let mut lines = Vec::new();
	let mut totals: BTreeMap<Vec<u8>, i64> = BTreeMap::new();
	for line in bytes.split(|&c| c == b'\n').filter(|line| !line.is_empty()) {
		let text = String::from_utf8_lossy(line);
		let half = [".gold_key = ", ".gold_rest = "]
			.iter()
			.find_map(|field| text.split_once(field));
		match half {
			Some((owner, value)) if owner.starts_with("players[") => {
				*totals.entry(owner.as_bytes().to_vec()).or_default() +=
					value.parse::<i64>().unwrap();
			}
			_ => lines.push(line.to_vec()),
		}
	}
	for (owner, total) in totals {
		let mut line = owner;
		line.extend_from_slice(format!(".gold_total = {total}").as_bytes());
		lines.push(line);
	}
	lines
}

/// The lines of `from` that `to` lacks, as a multiset, sorted.
fn lines_not_in(from: &[Vec<u8>], to: &[Vec<u8>]) -> Vec<Vec<u8>> {
	let mut left: BTreeMap<&[u8], i32> = BTreeMap::new();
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

fn digest(lines: &[Vec<u8>]) -> u64 {
	lines
		.iter()
		.fold(FNV_BASIS, |h, line| fnv1a64(line, fnv1a64(b"\n", h)))
}

/// A child's run of the messages on its save.
fn run_child(install: &std::path::Path) {
	let mut loaded = load(install, save, |_| {}, |_| {});
	let mut cx = loaded.cx();
	cx.gs.game.random.state = 1;
	cx.es.rand.srand(1);
	let before = dump(&mut cx);
	for m in messages() {
		super::handle_message(&mut cx, &m);
	}
	let after = dump(&mut cx);
	let removed = lines_not_in(&before, &after);
	let added = lines_not_in(&after, &before);
	if std::env::var_os("CIV3R_RECEIVED_LINES").is_some() {
		for line in &removed {
			report(&format!("- {}", String::from_utf8_lossy(line)));
		}
		for line in &added {
			report(&format!("+ {}", String::from_utf8_lossy(line)));
		}
	}
	report(&format!(
		"removed {} {:016x} added {} {:016x}",
		removed.len(),
		digest(&removed),
		added.len(),
		digest(&added)
	));
}

#[test]
fn handlers_change_a_save_as_the_cpp_port() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::path::PathBuf::from(install);
	if std::env::var_os(variable).is_some() {
		run_child(&install);
		return;
	}
	let lines = children(
		"net::received::received::save_tests::handlers_change_a_save_as_the_cpp_port",
		variable,
		&[save],
	);
	let expected: Vec<&str> = include_str!("save_tests/expected.txt").lines().collect();
	let actual: Vec<&str> = lines
		.iter()
		.map(String::as_str)
		.filter(|l| l.starts_with("removed"))
		.collect();
	assert_eq!(actual, expected);
}

#[test]
fn messages_are_whole() {
	for m in messages() {
		let size = u32::from_le_bytes(m[0..4].try_into().unwrap()) as usize;
		assert_eq!(m.len(), size);
	}
}
