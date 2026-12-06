//! Crafted saves and scenarios: each committed save (`saves/`) and each of
//! the install's scenario files with one field of one of its records set
//! to a value past what the game's tables hold (an owner past the 32
//! players, a unit type past the PRTO records, a landmass past the CONT
//! records, a BIQ section's count past its records), loaded headlessly as
//! `load_tests` loads a save, or a scenario loaded whole and a new game
//! made on it as the rules harness's Quick Start makes one; then played for
//! a few turns between the players with every player the AI's, and saved.
//! A load that the game's own checks refuse is fine, and so is the x86
//! divide error the game keeps (`civ3_base::x86::divide_error`); a
//! panic, any other abort or a hang (a case's time limit) is a finding,
//! which the rules fix at the use site or the reader, each fix recorded
//! among the departures from the original.
//!
//! A mutation is one line: the save's file name (or the scenario file's
//! path from the install), then the place, then the value, e.g.
//! `rome_conquest.SAV UNIT[12]+0x14=0x20`: the 13th UNIT record of the
//! exploded save (a FOURCC record of the save's body), 0x14 bytes into its
//! data, the dword 0x20 (`=b` writes the low byte alone). A BIQ section, of
//! a save's scenario or of a scenario file, is `biq:PRTO[3]+0x10`, a
//! record's data after its length, or `biq:PRTO[count]` for its count of
//! records. The places drawn are those that hold an index or a count in
//! some file: a dword of -1 to 0xfff, a byte below 0x40, a section's count;
//! each kind of place (a record's FOURCC, size and offset) takes each of
//! the values once (`systematic`, some seventy thousand mutations).
//!
//! `crafted_saves_regressions` (run by default, with CIV3_DIR) runs the
//! mutations of `fuzz_tests/regressions.txt`, each of which found a panic,
//! an abort or a hang, for a turn each. `crafted_saves_fuzz` (`--ignored`)
//! runs CIV3R_FUZZ_CASES of the systematic mutations (default 2000, 0 for
//! all) drawn from CIV3R_FUZZ_SEED, of the files whose
//! names contain CIV3R_FUZZ_SAVES; CIV3R_FUZZ_TURNS sets the turns played
//! (default 2), CIV3R_FUZZ_TIME_LIMIT a case's seconds (default 240),
//! CIV3R_FUZZ_ONLY runs one mutation's line, CIV3R_FUZZ_LIST those of a
//! file and CIV3R_FUZZ_JOBS the children at once (default 4). Each case
//! runs in a child process of the test binary, in deterministic mode, so
//! that a panic or an abort ends only it; a failure is reported with its
//! mutation's line.

use std::fmt;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::Mutex;
use std::time::{Duration, Instant};

use crate::interface::Interface;
use crate::save::load;
use crate::testing::files;
use crate::testing::load::{Scratch, Session};
use crate::testing::save_bytes;

/// The child's environment variables: its mutation's line, and the folder
/// of the parent's scratch that its own goes in, which the parent removes
/// whatever the child left.
const child_case: &str = "CIV3R_FUZZ_CHILD";
const child_scratch: &str = "CIV3R_FUZZ_SCRATCH";
/// The children at once: each holds a loaded game, of hundreds of MiB in a
/// debug build, on a machine that others' builds share.
const default_jobs: usize = 4;
/// The sample's seed and turns; the regressions', each of which met its
/// finding in the first turn, play one.
const default_seed: u32 = 0x5eed_0001;
const default_turns: u32 = 2;
const regression_turns: u32 = 1;
/// A case's time limit, CIV3R_FUZZ_TIME_LIMIT seconds where it is set: a
/// debug build's load and turns of the largest save take a minute or so.
fn time_limit() -> Duration {
	let seconds = std::env::var("CIV3R_FUZZ_TIME_LIMIT")
		.ok()
		.and_then(|s| s.parse().ok())
		.unwrap_or(240);
	Duration::from_secs(seconds)
}

