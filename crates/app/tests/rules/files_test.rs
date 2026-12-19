//! The game's files, read and written through the game's C runtime from
//! the game's folder (C:\Civ3\Conquests), so a case sees what the game
//! would: the preferences, the records' reads, the DCL, the mapped files,
//! the saved games, the high scores, the file dialogs, the campaign
//! record, the scenario's files and lists, a surface's flags and an
//! embassy's popup. Each case writes the files it reads first, and puts
//! back what it changed, so the install's own files (whose contents
//! differ between machines) decide nothing and later cases see the
//! overlay as it was.

use civ3_base::crt::streams::{fclose, fopen, fread, fseek, ftell, fwrite};
use civ3_base::raw::store;
use civ3_engine::files::MappedFile;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::name_list::NameList;
use civ3_game::biq::saved_scenario::remove_temp_files;
use civ3_game::engine::dataio::{BlockBound, BlockOwner, DataIO, DataIOBase, Transfer};
use civ3_game::game::Game;
use civ3_game::hall_of_fame::CampaignRecord;
use civ3_game::interface::Interface;
use civ3_game::map::WorldCharacteristics;
use civ3_game::player::Espionage;
use civ3_game::prefs;
use civ3_game::save::hall_of_fame::scores_write;
use civ3_game::save::save::{
	autosave, load_game, save_game, save_game_dialog, save_present_with_guid,
};
use civ3_game::save::{SaveHeader, TempFile};
use civ3_game::scenario::{BiqVersion, Scenario};
use civ3_game::state::{Cx, scenario};
use civ3_ui::engine::file_dialog::FileBox;
use civ3_ui::engine::form::GraphicWindow;
use civ3_ui::hall_of_fame_screen::{HallOfFame, HighScore, HighScoreList};
use civ3_ui::list_box::ListBoxBase;
use civ3_ui::main_screen::{Console, GameInterface};
use civ3_ui::scenario_list::ScenarioScreen;
use civ3_ui::screens::hall_of_fame_screen::ListAt;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

// ------------------------------------------------------------ the game's files

/// A file of the game's: whether it was found, and its bytes.
#[derive(Default)]
struct GameFile {
	found: bool,
	bytes: Vec<u8>,
}

fn read_file(path: &[u8]) -> GameFile {
	let Some(mut file) = fopen(path, b"rb") else {
		return GameFile::default();
	};
	fseek(&mut file, 0, 2);
	let size = ftell(&mut file);
	fseek(&mut file, 0, 0);
	let mut buffer = vec![0u8; size as usize + 1];
	let got = fread(&mut buffer, 1, size as u32, &mut file);
	fclose(file);
	buffer.truncate(got as usize);
	GameFile {
		found: true,
		bytes: buffer,
	}
}

fn write_file(path: &[u8], bytes: &[u8]) -> bool {
	let Some(mut file) = fopen(path, b"wb") else {
		return false;
	};
	let written = if bytes.is_empty() {
		0
	} else {
		fwrite(bytes, 1, bytes.len() as u32, &mut file)
	};
	fclose(file) == 0 && written as usize == bytes.len()
}

fn exists(path: &[u8]) -> bool {
	civ3_io::file::attributes(civ3_base::text::until_nul(path)).is_ok()
}

fn remove_file(path: &[u8]) {
	let _ = civ3_io::file::remove(civ3_base::text::until_nul(path));
}

/// A file put back as it was at the case's start, or removed where it was
/// not there.
struct KeptFile {
	path: Vec<u8>,
	kept: GameFile,
}

impl KeptFile {
	fn new(path: &[u8]) -> Self {
		KeptFile {
			path: path.to_vec(),
			kept: read_file(path),
		}
	}
}

impl Drop for KeptFile {
	fn drop(&mut self) {
		if self.kept.found {
			write_file(&self.path, &self.kept.bytes);
		} else {
			remove_file(&self.path);
		}
	}
}

fn fnv1a(bytes: &[u8]) -> u32 {
	bytes.iter().fold(0x811c_9dc5u32, |h, &b| {
		(h ^ u32::from(b)).wrapping_mul(0x0100_0193)
	})
}

fn le32(v: u32) -> Vec<u8> {
	v.to_le_bytes().to_vec()
}

fn text(bytes: &[u8]) -> String {
	String::from_utf8_lossy(bytes).into_owned()
}

fn screen_player(h: &Harness) -> i32 {
	let main = h.ui.console.id;
	h.ui.windows.part::<Console>(main).screen_player
}

// ------------------------------------------------------------ conquests.ini

/// The preferences file as the game names it (".\conquests.ini"), with the
/// keys the rule tests' overlay starts with, so no earlier case's keys stay.
const INI_HEAD: &[u8] = b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n";

fn prefs_path(h: &Harness) -> Vec<u8> {
	h.gs.prefs_file.get().to_vec()
}

fn test_prefs_reads(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let ini = prefs_path(harness);
	let _kept = KeptFile::new(&ini);
	let read_text =
		|h: &mut Harness, key: &[u8], value: &[u8]| prefs::read_string(&mut h.cx(), key, value, 0);
	let read_number =
		|h: &mut Harness, key: &[u8], value: i32| prefs::read_int(&mut h.cx(), key, value, 0);
	// A value that a player wrote in quotes keeps its white space
	// (GetPrivateProfileStringA strips only the quotes): atoi's skip at the
	// start of the value (0x00585b00 reads the number with atoi).
	let long_value = vec![b'L'; 0x120];
	let mut body = INI_HEAD.to_vec();
	body.extend_from_slice(
		b"Prefs Format=2\r\nRuleTestNumber=\" \t42\"\r\nRuleTestText=from file\r\nRuleTestLong=",
	);
	body.extend_from_slice(&long_value);
	body.extend_from_slice(b"\r\n");
	harness.require(
		write_file(&ini, &body),
		"The preferences file can be written",
	);
	let value = read_number(harness, b"RuleTestNumber", 7);
	let missing = read_number(harness, b"RuleTestMissing", -3);
	harness.check_in(
		"prefs_read_int",
		"0x00585b00",
		"quoted_white_space",
		Record::new().add("value", value).add("missing", missing),
	);
	// Format 2 asks the file: a key it lacks gives the default without the
	// spaces at its end, and a long value is cut to the 0x100 bytes of the
	// value buffer, its NUL included (0x00585a30).
	let padded = read_text(harness, b"RuleTestMissing", b"Default text   ");
	let from_file = read_text(harness, b"RuleTestText", b"default");
	let cut = read_text(harness, b"RuleTestLong", b"default");
	harness.check_in(
		"prefs_read_string",
		"0x00585a30",
		"format_2",
		Record::new()
			.add("padded_default", text(&padded))
			.add("padded_size", padded.len() as u32)
			.add("from_file", text(&from_file))
			.add("long_size", cut.len() as u32),
	);
	// An older file's format, 1, or none: the text is the default, whatever
	// the file has.
	for format in ["1", ""] {
		let mut body = INI_HEAD.to_vec();
		if !format.is_empty() {
			body.extend_from_slice(format!("Prefs Format={format}\r\n").as_bytes());
		}
		body.extend_from_slice(b"RuleTestText=from file\r\n");
		harness.require(
			write_file(&ini, &body),
			"The preferences file can be written",
		);
		let value = read_text(harness, b"RuleTestText", b"default");
		harness.check_in(
			"prefs_read_string",
			"0x00585a30",
			if format.is_empty() {
				"no_format"
			} else {
				"format_1"
			},
			Record::new().add("value", text(&value)),
		);
	}
}

