//! Save codec tests on the committed saves (`saves/`) against expected values
//! in `codec_tests/saves.txt`: `TempFile` explode/implode compression and
//! record-by-record read/write round-trips for the classes below (accounting
//! for unset save bytes and the empty initial turn added when reading replays).
//! Each fixture line records the exploded and recompressed lengths and hashes,
//! scenario/game counts, and record offsets in the exploded save.

use std::path::{Path, PathBuf};

use civ3_base::layout::{OriginalLayout, SavedRange};
use civ3_base::raw::load;
use civ3_base::symbols::globals;
use civ3_base::{fourcc, original_offset, saved, vtable};
use civ3_core::hash::{FNV_BASIS, fnv1a64};
use civ3_engine::state::EngineState;

use crate::city::{
	BITMAP_BLOCK, BitmapAt, BuildingInfoOf, CITIZEN_BLOCK, CITY_BUILDINGS_BLOCK, City,
};
use crate::engine::dataio::{self, BlockOwner, DataIO, DataIOBase};
use crate::game::{DateAt, Game, GameDate};
use crate::map::{CONTINENT_BLOCK, Continent};
use crate::net::civ3_peer::{Civ3Peer, TheCiv3Peer};
use crate::palace::{PALACE_BLOCK, Palace, PalaceAt};
use crate::player::{CULTURE_BLOCK, CultureOf, ESPIONAGE_BLOCK, EspionageOf, Leader};
use crate::replay::ReplaySystem;
use crate::save::TempFile;
use crate::score::Histograph;
use crate::state::{Cx, GameState};
use crate::tile::{AIRBASE_BLOCK, MAP_BUILDING_BLOCK, MapBuilding};
use crate::tutorial::{TUTORIAL_BLOCK, TheTutorial};

use crate::testing::headless::Headless;
use crate::testing::{files, game_path};

/// A save's line of the recorded results.
struct Expected {
	name: String,
	exploded: (usize, u64),
	compressed: (usize, u64),
	techs: i32,
	buildings: i32,
	unit_types: i32,
	base_unit_types: i32,
	biq: (u32, u32),
	/// units, cities, colonies, airbases, victory locations, radar towers,
	/// outposts
	counts: [i32; 7],
	game: usize,
	console: usize,
	colonies: usize,
	folder: usize,
	palaces: usize,
	history: usize,
	tutorial: usize,
	foreign: usize,
	replay: usize,
	netq: usize,
	peer: usize,
	/// airbases, victory locations, radar towers, outposts, the end
	buildings_at: [usize; 5],
}

