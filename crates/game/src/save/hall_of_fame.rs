//! The campaigns' record and the high scores (`hall_of_fame`).
//!
//! The record's file goes through the engine's mapped file, a copy of the
//! file's bytes on the platform's files: create makes it at 1.1 times the
//! size of the record's records and the record's vtable writes them into
//! its view, which the close writes back; a read gives the view to the
//! vtable's read. The record's create lists the folder of Conquests!'
//! scenarios with the platform's directory search, as the original does
//! with FindFirstFileA, whose find data nothing else reads. The high
//! scores are a text file of the C runtime's streams, a line of
//! "%s %d %d %d %d %d\n" (str_high_score_format) each, which the Hall of
//! Fame reads.

use civ3_base::crt::streams::{fclose, fopen, put_text};
use civ3_base::crt::{Arg, sprintf};
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_base::{FixedString, record_code, vtable};
use civ3_engine::files::{MappedFile, TextReader};

use crate::engine::dataio::{BlockOwner, rest};
use crate::engine::saved_fields::read_saved_record;
use crate::hall_of_fame::{
	CampaignEntries, CampaignEntry, CampaignRecord, campaign_entry_fields, campaign_entry_names,
	campaign_entry_version,
};
use crate::image_strings::{str_campaign_record_file_text, str_scenario_extensions_2};
use crate::map::paths::resolve_before_scenario;
use crate::player::Player;
use crate::save::campaign_entries::campaign_entries_copy;
use crate::source_literals::{
	float_1_1, float_1_4, str_any_extension, str_conquests_folder, str_gmrc,
};
use crate::state::{Cx, GameState};

mod source_literals {
	civ3_base::literal!(pub float_0_6: f32 = f32::from_bits(0x3f19_999a));
	civ3_base::literal!(pub float_0_8: f32 = f32::from_bits(0x3f4c_cccd));
	civ3_base::literal!(pub float_1_2: f32 = f32::from_bits(0x3f99_999a));
	civ3_base::literal!(pub float_1_6: f32 = f32::from_bits(0x3fcc_cccd));
	civ3_base::literal!(pub float_1_8: f32 = f32::from_bits(0x3fe6_6666));
	civ3_base::string!(pub str_append = b"a");
	civ3_base::string!(pub str_campaign_record = b"CAMPAIGN_RECORD");
	civ3_base::string!(pub str_cmrc = b"CMRC");
	civ3_base::string!(pub str_high_score_format = b"%s %d %d %d %d %d\n");
	civ3_base::string!(pub str_high_scores = b"HighScores.cv3");
}

/// The record's file, campaign_record_file's string (a pointer slot of the
/// original's that nothing writes).
fn record_file() -> &'static [u8] {
	str_campaign_record_file_text.get()
}

/// The vector made `target` entries long: copies of `fill` added at its
/// end, or the entries past `target` erased (vector::resize, inlined).
fn resize(record: &mut CampaignRecord, target: i32, fill: &CampaignEntry) {
	let entries = &mut record.entries;
	if record_size_of(entries) < target {
		let last = entries.first.len();
		let n = (target - record_size_of(entries)) as u32;
		entries.insert(last, n, fill);
	} else if record_size_of(entries) > target {
		let last = entries.first.len();
		entries.erase(target as usize, last);
	}
}

fn record_size_of(entries: &CampaignEntries) -> i32 {
	entries.first.len() as i32
}

/// The record's size in bytes, through its vtable, as the file's: 1.1
/// times it, truncated.
fn file_size(record: &mut CampaignRecord) -> u32 {
	let size = record.record_size() as i32;
	ftol(f64::from(size) * f64::from(*float_1_1.get())) as u32
}

/// The record read from its file through `mapped`, or the file made where
/// it cannot be opened.
fn read_or_create(cx: &mut Cx<'_>, mapped: &mut MappedFile) {
	match mapped.open(&mut cx.es.search_paths, record_file(), 1) {
		None => {
			CampaignRecord::create(cx);
		}
		Some(view) => {
			cx.gs.campaign_record.read(view);
			mapped.close();
		}
	}
}

/// The file made anew through a mapped file and the record written into it.
/// Where the file cannot be made, the record is not written and the game
/// carries on, where the original writes through the null view.
fn write_file(gs: &mut GameState) {
	let mut mapped = MappedFile::new();
	let size = file_size(&mut gs.campaign_record);
	if let Some(view) = mapped.create(record_file(), size, 1) {
		gs.campaign_record.write(view);
	}
	mapped.close();
	mapped.destruct();
}