/// The new-game setup's write (0x00587090), as the game's start writes it:
/// the game's preferences go into the setup's first, and "Prefs Format" is
/// written before the keys.
fn test_prefs_write_setup(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let ini = prefs_path(harness);
	let _kept = KeptFile::new(&ini);
	harness.require(
		write_file(&ini, INI_HEAD),
		"The preferences file can be written",
	);
	let game_preferences = harness.gs.game.preferences;
	// The setup's own differ from the game's: the options screen changes
	// the game's (preferences 0x00585xxx keys of the in-game options).
	harness.gs.new_game.preferences = game_preferences ^ 0x0000_0101;
	prefs::write_setup(&mut harness.cx());
	let written = read_file(&ini);
	harness.require(written.found, "The setup was written");
	let find = |what: &[u8]| written.bytes.windows(what.len()).position(|w| w == what);
	let format_at = find(b"Prefs Format=");
	let difficulty_at = find(b"Difficulty=");
	let preferences = match find(b"\nPreferences=") {
		None => String::new(),
		Some(at) => {
			let from = at + 13;
			let end = written.bytes[at..]
				.iter()
				.position(|&b| b == b'\r')
				.map_or(written.bytes.len(), |k| at + k);
			text(&written.bytes[from..end])
		}
	};
	let format_first = format_at.is_some_and(|at| at < difficulty_at.unwrap_or(usize::MAX));
	harness.check_in(
		"prefs_write_setup",
		"0x00587090",
		"game_preferences",
		Record::new()
			.add("format_first", format_first)
			.add(
				"setup_is_game",
				harness.gs.new_game.preferences == game_preferences,
			)
			.add("preferences", preferences)
			.add("file_hash", fnv1a(&written.bytes))
			.hex("game", game_preferences),
	);
}

// ------------------------------------------------------------ DataIO

/// A record of the base's class whose block is bytes of a buffer, as the
/// recorded case's `DataIO` on the stack had it. The game has no record
/// whose block the base copies byte for byte (each class moves its fields),
/// so the record's transfer is the original's copy itself: forwards, byte by
/// byte, from the payload's place in the same buffer, as rep movs copies a
/// block that overlaps the bytes it is read from.
struct RawRecord {
	io: DataIOBase,
	buffer: Vec<u8>,
}

impl DataIO for RawRecord {
	fn io<'a>(&'a mut self, _cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut self.io
	}
	fn delete_this(&mut self, _cx: &mut Cx<'_>, _free: bool) {}
	fn record_size(&mut self, _cx: &mut Cx<'_>) -> u32 {
		self.io.block_record_size()
	}
	fn transfer_object_fields(&mut self, _cx: &mut Cx<'_>, transfer: Transfer<'_>) -> bool {
		let Transfer::Read(payload) = transfer else {
			unreachable!("the case only reads")
		};
		let at = self.io.block_begin.expect("the record's block").offset as usize;
		let from = DataIOBase::HEADER as usize;
		for i in 0..payload.len() {
			self.buffer[at + i] = self.buffer[from + i];
		}
		true
	}
}

/// A record read into a block (0x004fcbb0), as a load reads each of a saved
/// game's: one of another FOURCC (a damaged file) fails, one recorded longer
/// than the block (a later format's) fills the block and no more and gives
/// its own size, and one whose block overlaps the bytes it is read from is
/// copied forwards.
fn test_dataio_read(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	const SIZE: u32 = 16;
	let mut io = DataIOBase::new();
	io.fourcc = 0x5449_4e55; // "UNIT"
	let mut r = RawRecord {
		io,
		buffer: vec![0; 0x40],
	};
	let fill = |r: &mut RawRecord, fourcc: u32, recorded: u32| {
		for (i, byte) in r.buffer.iter_mut().enumerate() {
			*byte = 0x80 + i as u8;
		}
		store(&mut r.buffer, 0, fourcc);
		store(&mut r.buffer, 4, recorded);
	};
	let record = |r: &RawRecord, result: u32, block_at: usize| {
		let block: String = r.buffer[block_at..block_at + SIZE as usize + 2]
			.iter()
			.map(|b| format!("{b},"))
			.collect();
		Record::new()
			.add("result", result)
			.add("error", r.io.last_error)
			.add("block", block)
	};
	let set_block = |r: &mut RawRecord, at: u32| {
		r.io.set_block(
			Some(BlockBound {
				owner: BlockOwner::Frame,
				offset: at,
			}),
			Some(BlockBound {
				owner: BlockOwner::Frame,
				offset: at + SIZE - 4,
			}),
			4,
		);
	};
	let read = |h: &mut Harness, r: &mut RawRecord| {
		let bytes = r.buffer.clone();
		DataIO::read(r, &mut h.cx(), &bytes)
	};
	set_block(&mut r, 0x20);
	r.io.last_error = 0;
	fill(&mut r, 0x5449_4e56, SIZE); // "VNIT": its low byte differs
	let result = read(harness, &mut r);
	harness.check("other_fourcc", record(&r, result, 0x20));
	r.io.last_error = 0;
	fill(&mut r, 0x5549_4e55, SIZE); // "UNIU": only its high byte differs
	let result = read(harness, &mut r);
	harness.check("other_fourcc_high_byte", record(&r, result, 0x20));
	r.io.last_error = 0;
	fill(&mut r, 0x5449_4e55, SIZE + 1);
	let result = read(harness, &mut r);
	harness.check("longer_by_one", record(&r, result, 0x20));
	fill(&mut r, 0x5449_4e55, SIZE + 8);
	let result = read(harness, &mut r);
	harness.check("longer", record(&r, result, 0x20));
	fill(&mut r, 0x5449_4e55, SIZE - 4);
	let result = read(harness, &mut r);
	harness.check("shorter", record(&r, result, 0x20));
	// The block four bytes past the record's own block.
	let at = DataIOBase::HEADER as u32 + 4;
	set_block(&mut r, at);
	fill(&mut r, 0x5449_4e55, SIZE);
	let result = read(harness, &mut r);
	harness.check("overlapping", record(&r, result, at as usize));
}

// ------------------------------------------------------------ the DCL

/// The original loads, then writes back, the unnamed bytes in the 0x1d8
/// UNIT payload (unit_write, 0x005cd050). The fixture has the exact input
/// bytes for the recorded compression check. Only substitute those bytes
/// after checking the native writer zeroed them in every unit.
fn restore_fixture_unit_padding(harness: &Harness, fixture: &[u8], saved: &mut [u8]) {
	let mut header = b"UNIT".to_vec();
	header.extend_from_slice(&le32(0x1d8));
	let mut cursor = 0;
	let mut units = 0;
	while let Some(found) = fixture[cursor..]
		.windows(header.len())
		.position(|w| w == header.as_slice())
	{
		let pos = cursor + found;
		let payload = pos + header.len();
		cursor = payload + 0x1d8;
		harness.require(
			cursor <= fixture.len()
				&& cursor <= saved.len()
				&& saved[pos..pos + header.len() + 4] == fixture[pos..pos + header.len() + 4],
			"UNIT header and id match the loaded fixture",
		);
		for i in [
			0x3e, 0x3f, 0x49, 0x4a, 0x4b, 0x1bd, 0x1be, 0x1bf, 0x1c9, 0x1ce, 0x1cf,
		] {
			harness.require(saved[payload + i] == 0, "UNIT file padding is zero");
			saved[payload + i] = fixture[payload + i];
		}
		units += 1;
	}
	harness.require(
		units == 128,
		"All 128 UNIT records in rome_multiplayer.SAV were checked",
	);
}