fn expected() -> Vec<Expected> {
	include_str!("codec_tests/saves.txt")
		.lines()
		.filter(|l| !l.starts_with('#') && !l.is_empty())
		.map(|line| {
			let f: Vec<&str> = line.split(' ').collect();
			let n = |i: usize| f[i].parse::<usize>().unwrap();
			let i = |k: usize| f[k].parse::<i32>().unwrap();
			let hex = |k: usize| u64::from_str_radix(f[k], 16).unwrap();
			let (major, minor) = f[9].split_once('.').unwrap();
			let counts: Vec<i32> = f[10].split(',').map(|c| c.parse().unwrap()).collect();
			Expected {
				name: f[0].to_owned(),
				exploded: (n(1), hex(2)),
				compressed: (n(3), hex(4)),
				techs: i(5),
				buildings: i(6),
				unit_types: i(7),
				base_unit_types: i(8),
				biq: (major.parse().unwrap(), minor.parse().unwrap()),
				counts: counts.try_into().unwrap(),
				game: n(11),
				console: n(12),
				colonies: n(13),
				folder: n(14),
				palaces: n(15),
				history: n(16),
				tutorial: n(17),
				foreign: n(18),
				replay: n(19),
				netq: n(20),
				peer: n(21),
				buildings_at: [n(22), n(23), n(24), n(25), n(26)],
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

/// The saves a run checks: all, or those whose names contain
/// CIV3R_CODEC_SAVES's text.
fn selected() -> Vec<Expected> {
	let only = std::env::var("CIV3R_CODEC_SAVES").unwrap_or_default();
	expected()
		.into_iter()
		.filter(|e| e.name.contains(&only))
		.collect()
}

/// The DCL's io over bytes in memory.
struct Memory<'a> {
	input: &'a [u8],
	at: usize,
	out: Vec<u8>,
}

impl civ3_base::dcl::Io for Memory<'_> {
	fn read(&mut self, buffer: &mut [u8]) -> u32 {
		let n = buffer.len().min(self.input.len() - self.at);
		buffer[..n].copy_from_slice(&self.input[self.at..self.at + n]);
		self.at += n;
		n as u32
	}
	fn write(&mut self, buffer: &[u8]) {
		self.out.extend_from_slice(buffer);
	}
}

/// A save's bytes, exploded where the game compressed it.
fn exploded(expected: &Expected) -> Vec<u8> {
	let data = std::fs::read(saves().join(&expected.name)).unwrap();
	if data.starts_with(b"CIV3") {
		return data;
	}
	let mut io = Memory {
		input: &data,
		at: 0,
		out: Vec::new(),
	};
	let mut work = Box::new(civ3_base::dcl::ExplodeWork::new());
	assert_eq!(
		civ3_base::dcl::explode(&mut io, &mut work),
		civ3_base::dcl::OK
	);
	io.out
}

// The bytes the game saves without having set them, by FOURCC and record
// size (golden's save.rs): the game writes zeros where the original writes
// what its memory held.
const UNSET: &[(&[u8; 4], usize, (usize, usize))] =
	&[(b"AIBS", 0x14, (0x11, 0x13)), (b"RPLE", 0x0a, (0x07, 0x09))];

/// `written` and `original`, records at the same places, equal but in the
/// unset bytes of the record of `tag` at `at`.
fn assert_same_record(what: &str, original: &[u8], written: &[u8]) {
	assert_eq!(original.len(), written.len(), "{what}: lengths");
	let tag: [u8; 4] = original[..4].try_into().unwrap();
	let size = load::<u32>(original, 4) as usize;
	for (k, (a, b)) in original.iter().zip(written).enumerate() {
		let masked = UNSET
			.iter()
			.any(|(t, s, (lo, hi))| **t == tag && *s == size && k >= 8 + lo && k <= 8 + hi);
		assert!(a == b || masked, "{what}: byte {k:#x} {a:#04x} / {b:#04x}");
	}
}

/// A state for the records, the interface none.
fn state() -> (Box<EngineState>, Box<GameState>) {
	let mut es = Box::new(EngineState::new());
	let gs = GameState::new(&mut es);
	(es, gs)
}

/// A record's base as its class's constructor leaves it: the class and the
/// FOURCC, no block yet.
fn base(class: civ3_base::Vtable, tag: &[u8; 4]) -> DataIOBase {
	let mut io = DataIOBase::new();
	io.vtable = class;
	io.fourcc = fourcc(tag);
	io
}

/// A record read through its class's slot and written back: the record's
/// bytes, and both the read's and the write's results.
fn round_trip(cx: &mut Cx<'_>, record: &mut dyn DataIO, bytes: &[u8], what: &str) -> usize {
	let n = record.read(cx, bytes) as usize;
	assert_eq!(n, 8 + load::<u32>(bytes, 4) as usize, "{what}: read");
	let mut out = vec![0u8; n];
	assert_eq!(record.write(cx, &mut out) as usize, n, "{what}: write");
	assert_same_record(what, &bytes[..n], &out);
	n
}

/// The records of `tag` of `size` bytes in `data`'s range.
fn records_of(data: &[u8], range: std::ops::Range<usize>, tag: &[u8; 4], size: u32) -> Vec<usize> {
	(range.start..range.end - 8)
		.filter(|&p| &data[p..p + 4] == tag && load::<u32>(data, p + 4) == size)
		.collect()
}

/// Verifies explode and implode round-trips on compressed saves under 100 KB.
#[test]
fn compression_round_trips() {
	compression(|data| !data.starts_with(b"CIV3") && data.len() < 100_000);
}

/// Every save, the rest of the compressed ones and the game's uncompressed
/// ones, which save_game writes before it compresses them (minutes in a
/// debug build): `cargo test -- --ignored`.
#[test]
#[ignore]
fn compression_of_every_save_matches_expected() {
	compression(|_| true);
}

/// The saves `which` takes, exploded by TempFile's decompress (where the
/// game compressed them) and imploded by its compress, through the C
/// runtime's files.
fn compression(which: impl Fn(&[u8]) -> bool) {
	// The temporary files (save0.tmp on) go to the game's folder of an
	// install of their own.
	let dir = tempfile::tempdir().unwrap();
	let install = dir.path().join("install");
	std::fs::create_dir_all(install.join("Conquests")).unwrap();
	let _files = files(&install, None);
	let path = |name: &str| game_path(&dir.path().join(name));
	for e in selected() {
		let original = std::fs::read(saves().join(&e.name)).unwrap();
		if !which(&original) {
			continue;
		}
		std::fs::write(dir.path().join("in.SAV"), &original).unwrap();
		let _ = std::fs::remove_file(dir.path().join("exploded.bin"));
		let _ = std::fs::remove_file(dir.path().join("compressed.bin"));
		let (input, exploded, compressed) =
			(path("in.SAV"), path("exploded.bin"), path("compressed.bin"));
		let mut temp = TempFile::new();
		let read_from = temp.decompress_file(&input, Some(&exploded)).to_vec();
		drop(temp);
		let was_compressed = read_from != input;
		assert_eq!(was_compressed, !original.starts_with(b"CIV3"), "{}", e.name);
		if !was_compressed {
			std::fs::write(dir.path().join("exploded.bin"), &original).unwrap();
		}
		let plain = std::fs::read(dir.path().join("exploded.bin")).unwrap();
		assert_eq!(digest(&plain), e.exploded, "{}: exploded", e.name);
		let mut temp = TempFile::new();
		assert_eq!(
			temp.compress_file(&exploded, Some(&compressed)),
			0,
			"{}",
			e.name
		);
		drop(temp);
		let packed = std::fs::read(dir.path().join("compressed.bin")).unwrap();
		assert_eq!(digest(&packed), e.compressed, "{}: compressed", e.name);
		if was_compressed {
			assert!(packed == original, "{}: recompressed", e.name);
		}
	}
	// The temporary files are gone, each TempFile's drop or rename's.
	let left: Vec<_> = std::fs::read_dir(dir.path().join("install/Conquests"))
		.unwrap()
		.collect();
	assert!(left.is_empty(), "{left:?}");
}

/// GAME, its date and plague: a record whose arrays by the scenario's
/// records the read leaves out (counts of 0), read and written back; then,
/// with the scenario's counts and the arrays the record holds, the whole
/// record written as the save has it.
fn game_record(expected: &Expected, data: &[u8]) {
	let (mut es, mut gs) = state();
	gs.save_major = load(data, 6);
	gs.save_minor = load(data, 0xa);
	gs.game.io = base(vtable!(GAME_VTABLE), b"GAME");
	for date in [DateAt::Game, DateAt::PlagueStart, DateAt::PlagueChecked] {
		*date.date(&mut gs) = GameDate::new(&gs, BlockOwner::Frame, 0);
	}
	gs.game.plague.io = base(vtable!(PLAGUE_INFO_VTABLE), b"PLGI");
	let record = &data[expected.game..expected.console];
	let header = 8 + 0x350;
	let continents: i32 = load(
		record,
		8 + original_offset!(Game, "continent_count") as usize - 0x1c,
	);
	let cut = |n: i32| (n.max(0) as usize) * 4;
	let arrays_at = header + cut(continents);
	let arrays = cut(expected.techs)
		+ cut(expected.buildings) * 3
		+ expected.buildings as usize
		+ cut(expected.unit_types) * 2
		+ cut(expected.techs);
	let short: Vec<u8> = [&record[..arrays_at], &record[arrays_at + arrays..]].concat();
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut Headless::default(),
	};
	assert_eq!(
		Game::read(&mut cx, &short) as usize,
		short.len(),
		"{}: GAME read",
		expected.name
	);
	let mut out = vec![0u8; short.len()];
	assert_eq!(Game::write(&mut cx, &mut out) as usize, short.len());
	assert!(
		out == short,
		"{}: GAME without the scenario's arrays",
		expected.name
	);

	let ints = |at: usize, n: i32| -> Vec<i32> {
		(0..n.max(0) as usize)
			.map(|k| load(record, at + 4 * k))
			.collect()
	};
	let scenario = &mut cx.gs.scenario;
	(
		scenario.tech_count,
		scenario.building_count,
		scenario.unit_type_count,
		scenario.base_unit_type_count,
	) = (
		expected.techs,
		expected.buildings,
		expected.unit_types,
		expected.base_unit_types,
	);
	(scenario.version.major, scenario.version.minor) = expected.biq;
	let game = &mut cx.gs.game;
	let mut at = arrays_at;
	let mut take = |n: i32| {
		let v = ints(at, n);
		at += cut(n);
		v
	};
	game.players_with_tech = Some(take(expected.techs));
	game.wonder_cities = Some(take(expected.buildings));
	let built = record[at..at + expected.buildings as usize].to_vec();
	at += expected.buildings as usize;
	game.wonders_built = Some(built);
	let mut take = |n: i32| {
		let v = ints(at, n);
		at += cut(n);
		v
	};
	game.building_governor_flags = Some(take(expected.buildings));
	game.building_governor_flags_often = Some(take(expected.buildings));
	game.unit_governor_flags = Some(take(expected.unit_types));
	game.unit_governor_flags_often = Some(take(expected.unit_types));
	game.tech_governor_flags = Some(take(expected.techs));
	assert_eq!(at, arrays_at + arrays);
	let mut out = vec![0u8; record.len()];
	assert_eq!(Game::write(&mut cx, &mut out) as usize, record.len());
	assert!(out == record, "{}: GAME", expected.name);
	assert_eq!(
		Game::record_size(cx.gs) as usize,
		record.len(),
		"{}: GAME's size",
		expected.name
	);
}

/// HIST, read and written back, and its size.
fn history_record(expected: &Expected, data: &[u8]) {
	let (_es, mut gs) = state();
	gs.game.flags = load(data, expected.game + 8 + 8);
	gs.history.io = base(vtable!(HISTOGRAPH_VTABLE), b"HIST");
	let record = &data[expected.history..expected.tutorial];
	assert_eq!(
		Histograph::read(&mut gs, record) as usize,
		record.len(),
		"{}: HIST read",
		expected.name
	);
	let mut out = vec![0u8; record.len()];
	assert_eq!(Histograph::write(&mut gs, &mut out) as usize, record.len());
	assert!(out == record, "{}: HIST", expected.name);
	assert_eq!(
		Histograph::record_size(&mut gs) as usize,
		record.len(),
		"{}: HIST's size",
		expected.name
	);
}

/// The replay's empty first turn, which its read adds to those it reads.
const EMPTY_RPLT: [u8; 17] = [
	b'R', b'P', b'L', b'T', 5, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
];

/// RPLS, read and written back: the save's records after the empty first
/// turn, as a reloaded save has them.
fn replay_record(expected: &Expected, data: &[u8]) {
	let (_es, mut gs) = state();
	ReplaySystem::construct(&mut gs);
	let record = &data[expected.replay..expected.netq];
	assert_eq!(
		ReplaySystem::read_data(&mut gs, record) as usize,
		record.len(),
		"{}: RPLS read",
		expected.name
	);
	let mut out = vec![0u8; record.len() + EMPTY_RPLT.len()];
	assert_eq!(
		ReplaySystem::write_data(&mut gs, &mut out) as usize,
		out.len()
	);
	assert_eq!(ReplaySystem::total_data_size(&mut gs) as usize, out.len());
	assert_eq!(&out[..4], &record[..4]);
	assert_eq!(load::<i32>(&out, 4), load::<i32>(record, 4) + 1);
	assert_eq!(&out[8..8 + EMPTY_RPLT.len()], &EMPTY_RPLT[..]);
	let rest = &out[8 + EMPTY_RPLT.len()..];
	// The turns' records, each entry's compared apart for its unset bytes.
	let mut at = 8;
	for _ in 0..load::<i32>(record, 4) {
		let entries: i32 = load(record, at + 13);
		let turn = at - 8;
		assert_eq!(
			&rest[turn..turn + 17],
			&record[at..at + 17],
			"{}: RPLT",
			expected.name
		);
		at += 17;
		for _ in 0..entries {
			let size = 8 + load::<u32>(record, at + 4) as usize;
			let text = record[at + size..].iter().position(|&b| b == 0).unwrap() + 1;
			let n = size + text;
			assert_same_record("RPLE", &record[at..at + n], &rest[at - 8..at - 8 + n]);
			at += n;
		}
	}
	assert_eq!(at, record.len());
}

/// The records the base DataIO writes and reads: the palaces, the
/// tutorial, the map's buildings and the network object's; and those of
/// the players', the cities' and the map's that the base moves (CULT,
/// ESPN, BITM, CTZN, BINF's count, CONT), and the cities' DATEs.
fn base_records(expected: &Expected, data: &[u8]) {
	let (mut es, mut gs) = state();
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut Headless::default(),
	};
	let mut at = expected.palaces;
	for i in 0..Palace::COUNT {
		let place = globals::PALACES + i * Palace::LAYOUT.size;
		let palace = &mut cx.gs.palaces[i as usize];
		palace.io = base(vtable!(PALACE_VTABLE), b"PALV");
		palace
			.io
			.set_block_of(BlockOwner::Global(place), &PALACE_BLOCK);
		at += round_trip(&mut cx, &mut PalaceAt(i as i32), &data[at..], "PALV");
	}
	assert_eq!(at, expected.history);
	cx.gs.tutorial.io = base(vtable!(CIV3_TUTORIAL_VTABLE), b"TUTR");
	cx.gs
		.tutorial
		.io
		.set_block_of(BlockOwner::Global(globals::TUTORIAL), &TUTORIAL_BLOCK);
	assert_eq!(
		expected.tutorial
			+ round_trip(
				&mut cx,
				&mut TheTutorial,
				&data[expected.tutorial..],
				"TUTR"
			),
		expected.foreign
	);

	let classes = [
		(
			vtable!(COLONY_VTABLE),
			expected.colonies,
			expected.counts[2],
			expected.folder,
		),
		(
			vtable!(AIRFIELD_VTABLE),
			expected.buildings_at[0],
			expected.counts[3],
			expected.buildings_at[1],
		),
		(
			vtable!(VICTORY_LOCATION_VTABLE),
			expected.buildings_at[1],
			expected.counts[4],
			expected.buildings_at[2],
		),
		(
			vtable!(RADAR_TOWER_VTABLE),
			expected.buildings_at[2],
			expected.counts[5],
			expected.buildings_at[3],
		),
		(
			vtable!(OUTPOST_VTABLE),
			expected.buildings_at[3],
			expected.counts[6],
			expected.buildings_at[4],
		),
	];
	for (class, mut at, count, end) in classes {
		for _ in 0..count {
			let tag: [u8; 4] = data[at..at + 4].try_into().unwrap();
			let mut building = cx.gs.map_buildings.insert(MapBuilding::default());
			let block = if class == vtable!(AIRFIELD_VTABLE) {
				AIRBASE_BLOCK
			} else {
				MAP_BUILDING_BLOCK
			};
			let b = &mut cx.gs.map_buildings[building];
			b.io = base(class, &tag);
			b.io.set_block_of(BlockOwner::object(building), &block);
			at += round_trip(&mut cx, &mut building, &data[at..], "map building");
		}
		assert_eq!(at, end);
	}

	// The network object's record: its read is the base's, which its slot
	// hands the record's bytes.
	const CIV3_PEER_BLOCK: SavedRange = saved!(Civ3Peer, "turn_slice", "progress_to");
	let tag: [u8; 4] = data[expected.peer..expected.peer + 4].try_into().unwrap();
	cx.gs.mp_peer.io = base(vtable!(CIV3_PEER_VTABLE), &tag);
	cx.gs
		.mp_peer
		.io
		.set_block_of(BlockOwner::Global(globals::CIV3_PEER), &CIV3_PEER_BLOCK);
	let record = &data[expected.peer..expected.buildings_at[0]];
	assert_eq!(
		dataio::read(&mut TheCiv3Peer, &mut cx, record) as usize,
		record.len()
	);
	let mut out = vec![0u8; record.len()];
	assert_eq!(
		DataIO::write(&mut TheCiv3Peer, &mut cx, &mut out) as usize,
		record.len()
	);
	assert!(
		out == record,
		"{}: the network object's record",
		expected.name
	);

	// The records inside others', found by their FOURCC and size between
	// the console's record and the colonies': at least the records the
	// game's objects have, and any stale header in bytes the game saves
	// unset, whose bytes the round trip keeps as they are.
	let nested = expected.console..expected.colonies;
	let player = BlockOwner::Global(globals::PLAYERS);
	cx.gs.players[0].culture.io = base(vtable!(CULTURE_VTABLE), b"CULT");
	cx.gs.players[0].culture.io.set_block_in(
		player,
		original_offset!(Leader, "culture"),
		&CULTURE_BLOCK,
	);
	let found = records_of(data, nested.clone(), b"CULT", CULTURE_BLOCK.size());
	assert!(
		found.len() >= Leader::COUNT as usize,
		"{}: CULT",
		expected.name
	);
	for at in found {
		round_trip(&mut cx, &mut CultureOf(0), &data[at..], "CULT");
	}
	let espionage = &mut cx.gs.players[0].diplomat_espionage;
	espionage.io = base(vtable!(DIPLOMAT_VTABLE), b"ESPN");
	espionage.io.set_block_in(
		player,
		original_offset!(Leader, "diplomat_espionage"),
		&ESPIONAGE_BLOCK,
	);
	let found = records_of(data, nested.clone(), b"ESPN", ESPIONAGE_BLOCK.size());
	assert!(
		found.len() >= 2 * Leader::COUNT as usize,
		"{}: ESPN",
		expected.name
	);
	for at in found {
		round_trip(
			&mut cx,
			&mut EspionageOf { player: 0, slot: 0 },
			&data[at..],
			"ESPN",
		);
	}

	let city = cx.gs.cities.insert(City::default());
	let founded = GameDate::new(cx.gs, BlockOwner::Frame, 0);
	let city_data = &mut cx.gs.cities[city];
	city_data.founded = founded;
	city_data.improvements.io = base(vtable!(BITMAP_VTABLE), b"BITM");
	city_data.improvements.io.set_block_in(
		BlockOwner::object(city),
		original_offset!(City, "improvements"),
		&BITMAP_BLOCK,
	);
	city_data.buildings.io = base(vtable!(BUILDING_INFO_VTABLE), b"BINF");
	city_data.buildings.io.set_block_in(
		BlockOwner::object(city),
		original_offset!(City, "buildings"),
		&CITY_BUILDINGS_BLOCK,
	);
	let found = records_of(data, nested.clone(), b"BITM", BITMAP_BLOCK.size());
	assert!(
		found.len() >= expected.counts[1] as usize,
		"{}: BITM",
		expected.name
	);
	for at in found {
		round_trip(
			&mut cx,
			&mut BitmapAt::Improvements(city),
			&data[at..],
			"BITM",
		);
	}
	let found = records_of(data, nested.clone(), b"BINF", CITY_BUILDINGS_BLOCK.size());
	assert!(
		found.len() >= expected.counts[1] as usize,
		"{}: BINF",
		expected.name
	);
	for at in found {
		// The count's record, which the city's own write follows with its
		// entries.
		let n = 8 + CITY_BUILDINGS_BLOCK.size() as usize;
		let mut record = BuildingInfoOf(city);
		assert_eq!(dataio::read(&mut record, &mut cx, &data[at..]) as usize, n);
		let mut out = vec![0u8; n];
		assert_eq!(dataio::write(&mut record, &mut cx, &mut out) as usize, n);
		assert!(out == data[at..at + n], "{}: BINF", expected.name);
	}
	for at in records_of(
		data,
		nested.clone(),
		b"DATE",
		crate::game::DATE_BLOCK.size(),
	) {
		let mut record = DateAt::Founded(city);
		round_trip(&mut cx, &mut record, &data[at..], "DATE");
	}
	let citizen = cx.gs.citizens.insert(Default::default());
	let z = &mut cx.gs.citizens[citizen];
	z.io = base(vtable!(CITIZEN_VTABLE), b"CTZN");
	z.io.set_block_of(BlockOwner::object(citizen), &CITIZEN_BLOCK);
	for at in records_of(data, nested.clone(), b"CTZN", CITIZEN_BLOCK.size()) {
		round_trip(&mut cx, &mut citizen.clone(), &data[at..], "CTZN");
	}
	let mut continent = cx.gs.continents.insert(Continent::default());
	let l = &mut cx.gs.continents[continent];
	l.io = base(vtable!(CONTINENT_VTABLE), b"CONT");
	l.io.set_block_of(BlockOwner::object(continent), &CONTINENT_BLOCK);
	for at in records_of(data, nested, b"CONT", CONTINENT_BLOCK.size()) {
		round_trip(&mut cx, &mut continent, &data[at..], "CONT");
	}
}