// The campaigns' labels of #CAMPAIGN_RECORD (Labels.txt), 0x104 bytes
// each: the screen's texts, then from the tenth the campaigns' names, which
// a scenario's file name starts with.
const label_size: u32 = 0x104;
const label_count: u32 = 19;
const first_campaign: u32 = 10;
const campaigns: u32 = 9;

/// The score weighed by the difficulty, as the original's switch: twice it,
/// 1.8, 1.6, 1.4, 1.2, as it is and 0.8 times it from the hardest down, 0.6
/// times it for the first and any other, truncated.
fn weighed(score: i32, difficulty: i32) -> i32 {
	let factors = [
		*source_literals::float_0_8.get(),
		1.0f32,
		*source_literals::float_1_2.get(),
		*float_1_4.get(),
		*source_literals::float_1_6.get(),
		*source_literals::float_1_8.get(),
	];
	let mut v = f64::from(score);
	let k = (difficulty as u32).wrapping_sub(1);
	if k == 6 {
		v += v;
	} else if k > 6 {
		v *= f64::from(*source_literals::float_0_6.get());
	} else if k != 1 {
		v *= f64::from(factors[k as usize]);
	}
	ftol(v)
}

/// The difficulty's name, the civilization's noun.
fn difficulty_name(gs: &GameState, i: i32) -> Vec<u8> {
	crate::state::scenario::difficulty(gs, i)
		.name
		.view()
		.to_vec()
}
fn civilization_noun(cx: &mut Cx<'_>, i: i32) -> Vec<u8> {
	let civilization = crate::state::scenario::civilization(cx.gs, i);
	civilization.get_noun(cx.es).to_vec()
}

// Game::flags under which a player's score is its victory points [guess:
// victory point scoring's].
const victory_point_flags: u32 = 0x26000;

impl CampaignEntry {
	/// An entry's scalar deleting destructor, slot 0 of its vtable: its
	/// DataIO's destructor. The vector's entries are freed with its block.
	pub fn delete_this(&mut self, flags: u32) {
		let _ = flags;
		self.io.vtable = vtable!(dataio_vtable);
	}

	/// An entry's read (DataIO::read_slot, slot 0xc) from `bytes`: its
	/// version's record, then the one of its fields from its name to its
	/// race, then, from version 1, its names'. The bytes read.
	pub fn read(&mut self, bytes: &[u8]) -> u32 {
		let mut io = self.io;
		let mut n = read_saved_record(
			&mut io,
			BlockOwner::Frame,
			self,
			&campaign_entry_version,
			bytes,
		);
		n = n.wrapping_add(read_saved_record(
			&mut io,
			BlockOwner::Frame,
			self,
			&campaign_entry_fields,
			rest(bytes, n),
		));
		if self.version >= 1 {
			n = n.wrapping_add(read_saved_record(
				&mut io,
				BlockOwner::Frame,
				self,
				&campaign_entry_names,
				rest(bytes, n),
			));
		}
		self.io = io;
		n
	}
}

impl CampaignRecord {
	/// The game's record built (its constructor, before WinMain): no
	/// entries, then the least of them, each a copy of a cleared entry; the
	/// labels read once; "CMRC"; the least again, emptied; and the file made
	/// where it is not there.
	pub fn construct(cx: &mut Cx<'_>) {
		let record = &mut cx.gs.campaign_record;
		record.io = crate::engine::dataio::DataIOBase::new();
		record.io.vtable = vtable!(campaign_record_vtable);
		record.entries = CampaignEntries::new();
		{
			let mut fill = CampaignEntry::new();
			fill.set_fourcc(str_gmrc.get());
			record.entries.resize(CampaignEntries::least, &fill);
		}
		let mut mapped = MappedFile::new();
		if cx.gs.campaign_labels_loaded == 0 {
			let mut reader = TextReader::with_size(label_size);
			let labels = cx.es.labels_file.get();
			let path = resolve_before_scenario(cx, labels, true).to_vec();
			let missing = reader.open(
				cx.es,
				Some(&path),
				Some(source_literals::str_campaign_record.get()),
			);
			if !missing {
				// lstrcpynA's: at most 0x103 bytes and a NUL. A line past the
				// file's end (read_line's null) leaves the label as it was,
				// as lstrcpynA's exception handler leaves it ("Campaign
				// labels past the labels' end").
				for i in 0..label_count as usize {
					let Some(line) = reader.read_line() else {
						continue;
					};
					let line = cstr::view(line).to_vec();
					let n = line.len().min(label_size as usize - 1);
					cx.gs.campaign_labels[i].assign(&line[..n]);
				}
			}
			reader.close();
			reader.destruct();
			cx.gs.campaign_labels_loaded = 1;
		}
		let record = &mut cx.gs.campaign_record;
		record.io.fourcc = record_code(source_literals::str_cmrc.get(), true);
		let last = record.entries.first.len();
		record.entries.erase(0, last);
		resize(record, CampaignEntries::least as i32, &CampaignEntry::new());
		record.unknown_1c = 0;
		record.count = 0;
		if mapped
			.open(&mut cx.es.search_paths, record_file(), 1)
			.is_some()
		{
			mapped.close();
		} else {
			CampaignRecord::create(cx);
		}
		mapped.destruct();
	}