/// Repeated lines exercise compression across several input blocks. The
/// line numbers keep the compressed output long enough to cut mid-block.
fn test_dcl(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let source = br"Saves\RuleTest\repeated.txt";
	let plain: String = (0..4096)
		.map(|i| format!("Repeated line {i:04}\r\n"))
		.collect();
	assert!(write_file(source, plain.as_bytes()));
	let packed_path: &[u8] = br"Saves\RuleTest\rule-dcl.bin";
	let unpacked_path: &[u8] = br"Saves\RuleTest\rule-dcl.txt";
	{
		let mut temp = TempFile::new();
		let r = temp.compress_file(source, Some(packed_path));
		drop(temp);
		let out = read_file(packed_path);
		harness.check_in(
			"compress_file",
			"0x005f7540",
			"repeated_lines",
			Record::new()
				.add("result", r)
				.add("smaller", out.bytes.len() < plain.len()),
		);
	}
	{
		let mut temp = TempFile::new();
		let to_out = temp.decompress_file(packed_path, Some(unpacked_path)) == unpacked_path;
		drop(temp);
		let out = read_file(unpacked_path);
		harness.check_in(
			"decompress_file",
			"0x005f76c0",
			"repeated_lines",
			Record::new()
				.add("to_out", to_out)
				.add("same", out.bytes == plain.as_bytes()),
		);
	}
	// A saved game compressed as save_game compresses one, with the custom
	// names a player typed on the new game's screen (Player 0x10fc on),
	// which repeat an eleven-letter text twice before the third: implode
	// takes the first repetition of exactly that length it finds.
	{
		let me = screen_player(harness) as usize;
		let leader = &mut harness.gs.players[me];
		leader.custom_leader_name.assign_padded(b"Rule Harbor1");
		leader.custom_leader_title.assign_padded(b"Rule Harbor2");
		leader.custom_formal_name.assign_padded(b"The Rule Harbor3");
		let game_packed: &[u8] = br"Saves\RuleTest\rule-dcl.SAV";
		// The network game's GUID, which a save of one keeps.
		let guid = *b"0123456789abcdef";
		let written = save_game(&mut harness.cx(), game_packed, true, Some(&guid));
		// The original file is 60370 bytes. Its checked prefix ends at
		// 56274, even when the size of the trailing RPLE records changes.
		const CHECKED_BYTES: usize = 60370 - 0x1000;
		let actual = read_file(game_packed);
		// Running the original save_game (0x00591bb0) with only the eleven
		// UNIT padding bytes cleared in each of the fixture's 128 units
		// gives this hash over the very same prefix of its DCL output.
		harness.require(
			actual.bytes.len() >= CHECKED_BYTES
				&& fnv1a(&actual.bytes[..CHECKED_BYTES]) == 0x9a7a_1884,
			"The saved file matches the original compressor on zero-padded units",
		);
		let comparison: &[u8] = br"Saves\RuleTest\rule-dcl-comparison.SAV";
		let mut temp = TempFile::new();
		harness.require(
			temp.decompress_file(game_packed, Some(comparison)) == comparison,
			"The compressed game can be decompressed",
		);
		let fixture = read_file(br"Saves\RuleTest\test.SAV");
		let mut comparison_game = read_file(comparison);
		restore_fixture_unit_padding(harness, &fixture.bytes, &mut comparison_game.bytes);
		harness.require(
			write_file(comparison, &comparison_game.bytes),
			"The comparison copy was written",
		);
		harness.require(
			temp.compress_file(comparison, None) == 0,
			"The comparison copy was compressed",
		);
		drop(temp);
		let packed_game = read_file(comparison);
		remove_file(comparison);
		remove_file(game_packed);
		harness.require(
			packed_game.bytes.len() >= CHECKED_BYTES,
			"The saved game contains the checked prefix",
		);
		harness.check_in(
			"save_game",
			"0x00591bb0",
			"compressed_custom_names",
			Record::new()
				.add("written", written != 0)
				.hex("hash", fnv1a(&packed_game.bytes[..CHECKED_BYTES])),
		);
	}
	// The compressed file cut short inside its second block of input: the
	// read past the cut ends the explosion.
	{
		let whole = read_file(packed_path);
		harness.require(
			whole.bytes.len() > 0x1000,
			"The compressed file is more than two of explode's reads",
		);
		let cut_path: &[u8] = br"Saves\RuleTest\rule-dcl-cut.bin";
		let cut_out: &[u8] = br"Saves\RuleTest\rule-dcl-cut.txt";
		harness.require(
			write_file(cut_path, &whole.bytes[..0xa40]),
			"The cut file can be written",
		);
		remove_file(cut_out);
		let mut temp = TempFile::new();
		let to_path = temp.decompress_file(cut_path, Some(cut_out)) == cut_path;
		let temp_name = temp.name.view().to_vec();
		let left = read_file(&temp_name);
		drop(temp);
		harness.check_in(
			"explode",
			"0x00649400",
			"cut_short",
			Record::new()
				.add("to_path", to_path)
				.add("out_made", exists(cut_out))
				.add(
					"partial",
					!left.bytes.is_empty() && left.bytes.len() < plain.len(),
				)
				.add("prefix", plain.as_bytes().starts_with(&left.bytes))
				.add("temp_removed", !exists(&temp_name)),
		);
		remove_file(cut_path);
	}
	// The CRC of the file's bytes as the read callback starts it.
	{
		let head = &plain.as_bytes()[..0x800];
		let crc = civ3_base::dcl::crc32(head, 0xffff_ffff);
		let continued = civ3_base::dcl::crc32(head, crc);
		harness.check_in(
			"crc32",
			"0x006488e0",
			"repeated_lines_block",
			Record::new().hex("crc", crc).hex("continued", continued),
		);
	}
	remove_file(source);
	remove_file(packed_path);
	remove_file(unpacked_path);
}

// ------------------------------------------------------------ mapped files

/// The campaign record's and the saves' file (0x0062aee0 to 0x0062b0c0):
/// the size an open keeps, a file made over a longer one, and the handle a
/// close gives back, which the next open takes again.
fn test_mapped_files(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let path: &[u8] = br"Saves\RuleTest\rule-mapped.bin";
	harness.require(write_file(path, &[b'M'; 0x123]), "The file can be written");
	let mut file = MappedFile::new();
	let first_byte = file
		.open(&mut harness.es.search_paths, path)
		.map(|view| view[0]);
	harness.require(first_byte.is_some(), "The file maps");
	let first_handle = file.handle;
	let size = file.file_size;
	file.close();
	let closed_handle = file.handle;
	let again = file.open(&mut harness.es.search_paths, path).is_some();
	harness.require(again, "The file maps again");
	let second_handle = file.handle;
	file.close();
	harness.check_in(
		"mapped_file_open",
		"0x0062aee0",
		"existing",
		Record::new()
			.add("size", size)
			.add("first_byte", first_byte.unwrap()),
	);
	harness.check_in(
		"mapped_file_close",
		"0x0062b0c0",
		"reopened",
		Record::new()
			.add("same_handle", second_handle == first_handle)
			.hex("closed_handle", closed_handle),
	);
	// Made at 0x20 bytes over the file of 0x123.
	let made = file.create(path, 0x20).map(|view| view[0] = b'N');
	harness.require(made.is_some(), "The file is made");
	file.close();
	let after = read_file(path);
	harness.check_in(
		"mapped_file_create",
		"0x0062afa0",
		"over_longer",
		Record::new()
			.add("size", after.bytes.len() as u32)
			.hex("hash", fnv1a(&after.bytes)),
	);
	file.destruct();
	remove_file(path);
}

// ------------------------------------------------------------ saved games

/// The compressor's temporary file deleted with its name (0x005f7820), as
/// load_game deletes the exploded copy of a save.
fn test_temp_file(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let path: &[u8] = b"save3.tmp";
	h.require(
		write_file(path, b"temporary"),
		"The temporary file can be written",
	);
	let mut temp = TempFile::new();
	temp.name.assign_padded(path);
	drop(temp);
	let removed = !exists(path);
	remove_file(path);
	h.check_in(
		"temp_file_destruct",
		"0x005f7820",
		"existing",
		Record::new().add("removed", removed),
	);
}

/// A saved game's header as save_game writes it (0x00591bb0): "CIV3", its
/// NUL and 0x1a, the major and minor versions and the GUID.
fn save_header(major: i32, minor: i32, guid: &[u8]) -> Vec<u8> {
	let mut s = b"CIV3\0\x1a".to_vec();
	s.extend_from_slice(&le32(major as u32));
	s.extend_from_slice(&le32(minor as u32));
	s.extend_from_slice(guid);
	s
}

/// Headers of older formats, which the load (0x005920e0) refuses or reads
/// on, and the network game's check of a save's GUID (0x00592b10), which
/// only a format with one has.
fn test_save_headers(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let guid = *b"0123456789abcdef";
	let path: &[u8] = br"Saves\RuleTest\rule-header.SAV";
	// The saved game's records under the header of an older format, which
	// has no GUID: the minor version 1 of the major 0x11 on is refused, the
	// minor 2 read (0x005920e0's test of the minor, then of a GUID's).
	{
		let mut temp = TempFile::new();
		temp.decompress_file(
			br"Saves\RuleTest\test.SAV",
			Some(br"Saves\RuleTest\rule-plain.SAV"),
		);
	}
	// A saved game written uncompressed is not exploded.
	let mut plain = read_file(br"Saves\RuleTest\rule-plain.SAV");
	if !plain.found {
		plain = read_file(br"Saves\RuleTest\test.SAV");
	}
	remove_file(br"Saves\RuleTest\rule-plain.SAV");
	let header_bytes = <SaveHeader as civ3_base::layout::OriginalLayout>::LAYOUT.size as usize;
	harness.require(
		plain.found && plain.bytes.starts_with(b"CIV3") && plain.bytes.len() > header_bytes,
		"The saved game decompresses",
	);
	for minor in [1, 2] {
		let mut bytes = save_header(0x18, minor, b"");
		bytes.extend_from_slice(&plain.bytes[header_bytes..]);
		harness.require(write_file(path, &bytes), "The saved game can be written");
		let r = load_game(&mut harness.cx(), path);
		harness.gs.scenario.loaded = 0;
		harness.check_in(
			"load_game",
			"0x005920e0",
			format!("minor_{minor}"),
			Record::new()
				.add("result", r)
				.add("turn", harness.gs.game.turn),
		);
	}
	for minor in [6, 7] {
		harness.require(
			write_file(path, &save_header(0x18, minor, &guid)),
			"The header can be written",
		);
		harness.check_in(
			"save_present_with_guid",
			"0x00592b10",
			format!("minor_{minor}"),
			Record::new().add("present", save_present_with_guid(path, &guid)),
		);
	}
	remove_file(path);
}