/// The values a mutation writes: past each table the game indexes (the 32
/// players, the 0x100 a byte holds, the PRTO and BLDG records), and the
/// signed and unsigned extremes.
const dword_values: [u32; 8] = [
	0xffff_ffff,
	0x20,
	0x40,
	0x100,
	0x1000,
	0x7fff,
	0x7fff_ffff,
	0x8000_0000,
];
const byte_values: [u8; 3] = [0x20, 0x80, 0xff];

fn saves() -> PathBuf {
	Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves")
}

fn dword(bytes: &[u8], at: usize) -> u32 {
	bytes
		.get(at..at + 4)
		.map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()))
}

/// Where a mutation writes.
#[derive(Clone, PartialEq, Eq, Debug)]
enum Place {
	/// The nth record of a FOURCC in the save's body, at an offset of its
	/// data.
	Record {
		tag: [u8; 4],
		nth: usize,
		offset: usize,
	},
	/// The nth record of a BIQ section of the save's scenario, at an offset
	/// of its data after its length.
	Biq {
		tag: [u8; 4],
		nth: usize,
		offset: usize,
	},
	/// A BIQ section's count of records.
	BiqCount { tag: [u8; 4] },
}

#[derive(Clone, PartialEq, Eq, Debug)]
struct Mutation {
	save: String,
	place: Place,
	value: u32,
	/// Only the low byte.
	byte: bool,
}

impl fmt::Display for Mutation {
	fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
		// A tag's space ("BIC ") is written `_`, as the line's fields are
		// parted by spaces.
		let tag = |t: &[u8; 4]| String::from_utf8_lossy(t).replace(' ', "_");
		write!(f, "{} ", self.save)?;
		match &self.place {
			Place::Record {
				tag: t,
				nth,
				offset,
			} => write!(f, "{}[{nth}]+{offset:#x}", tag(t))?,
			Place::Biq {
				tag: t,
				nth,
				offset,
			} => write!(f, "biq:{}[{nth}]+{offset:#x}", tag(t))?,
			Place::BiqCount { tag: t } => write!(f, "biq:{}[count]", tag(t))?,
		}
		if self.byte {
			write!(f, "=b{:#04x}", self.value)
		} else {
			write!(f, "={:#x}", self.value)
		}
	}
}

impl Mutation {
	/// The line's mutation: its text before a ` #` comment.
	fn from_line(line: &str) -> Option<Mutation> {
		let text = match line.find(" #") {
			Some(k) => &line[..k],
			None => line,
		}
		.trim();
		if text.is_empty() || text.starts_with('#') {
			return None;
		}
		let (save, rest) = text.rsplit_once(' ')?;
		let (place, value) = rest.trim().split_once('=')?;
		let (byte, value) = match value.strip_prefix('b') {
			Some(v) => (true, v),
			None => (false, value),
		};
		let value = u32::from_str_radix(value.trim_start_matches("0x"), 16).ok()?;
		let (biq, place) = match place.strip_prefix("biq:") {
			Some(p) => (true, p),
			None => (false, place),
		};
		let (tag, at) = place.split_once('[')?;
		let tag: [u8; 4] = tag.replace('_', " ").as_bytes().try_into().ok()?;
		let (at, offset) = at.split_once(']')?;
		let place = if at == "count" && offset.is_empty() {
			if !biq {
				return None;
			}
			Place::BiqCount { tag }
		} else {
			let nth = at.parse().ok()?;
			let offset = offset.strip_prefix("+0x")?;
			let offset = usize::from_str_radix(offset, 16).ok()?;
			if biq {
				Place::Biq { tag, nth, offset }
			} else {
				Place::Record { tag, nth, offset }
			}
		};
		Some(Mutation {
			save: save.to_owned(),
			place,
			value,
			byte,
		})
	}
}

/// A BIQ section of the save's scenario: its tag, where its count is, and
/// where each record's data starts and how long it is.
struct Section {
	tag: [u8; 4],
	count_at: usize,
	records: Vec<(usize, usize)>,
}

