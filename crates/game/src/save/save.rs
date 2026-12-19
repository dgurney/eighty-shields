//! Saved games written and read (`save`) with PKWARE's DCL.
//!
//! A save is assembled in memory at the size the objects ask for. Only
//! the complete file, compressed or plain, replaces the previous save.
//! A load first tries to decompress the file into a temporary file. For
//! a plain save it reads the file itself.
//!
//! Play time (Game+0x270, Game+0x4ec) and the GUID use GetTickCount and
//! CoCreateGuid as in the original. In deterministic mode the platform's
//! virtual clock and seeded GUIDs make them the same from run to run.
//!
//! What the original keeps in its frames that nothing reads is not kept:
//! the temporary file's 0x400 bytes past its name, the magic that the
//! loader copies out of the view before it compares it (the loader here
//! compares in place), and the results of the "Latest Save" saver's
//! strrchr calls, which it drops. The DCL's work buffers are made zeroed,
//! as a new heap block is.
//!
//! The autosaves are named by the turn's date: the rotation removes the
//! one of the turn `Max Autosaves` turns back by its name, without looking
//! at the folder, and at a new game every file the C runtime's search of
//! saves\auto\*.* finds is removed, whatever the order the search gives
//! them in. Their paths are built in the game's temporary string, which
//! save_game and remove take.

use civ3_base::FixedString;
use civ3_base::crt::streams::{CrtFile, fclose, fopen, fread, fwrite};
use civ3_base::crt::{Arg, sprintf};
use civ3_base::dcl::{self, ExplodeWork, ImplodeWork};
use civ3_base::literals::source;
use civ3_base::raw::{load, store};
use civ3_base::text::cstr;
use civ3_base::text::until_nul;
use civ3_engine::audio::SoundProxy;
use civ3_engine::files::MappedFile;
use civ3_io::file::AtomicWrite;

use crate::audio_policy::{load_music, unload_build_music};
use crate::dates::{say_current_date, say_date};
use crate::engine::dataio::{BlockOwner, DataIO};
use crate::engine::graphics::unit_art::init_unit_animations;
use crate::game::{Game, GameDate};
use crate::image_strings::{
	STR_AUTOSAVE_FOLDER_TEXT, STR_AUTOSAVE_PREFIX_TEXT, STR_TEMP_NAME_PREFIX_TEXT,
	STR_TEMP_NAME_SUFFIX_TEXT,
};
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::map::TheMap;
use crate::net::civ3_peer::TheCiv3Peer;
use crate::net::multiplayer::is_multiplayer;
use crate::net::net_queue::TheNetQueue;
use crate::palace::PalaceAt;
use crate::player::Leader;
use crate::prefs;
use crate::save::save_body::serialize_game_data;
use crate::save::{FileStreams, SaveHeader, TempFile, load};
use crate::scenario::Scenario;
use crate::score::Histograph;
use crate::state::{Cx, GameState};
use crate::tutorial::TheTutorial;

mod source_literals {
	pub const STR_ALL_FILES: &[u8] = b"*.*";
	pub const STR_MAX_AUTOSAVES: &[u8] = b"Max Autosaves";
	pub const STR_SAVEFAILED: &[u8] = b"SAVEFAILED";
	pub const STR_TEMP_FORMAT: &[u8] = b"%s%d%s";
}

const GUID_SIZE: usize = 16;
// The cursor while a game is written or read (IDC_WAIT).
const IDC_WAIT: u32 = 32514;
// The magic, its NUL and the 0x1a after it; the header's bytes, which the
// records follow.
const MAGIC: &[u8; 5] = b"CIV3\0";
// The original accepts newer save versions. A distinct signature ensures
// it rejects expanded games before reading any records.
const EXPANDED_MAGIC: &[u8; 5] = b"CIVR\0";
const MAGIC_BYTES: usize = 6;
const HEADER_SIZE: u32 = 0x1e;

fn load_i32(bytes: &[u8], at: usize) -> i32 {
	load(bytes, at)
}

pub(crate) fn matches_magic(bytes: &[u8]) -> bool {
	bytes.starts_with(MAGIC) || bytes.starts_with(EXPANDED_MAGIC)
}

/// The cursor's while a save or a load works, which it gives back.
fn wait_cursor() -> u32 {
	let old = civ3_window::input::cursor();
	civ3_window::input::set_cursor(IDC_WAIT);
	old
}

// ------------------------------------------------------------ the DCL's callbacks