/// Two saves in a row (0x00591bb0): the play time is brought up to each,
/// the ticks since the last one, one less where the clock has not moved
/// past it.
fn test_save_play_time(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let path: &[u8] = br"Saves\RuleTest\rule-play-time.SAV";
	let before = harness.gs.game.elapsed_time_ms;
	let first = save_game(&mut harness.cx(), path, false, None);
	let after_first = harness.gs.game.elapsed_time_ms;
	// The tick count of the last save ahead of the clock, as after a save
	// on a machine whose clock has wrapped round since.
	harness.gs.game.elapsed_time_start_ms = 0xffff_ffff;
	let second = save_game(&mut harness.cx(), path, false, None);
	let after_second = harness.gs.game.elapsed_time_ms;
	// The second save adds the ticks from 0xffffffff to its own stamp,
	// which is wherever the clock is after the cases before: what it adds
	// beyond the stamp is what the rule decides.
	let stamp = harness.gs.game.elapsed_time_start_ms;
	let written = read_file(path);
	remove_file(path);
	harness.check_in(
		"save_game",
		"0x00591bb0",
		"two_saves",
		Record::new()
			.add("written", first != 0 && second != 0)
			.add("first_added", after_first.wrapping_sub(before))
			.add(
				"second_added_past_stamp",
				after_second.wrapping_sub(after_first).wrapping_sub(stamp) as i32,
			)
			.add("uncompressed", written.bytes.starts_with(b"CIV3")),
	);
}

fn set_save_messages(harness: &Harness, enabled: bool) {
	let path = harness.overlay().join("eightyshields.ini");
	let original = std::fs::read(&path).unwrap();
	std::fs::write(
		&path,
		format!("[General]\nSaveMessages={}\n", u8::from(enabled)),
	)
	.unwrap();
	assert!(civ3_io::config::load_settings(path.clone()));
	std::fs::write(path, original).unwrap();
}

fn message_log(harness: &Harness) -> &GameInterface {
	harness.ui.windows.part(harness.ui.game_interface())
}

/// One turn back from 1345 AD is 1340 AD. A directory in the way of
/// today's save makes the write fail even on a writable filesystem.
fn test_autosave(harness: &mut Harness) {
	harness.load_save("saves/idle_workers_gog.SAV");
	harness.set_game_rng(1);
	harness.set_crt_rng(1);
	harness.gs.game.preferences |= Game::AUTOSAVES;
	let _ini = KeptFile::new(&prefs_path(harness));
	let previous = br"Saves\Auto\Conquests Autosave 1340 AD.SAV";
	let current = br"Saves\Auto\Conquests Autosave 1345 AD.SAV";
	if !exists(br"Saves\Auto") {
		civ3_io::file::make_directory(br"Saves\Auto").unwrap();
	}
	let _previous = KeptFile::new(previous);
	let _current = KeptFile::new(current);
	assert!(write_file(previous, b"previous"));
	prefs::write_int(&mut harness.cx(), b"Max Autosaves", 1, 0);
	civ3_io::file::make_directory(current).unwrap();
	set_save_messages(harness, true);
	let slot = message_log(harness).next_message;
	autosave(&mut harness.cx());
	let silent_failure = message_log(harness).next_message == slot;
	let kept = read_file(previous).bytes == b"previous";
	std::fs::remove_dir(civ3_io::vfs::resolve(current).unwrap()).unwrap();
	civ3_io::vfs::written(current);
	autosave(&mut harness.cx());
	let rotated = !exists(previous) && read_file(current).bytes.starts_with(b"CIV3");
	let confirmation = text(message_log(harness).messages[slot as usize].view());
	let next = message_log(harness).next_message;
	set_save_messages(harness, false);
	// With a zero limit the file to retire is also the new save.
	assert!(write_file(current, b"stale"));
	prefs::write_int(&mut harness.cx(), b"Max Autosaves", 0, 0);
	autosave(&mut harness.cx());
	harness.check(
		"rotation",
		Record::new()
			.add("kept_on_failure", kept)
			.add("silent_failure", silent_failure)
			.add("confirmation", confirmation)
			.add("silent_when_off", message_log(harness).next_message == next)
			.add("rotated", rotated)
			.add(
				"same_date_kept",
				read_file(current).bytes.starts_with(b"CIV3"),
			),
	);
}

// ------------------------------------------------------------ the high scores

/// HighScores.cv3 written by a game's end (0x00540710) and read by the Hall
/// of Fame (0x00540820): a leader's name with a space is kept with '_'.
fn test_high_scores(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let path: &[u8] = b"HighScores.cv3";
	let _kept = KeptFile::new(path);
	harness.require(
		write_file(path, b"Abe_Lincoln 2 1200 3 1 1\r\n"),
		"The high scores can be written",
	);
	let me = screen_player(harness) as usize;
	// A custom leader's name of the new game's screen.
	harness.gs.players[me]
		.custom_leader_name
		.assign_padded(b"Gaius Julius");
	let hall = harness.ui.windows.make::<HallOfFame>(&mut harness.es).id;
	HallOfFame::construct(&mut harness.ui_cx(), hall);
	scores_write(&mut harness.cx(), 3, 1);
	let written = read_file(path);
	HallOfFame::read_and_sort_scores(&mut harness.ui_cx(), hall);
	let mut names = String::new();
	let mut n = 0;
	let mut e = harness.ui.windows.part::<HallOfFame>(hall).scores.first;
	while let Some(at) = e {
		let s = &harness.ui.high_scores[at];
		names.push_str(&format!("{}/{};", text(s.name.view()), s.score));
		n += 1;
		e = s.next;
	}
	let line = written
		.bytes
		.iter()
		.position(|&b| b == b'\n')
		.map_or(0, |k| k + 1);
	let end = written.bytes[line..]
		.iter()
		.position(|&b| b == b' ')
		.map_or(written.bytes.len(), |k| line + k);
	harness.check_in(
		"high_scores_write",
		"0x00540710",
		"spaced_leader",
		Record::new().add("file", text(&written.bytes[line..end])),
	);
	harness.check_in(
		"high_scores_read",
		"0x00540820",
		"underscores",
		Record::new().add("count", n).add("names", names),
	);
	// An edited file's name of 300 bytes: its first 0x103 kept, the rest of
	// the word read past, and the numbers after it read.
	let mut body = vec![b'A'; 300];
	body.extend_from_slice(b" 2 1200 3 1 1\r\n");
	harness.require(write_file(path, &body), "The high scores can be written");
	HallOfFame::read_and_sort_scores(&mut harness.ui_cx(), hall);
	let first = harness
		.ui
		.windows
		.part::<HallOfFame>(hall)
		.scores
		.first
		.unwrap();
	let s = &harness.ui.high_scores[first];
	let r = Record::new()
		.add("name_length", s.name.view().len() as i32)
		.add("race", s.race)
		.add("score", s.score)
		.add("next", s.next.is_some());
	harness.check_in("high_scores_read", "0x00540820", "long_name", r);
	// Two 0x100-byte names without NULs sorted by name: each reads on into
	// `race` by name (and stops at `won` when no field has a zero byte).
	let mut body = vec![b'A'; 256];
	body.extend_from_slice(b" 2 1200 3 1 1\r\n");
	body.extend_from_slice(&[b'A'; 256]);
	body.extend_from_slice(b" 1 1200 3 1 1\r\n");
	harness.require(write_file(path, &body), "The high scores can be written");
	HallOfFame::read_and_sort_scores(&mut harness.ui_cx(), hall);
	HighScoreList::sort(&mut harness.ui_cx(), hall, ListAt::Scores, 1, 0);
	let sorted_first = harness
		.ui
		.windows
		.part::<HallOfFame>(hall)
		.scores
		.first
		.unwrap();
	let sorted_second = harness.ui.high_scores[sorted_first].next.unwrap();
	let mut all_nonzero = HighScore::default();
	all_nonzero.name.data_mut().fill(b'A');
	all_nonzero.race = 0x4141_4141;
	all_nonzero.score = 0x4242_4242;
	all_nonzero.difficulty = 0x4343_4343;
	all_nonzero.victory = 0x4444_4444;
	all_nonzero.won = 0x4545_4545;
	all_nonzero.next = Some(sorted_first);
	let (a, b) = (
		&harness.ui.high_scores[sorted_first],
		&harness.ui.high_scores[sorted_second],
	);
	let record = Record::new()
		.add("first_race", a.race)
		.add("second_race", b.race)
		.add("first_text_len", a.name_text().len() as i32)
		.add("all_nonzero_len", all_nonzero.name_text().len() as i32);
	harness.check_in(
		"high_score_order_name",
		"0x00541360",
		"unterminated_name",
		record,
	);
	HallOfFame::destruct(&mut harness.ui_cx(), hall);
	harness.ui.windows.free(&mut harness.es, hall);
}