/// The save's records and its scenario's sections.
struct Layout {
	records: Vec<save_bytes::Record>,
	sections: Vec<Section>,
}

impl Layout {
	fn of(data: &[u8]) -> Layout {
		if data.starts_with(b"BIC") {
			// A scenario file: its sections alone.
			return Layout {
				records: Vec::new(),
				sections: biq_sections(data, 0),
			};
		}
		let mut records = save_bytes::records(data);
		let mut sections = Vec::new();
		// The BIQ data follows the "BIC " record; the FOURCCs found in it
		// are its sections', not the save's records.
		if let Some(bic) = records.iter().find(|r| r.tag == *b"BIC ").copied() {
			let start = bic.at + 8 + bic.size;
			let biq_size = dword(data, bic.at + 8);
			let end = (start + biq_size as usize).min(data.len());
			if data.get(start..start + 3) == Some(b"BIC") {
				sections = biq_sections(&data[..end], start);
			}
			records.retain(|r| !(start..end).contains(&r.at));
		}
		Layout { records, sections }
	}

	/// Where the mutation writes in the save, and the length of the record
	/// that holds it; none where the save has no such place.
	fn find(&self, place: &Place) -> Option<(usize, usize)> {
		match place {
			Place::Record { tag, nth, offset } => {
				let r = self.records.iter().filter(|r| r.tag == *tag).nth(*nth)?;
				(*offset + 4 <= r.size).then_some((r.at + 8 + offset, r.size))
			}
			Place::Biq { tag, nth, offset } => {
				let s = self.sections.iter().find(|s| s.tag == *tag)?;
				let &(at, len) = s.records.get(*nth)?;
				(*offset + 4 <= len).then_some((at + offset, len))
			}
			Place::BiqCount { tag } => self
				.sections
				.iter()
				.find(|s| s.tag == *tag)
				.map(|s| (s.count_at, 4)),
		}
	}
}

/// The sections of the BIQ data at `start`: after its magic, each section's
/// tag and count and its records of a length each; FLAV's records are a
/// version, a name and a count of relations each, which no length gives.
fn biq_sections(b: &[u8], start: usize) -> Vec<Section> {
	let mut out = Vec::new();
	let mut pos = start + 4;
	while pos + 8 <= b.len() {
		let tag: [u8; 4] = b[pos..pos + 4].try_into().unwrap();
		if !tag
			.iter()
			.all(|c| c.is_ascii_uppercase() || *c == b'#' || *c == b' ')
		{
			break;
		}
		if tag == *b"FLAV" {
			let mut end = pos + 8;
			let count = dword(b, end);
			end += 4;
			let mut i = 0;
			while i < count && end < b.len() {
				end += 4 + 256;
				end += 4 + 4 * dword(b, end) as usize;
				i += 1;
			}
			pos = end;
			continue;
		}
		let count_at = pos + 4;
		let count = dword(b, count_at) as i32;
		pos += 8;
		let mut records = Vec::new();
		let mut i = 0;
		while i < count && pos + 4 <= b.len() {
			let len = dword(b, pos) as usize;
			if pos + 4 + len > b.len() {
				break;
			}
			records.push((pos + 4, len));
			pos += 4 + len;
			i += 1;
		}
		out.push(Section {
			tag,
			count_at,
			records,
		});
	}
	out
}

/// Whether a source is one of the install's scenario files (its path from
/// the install) rather than a committed save.
fn is_scenario(name: &str) -> bool {
	let lower = name.to_ascii_lowercase();
	[".biq", ".bix", ".bic"].iter().any(|e| lower.ends_with(e))
}

fn install() -> PathBuf {
	PathBuf::from(std::env::var_os("CIV3_DIR").expect("CIV3_DIR"))
}

/// A committed save's bytes, or a scenario file's, exploded.
fn save_bytes_of(name: &str) -> Vec<u8> {
	let path = if is_scenario(name) {
		install().join(name)
	} else {
		saves().join(name)
	};
	let file = std::fs::read(path).unwrap();
	if file.starts_with(b"CIV3") || file.starts_with(b"BIC") {
		file
	} else {
		crate::biq::tests::exploded(&file)
	}
}