/// The DCL's callbacks (cdecl (buffer, &size, streams)): read_file reads up
/// to the buffer's size of the file read into the buffer, and gives how
/// many; write_file writes the buffer to the file written (its CRC-32 after
/// them, which the library does not read). Each keeps the count in its
/// streams argument's slot, which it runs the CRC-32 with (the bytes
/// counted, only where there are some).
impl dcl::Io for FileStreams<'_> {
	fn read(&mut self, buffer: &mut [u8]) -> u32 {
		let size = buffer.len() as u32;
		let n = fread(buffer, 1, size, self.r#in);
		if n != 0 {
			self.crc = dcl::crc32(&buffer[..n as usize], self.crc);
		}
		n
	}

	fn write(&mut self, buffer: &[u8]) {
		let size = buffer.len() as u32;
		let n = fwrite(buffer, 1, size, self.out);
		if n == 0 {
			return;
		}
		self.crc = dcl::crc32(&buffer[..n as usize], self.crc);
	}
}

// ------------------------------------------------------------ compress and decompress

// What compress gives where a file cannot be opened or the work buffer
// allocated.
const CANNOT_COMPRESS: u32 = 6;

/// The temporary file made, the first of save0.tmp to save4.tmp that fopen
/// can open for writing, its name kept in `temp`; the stream, or none,
/// which leaves `temp` as it is. Each name is sprintf's.
fn make_temp(temp: &mut TempFile) -> Option<CrtFile> {
	for i in 0..TempFile::NAME_COUNT {
		let name = sprintf(
			source_literals::STR_TEMP_FORMAT,
			&[
				Arg::from(STR_TEMP_NAME_PREFIX_TEXT),
				Arg::from(i),
				Arg::from(STR_TEMP_NAME_SUFFIX_TEXT),
			],
		);
		if let Some(out) = fopen(&name, source::STR_WB) {
			temp.name.assign(&name);
			return Some(out);
		}
	}
	None
}