// ------------------------------------------------------------ file dialogs

/// A file the host's dialog answers with, as a player picks one: the OS path
/// of a game path (the platform dialog's answer for scripted sessions).
fn answer_dialog(path: &[u8]) {
	let real = civ3_io::vfs::resolve(path);
	civ3_window::dialog::answer(real);
}

fn test_file_dialogs(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	// As the save and load callers set them up (0x005923a9, 0x00592dba),
	// asked for the chosen file's name (the argument 1): a new file to save
	// to, and the loaded save to open.
	let choose = |h: &mut Harness, function: &str, address: &str, save: bool, path: &[u8]| {
		let mut dialog = FileBox::new();
		dialog.set_title(Some(b"Rule Start.SAV"));
		dialog.set_extension(Some(b"SAV"));
		dialog.add_filter(Some(b"*.SAV"), Some(b"Save Files"));
		answer_dialog(path);
		let chosen = if save {
			dialog.save(true)
		} else {
			dialog.open(true)
		};
		let record = Record::new()
			.add("chosen", chosen.is_some())
			.add("result", text(chosen.as_deref().unwrap_or_default()))
			.add("is_title", chosen.as_deref() == Some(dialog.title.view()))
			.add("title", text(dialog.title.view()))
			.add("file", text(dialog.file.view()));
		h.check_in(function, address, "chosen_name", record);
		dialog.destruct();
	};
	choose(
		harness,
		"file_dialog_save",
		"0x0062e250",
		true,
		br"C:\Civ3\Conquests\Saves\RuleTest\Rule Dialog.SAV",
	);
	choose(
		harness,
		"file_dialog_open",
		"0x0062e360",
		false,
		br"C:\Civ3\Conquests\Saves\RuleTest\test.SAV",
	);
}

/// The Save command during the player's turn (0x00592c50): the file the
/// Windows file box gives, saved compressed, and Latest Save.
fn test_save_dialog(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	harness.set_game_rng(1);
	harness.set_crt_rng(1);
	let ini = prefs_path(harness);
	let _kept = KeptFile::new(&ini);
	let mut body = INI_HEAD.to_vec();
	body.extend_from_slice(b"Prefs Format=2\r\n");
	harness.require(
		write_file(&ini, &body),
		"The preferences file can be written",
	);
	let path: &[u8] = br"C:\Civ3\Conquests\Saves\RuleTest\Rule Saved.SAV";
	remove_file(path);
	harness.ui.set_turn_waiting(true);
	set_save_messages(harness, true);
	let slot = message_log(harness).next_message;
	answer_dialog(path);
	save_game_dialog(&mut harness.cx());
	let saved = read_file(path);
	let latest = prefs::read_string(&mut harness.cx(), b"Latest Save", b"none", 0);
	harness.check_in(
		"save_game_dialog",
		"0x00592c50",
		"players_turn",
		Record::new()
			.add(
				"confirmation",
				text(message_log(harness).messages[slot as usize].view()),
			)
			.add("size_nonzero", !saved.bytes.is_empty())
			.add("compressed", !saved.bytes.starts_with(b"CIV3"))
			.add("latest", text(&latest)),
	);
	let next = message_log(harness).next_message;
	civ3_window::dialog::answer(None);
	save_game_dialog(&mut harness.cx());
	let silent_cancel = message_log(harness).next_message == next;
	// The folder is gone by the time the game tries to save. Dismiss
	// the failure message and check the previous choice is still current.
	answer_dialog(br"C:\Civ3\Conquests\Saves\RuleTest\Missing\Other.SAV");
	harness.queue_input("key RETURN");
	save_game_dialog(&mut harness.cx());
	harness.ui.set_turn_waiting(false);
	let after = prefs::read_string(&mut harness.cx(), b"Latest Save", b"none", 0);
	harness.check(
		"failed",
		Record::new()
			.add("latest_unchanged", after == latest)
			.add("silent_cancel", silent_cancel)
			.add("silent_failure", message_log(harness).next_message == next),
	);
	set_save_messages(harness, false);
	remove_file(path);
}

// ------------------------------------------------------------ the campaign record

/// Eleven matching files force the campaign record to grow past its initial
/// ten slots. An unrelated scenario must stay out of the record.
fn test_campaign_record(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let file: &[u8] = br".\CampaignRecord.hof";
	let _kept = KeptFile::new(file);
	civ3_game::testing::isolate_scenario_folder(b"Conquests");
	let label = harness.gs.campaign_labels[10];
	harness.gs.campaign_labels[10].assign(b"Islands");
	let names: Vec<_> = (0..11).map(|i| format!("Islands {i:02}")).collect();
	for name in &names {
		assert!(write_file(
			format!(r"Conquests\{name}.biq").as_bytes(),
			b"BICQ"
		));
	}
	assert!(write_file(br"Conquests\Unrelated.biq", b"BICQ"));
	let entries = |record: &CampaignRecord| {
		let mut entries = (0..record.count).map(|i| record.entry(i));
		Record::new()
			.add("count", record.count)
			.add("size", record.size())
			.add(
				"names_match",
				entries
					.clone()
					.map(|e| e.name.view())
					.eq(names.iter().map(String::as_bytes)),
			)
			.add(
				"unplayed",
				entries.all(|e| e.score == -1 && e.campaign == 1),
			)
	};
	remove_file(file);
	CampaignRecord::load(&mut harness.cx());
	let made = read_file(file);
	let r = entries(&harness.gs.campaign_record)
		.add("file_size", made.bytes.len() as u32)
		.hex("file_hash", fnv1a(&made.bytes));
	harness.check_in(
		"campaign_record_create",
		"0x004a9050",
		"eleven_campaign_files",
		r,
	);
	for name in &names {
		remove_file(format!(r"Conquests\{name}.biq").as_bytes());
	}
	remove_file(br"Conquests\Unrelated.biq");
	harness.gs.campaign_labels[10] = label;
	CampaignRecord::load(&mut harness.cx());
	let r = entries(&harness.gs.campaign_record);
	harness.check_in("campaign_record_reload", "0x004a9560", "from_its_file", r);
	// An entry whose text fields hold no NULs: each read runs across the
	// named members after it and stops at the entry's end.
	let e = &mut harness.gs.campaign_record.entries.first[0];
	e.name.data_mut().fill(b'N');
	e.civilization_name.data_mut().fill(b'C');
	e.difficulty_name.data_mut().fill(b'D');
	e.campaign = 0x004241; // "AB\0" in little-endian
	let name_into_campaign = e.name_text().len() as i32;
	e.campaign = 0x3131_3131;
	e.score = 0x3232_3232;
	e.reserved = 0x3333_3333;
	e.civilization = 0x3434_3434;
	e.difficulty = 0x3535_3535;
	e.victory = 0x3636_3636;
	e.race = 0x3737_3737;
	let name_to_end = e.name_text().len() as i32;
	let civ_to_end = e.civilization_name_text().len() as i32;
	let diff_to_end = e.difficulty_name_text().len() as i32;
	// Round-trip through the record file and run CampaignRecord::add_better_record
	// against it.
	let saved_name = harness.gs.campaign_record.entry(1).name.view().to_vec();
	{
		// A frame's zero-filled mapped file, which no constructor set up.
		let mut mapped = MappedFile::default();
		let bytes = harness.gs.campaign_record.total_data_size();
		if let Some(view) = mapped.create(file, bytes) {
			harness.gs.campaign_record.write_data(view);
		}
		mapped.close();
	}
	let added =
		CampaignRecord::add_better_record(&mut harness.cx(), 1, &saved_name, 1, 500, 1, 0, 1);
	harness.check_in(
		"campaign_record_add",
		"0x004a97a0",
		"unterminated_entry",
		Record::new()
			.add("name_into_campaign", name_into_campaign)
			.add("name_to_end", name_to_end)
			.add("civ_to_end", civ_to_end)
			.add("diff_to_end", diff_to_end)
			.add("added", added),
	);
}