#[test]
fn records_read_and_write_back() {
	for e in selected() {
		let data = exploded(&e);
		assert_eq!(digest(&data), e.exploded, "{}", e.name);
		game_record(&e, &data);
		history_record(&e, &data);
		replay_record(&e, &data);
		base_records(&e, &data);
	}
}

// The corrupt saves' checks run in a child process of the test binary with
// no display, where DataIO's error boxes fail at once rather than wait for
// a click.
const CORRUPT_CHILD: &str = "CIV3_GAME_CORRUPT_CHILD";

/// Runs the test `name` (its path in the crate) in a child process without
/// a display, which gives its status and what it wrote to stderr.
fn in_child(name: &str) -> (bool, String) {
	let output = std::process::Command::new(std::env::current_exe().unwrap())
		.args(["--exact", name, "--nocapture", "--test-threads=1"])
		.env(CORRUPT_CHILD, name)
		.env_remove("DISPLAY")
		.env_remove("WAYLAND_DISPLAY")
		.env("SDL_VIDEO_DRIVER", "offscreen")
		.output()
		.unwrap();
	(
		output.status.success(),
		String::from_utf8_lossy(&output.stderr).into_owned(),
	)
}

fn is_child(name: &str) -> bool {
	std::env::var(CORRUPT_CHILD).as_deref() == Ok(name)
}

