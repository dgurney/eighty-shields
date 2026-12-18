//! Loads every committed save (`saves/`) headlessly and saves it back, checking
//! the expected digests in `load_tests/expected.txt`: the loaded game's value
//! dump (`state::value_hash`), value hash and unwalked marker count, and
//! uncompressed resaved bytes (compared with `testing::save_bytes` as `golden
//! roundtrip` does).
//!
//! Each save runs in a deterministic child process with the clock advanced to
//! one hour and C `rand` seeded to 1. Because a full UI load advances the clock
//! further (art, palettes, screen timers, paints) than the headless interface
//! does, the two clock-derived fields kept by the loaded game
//! (`Game::elapsed_time_start_ms` and, without `KEEP_RANDOM_STATE`, the reseeded random
//! state) are verified to come from this load's clock and then pinned to the
//! expected baseline values before hashing. Without `CIV3_DIR` the test does
//! nothing.
//!
//! `CIV3R_LOAD_SAVES` limits a run to saves whose names contain its text.

use std::path::{Path, PathBuf};
use std::sync::Mutex;

use civ3_core::hash::{FNV_BASIS, fnv1a64};

use crate::game::Game;
use crate::save::load;
use crate::state::value_hash::value_hash;
use crate::testing::files;
use crate::testing::load::{Scratch, Session};
use crate::testing::save_bytes::{self, Counts};

/// Deterministic clock starting point (1 hour, in microseconds) for each load.
const LOAD_AT_US: u64 = 3_600_000_000;
/// The child's environment variable that names its save.
const CHILD_SAVE: &str = "CIV3R_LOAD_CHILD_SAVE";

/// A save's line of the recorded results.
struct Expected {
	name: String,
	file: String,
	dump: (usize, u64),
	hash: u64,
	elsewhere: u64,
	saved: (usize, u64),
	/// Expected baseline clock readings (`Game::elapsed_time_start_ms` and random state).
	ticks: u32,
	random: u32,
}

fn expected() -> Vec<Expected> {
	include_str!("load_tests/expected.txt")
		.lines()
		.filter(|l| !l.starts_with('#') && !l.is_empty())
		.map(|line| {
			let f: Vec<&str> = line.split(' ').collect();
			let n = |i: usize| f[i].parse::<usize>().unwrap();
			let hex = |k: usize| u64::from_str_radix(f[k], 16).unwrap();
			Expected {
				name: f[0].to_owned(),
				file: f[1].to_owned(),
				dump: (n(2), hex(3)),
				hash: hex(4),
				elsewhere: f[5].parse().unwrap(),
				saved: (n(6), hex(7)),
				ticks: hex(8) as u32,
				random: hex(9) as u32,
			}
		})
		.collect()
}

fn saves() -> PathBuf {
	Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves")
}

fn digest(bytes: &[u8]) -> (usize, u64) {
	(bytes.len(), fnv1a64(bytes, FNV_BASIS))
}

#[test]
fn every_save_loads_and_resaves() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(name) = std::env::var(CHILD_SAVE) {
		let e = expected().into_iter().find(|e| e.name == name).unwrap();
		if let Err(why) = round_trip(Path::new(&install), &e) {
			eprintln!("{why}");
			std::process::exit(1);
		}
		return;
	}
	let only = std::env::var("CIV3R_LOAD_SAVES").unwrap_or_default();
	let all: Vec<Expected> = expected()
		.into_iter()
		.filter(|e| e.name.contains(&only))
		.collect();
	let next = Mutex::new(all.iter());
	let failures = Mutex::new(Vec::new());
	let workers = std::thread::available_parallelism().map_or(4, |n| n.get());
	std::thread::scope(|scope| {
		for _ in 0..workers {
			scope.spawn(|| {
				loop {
					let Some(e) = next.lock().unwrap().next() else {
						return;
					};
					let output = std::process::Command::new(std::env::current_exe().unwrap())
						.args([
							"--exact",
							"save::load_tests::every_save_loads_and_resaves",
							"--nocapture",
							"--test-threads=1",
						])
						.env(CHILD_SAVE, &e.name)
						.env("CIV3R_DETERMINISTIC", "1")
						.env_remove("DISPLAY")
						.env_remove("WAYLAND_DISPLAY")
						.output()
						.unwrap();
					if !output.status.success() {
						let stderr = String::from_utf8_lossy(&output.stderr);
						failures
							.lock()
							.unwrap()
							.push(format!("{}: {}", e.name, stderr.trim_end()));
					}
				}
			});
		}
	});
	let failures = failures.into_inner().unwrap();
	assert!(
		failures.is_empty(),
		"{} of {} saves differ from the recorded results:\n{}",
		failures.len(),
		all.len(),
		failures.join("\n")
	);
}