// ------------------------------------------------------------ the scenario's files

/// A saved game's scenario looked for where its file was moved (0x00597fe0,
/// from the "BIC " record's read): Scenarios\ has a file of its name, but
/// another one (the Adler-32 of the missing file is 1).
fn test_find_folder(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let scenario = &harness.gs.scenario;
	let (path, file, changed) = (
		scenario.path.view().to_vec(),
		scenario.file.view().to_vec(),
		scenario.path_changed,
	);
	civ3_game::testing::isolate_scenario_folder(b"Scenarios");
	let other = br"Scenarios\Rule Copy.biq";
	assert!(write_file(other, b"BICQ"));
	Scenario::find_scenario_folder(&mut harness.cx(), br"C:\Civ3\Conquests\Moved\Rule Copy.biq");
	remove_file(other);
	let scenario = &harness.gs.scenario;
	let record = Record::new()
		.add("path", text(scenario.path.view()))
		.add("file", text(scenario.file.view()))
		.add("changed", scenario.path_changed);
	harness.check_in(
		"scenario_find_folder",
		"0x00597fe0",
		"other_file_of_its_name",
		record,
	);
	let scenario = &mut harness.gs.scenario;
	scenario.path.assign_padded(&path);
	scenario.file.assign_padded(&file);
	scenario.path_changed = changed;
}

/// A file looked for in a scenario's folder too long for the resolver's
/// `found` with the file's name (0x00598580): nothing found there, as
/// Windows finds no path that long, the scenario's fields after `found`
/// left as they were, and the file found in the game's folder.
fn test_resolve_long_folder(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let path = harness.gs.scenario.path.view().to_vec();
	let mut folder = br"C:\Civ3\Conquests\Scenarios\".to_vec();
	folder.extend_from_slice(&[b'x'; 220]);
	folder.push(b'\\');
	harness.gs.scenario.path.assign_padded(&folder);
	let sections = harness.gs.scenario.sections_loaded;
	let (citizen, buildings) = (
		harness.gs.scenario.default_citizen,
		harness.gs.scenario.building_count,
	);
	let fallback = br"C:\Civ3\Rule fallback asset.bin";
	assert!(write_file(fallback, b"base"));
	let found = Scenario::resolve(&mut harness.cx(), b"Rule fallback asset.bin", false).to_vec();
	let contents = read_file(&found);
	remove_file(fallback);
	let scenario = &harness.gs.scenario;
	let record = Record::new()
		.add("found", contents.bytes == b"base")
		.add("sections_kept", scenario.sections_loaded == sections)
		.add(
			"counts_kept",
			scenario.default_citizen == citizen && scenario.building_count == buildings,
		);
	harness.check_in("scenario_resolve", "0x00598580", "folder_too_long", record);
	harness.gs.scenario.path.assign_padded(&path);
}