/// The records of a save that these checks read, as a load reads them, from
/// a copy of its bytes that may be cut short or corrupt: the header, GAME
/// (with no arrays by the scenario's records, which no scenario here
/// loads), the
/// palaces, HIST, TUTR, RPLS, the network object's and the map's buildings,
/// each from its place in the save, the palaces and the buildings in turn
/// until one fails.
fn read_everything(expected: &Expected, data: &[u8]) {
	let (mut es, mut gs) = state();
	let _ = super::save::read_header(&mut gs, data);
	gs.game.io = base(vtable!(GAME_VTABLE), b"GAME");
	for date in [DateAt::Game, DateAt::PlagueStart, DateAt::PlagueChecked] {
		*date.date(&mut gs) = GameDate::new(&gs, BlockOwner::Frame, 0);
	}
	gs.game.plague.io = base(vtable!(PLAGUE_INFO_VTABLE), b"PLGI");
	gs.history.io = base(vtable!(HISTOGRAPH_VTABLE), b"HIST");
	ReplaySystem::construct(&mut gs);
	let rest = dataio::rest;
	let mut ui = Headless::default();
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	Game::read(&mut cx, rest(data, expected.game as u32));
	let mut at = expected.palaces as u32;
	for i in 0..Palace::COUNT {
		let place = globals::PALACES + i * Palace::LAYOUT.size;
		let palace = &mut cx.gs.palaces[i as usize];
		palace.io = base(vtable!(PALACE_VTABLE), b"PALV");
		palace
			.io
			.set_block_of(BlockOwner::Global(place), &PALACE_BLOCK);
		let n = DataIO::read(&mut PalaceAt(i as i32), &mut cx, rest(data, at));
		if n == 0 {
			break;
		}
		at = at.wrapping_add(n);
	}
	Histograph::read(cx.gs, rest(data, expected.history as u32));
	cx.gs.tutorial.io = base(vtable!(CIV3_TUTORIAL_VTABLE), b"TUTR");
	cx.gs
		.tutorial
		.io
		.set_block_of(BlockOwner::Global(globals::TUTORIAL), &TUTORIAL_BLOCK);
	DataIO::read(
		&mut TheTutorial,
		&mut cx,
		rest(data, expected.tutorial as u32),
	);
	ReplaySystem::read_data(cx.gs, rest(data, expected.replay as u32));
	const CIV3_PEER_BLOCK: SavedRange = saved!(Civ3Peer, "turn_slice", "progress_to");
	cx.gs.mp_peer.io = base(vtable!(CIV3_PEER_VTABLE), b"PEER");
	cx.gs
		.mp_peer
		.io
		.set_block_of(BlockOwner::Global(globals::CIV3_PEER), &CIV3_PEER_BLOCK);
	dataio::read(&mut TheCiv3Peer, &mut cx, rest(data, expected.peer as u32));
	let lists = [
		(
			vtable!(COLONY_VTABLE),
			b"CLNY",
			expected.colonies,
			expected.counts[2],
		),
		(
			vtable!(AIRFIELD_VTABLE),
			b"AIBS",
			expected.buildings_at[0],
			expected.counts[3],
		),
		(
			vtable!(VICTORY_LOCATION_VTABLE),
			b"VLOC",
			expected.buildings_at[1],
			expected.counts[4],
		),
		(
			vtable!(RADAR_TOWER_VTABLE),
			b"RADT",
			expected.buildings_at[2],
			expected.counts[5],
		),
		(
			vtable!(OUTPOST_VTABLE),
			b"OUTP",
			expected.buildings_at[3],
			expected.counts[6],
		),
	];
	for (class, tag, at, count) in lists {
		let mut at = at as u32;
		for _ in 0..count {
			let mut building = cx.gs.map_buildings.insert(MapBuilding::default());
			let block = if class == vtable!(AIRFIELD_VTABLE) {
				AIRBASE_BLOCK
			} else {
				MAP_BUILDING_BLOCK
			};
			let b = &mut cx.gs.map_buildings[building];
			b.io = base(class, tag);
			b.io.set_block_of(BlockOwner::object(building), &block);
			let n = DataIO::read(&mut building, &mut cx, rest(data, at));
			if n == 0 {
				break;
			}
			at = at.wrapping_add(n);
		}
	}
}