/// The save of `expected` loaded, dumped and saved back in this process, which
/// runs in deterministic mode: why it differs from the recorded results, if
/// it does.
fn round_trip(install: &Path, expected: &Expected) -> Result<(), String> {
	assert!(
		civ3_core::clock::deterministic(),
		"the load runs in deterministic mode"
	);
	let install = std::fs::canonicalize(install).unwrap();
	let scratch = Scratch::new(&format!("load-{}", expected.name));
	let conquests = scratch.path().join("Conquests");
	let folder = conquests.join("Saves").join("RoundTrip");
	std::fs::create_dir_all(&folder).unwrap();
	// The rules harness's preferences: no sound, no force feedback and
	// no AI patrol.
	std::fs::write(
		conquests.join("conquests.ini"),
		b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
	)
	.unwrap();
	std::fs::copy(saves().join(&expected.file), folder.join("in.SAV")).unwrap();
	let _files = files(&install, Some(scratch.path()));

	let mut s = Session::start();
	let now = civ3_core::clock::now_us();
	assert!(
		now < LOAD_AT_US,
		"the start-up's clock {now} is past the load's"
	);
	civ3_core::clock::advance_us(LOAD_AT_US - now);
	s.es.rand.srand(1);
	let start = civ3_core::timer::tick_count();
	let r = s.load(b"Saves\\RoundTrip\\in.SAV");
	if r != load::LOADED {
		let errors: Vec<String> =
			s.ui.errors
				.iter()
				.map(|e| String::from_utf8_lossy(e).into_owned())
				.collect();
		return Err(format!("load_game: {r}, error boxes {errors:?}"));
	}
	let end = civ3_core::timer::tick_count();
	let mut why = Vec::new();
	let game = &mut s.gs.game;
	let own = (game.elapsed_time_start_ms, game.random.state);
	let reseeded = game.flags & Game::KEEP_RANDOM_STATE == 0;
	let reading = |what: &str, value: u32, why: &mut Vec<String>| {
		if !(start..=end).contains(&value) {
			why.push(format!(
				"{what} {value:#x} is no reading of the load's clock ({start:#x} to {end:#x})"
			));
		}
	};
	reading("elapsed_time_start_ms", own.0, &mut why);
	game.elapsed_time_start_ms = expected.ticks;
	if reseeded {
		reading("the reseeded random state", own.1, &mut why);
		game.random.state = expected.random;
	}
	let mut dump = Vec::new();
	let value = value_hash(&s.gs, &s.es, Some(&mut dump));
	(s.gs.game.elapsed_time_start_ms, s.gs.game.random.state) = own;
	let written = s.save(b"Saves\\RoundTrip\\out.SAV");
	if written == 0 {
		return Err("save_game wrote nothing".into());
	}
	let saved = std::fs::read(folder.join("out.SAV")).unwrap();
	let counts = Counts::of(&s.gs);
	let compared = save_bytes::compared(&saved, &counts);

	if value.hash != expected.hash || value.elsewhere != expected.elsewhere {
		why.push(format!(
			"loaded state differs, hash {:016x} (expected {:016x}), elsewhere {} (expected {})",
			value.hash, expected.hash, value.elsewhere, expected.elsewhere
		));
	}
	// The diagnostic dump includes field paths. A rename changes this
	// digest even when the state hash and resaved bytes stay identical.
	let dump_digest = digest(&dump);
	if dump_digest != expected.dump {
		why.push(format!(
			"diagnostic dump differs, {} bytes, {:016x} (expected {} bytes, {:016x})",
			dump_digest.0, dump_digest.1, expected.dump.0, expected.dump.1
		));
	}
	if digest(&compared) != expected.saved {
		why.push(format!(
			"the saved file differs: {:?} (expected {:?})",
			digest(&compared),
			expected.saved
		));
	}
	if why.is_empty() {
		Ok(())
	} else {
		Err(why.join("\n"))
	}
}