/// The game's exit removes the scenario's two temporary files (0x0059a240).
fn test_remove_temp_files(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let r#in = h.es.bic_in_tmp_name.get().to_vec();
	let out = h.es.bic_out_tmp_name.get().to_vec();
	h.require(
		write_file(&r#in, b"BICQ") && write_file(&out, b"BICQ"),
		"The temporary files can be written",
	);
	remove_temp_files(&h.es);
	h.check_in(
		"scenario_remove_temp_files",
		"0x0059a240",
		"both_there",
		Record::new()
			.add("in_removed", !exists(&r#in))
			.add("out_removed", !exists(&out)),
	);
}

/// A VER# record (its length, then the fields it holds), as the editor's
/// files have it: the full record is 0x2d0 bytes after its length.
fn version_record(length: u32, major: u32, minor: u32, title: &[u8]) -> Vec<u8> {
	let mut s = Vec::new();
	for v in [length, 0, 0, major, minor] {
		s.extend_from_slice(&le32(v));
	}
	s.extend_from_slice(&[0; 640]);
	let mut t = title.to_vec();
	t.resize(64, 0);
	s.extend_from_slice(&t);
	s.truncate(4 + length as usize);
	s
}

fn version_section(major: u32, minor: u32, title: &[u8]) -> Vec<u8> {
	let mut s = b"VER#".to_vec();
	s.extend_from_slice(&le32(1));
	s.extend_from_slice(&version_record(0x2d0, major, minor, title));
	s
}

/// The loader's own reads of VER# (0x005e8180) after its reset
/// (0x0059b540): a record of 8 bytes holds the field after the length and,
/// as the original's test falls through, the major version.
fn test_version_read(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let path: &[u8] = br"Saves\RuleTest\rule-version.bin";
	for length in [8u32, 12, 16] {
		let mut bytes = Vec::new();
		for v in [length, 0x1111, 11, 3, 4] {
			bytes.extend_from_slice(&le32(v));
		}
		h.require(write_file(path, &bytes), "The record can be written");
		let file = fopen(path, b"rb");
		h.require(file.is_some(), "The record can be read");
		let mut f = file.unwrap();
		let mut v = BiqVersion::default();
		v.reset();
		v.read(&mut f);
		fclose(f);
		h.check_in(
			"biq_version_read",
			"0x005e8180",
			format!("length_{length}"),
			Record::new()
				.add("unused_word", v.unused_word)
				.add("reserved", v.reserved)
				.add("major", v.major)
				.add("minor", v.minor)
				.add("unread", v.unread),
		);
	}
	remove_file(path);
}

/// The scenario's fields that the loader's VER#, WCHR and file reads set,
/// put back after a case's load.
struct KeptScenario {
	version: BiqVersion,
	old_format: u8,
	biq_size: u32,
	load_path: Vec<u8>,
	sections: [u32; 5],
	world: [i32; 13],
}

fn world_fields(w: &mut WorldCharacteristics) -> [&mut i32; 13] {
	[
		&mut w.aridity,
		&mut w.final_aridity,
		&mut w.chosen_barbarian_activity,
		&mut w.barbarian_activity,
		&mut w.landmass,
		&mut w.final_landmass,
		&mut w.ocean_coverage,
		&mut w.final_ocean_coverage,
		&mut w.temperature,
		&mut w.final_temperature,
		&mut w.age,
		&mut w.final_age,
		&mut w.world_size,
	]
}

impl KeptScenario {
	fn new(h: &mut Harness) -> Self {
		let scenario = &mut h.gs.scenario;
		KeptScenario {
			version: scenario.version.clone(),
			old_format: scenario.old_format,
			biq_size: scenario.biq_size,
			load_path: scenario.load_path.view().to_vec(),
			sections: scenario.sections_loaded,
			world: world_fields(&mut scenario.map.world).map(|f| *f),
		}
	}

	/// Where the recorded case's scope ended.
	fn restore(self, h: &mut Harness) {
		let scenario = &mut h.gs.scenario;
		let v = &mut scenario.version;
		v.unread = self.version.unread;
		v.unused_word = self.version.unused_word;
		v.reserved = self.version.reserved;
		v.major = self.version.major;
		v.minor = self.version.minor;
		v.title.assign_padded(self.version.title.view());
		v.description.assign_padded(self.version.description.view());
		scenario.old_format = self.old_format;
		scenario.biq_size = self.biq_size;
		scenario.load_path.assign_padded(&self.load_path);
		scenario.sections_loaded = self.sections;
		for (field, value) in world_fields(&mut scenario.map.world)
			.into_iter()
			.zip(self.world)
		{
			*field = value;
		}
	}
}

/// The loader (0x00594290) on BIQ files: a version past the newest it reads
/// (12), a CULT section of a file before 4.00 skipped with the 8 bytes those
/// files have more, and a WCHR record of a file that ends before the
/// world's size, which keeps the reset's.
fn test_load_file(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let kept = KeptScenario::new(harness);
	let path: &[u8] = br"Saves\RuleTest\rule-load.biq";
	let load = |h: &mut Harness, sections: &[Vec<u8>], word0: u32, word1: u32| {
		let mut bytes = b"BICQ".to_vec();
		for section in sections {
			bytes.extend_from_slice(section);
		}
		h.require(write_file(path, &bytes), "The scenario file can be written");
		Scenario::load(&mut h.cx(), path, &[word0, word1, 0, 0, 0])
	};
	for major in [12u32, 13] {
		let r = load(harness, &[version_section(major, 8, b"Rule Version")], 0, 0);
		let v = &harness.gs.scenario.version;
		let rec = Record::new()
			.add("result", r)
			.add("major", v.major)
			.add("title", text(v.title.view()));
		harness.check_in(
			"scenario_load_file",
			"0x00594290",
			format!("major_{major}"),
			rec,
		);
	}
	{
		// A CULT section that the mask does not want, of one record of 4
		// bytes, between two VER# sections.
		let mut cult = b"CULT".to_vec();
		for v in [1u32, 0, 1, 4, 0x1234_5678] {
			cult.extend_from_slice(&le32(v));
		}
		let sections = [
			version_section(3, 0, b"First"),
			cult,
			version_section(3, 0, b"Second"),
		];
		let r = load(harness, &sections, 0, 0);
		let v = &harness.gs.scenario.version;
		let rec = Record::new()
			.add("result", r)
			.add("major", v.major)
			.add("title", text(v.title.view()));
		harness.check_in(
			"scenario_load_file",
			"0x00594290",
			"old_culture_skipped",
			rec,
		);
	}
	{
		// The twelve settings and no size.
		let mut wchr = b"WCHR".to_vec();
		wchr.extend_from_slice(&le32(1));
		wchr.extend_from_slice(&le32(48));
		for k in 0..12u32 {
			wchr.extend_from_slice(&le32(k % 3));
		}
		let r = load(
			harness,
			&[version_section(12, 8, b"World"), wchr],
			0,
			0xffff_ffff,
		);
		let w = &harness.gs.scenario.map.world;
		let rec = Record::new()
			.add("result", r)
			.add("aridity", w.aridity)
			.add("final_age", w.final_age)
			.add("world_size", w.world_size);
		harness.check_in(
			"scenario_read_world_characteristics",
			"0x00596ef0",
			"without_size",
			rec,
		);
	}
	remove_file(path);
	kept.restore(harness);
}

// ------------------------------------------------------------ the scenario lists

fn list_names(h: &Harness, list: &NameList) -> String {
	let mut output = String::new();
	let mut cursor = list.list.first;
	for _ in 0..list.list.count {
		let node = &h.es.name_nodes[cursor.unwrap()];
		let item = &h.es.name_items[node.item.unwrap()];
		let name = text(item.name.as_deref().unwrap());
		let tag = item.tag.to_le_bytes();
		output.push_str(&format!("{name}#{}/{};", node.id, text(tag.trim_ascii())));
		cursor = node.next;
	}
	output
}

/// A frame's scenario screen (the recorded case's ScratchObject), made and
/// constructed with its argument.
fn scenario_screen(h: &mut Harness, scenarios: i32) -> WindowId {
	let id = h.ui.windows.make::<ScenarioScreen>(&mut h.es).id;
	ScenarioScreen::construct(&mut h.ui_cx(), id, scenarios);
	id
}

/// Its destructor where the recorded case's scope ended, then its storage
/// freed.
fn end_scenario_screen(h: &mut Harness, id: WindowId) {
	ScenarioScreen::destruct(&mut h.ui_cx(), id);
	h.ui.windows.free(&mut h.es, id);
}

fn screen_list(h: &Harness, id: WindowId) -> Record {
	let screen = h.ui.windows.part::<ScenarioScreen>(id);
	let base = h.ui.windows.part::<ListBoxBase>(screen.list.id);
	Record::new()
		.add("rows", base.rows.list.count)
		.add("selected", base.selected)
		.add("has_file", !screen.path.view().is_empty())
		.add("previewed", screen.previewed)
}

/// The latest scenario is in a different folder from the first BIQ. Its
/// sorted row differs from its id, and the saved path differs in case.
fn test_scenario_lists(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	civ3_game::testing::isolate_scenario_folders();
	let ini = prefs_path(harness);
	let _kept = KeptFile::new(&ini);
	let mut body = INI_HEAD.to_vec();
	body.extend_from_slice(
		b"Prefs Format=2\r\nLatest Scenario=c:\\civ3\\CIV3ptw\\scenarios\\ZULU.biq\r\n",
	);
	assert!(write_file(&ini, &body));
	let latest = br"C:\Civ3\civ3PTW\Scenarios\Zulu.biq";
	civ3_game::testing::write_scenario_map(&mut harness.gs, latest, b"Latest map");
	let files: &[&[u8]] = &[
		br"Scenarios\Local.biq",
		br"C:\Civ3\Scenarios\alpha.biq",
		br"C:\Civ3\civ3PTW\Scenarios\Middle.bix",
		br"C:\Civ3\Scenarios\Classic.bic",
		br"Scenarios\Notes.txt",
	];
	for file in files {
		assert!(write_file(file, b"BICQ"));
	}
	civ3_io::file::make_directory(br"Scenarios\Rule Folder.biq").unwrap();
	let (sw, sh) = (
		harness.gs.scenario.screen_width,
		harness.gs.scenario.screen_height,
	);
	{
		let screen = scenario_screen(harness, 1);
		ScenarioScreen::load_text(&mut harness.ui_cx(), screen);
		ScenarioScreen::load_art(&mut harness.ui_cx());
		ScenarioScreen::load_scenarios(&mut harness.ui_cx(), screen);
		let lists = Record::new()
			.add("biq", list_names(harness, &harness.ui.scenario_list_biq))
			.add("bix", list_names(harness, &harness.ui.scenario_list_bix))
			.add("bic", list_names(harness, &harness.ui.scenario_list_bic));
		harness.check_in("scenario_lists_fill", "0x0059dd50", "players_files", lists);
		GraphicWindow::init(
			&mut harness.ui_cx(),
			screen,
			0,
			0,
			sw,
			sh,
			None,
			0,
			None,
			None,
			None,
		);
		ScenarioScreen::init_buttons(&mut harness.ui_cx(), screen);
		ScenarioScreen::init_list(&mut harness.ui_cx(), screen);
		let r = screen_list(harness, screen)
			.add("title", text(harness.gs.scenario.version.title.view()));
		harness.check_in(
			"scenario_screen_list",
			"0x0059d220",
			"latest_in_other_case",
			r,
		);
		ScenarioScreen::close(&mut harness.ui_cx(), screen);
		end_scenario_screen(harness, screen);
	}
	// The screen shown with the lists the destructor emptied, as a folder
	// without scenario files leaves them: no row to select.
	{
		let screen = scenario_screen(harness, 0);
		ScenarioScreen::load_text(&mut harness.ui_cx(), screen);
		ScenarioScreen::load_art(&mut harness.ui_cx());
		GraphicWindow::init(
			&mut harness.ui_cx(),
			screen,
			0,
			0,
			sw,
			sh,
			None,
			0,
			None,
			None,
			None,
		);
		ScenarioScreen::init_buttons(&mut harness.ui_cx(), screen);
		ScenarioScreen::init_list(&mut harness.ui_cx(), screen);
		let r = screen_list(harness, screen);
		harness.check_in("scenario_screen_list", "0x0059d220", "no_files", r);
		ScenarioScreen::close(&mut harness.ui_cx(), screen);
		end_scenario_screen(harness, screen);
	}
	remove_file(latest);
	for file in files {
		remove_file(file);
	}
}

/// The Campaigns screen's Next (conquests_scenario_find, 0x0059e840) looks
/// for a campaign's file in Conquests!' folder: the list it makes at its
/// first call keeps what it listed after a find, so a file added since is
/// listed after the kept ones; a find without a file empties it.
fn test_conquests_find(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let screen = scenario_screen(harness, 0);
	let find = |h: &mut Harness, case_name: &str, name: &[u8]| {
		let found = ScenarioScreen::find_scenario_by_substring(&mut h.ui_cx(), screen, name);
		let path = h.ui.windows.part::<ScenarioScreen>(screen).path.view();
		assert_eq!(found, !path.is_empty());
		let contents = if found {
			text(&read_file(path).bytes)
		} else {
			String::new()
		};
		h.check(
			case_name,
			Record::new().add("found", found).add("contents", contents),
		);
	};
	civ3_game::testing::isolate_scenario_folder(b"Conquests");
	let first = br"Conquests\B Rule Islands.biq";
	let added = br"Conquests\A Rule Islands.biq";
	assert!(write_file(first, b"original"));
	find(harness, "first", b"Rule Islands");
	assert!(write_file(added, b"added"));
	find(harness, "after_added_file", b"Rule Islands");
	find(harness, "none", b"Rule Campaign Missing");
	find(harness, "none_again", b"Rule Campaign Missing");
	find(harness, "after_none", b"Rule Islands");
	remove_file(added);
	remove_file(first);
	end_scenario_screen(harness, screen);
}

/// The rules written by save_to_file_stream's write of the scenario (0x00597070
/// with the rules' word of the mask, as at 0x0059b1c5): rules read from
/// Civilization III's own file, whose TERR records are too short for the
/// field at 0x80 (0x00596490 leaves it 0), are written with 3 there
/// (terrain_write, 0x005e8ef0).
fn test_write_rules(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	civ3_game::testing::LegacyRules::Civ3.preview(&mut h.cx());
	let terrain_versions = |h: &Harness| {
		(0..h.gs.scenario.terrain_count)
			.map(|i| format!("{},", scenario::terrain(&h.gs, i).record_version))
			.collect::<String>()
	};
	let before = terrain_versions(h);
	let path: &[u8] = br"Saves\RuleTest\rule-rules.biq";
	let opened = Scenario::write_file(&mut h.gs, path, [u32::MAX, 0, 0, 0, 0]);
	let written = read_file(path);
	remove_file(path);
	let rec = Record::new()
		.add("opened", opened)
		.add("before", before)
		.add("after", terrain_versions(h))
		.add("size", written.bytes.len() as u32);
	h.check_in("terrain_write", "0x005e8ef0", "civ3_rules", rec);
}

/// The load sequence (0x0059ab50) of a scenario without rules of its own,
/// which takes the default rules: its title and description are copied as
/// far as their NUL into its frame (0x0059ad0d on), and a description that
/// fills VER#'s 640 bytes runs on with the title into the temporary file's
/// name, so the empty file of the failed explosion stays.
fn test_load_sequence(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let path: &[u8] = br"Saves\RuleTest\Rule Long.biq";
	let mut bytes = b"BICQVER#".to_vec();
	bytes.extend_from_slice(&le32(1));
	for v in [0x2d0u32, 0, 0, 12, 8] {
		bytes.extend_from_slice(&le32(v));
	}
	bytes.extend_from_slice(&[b'D'; 640]);
	let mut title = b"Rule Long".to_vec();
	title.resize(64, 0);
	bytes.extend_from_slice(&title);
	harness.require(write_file(path, &bytes), "The scenario can be written");
	let temps: [&[u8]; 5] = [
		b"save0.tmp",
		b"save1.tmp",
		b"save2.tmp",
		b"save3.tmp",
		b"save4.tmp",
	];
	for temp in temps {
		remove_file(temp);
	}
	let r = Scenario::load_scenario(&mut harness.cx(), path, &[u32::MAX; 5]);
	let left: String = temps
		.iter()
		.filter(|temp| exists(temp))
		.map(|temp| format!("{};", text(temp)))
		.collect();
	for temp in temps {
		remove_file(temp);
	}
	remove_file(path);
	let rec = Record::new()
		.add("result", r)
		.add("temp_left", left)
		.add("terrains", harness.gs.scenario.terrain_count);
	harness.check_in(
		"scenario_load_sequence",
		"0x0059ab50",
		"description_fills_record",
		rec,
	);
}

// ------------------------------------------------------------ surfaces

/// A surface made as every original caller of Buffer::init (0x005fc710)
/// makes one, with the jgl flags 1 (49 calls) or 0 (2 calls): the flags
/// given become the surface's, or, with none, its own or 1.
fn test_surface_init(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let mut cx = h.ui_cx();
	let mut s = Buffer::new(&mut cx);
	let first = s.init(&mut cx, 0x80, 0x80, 0, 1, 0);
	let given = s.jgl_flags;
	let second = s.init(&mut cx, 0x20, 0x20, 0, 0, 0);
	let kept = s.jgl_flags;
	s.destruct(&mut cx);
	h.check(
		"flags_1_then_0",
		Record::new()
			.add("first", first)
			.add("given", given)
			.add("second", second)
			.add("kept", kept),
	);
}

// ------------------------------------------------------------ espionage

/// Persia's diplomat sent to establish an embassy with a civilization of
/// the player's choice (0x00524500): the popup lists the civilizations
/// without one, and the player takes the first.
fn test_start_embassy(harness: &mut Harness) {
	harness.load_save("saves/xerxes_espionage.SAV");
	let me = screen_player(harness);
	harness.set_game_rng(0x2468_ace0);
	harness.set_crt_rng(0x2468_ace0);
	harness.queue_input("key RETURN; wait idle; key RETURN; wait idle; key RETURN");
	let started = Espionage::start_mission_establish_embassy(&mut harness.cx(), me, 0, me);
	let embassies: String = harness.gs.players[me as usize].contact[1..]
		.iter()
		.map(|contact| format!("{contact},"))
		.collect();
	let record = Record::new()
		.add("me", me)
		.add("started", started)
		.add("contact", embassies)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check("first_choice", record);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!("files", "prefs_read_int", "0x00585b00", test_prefs_reads),
	rule_test!(
		"files",
		"prefs_write_setup",
		"0x00587090",
		test_prefs_write_setup
	),
	rule_test!("files", "dataio_read", "0x004fcbb0", test_dataio_read),
	rule_test!("files", "implode", "0x00648920", test_dcl),
	rule_test!("files", "mapped_file_open", "0x0062aee0", test_mapped_files),
	rule_test!("files", "temp_file_destruct", "0x005f7820", test_temp_file),
	rule_test!("files", "load_game", "0x005920e0", test_save_headers),
	rule_test!("files", "save_game", "0x00591bb0", test_save_play_time),
	rule_test!("files", "autosave", "0x00593c30", test_autosave),
	rule_test!("files", "high_scores_read", "0x00540820", test_high_scores),
	rule_test!("files", "file_dialog_open", "0x0062e360", test_file_dialogs),
	rule_test!("files", "save_game_dialog", "0x00592c50", test_save_dialog),
	rule_test!(
		"files",
		"campaign_record_create",
		"0x004a9050",
		test_campaign_record
	),
	rule_test!(
		"files",
		"scenario_find_folder",
		"0x00597fe0",
		test_find_folder
	),
	rule_test!(
		"files",
		"scenario_resolve",
		"0x00598580",
		test_resolve_long_folder
	),
	rule_test!(
		"files",
		"scenario_remove_temp_files",
		"0x0059a240",
		test_remove_temp_files
	),
	rule_test!("files", "biq_version_read", "0x005e8180", test_version_read),
	rule_test!("files", "scenario_load_file", "0x00594290", test_load_file),
	rule_test!(
		"files",
		"scenario_lists_fill",
		"0x0059dd50",
		test_scenario_lists
	),
	rule_test!(
		"files",
		"conquests_scenario_find",
		"0x0059e840",
		test_conquests_find
	),
	rule_test!("files", "terrain_write", "0x005e8ef0", test_write_rules),
	rule_test!(
		"files",
		"scenario_load_sequence",
		"0x0059ab50",
		test_load_sequence
	),
	rule_test!("files", "surface_init", "0x005fc710", test_surface_init),
	rule_test!(
		"files",
		"espionage_start_mission_establish_embassy",
		"0x00524500",
		test_start_embassy
	),
];