/// The streams that compress and decompress open: the file at `path`, and
/// the temporary file. Both closed again (as far as they opened) unless both
/// are open.
fn open_streams(temp: &mut TempFile, path: &[u8]) -> Option<(CrtFile, CrtFile)> {
	let r#in = fopen(path, source::STR_RB.get());
	let out = make_temp(temp);
	match (r#in, out) {
		(Some(r#in), Some(out)) => Some((r#in, out)),
		(None, Some(out)) => {
			fclose(out);
			None
		}
		(Some(r#in), None) => {
			fclose(r#in);
			None
		}
		(None, None) => None,
	}
}

/// The temporary file in the place of `target`.
fn replace(temp: &TempFile, target: &[u8]) {
	let target = until_nul(target);
	let _ = civ3_io::file::remove(target);
	let _ = civ3_io::file::rename(temp.name.view(), target);
}

impl TempFile {
	/// Its 0x400 bytes zeroed (0x005f7800).
	pub fn new() -> Self {
		Self::default()
	}

	/// The file deleted, if it has a name and is there.
	pub fn delete_file(&mut self) {
		if self.name[0] != 0 && civ3_io::file::attributes(self.name.view()).is_ok() {
			let _ = civ3_io::file::remove(self.name.view());
		}
	}

	/// compress(path, out): the file `path` imploded (binary, a 4 KiB
	/// dictionary) into the first of save0.tmp to save4.tmp that can be made,
	/// which then takes the place of `out`, or of `path` without one. implode's
	/// result, or 6 where a file cannot be opened, which leaves the files as
	/// they are.
	pub fn compress_file(&mut self, path: &[u8], out: Option<&[u8]>) -> u32 {
		let Some((mut r#in, mut written)) = open_streams(self, path) else {
			return CANNOT_COMPRESS;
		};
		let mut work = Box::new(ImplodeWork::new());
		let mut streams = FileStreams {
			r#in: &mut r#in,
			out: &mut written,
			crc: 0xffff_ffff,
		};
		let r = dcl::implode(&mut streams, &mut work, dcl::BINARY, 0x1000);
		fclose(r#in);
		fclose(written);
		drop(work);
		replace(self, out.unwrap_or(path));
		r
	}

	/// decompress(path, out): `path` exploded the same way; the file to read
	/// what it holds from: `out`, which the temporary file then replaces, or
	/// the temporary file without one; `path` itself where it cannot be
	/// exploded, as a file the game wrote uncompressed cannot.
	pub fn decompress_file<'a>(&'a mut self, path: &'a [u8], out: Option<&'a [u8]>) -> &'a [u8] {
		let Some((mut r#in, mut written)) = open_streams(self, path) else {
			return path;
		};
		let mut work = Box::new(ExplodeWork::new());
		let mut streams = FileStreams {
			r#in: &mut r#in,
			out: &mut written,
			crc: 0xffff_ffff,
		};
		let r = dcl::explode(&mut streams, &mut work);
		fclose(r#in);
		fclose(written);
		drop(work);
		if r != dcl::OK {
			return path;
		}
		let Some(out) = out else {
			return self.name.view();
		};
		replace(self, out);
		out
	}
}

/// Its file deleted, if it has a name and is there (its destructor).
impl Drop for TempFile {
	fn drop(&mut self) {
		self.delete_file();
	}
}

// ------------------------------------------------------------ the save's size

/// The objects of a list by id asked for their records' bytes, by its slots
/// in turn as far as its last, which each call can change.
fn list_records<H: DataIO + crate::trash_array::ListItem>(
	cx: &mut Cx<'_>,
	list: impl Fn(&GameState) -> &crate::trash_array::TrashArray<H>,
) -> u32 {
	let mut n: u32 = 0;
	let mut id = 0;
	while id <= list(cx.gs).last {
		if let Some(mut object) = list(cx.gs).object(id) {
			n = n.wrapping_add(object.record_size(cx));
		}
		id += 1;
	}
	n
}

/// A record's DataIO block size with its header, which the original asks
/// directly rather than through the vtable.
fn record_size(record: &mut dyn DataIO, cx: &mut Cx<'_>) -> u32 {
	record.io(cx).block_record_size()
}

/// What save_size adds to the records' bytes [guess: room for a record that
/// grows as it is written].
const SLACK: u32 = 0x100;

/// The bytes a saved game of the game's state takes at most: the header's,
/// each object's records' (DataIO's record_size) and 0x100.
pub fn save_size(cx: &mut Cx<'_>) -> u32 {
	let mut n = HEADER_SIZE;
	n = n.wrapping_add(Scenario::total_data_size(cx));
	n = n.wrapping_add(Game::record_size(cx.gs));
	let mut console = cx.ui.console_record();
	n = n.wrapping_add(record_size(console.as_mut(), cx));
	for i in 0..Leader::COUNT {
		n = n.wrapping_add(Leader::record_size(cx, i as i32));
	}
	n = n.wrapping_add(DataIO::record_size(&mut TheMap, cx));
	n = n.wrapping_add(list_records(cx, |gs| &gs.unit_list.0));
	n = n.wrapping_add(list_records(cx, |gs| &gs.city_list.0));
	n = n.wrapping_add(list_records(cx, |gs| &gs.colony_list.0));
	n = n.wrapping_add(SLACK);
	for i in 0..crate::palace::Palace::COUNT {
		n = n.wrapping_add(record_size(&mut PalaceAt(i as i32), cx));
	}
	n = n.wrapping_add(Histograph::record_size(cx.gs) as i32 as u32);
	n = n.wrapping_add(record_size(&mut TheTutorial, cx));
	let mut foreign = cx.ui.foreign_advisor_record();
	n = n.wrapping_add(record_size(foreign.as_mut(), cx));
	n = n.wrapping_add(crate::replay::ReplaySystem::total_data_size(cx.gs) as i32 as u32);
	n = n.wrapping_add(DataIO::record_size(&mut TheNetQueue, cx));
	n = n.wrapping_add(record_size(&mut TheCiv3Peer, cx));
	n = n.wrapping_add(list_records(cx, |gs| &gs.airbase_list.0));
	n = n.wrapping_add(list_records(cx, |gs| &gs.victory_location_list.0));
	n = n.wrapping_add(list_records(cx, |gs| &gs.radar_tower_list.0));
	n = n.wrapping_add(list_records(cx, |gs| &gs.outpost_list.0));
	n
}

// ------------------------------------------------------------ writing and reading

/// save_game(path, compress, guid): the game written to `path` (with ".SAV"
/// added where it has no '.'), its play time brought up to now, with `guid`, or
/// a new one, and compressed with `compress`. The bytes written, or 0.
pub fn save_game(cx: &mut Cx<'_>, path: &[u8], compress: bool, guid: Option<&[u8; 16]>) -> u32 {
	let old_cursor = wait_cursor();
	let mut with_extension = cstr::view(path).to_vec();
	let base = with_extension
		.iter()
		.rposition(|&b| matches!(b, b'\\' | b'/'))
		.map_or(0, |slash| slash + 1);
	if !with_extension[base..].contains(&b'.') {
		with_extension.push(b'.');
		with_extension.extend_from_slice(cx.gs.save_extension.get());
	}
	let mut name = FixedString::<0x104>::new();
	name.assign(&with_extension);
	// The play time adds the ticks since the last save or load, one less
	// where the clock has not moved past them.
	let now = civ3_core::timer::milliseconds();
	let last = cx.gs.game.elapsed_time_start_ms;
	cx.gs.game.elapsed_time_ms += if now > last {
		now - last
	} else {
		now - last - 1
	};
	cx.gs.game.elapsed_time_start_ms = civ3_core::timer::milliseconds();
	cx.gs.save_major = SaveHeader::CURRENT_MAJOR;
	cx.gs.save_minor = SaveHeader::CURRENT_MINOR;
	let size = save_size(cx);
	let mut written = 0;
	let mut view = Vec::new();
	if view.try_reserve_exact(size as usize).is_ok()
		&& let Ok(file) = AtomicWrite::new(name.view())
	{
		// Both save formats include the zero-filled slack after the last
		// record. Only the return value excludes it.
		view.resize(size as usize, 0);
		let magic = if cx.gs.expanded_civs.is_some() {
			EXPANDED_MAGIC
		} else {
			MAGIC
		};
		view[..5].copy_from_slice(magic);
		view[5] = SaveHeader::END_OF_TEXT_MARK;
		store(&mut view, 6, SaveHeader::CURRENT_MAJOR);
		store(&mut view, 0xa, SaveHeader::CURRENT_MINOR);
		let id = match guid {
			Some(guid) => *guid,
			None => civ3_core::process::make_guid(),
		};
		view[0xe..0xe + GUID_SIZE].copy_from_slice(&id);
		let records = serialize_game_data(cx, &mut view[HEADER_SIZE as usize..], true);
		if records != 0 {
			let bytes = if compress {
				dcl::implode_binary(&view)
			} else {
				view
			};
			if file.commit(&bytes).is_ok() {
				written = HEADER_SIZE + records;
			}
		}
	}
	civ3_window::input::set_cursor(old_cursor);
	written
}

// The menu's music, which a load fades out over two seconds.
const FADE_MS: u32 = 2000;

/// The header from the view: the format and the GUID into their globals,
/// and where the records start; or why the game refuses it. A header that
/// the file cuts short, whose fields the original reads past the file's
/// view, is refused.
pub(crate) fn read_header(gs: &mut GameState, view: &[u8]) -> Result<usize, i32> {
	if !matches_magic(view) {
		return Err(load::BAD_MAGIC);
	}
	let field = |at: usize, n: usize| view.get(at..at + n).ok_or(load::REFUSED);
	let mut at = MAGIC_BYTES;
	let major: i32 = load(field(at, 4)?, 0);
	at += 4;
	if major < SaveHeader::OLDEST_MAJOR {
		return Err(load::REFUSED);
	}
	gs.save_major = major;
	let mut minor = 0;
	if major >= SaveHeader::FIRST_MAJOR_WITH_MINOR {
		minor = load(field(at, 4)?, 0);
		at += 4;
		if minor == 1 {
			return Err(load::REFUSED);
		}
	}
	gs.save_minor = minor;
	let guid: [u8; 16] = if minor >= SaveHeader::FIRST_MINOR_WITH_GUID {
		let mut guid = [0u8; 16];
		guid.copy_from_slice(field(at, GUID_SIZE)?);
		at += GUID_SIZE;
		guid
	} else {
		civ3_core::process::make_guid()
	};
	gs.save_guid = guid;
	Ok(at)
}

/// load_game(path): the saved game at `path` read, compressed or not: a
/// `save::load` result.
pub fn load_game(cx: &mut Cx<'_>, path: &[u8]) -> i32 {
	let mut mapped = MappedFile::new();
	let old_cursor = wait_cursor();
	let mut temp = TempFile::new();
	let file = temp.decompress_file(path, None).to_vec();
	let mut r = load::CANNOT_OPEN;
	if let Some(view) = mapped.open(&mut cx.es.search_paths, &file) {
		let music = cx.gs.menu_music;
		if SoundProxy::wave_is_playing(cx.es, music) != 0 {
			SoundProxy::fade_out(cx.es, music, FADE_MS);
		}
		unload_build_music(cx);
		match read_header(cx.gs, view) {
			Err(refusal) => r = refusal,
			Ok(records) => {
				r = load::LOADED;
				cx.ui.select_unit(cx.gs, cx.es, None, 0);
				cx.ui.set_turn_waiting(false);
				cx.ui.set_loading(true);
				cx.ui.set_start_rates_pending(0);
				cx.ui.progress(cx.gs, cx.es, 1, b"");
				let read = cx
					.with_asset_indexes(|cx| serialize_game_data(cx, &mut view[records..], false));
				if read == 0 {
					r = load::BAD_RECORDS;
				} else {
					cx.gs.game.elapsed_time_start_ms = civ3_core::timer::milliseconds();
					cx.ui.redraw_map();
					match cx.ui.selected_unit() {
						Some(unit) => {
							let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
							cx.ui.center_on(cx.gs, cx.es, x, y, 1, false);
						}
						None => cx.ui.scroll_back(cx.gs, cx.es),
					}
					init_unit_animations(cx);
					let id = cx.ui.screen_player();
					// A screen player past the 32, from a corrupt console
					// record, has era 0.
					let era = cx.gs.players.get(id as u32 as usize).map_or(0, |p| p.era);
					load_music(cx, id as u32, era as u32, 0);
				}
			}
		}
		mapped.close();
		cx.ui.flush_paint_messages(cx.gs, cx.es);
	}
	civ3_window::input::set_cursor(old_cursor);
	drop(temp);
	mapped.destruct();
	r
}

/// `size` bytes of a header freaded into `buffer`, which a short read leaves
/// as they were: the buffer.
fn read_header_bytes<'a>(
	stream: &mut CrtFile,
	buffer: &'a mut [u8; GUID_SIZE],
	size: usize,
) -> &'a [u8; GUID_SIZE] {
	fread(&mut buffer[..size], size as u32, 1, stream);
	buffer
}

/// Whether the saved game at `path` is of a format with a GUID and has this
/// one: it reads the header with fread. What it freads of the header, the
/// magic, the 0x1a, a version (the major, then the minor) and the GUID,
/// goes through one buffer, whose bytes a short read leaves as they were.
pub fn save_present_with_guid(path: &[u8], guid: &[u8; 16]) -> bool {
	let mut temp = TempFile::new();
	temp.name[0] = 0;
	let file = temp.decompress_file(path, None).to_vec();
	let mut present = false;
	if let Some(mut stream) = fopen(&file, source::STR_RB.get()) {
		let mut buffer = [0u8; GUID_SIZE];
		present = matches_magic(read_header_bytes(&mut stream, &mut buffer, MAGIC_BYTES - 1))
			&& read_header_bytes(&mut stream, &mut buffer, 1)[0] == SaveHeader::END_OF_TEXT_MARK
			&& load_i32(read_header_bytes(&mut stream, &mut buffer, 4), 0)
				>= SaveHeader::FIRST_MAJOR_WITH_MINOR
			&& load_i32(read_header_bytes(&mut stream, &mut buffer, 4), 0)
				>= SaveHeader::FIRST_MINOR_WITH_GUID;
		if present {
			let saved = read_header_bytes(&mut stream, &mut buffer, GUID_SIZE);
			present = saved == guid;
		}
		fclose(stream);
	}
	present
}

// The Save dialog's path and its copy without the extension.
const PATH_SIZE: u32 = 0x100;
const NONE: u32 = 0xffff_ffff;

/// Player-requested saves, including the local copy of a network save.
pub fn save_manual_game(cx: &mut Cx<'_>, path: &[u8], guid: Option<&[u8; 16]>) -> bool {
	if save_game(cx, path, true, guid) == 0 {
		return false;
	}
	cx.ui.game_saved(false);
	true
}

/// The Save dialog's game, during the player's turn or a play-by-email game,
/// written compressed, its path without the extension kept as "Latest Save"; a
/// message where it cannot be.
pub fn save_game_dialog(cx: &mut Cx<'_>) {
	if !cx.ui.turn_waiting() && cx.gs.game.is_pbem == 0 {
		return;
	}
	let mut chosen = FixedString::<{ PATH_SIZE as usize }>::new();
	if cx
		.ui
		.get_save_name(cx.gs, cx.es, chosen.data_mut(), PATH_SIZE)
		!= 0
	{
		return;
	}
	let mut popup = Popup::new(cx, PopupKind::Shared);
	let name = chosen.view().to_vec();
	let base = name
		.iter()
		.rposition(|&b| matches!(b, b'\\' | b'/'))
		.map_or(0, |slash| slash + 1);
	let stem = match name[base..].iter().position(|&b| b == b'.') {
		Some(dot) => &name[..base + dot],
		None => &name[..],
	};
	let mut latest = FixedString::<{ PATH_SIZE as usize }>::new();
	latest.assign(stem);
	if save_manual_game(cx, &name, None) {
		prefs::write_string(cx.gs, source::STR_LATEST_SAVE, latest.view());
		popup.release(cx);
		return;
	}
	civ3_engine::graphics::snippets::text_param_string(cx.es, 0, &name, NONE as i32, NONE as i32);
	let flags = if is_multiplayer(cx.gs) {
		Popup::NONBLOCKING
	} else {
		0
	};
	popup.text(cx, source_literals::STR_SAVEFAILED, -1, None, flags);
	popup.show(cx);
	cx.ui.flush_paint_messages(cx.gs, cx.es);
	popup.release(cx);
}

// ------------------------------------------------------------ the autosaves

const DEFAULT_AUTOSAVES: i32 = 5;

/// saves\auto\Conquests <label> into the temporary string, for a date to
/// follow. A label that the labels' table does not hold reads as empty,
/// where the original copies from null.
fn autosave_prefix(cx: &mut Cx<'_>) {
	let label = crate::state::labels::get(cx.gs, cx.es, labels::AUTOSAVE)
		.unwrap_or_default()
		.to_vec();
	let mut text = STR_AUTOSAVE_FOLDER_TEXT.to_vec();
	text.extend_from_slice(STR_AUTOSAVE_PREFIX_TEXT);
	text.extend_from_slice(&label);
	text.extend_from_slice(source::STR_SPACE.get());
	cx.es.temp_str.assign(&text);
}

/// The extension after the date that the temporary string holds.
fn add_extension(cx: &mut Cx<'_>) {
	let mut text = cx.es.temp_str.view().to_vec();
	text.extend_from_slice(source::STR_DOT.get());
	text.extend_from_slice(cx.gs.save_extension.get());
	cx.es.temp_str.assign(&text);
}

fn autosaving(gs: &GameState) -> bool {
	gs.game.preferences & Game::AUTOSAVES != 0
}

/// Write an uncompressed save for the current date. Retire the autosave
/// from `Max Autosaves` turns earlier (five by default) once this one exists.
pub fn autosave(cx: &mut Cx<'_>) {
	if !autosaving(cx.gs) {
		return;
	}
	let kept = prefs::read_int(cx, source_literals::STR_MAX_AUTOSAVES, DEFAULT_AUTOSAVES, 0);
	// The turn whose autosave goes, as the original's subtraction wraps.
	let turn = cx.gs.game.turn as u32;
	let oldest = turn.wrapping_sub(kept as u32) as i32;
	let expired = (oldest > 0).then(|| {
		autosave_prefix(cx);
		let mut date = GameDate::new(cx.gs, BlockOwner::Frame, 0);
		date.set_turn(cx.gs, oldest);
		let mut out = *cx.es.temp_str;
		say_date(cx, out.data_mut(), &mut date);
		*cx.es.temp_str = out;
		add_extension(cx);
		cx.es.temp_str.view().to_vec()
	});
	autosave_prefix(cx);
	let mut out = *cx.es.temp_str;
	say_current_date(cx, out.data_mut());
	*cx.es.temp_str = out;
	add_extension(cx);
	let path = cx.es.temp_str.view().to_vec();
	// A failed autosave must leave the previous turn available. Two turns
	// can also have the same displayed date and hence the same file.
	if save_game(cx, &path, false, None) == 0 {
		return;
	}
	cx.ui.game_saved(true);
	if let Some(expired) = expired
		&& expired != path
	{
		let _ = civ3_io::file::remove(&expired);
	}
}

/// With the game's autosave preference: every file in saves\auto\ removed (a
/// new game's start).
pub fn remove_autosaves(cx: &mut Cx<'_>) {
	if !autosaving(cx.gs) {
		return;
	}
	let folder = STR_AUTOSAVE_FOLDER_TEXT;
	let mut pattern = folder.to_vec();
	pattern.extend_from_slice(source_literals::STR_ALL_FILES);
	let Ok(entries) = civ3_io::file::find(&pattern) else {
		return;
	};
	for entry in entries {
		let mut path = folder.to_vec();
		path.extend_from_slice(&entry.name);
		cx.es.temp_str.assign(&path);
		let _ = civ3_io::file::remove(cx.es.temp_str.view());
	}
}