	/// The game's record's file made from what the folder of Conquests!'
	/// scenarios holds: an entry for each BIQ file whose name starts with a
	/// campaign's, not won yet, and the file written after each. Whether it
	/// added any. The pattern is built in the game's temporary string.
	pub fn create(cx: &mut Cx<'_>) -> bool {
		let mut pattern = cstr::view(str_conquests_folder.get()).to_vec();
		pattern.extend_from_slice(str_any_extension.get());
		pattern.extend_from_slice(str_scenario_extensions_2.get());
		cx.es.temp_str.assign(&pattern);
		let Ok(found) = civ3_io::file::find(cx.es.temp_str.view()) else {
			return false;
		};
		let mut added = false;
		for entry in found {
			let name = entry.name;
			let record = &cx.gs.campaign_record;
			let known = (0..record.count).any(|i| record.entry(i).name_text() == name);
			if known {
				continue;
			}
			let mut e = CampaignEntry::new();
			// The name without its folder and extension, where its last '.'
			// comes after the folder; else the whole name.
			let base = name
				.iter()
				.rposition(|&b| b == b'\\')
				.map_or(0, |slash| slash + 1);
			let stem = match name.iter().rposition(|&b| b == b'.') {
				Some(dot) if dot > base => &name[base..dot],
				_ => &name[..],
			};
			e.name.assign(stem);
			let entry_name = e.name_text();
			let campaign = (first_campaign..first_campaign + campaigns)
				.any(|i| entry_name.starts_with(cx.gs.campaign_labels[i as usize].view()));
			if campaign {
				e.score = CampaignEntry::no_score;
				e.campaign = 1;
				let record = &mut cx.gs.campaign_record;
				if record.size() <= record.count {
					let target = record.count + 10;
					resize(record, target, &CampaignEntry::new());
				}
				let k = record.count;
				record.count = k + 1;
				record.entries.first[k as usize].assign(&e);
				write_file(cx.gs);
				added = true;
			}
		}
		added
	}

	/// The entries cleared and read again from the file, or the file made. 1.
	pub fn reload(cx: &mut Cx<'_>) -> bool {
		let mut mapped = MappedFile::new();
		// The entries erased (erase(first, last), inlined): the copy of none
		// of them to the first, and what is left destroyed.
		let record = &mut cx.gs.campaign_record;
		let last = record.entries.first.len();
		let kept = campaign_entries_copy(&[], &mut record.entries.first);
		record.entries.destroy(kept, last);
		resize(record, CampaignEntries::least as i32, &CampaignEntry::new());
		record.unknown_1c = 0;
		record.count = 0;
		read_or_create(cx, &mut mapped);
		mapped.destruct();
		true
	}