/// The save's bytes with the mutation, or none where the save has no
/// such place.
fn mutated(m: &Mutation) -> Option<Vec<u8>> {
	let mut data = save_bytes_of(&m.save);
	let (at, length) = Layout::of(&data).find(&m.place)?;
	// What the case changes, for its report.
	println!(
		"FUZZ a record of {length:#x} bytes, whose dword there was {:#x}",
		dword(&data, at)
	);
	if m.byte {
		data[at] = m.value as u8;
	} else {
		data[at..at + 4].copy_from_slice(&m.value.to_le_bytes());
	}
	Some(data)
}

/// The committed saves, by file name, then the install's scenario files.
fn save_names() -> Vec<String> {
	let mut names: Vec<String> = std::fs::read_dir(saves())
		.unwrap()
		.flatten()
		.map(|e| e.file_name().to_string_lossy().into_owned())
		.filter(|n| n.to_ascii_lowercase().ends_with(".sav"))
		.collect();
	names.sort();
	names.extend(crate::biq::tests::scenario_files(&install()));
	names
}

/// The generator's LCG, as the other tests' fields use.
struct Lcg(u32);

impl Lcg {
	fn next(&mut self) -> u32 {
		self.0 = self.0.wrapping_mul(1_103_515_245).wrapping_add(12345);
		self.0 >> 8
	}
	fn below(&mut self, n: usize) -> usize {
		if n == 0 { 0 } else { self.next() as usize % n }
	}
}

/// A kind of place: a record's FOURCC and size (or a BIQ section's tag,
/// size 0), the offset in its data, and whether a byte or a dword; or a
/// section's count.
#[derive(Clone, Copy, PartialEq, Eq, Hash, PartialOrd, Ord)]
struct Kind {
	biq: bool,
	tag: [u8; 4],
	size: usize,
	offset: usize,
	byte: bool,
	count: bool,
}

/// One place of each kind that holds an index or a count in some save: a
/// dword of -1 to 0xfff (strings, flags and coordinates mostly hold more),
/// a byte below 0x40 off a dword's start, or a BIQ section's count; of all
/// the places of a kind in the saves, one drawn from `rng` as they are
/// found (a reservoir of one).
fn kinds(names: &[String], rng: &mut Lcg) -> Vec<(Kind, Mutation)> {
	let mut found: std::collections::BTreeMap<Kind, (usize, Mutation)> = Default::default();
	let mut offer = |kind: Kind, save: &str, place: Place, rng: &mut Lcg| {
		let entry = found.entry(kind).or_insert_with(|| {
			(
				0,
				Mutation {
					save: String::new(),
					place: place.clone(),
					value: 0,
					byte: kind.byte,
				},
			)
		});
		entry.0 += 1;
		if rng.below(entry.0) == 0 {
			entry.1.save = save.to_owned();
			entry.1.place = place;
		}
	};
	for save in names {
		let data = save_bytes_of(save);
		let layout = Layout::of(&data);
		let small = |at: usize| (-1..0x1000).contains(&(dword(&data, at) as i32));
		let mut nths = std::collections::HashMap::new();
		for r in &layout.records {
			let nth = nths.entry(r.tag).or_insert(0usize);
			for offset in 0..r.size {
				let at = r.at + 8 + offset;
				let byte = offset % 4 != 0;
				let index_like = if byte {
					data[at] < 0x40
				} else {
					offset + 4 <= r.size && small(at)
				};
				if !index_like {
					continue;
				}
				let kind = Kind {
					biq: false,
					tag: r.tag,
					size: r.size,
					offset,
					byte,
					count: false,
				};
				let place = Place::Record {
					tag: r.tag,
					nth: *nth,
					offset,
				};
				offer(kind, save, place, rng);
			}
			*nth += 1;
		}
		for sec in &layout.sections {
			let kind = Kind {
				biq: true,
				tag: sec.tag,
				size: 0,
				offset: 0,
				byte: false,
				count: true,
			};
			offer(kind, save, Place::BiqCount { tag: sec.tag }, rng);
			for (nth, &(at, len)) in sec.records.iter().enumerate() {
				for offset in (0..len.saturating_sub(3)).step_by(4) {
					if !small(at + offset) {
						continue;
					}
					let kind = Kind {
						biq: true,
						tag: sec.tag,
						size: 0,
						offset,
						byte: false,
						count: false,
					};
					let place = Place::Biq {
						tag: sec.tag,
						nth,
						offset,
					};
					offer(kind, save, place, rng);
				}
			}
		}
	}
	found.into_iter().map(|(k, (_, m))| (k, m)).collect()
}