/// A save's copies cut at places in each of these records, and with
/// the sizes and counts of its records' headers set too large or too small.
fn corrupt_copies(expected: &Expected, data: &[u8]) -> Vec<(String, Vec<u8>)> {
	let mut copies = Vec::new();
	let cuts = [
		0,
		3,
		5,
		9,
		13,
		0x1d,
		0x1e,
		expected.game + 4,
		expected.game + 0x100,
		expected.game + 8 + 0x350 + 10,
		expected.console - 3,
		expected.palaces + 7,
		expected.palaces + 0x9c + 3,
		expected.history + 5,
		expected.history + 20,
		expected.tutorial - 1,
		expected.tutorial + 10,
		expected.replay + 3,
		expected.replay + 12,
		expected.replay + 30,
		expected.replay + 60,
		expected.netq - 2,
		expected.peer + 12,
		expected.buildings_at[4] - 1,
	];
	for cut in cuts {
		copies.push((
			format!("cut at {cut:#x}"),
			data[..cut.min(data.len())].to_vec(),
		));
	}
	let date = expected.game
		+ 8
		+ 0x350
		+ data[expected.game + 8 + 0x350..expected.console]
			.windows(4)
			.position(|w| w == b"DATE")
			.unwrap();
	let dwords = [
		(6, 0x7fff_ffffu32),
		(0xa, 1),
		(expected.game + 4, 0x7fff_0000),
		(expected.game + 4, 0x10),
		(date + 4, 0x7fff_0000),
		(date + 4, 0),
		(expected.palaces + 4, 0x7fff_ffff),
		(expected.palaces + 4, 2),
		(expected.history + 4, 0x7fff_ffff),
		(expected.history + 12 + 8, 0x7fff_ffff),
		(expected.tutorial + 4, 0x7fff_ffff),
		(expected.replay + 4, 0x7fff_ffff),
		(expected.replay + 8 + 4, 0x7fff_ffff),
		(expected.replay + 8 + 13, 0x7fff_ffff),
		(expected.peer + 4, 0x7fff_ffff),
	];
	for (at, value) in dwords {
		let mut copy = data.to_vec();
		copy[at..at + 4].copy_from_slice(&value.to_le_bytes());
		let mut cut = copy.clone();
		copies.push((format!("{value:#x} at {at:#x}"), copy));
		cut.truncate(at + 8);
		copies.push((format!("{value:#x} at {at:#x}, cut after it"), cut));
	}
	copies
}