	/// A win of the campaign `name` (the scenario's file name without its
	/// folder and extension): the record read again (or made), and the
	/// campaign's entry, if it has one, takes the win where its score
	/// weighed by its difficulty is not above the new one's; the file is
	/// then written. Whether the entry took it.
	pub fn add(
		cx: &mut Cx<'_>,
		campaign: i32,
		name: &[u8],
		civilization: i32,
		score: i32,
		difficulty: i32,
		victory: i32,
		race: i32,
	) -> bool {
		let mut won = CampaignEntry::new();
		won.set_fourcc(str_gmrc.get());
		won.campaign = campaign;
		won.name.assign(name);
		won.civilization = civilization;
		won.score = score;
		won.difficulty_name
			.assign(&difficulty_name(cx.gs, difficulty));
		won.civilization_name
			.assign(&civilization_noun(cx, civilization));
		let weight = weighed(score, difficulty);
		{
			let mut mapped = MappedFile::new();
			cx.gs.campaign_record.clear();
			read_or_create(cx, &mut mapped);
			mapped.destruct();
		}
		let record = &cx.gs.campaign_record;
		let won_name = won.name_text();
		let mut i = 0;
		while i < record.count && record.entry(i).name_text() != won_name {
			i += 1;
		}
		// The campaign's entry takes the win where its own weighs no more.
		if i >= record.count {
			return false;
		}
		let old = record.entry(i);
		if score_weighed(old.score, old.difficulty) > weight {
			return false;
		}
		let e = &mut cx.gs.campaign_record.entries.first[i as usize];
		e.score = score;
		e.civilization = civilization;
		e.race = race;
		e.victory = victory;
		e.difficulty = difficulty;
		// Names that the scenario left empty are asked for again: the
		// difficulty's by the win's own, which nothing set, so the first.
		if won.difficulty_name.is_empty() {
			won.difficulty_name
				.assign(&difficulty_name(cx.gs, won.difficulty));
		}
		let difficulty_text = won.difficulty_name_text();
		cx.gs.campaign_record.entries.first[i as usize]
			.difficulty_name
			.assign(&difficulty_text);
		if won.civilization_name.is_empty() {
			let noun = civilization_noun(cx, won.civilization);
			won.civilization_name.assign(&noun);
		}
		let civilization_text = won.civilization_name_text();
		cx.gs.campaign_record.entries.first[i as usize]
			.civilization_name
			.assign(&civilization_text);
		write_file(cx.gs);
		true
	}

	/// The record cleared and read again through a mapped file of its own,
	/// or the file made, as the Campaigns screen's set-up reads it.
	pub fn read_file(cx: &mut Cx<'_>) {
		let mut mapped = MappedFile::new();
		let record = &mut cx.gs.campaign_record;
		record.entries.reset();
		record.unknown_1c = 0;
		record.count = 0;
		read_or_create(cx, &mut mapped);
		mapped.destruct();
	}

	/// Whether every campaign of the record, read again, is won: its score
	/// weighed by its difficulty at least 1. None where the read fails.
	pub fn all_won(cx: &mut Cx<'_>) -> bool {
		if !CampaignRecord::reload(cx) {
			return false;
		}
		let record = &cx.gs.campaign_record;
		let n = record.count;
		(0..n).all(|i| weighed(record.entry(i).score, record.entry(i).difficulty) >= 1)
	}
}

fn score_weighed(score: i32, difficulty: i32) -> i32 {
	weighed(score, difficulty)
}

/// A campaign's score weighed by its difficulty (cdecl).
pub fn score(score: i32, difficulty: i32) -> i32 {
	weighed(score, difficulty)
}

/// The game's end appends a line to HighScores.cv3: the screen player's
/// leader's name (its spaces '_'), race, score, difficulty, the end's kind
/// and whether the player won. The original's first argument, the Hall of
/// Fame, is unread. Where the file cannot be opened, the line is not
/// written and the game carries on, where the original writes through the
/// null stream.
pub fn scores_write(cx: &mut Cx<'_>, victory: i32, won: i32) {
	let f = fopen(
		source_literals::str_high_scores.get(),
		source_literals::str_append.get(),
	);
	let id = cx.ui.screen_player();
	let mut name = Player::leader_name(cx, id);
	for ch in name.iter_mut() {
		if *ch == b' ' {
			*ch = b'_';
		}
	}
	let mut buffer = FixedString::<0x100>::new();
	buffer.assign(&name);
	let p = &cx.gs.players[id as usize];
	let score = if cx.gs.game.flags & victory_point_flags != 0 {
		p.victory_points[0]
	} else {
		ftol(f64::from(p.score.get()))
	};
	let line = sprintf(
		source_literals::str_high_score_format.get(),
		&[
			Arg::from(buffer.view()),
			Arg::from(p.race),
			Arg::from(score),
			Arg::from(p.difficulty),
			Arg::from(victory),
			Arg::from(won),
		],
	);
	if let Some(mut f) = f {
		put_text(&mut f, &line);
		fclose(f);
	}
}