/// The saves and scenario files whose names contain `only`.
fn names_with(only: &str) -> Vec<String> {
	save_names()
		.into_iter()
		.filter(|s| s.contains(only))
		.collect()
}

/// Every kind of place of the files `names`, with each of the values: its
/// place drawn from `seed`.
fn systematic(seed: u32, names: &[String]) -> Vec<Mutation> {
	let mut rng = Lcg(seed);
	let mut out = Vec::new();
	for (kind, m) in kinds(names, &mut rng) {
		if kind.byte {
			for v in byte_values {
				out.push(Mutation {
					value: u32::from(v),
					..m.clone()
				});
			}
		} else {
			for v in dword_values {
				out.push(Mutation {
					value: v,
					..m.clone()
				});
			}
		}
	}
	out
}

/// `n` of the mutations `all`, drawn from `seed`.
fn sample(n: usize, seed: u32, mut all: Vec<Mutation>) -> Vec<Mutation> {
	let mut rng = Lcg(seed ^ 0x9e37_79b9);
	let mut out = Vec::new();
	while out.len() < n && !all.is_empty() {
		let k = rng.below(all.len());
		out.push(all.swap_remove(k));
	}
	out
}

fn regressions() -> Vec<Mutation> {
	include_str!("fuzz_tests/regressions.txt")
		.lines()
		.filter_map(|l| {
			let m = Mutation::from_line(l);
			assert!(
				m.is_some() || l.trim().is_empty() || l.starts_with('#'),
				"a malformed regression: {l}"
			);
			m
		})
		.collect()
}

/// What a case's child did.
enum Outcome {
	/// It loaded and played.
	Played,
	/// The game's checks refused the load.
	Refused,
	/// The save has no such place.
	Absent,
	/// The game ended itself where the original does: an x86 divide error
	/// it keeps (`civ3_base::x86::divide_error`).
	Trapped(String),
	Failed(String),
	TimedOut,
}

/// The mutations, each in a child process, CIV3R_FUZZ_JOBS of them at once
/// (default 4): the failures, by mutation.
fn run_cases(test: &str, cases: &[Mutation], turns: u32) -> Vec<String> {
	let turns = turns.to_string();
	let next = Mutex::new(cases.iter());
	let failures = Mutex::new(Vec::new());
	// Played, refused, absent and trapped.
	let tally = Mutex::new([0usize; 4]);
	let workers = std::env::var("CIV3R_FUZZ_JOBS")
		.ok()
		.and_then(|n| n.parse().ok())
		.unwrap_or(default_jobs)
		.max(1);
	let scratch = Scratch::new("fuzz-runs");
	let started = Instant::now();
	std::thread::scope(|scope| {
		for worker in 0..workers {
			let (next, failures, tally, scratch, turns) =
				(&next, &failures, &tally, &scratch, &turns);
			scope.spawn(move || {
				loop {
					let Some(m) = next.lock().unwrap().next() else {
						return;
					};
					let outcome = run_child(test, m, scratch.path(), worker, turns);
					let counted = |k: usize| tally.lock().unwrap()[k] += 1;
					let why = match outcome {
						Outcome::Played => {
							counted(0);
							continue;
						}
						Outcome::Refused => {
							counted(1);
							continue;
						}
						Outcome::Absent => {
							counted(2);
							continue;
						}
						Outcome::Trapped(why) => {
							counted(3);
							eprintln!("TRAPPED {m}: {why}");
							continue;
						}
						Outcome::Failed(why) => why,
						Outcome::TimedOut => format!("no end within {:?}", time_limit()),
					};
					eprintln!("FAILED {m}\n{why}");
					failures.lock().unwrap().push(format!("{m}\n{why}"));
				}
			});
		}
	});
	let [played, refused, absent, trapped] = tally.into_inner().unwrap();
	eprintln!(
		"{} crafted saves in {:.0?}: {played} played, {refused} refused, {trapped} ended by a \
		 divide error the game keeps, {absent} without the place",
		cases.len(),
		started.elapsed()
	);
	failures.into_inner().unwrap()
}