/// Truncated and corrupted copies of committed saves read as a load reads
/// them: every read ends, with its record, a short one, or a failure, and
/// none panics. Their compressed copies cut or with flipped bytes explode
/// to a file or fail as a file the game did not compress.
#[test]
fn corrupt_saves_end_cleanly() {
	let name = "save::codec_tests::corrupt_saves_end_cleanly";
	if !is_child(name) {
		let (succeeded, stderr) = in_child(name);
		assert!(succeeded, "{stderr}");
		return;
	}
	for e in expected().into_iter().filter(|e| {
		["rome_princess_captured", "hotseat_vikings_3400bc"]
			.iter()
			.any(|n| e.name.starts_with(n))
	}) {
		let data = exploded(&e);
		for (what, copy) in corrupt_copies(&e, &data) {
			eprintln!("{}: {what}", e.name);
			read_everything(&e, &copy);
		}
		let original = std::fs::read(saves().join(&e.name)).unwrap();
		if original.starts_with(b"CIV3") {
			continue;
		}
		let dir = tempfile::tempdir().unwrap();
		let install = dir.path().join("install");
		std::fs::create_dir_all(install.join("Conquests")).unwrap();
		let _files = files(&install, None);
		let mut copies = vec![original[..1000].to_vec(), original[..2].to_vec()];
		for at in [0, 1, 2, 100, 1000, original.len() / 2] {
			let mut copy = original.clone();
			copy[at] ^= 0x5a;
			copies.push(copy);
		}
		for copy in copies {
			std::fs::write(dir.path().join("in.SAV"), &copy).unwrap();
			let input = game_path(&dir.path().join("in.SAV"));
			let mut temp = TempFile::new();
			temp.decompress_file(&input, None);
		}
	}
}

/// A record's negative size ends the game where the original's copy
/// faults.
#[test]
fn a_negative_record_size_ends_the_game() {
	let name = "save::codec_tests::a_negative_record_size_ends_the_game";
	if !is_child(name) {
		let (succeeded, stderr) = in_child(name);
		assert!(
			!succeeded && stderr.contains("negative DataIO payload size -2"),
			"{stderr}"
		);
		return;
	}
	let e = expected()
		.into_iter()
		.find(|e| e.name.starts_with("rome_princess_captured"))
		.unwrap();
	let mut data = exploded(&e);
	data[e.palaces + 4..e.palaces + 8].copy_from_slice(&(-2i32).to_le_bytes());
	read_everything(&e, &data);
}