/// A panic's message and place from a child's stderr, or its last lines.
fn panic_of(stderr: &str) -> String {
	let lines: Vec<&str> = stderr.lines().collect();
	if let Some(k) = lines.iter().position(|l| l.contains("panicked at")) {
		return lines[k..(k + 2).min(lines.len())].join("\n");
	}
	let from = lines.len().saturating_sub(4);
	lines[from..].join("\n")
}

fn run_child(test: &str, m: &Mutation, scratch: &Path, worker: usize, turns: &str) -> Outcome {
	let folder = scratch.join(format!("case-{worker}"));
	let _ = std::fs::remove_dir_all(&folder);
	std::fs::create_dir_all(&folder).unwrap();
	let log = scratch.join(format!("{worker}.log"));
	let stderr = std::fs::File::create(&log).unwrap();
	let out = scratch.join(format!("{worker}.out"));
	let stdout = std::fs::File::create(&out).unwrap();
	let mut child = Command::new(std::env::current_exe().unwrap())
		.args([
			"--exact",
			test,
			"--nocapture",
			"--test-threads=1",
			"--include-ignored",
		])
		.env(child_case, m.to_string())
		.env(child_scratch, &folder)
		.env("CIV3R_FUZZ_TURNS", turns)
		.env("CIV3R_DETERMINISTIC", "1")
		.env("CIV3R_HEADLESS", "1")
		.env("CIV3R_LOG", "error")
		.env("RUST_BACKTRACE", "0")
		.env("DBUS_SESSION_BUS_ADDRESS", "disabled:")
		.env("DBUS_SYSTEM_BUS_ADDRESS", "disabled:")
		.env_remove("DISPLAY")
		.env_remove("WAYLAND_DISPLAY")
		.stdout(stdout)
		.stderr(stderr)
		.spawn()
		.unwrap();
	let deadline = Instant::now() + time_limit();
	let status = loop {
		if let Some(status) = child.try_wait().unwrap() {
			break Some(status);
		}
		if Instant::now() > deadline {
			let _ = child.kill();
			let _ = child.wait();
			break None;
		}
		std::thread::sleep(Duration::from_millis(50));
	};
	let stdout = std::fs::read_to_string(&out).unwrap_or_default();
	let Some(status) = status else {
		return Outcome::TimedOut;
	};
	if status.success() {
		if stdout.contains("FUZZ absent") {
			return Outcome::Absent;
		}
		if stdout.contains("FUZZ refused") {
			return Outcome::Refused;
		}
		if stdout.contains("FUZZ done") {
			return Outcome::Played;
		}
	}
	let stderr = std::fs::read_to_string(&log).unwrap_or_default();
	if let Some(line) = stderr
		.lines()
		.find(|l| l.contains("fatal: divide error in"))
	{
		return Outcome::Trapped(line.trim().to_owned());
	}
	Outcome::Failed(format!("{status}: {}", panic_of(&stderr)))
}

/// The case of the line in `child_case`, in this process: load the mutated
/// save, play the turns between the players with every player the AI's,
/// and save the game again.
fn run_case(install: &Path, line: &str) {
	assert!(
		civ3_core::clock::deterministic(),
		"the case runs in deterministic mode"
	);
	let m = Mutation::from_line(line).expect("the child's mutation");
	let Some(data) = mutated(&m) else {
		println!("FUZZ absent");
		return;
	};
	let turns: u32 = std::env::var("CIV3R_FUZZ_TURNS")
		.ok()
		.and_then(|t| t.parse().ok())
		.expect("the child's turns");
	let install = std::fs::canonicalize(install).unwrap();
	let scratch = PathBuf::from(std::env::var_os(child_scratch).expect("the child's scratch"));
	let conquests = scratch.join("Conquests");
	let folder = conquests.join("Saves").join("Fuzz");
	std::fs::create_dir_all(&folder).unwrap();
	std::fs::write(
		conquests.join("conquests.ini"),
		b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
	)
	.unwrap();
	std::fs::write(scratch.join("civ3remaster.ini"), b"").unwrap();
	let scenario = is_scenario(&m.save);
	if scenario {
		let folder = conquests.join("Scenarios");
		std::fs::create_dir_all(&folder).unwrap();
		std::fs::write(folder.join("Fuzz.biq"), &data).unwrap();
	} else {
		std::fs::write(folder.join("in.SAV"), &data).unwrap();
	}
	let _files = files(&install, Some(&scratch));
	civ3_core::log::set_level(civ3_core::log::Level::Error);

	let mut s = Session::start();
	s.ui.plays = true;
	if scenario {
		if !new_game_of(&mut s, b"Scenarios\\Fuzz.biq") {
			println!("FUZZ refused");
			return;
		}
	} else {
		let r = s.load(b"Saves\\Fuzz\\in.SAV");
		if r != load::loaded {
			println!("FUZZ refused {r}");
			return;
		}
	}
	s.ui.loading = false;
	s.gs.game.human_players = 0;
	s.ui.set_screen_player(0);
	for _ in 0..turns {
		crate::turn_loop::interturn(&mut s.cx());
		if s.gs.quit_game != 0 {
			break;
		}
	}
	s.save(b"Saves\\Fuzz\\out.SAV");
	println!("FUZZ done");
}

/// A new game on the scenario at `path` (in the game's folder), as the
/// rules harness's Quick Start makes one (mode 2, without the setup's
/// screens) on its rules: the scenario loaded whole, a world generated of
/// the random size and settings drawn from a fixed seed, and the game up to
/// its first turn. Whether the scenario loaded and the game started. The
/// scenario's own setup, which keeps its map and players, takes the player
/// setup screen.
fn new_game_of(s: &mut Session, path: &[u8]) -> bool {
	use crate::map::{Map, WorldCharacteristics};
	use crate::scenario::Scenario;
	use crate::score::History;
	const seed: u32 = 0x5eed;
	let mut mask = [0u32; 5];
	crate::save::scenario_load::set_all_sections(&mut mask);
	if Scenario::load(&mut s.cx(), Some(path), None, &mask, 0) != 0 {
		return false;
	}
	let civilizations = s.gs.scenario.civilization_count;
	let settings = &mut s.gs.new_game;
	settings.seed = seed as i32;
	settings.world_size = 5;
	let random = WorldCharacteristics::random_choice;
	settings.aridity = random;
	settings.landmass = random;
	settings.ocean_coverage = random;
	settings.temperature = random;
	settings.age = random;
	settings.factions = [-1; 31];
	settings.factions[0] = civilizations;
	s.es.rand.srand(seed);
	// The main menu's new game: the world's settings from the new game's,
	// clamped, the random world size drawn on rand, then the setup.
	let settings = s.gs.new_game.clone();
	let world = &mut s.gs.scenario.map.world;
	world.aridity = settings.aridity.clamp(0, 3);
	world.chosen_barbarian_activity = settings.barbarian_activity.clamp(-1, 4);
	world.landmass = settings.landmass.clamp(0, 3);
	world.ocean_coverage = settings.ocean_coverage.clamp(0, 4);
	world.temperature = settings.temperature.clamp(0, 3);
	world.age = settings.age.clamp(0, 3);
	world.world_size = (s.es.rand.rand() as i32 % 5).clamp(0, 4);
	if crate::new_game::set_up(&mut s.cx(), 2) != 0 {
		return false;
	}
	History::record_turn(&mut s.gs);
	let visible = s.gs.scenario.game_setup.map_visible != 0;
	Map::reveal(&mut s.cx(), visible);
	true
}

/// The child's case, where this process is one: whether it was.
fn child(install: &Path) -> bool {
	let Ok(line) = std::env::var(child_case) else {
		return false;
	};
	run_case(install, &line);
	true
}

#[test]
fn crafted_saves_regressions() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if child(Path::new(&install)) {
		return;
	}
	let cases = regressions();
	let failures = run_cases(
		"save::fuzz_tests::crafted_saves_regressions",
		&cases,
		regression_turns,
	);
	assert!(
		failures.is_empty(),
		"{} of {} crafted saves failed:\n{}",
		failures.len(),
		cases.len(),
		failures.join("\n")
	);
}

#[test]
#[ignore = "slow: thousands of crafted saves, each loaded and played"]
fn crafted_saves_fuzz() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if child(Path::new(&install)) {
		return;
	}
	let listed = std::env::var("CIV3R_FUZZ_LIST").ok().map(|file| {
		std::fs::read_to_string(file)
			.expect("CIV3R_FUZZ_LIST's file")
			.lines()
			.filter_map(Mutation::from_line)
			.collect::<Vec<_>>()
	});
	let cases = match std::env::var("CIV3R_FUZZ_ONLY") {
		Ok(line) => vec![Mutation::from_line(&line).expect("CIV3R_FUZZ_ONLY's mutation")],
		Err(_) if listed.is_some() => listed.unwrap_or_default(),
		Err(_) => {
			let n = std::env::var("CIV3R_FUZZ_CASES")
				.ok()
				.and_then(|n| n.parse().ok())
				.unwrap_or(2000);
			let seed = std::env::var("CIV3R_FUZZ_SEED")
				.ok()
				.and_then(|s| u32::from_str_radix(s.trim_start_matches("0x"), 16).ok())
				.unwrap_or(default_seed);
			let only = std::env::var("CIV3R_FUZZ_SAVES").unwrap_or_default();
			let names = names_with(&only);
			let all = systematic(seed, &names);
			eprintln!("{} systematic mutations", all.len());
			if n == 0 || n >= all.len() {
				all
			} else {
				sample(n, seed, all)
			}
		}
	};
	let turns = std::env::var("CIV3R_FUZZ_TURNS")
		.ok()
		.and_then(|t| t.parse().ok())
		.unwrap_or(default_turns);
	let failures = run_cases("save::fuzz_tests::crafted_saves_fuzz", &cases, turns);
	assert!(
		failures.is_empty(),
		"{} of {} crafted saves failed:\n{}",
		failures.len(),
		cases.len(),
		failures.join("\n")
	);
}

#[test]
fn mutations_read_back_as_written() {
	for line in [
		"rome_conquest.SAV UNIT[12]+0x14=0x20",
		"rome_conquest.SAV biq:PRTO[3]+0x10=b0xff",
		"rome_conquest.SAV biq:VER#[count]=0x7fffffff",
		"Conquests/Scenarios/1 MP Mesopotamia.biq biq:GOOD[2]+0x8=0x20",
		"space_win.SAV BIC_[0]+0x11c=0x1000",
	] {
		let m = Mutation::from_line(line).unwrap();
		assert_eq!(m.to_string(), line);
	}
	assert!(Mutation::from_line("# a comment").is_none());
	let m = Mutation::from_line("rome_conquest.SAV UNIT[1]+0x4=0x1 # a note").unwrap();
	assert_eq!(m.save, "rome_conquest.SAV");
}
