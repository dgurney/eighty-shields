//! Saved games written and read (`save`), and the files compressed and
//! decompressed with PKWARE's DCL through a temporary file.
//!
//! A save is the mapped file made at the size the objects ask for, the
//! header and the records written into its view, and with `compress` the
//! file imploded into a temporary save<N>.tmp, which then takes its place;
//! a load explodes the file into the temporary file first, which fails for
//! an uncompressed one, so that the file itself is read. The files go
//! through the engine's mapped file and the C runtime's streams. The play
//! time (Game+0x270, Game+0x4ec) and the GUID stay as the original computes
//! them, from GetTickCount and CoCreateGuid, which the saves hold: in
//! deterministic mode the platform's virtual clock and seeded GUIDs make
//! them the same from run to run.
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
use civ3_base::crt::fileops::{FindData, Searches, access, remove, rename};
use civ3_base::crt::streams::{CrtFile, fclose, fopen, fread, fwrite};
use civ3_base::crt::{Arg, sprintf};
use civ3_base::dcl::{self, ExplodeWork, ImplodeWork};
use civ3_base::literals::source;
use civ3_base::raw::{load, store};
use civ3_base::text::cstr;
use civ3_engine::audio::SoundProxy;
use civ3_engine::files::MappedFile;

use crate::audio_policy::{initialize_map_music, map_music_stop};
use crate::dates::{date_format, date_format_current};
use crate::engine::dataio::{BlockOwner, DataIO};
use crate::engine::graphics::unit_art::units_set_animations;
use crate::game::{Date, Game};
use crate::image_strings::{
	str_autosave_folder_text, str_autosave_prefix_text, str_temp_name_prefix_text,
	str_temp_name_suffix_text,
};
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::map::TheMap;
use crate::net::mp_object::TheMpObject;
use crate::net::multiplayer::is_multiplayer;
use crate::net::net_queue::TheNetQueue;
use crate::palace::PalaceAt;
use crate::player::Player;
use crate::prefs;
use crate::save::save_body::serialize_game_data;
use crate::save::{FileStreams, SaveHeader, TempFile, load};
use crate::scenario::Scenario;
use crate::score::History;
use crate::state::{Cx, GameState};
use crate::tutorial::TheTutorial;

mod source_literals {
	civ3_base::string!(pub str_all_files = b"*.*");
	civ3_base::string!(pub str_max_autosaves = b"Max Autosaves");
	civ3_base::string!(pub str_savefailed = b"SAVEFAILED");
	civ3_base::string!(pub str_temp_format = b"%s%d%s");
}

const guid_size: usize = 16;
// The cursor while a game is written or read (IDC_WAIT).
const idc_wait: u32 = 32514;
// The magic, its NUL and the 0x1a after it; the header's bytes, which the
// records follow.
const magic: &[u8; 4] = b"CIV3";
const magic_bytes: usize = 6;
const header_size: u32 = 0x1e;

fn load_i32(bytes: &[u8], at: usize) -> i32 {
	load(bytes, at)
}

fn matches_magic(bytes: &[u8]) -> bool {
	bytes.len() > magic.len() && bytes[..magic.len()] == magic[..] && bytes[magic.len()] == 0
}

/// The cursor's while a save or a load works, which it gives back.
fn wait_cursor() -> u32 {
	let old = civ3_window::input::cursor();
	civ3_window::input::set_cursor(idc_wait);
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
const cannot_compress: u32 = 6;

/// The temporary file made, the first of save0.tmp to save4.tmp that fopen
/// can open for writing, its name kept in `temp`; the stream, or none,
/// which leaves `temp` as it is. Each name is sprintf's.
fn make_temp(temp: &mut TempFile) -> Option<CrtFile> {
	for i in 0..TempFile::names {
		let name = sprintf(
			source_literals::str_temp_format.get(),
			&[
				Arg::from(str_temp_name_prefix_text.get()),
				Arg::from(i),
				Arg::from(str_temp_name_suffix_text.get()),
			],
		);
		if let Some(out) = fopen(&name, source::str_wb.get()) {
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
	let r#in = fopen(path, source::str_rb.get());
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
	remove(target);
	rename(temp.name.view(), target);
}

impl TempFile {
	/// Its 0x400 bytes zeroed (0x005f7800).
	pub fn new() -> Self {
		TempFile {
			name: FixedString::new(),
		}
	}

	/// The file deleted, if it has a name and is there.
	pub fn delete_file(&mut self) {
		if self.name[0] != 0 && access(self.name.view(), 0) == 0 {
			remove(self.name.view());
		}
	}

	/// compress(path, out): the file `path` imploded (binary, a 4 KiB
	/// dictionary) into the first of save0.tmp to save4.tmp that can be made,
	/// which then takes the place of `out`, or of `path` without one. implode's
	/// result, or 6 where a file cannot be opened, which leaves the files as
	/// they are.
	pub fn compress_file(&mut self, path: &[u8], out: Option<&[u8]>) -> u32 {
		let Some((mut r#in, mut written)) = open_streams(self, path) else {
			return cannot_compress;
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
fn list_records<H: DataIO + crate::id_list::ListItem>(
	cx: &mut Cx<'_>,
	list: impl Fn(&GameState) -> &crate::id_list::IdList<H>,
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
const slack: u32 = 0x100;

/// The bytes a saved game of the game's state takes at most: the header's,
/// each object's records' (DataIO's record_size) and 0x100.
pub fn save_size(cx: &mut Cx<'_>) -> u32 {
	let mut n = header_size;
	n = n.wrapping_add(Scenario::record_size(cx));
	n = n.wrapping_add(Game::record_size(cx.gs));
	let mut console = cx.ui.console_record();
	n = n.wrapping_add(record_size(console.as_mut(), cx));
	for i in 0..Player::count {
		n = n.wrapping_add(Player::record_size(cx, i as i32));
	}
	n = n.wrapping_add(DataIO::record_size(&mut TheMap, cx));
	n = n.wrapping_add(list_records(cx, |gs| &gs.unit_list.0));
	n = n.wrapping_add(list_records(cx, |gs| &gs.city_list.0));
	n = n.wrapping_add(list_records(cx, |gs| &gs.colony_list.0));
	n = n.wrapping_add(slack);
	for i in 0..crate::palace::Palace::count {
		n = n.wrapping_add(record_size(&mut PalaceAt(i as i32), cx));
	}
	n = n.wrapping_add(History::record_size(cx.gs) as i32 as u32);
	n = n.wrapping_add(record_size(&mut TheTutorial, cx));
	let mut foreign = cx.ui.foreign_advisor_record();
	n = n.wrapping_add(record_size(foreign.as_mut(), cx));
	n = n.wrapping_add(crate::replay::Replay::record_size(cx.gs) as i32 as u32);
	n = n.wrapping_add(DataIO::record_size(&mut TheNetQueue, cx));
	n = n.wrapping_add(record_size(&mut TheMpObject, cx));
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
	if !with_extension.contains(&b'.') {
		with_extension.push(b'.');
		with_extension.extend_from_slice(cx.gs.save_extension.get());
	}
	let mut name = FixedString::<0x104>::new();
	name.assign(&with_extension);
	let mut mapped = MappedFile::new();
	// The play time adds the ticks since the last save or load, one less
	// where the clock has not moved past them.
	let now = civ3_core::timer::milliseconds();
	let last = cx.gs.game.ticks_at_save;
	cx.gs.game.play_time += if now > last {
		now - last
	} else {
		now - last - 1
	};
	cx.gs.game.ticks_at_save = civ3_core::timer::milliseconds();
	cx.gs.save_major = SaveHeader::current_major;
	cx.gs.save_minor = SaveHeader::current_minor;
	let size = save_size(cx);
	let mut written = 0;
	if let Some(view) = mapped.create(name.view(), size, MappedFile::sequential) {
		cstr::copy(&mut view[..5], magic);
		view[5] = SaveHeader::end_of_text_mark;
		store(view, 6, SaveHeader::current_major);
		store(view, 0xa, SaveHeader::current_minor);
		let id = match guid {
			Some(guid) => *guid,
			None => civ3_core::process::make_guid(),
		};
		view[0xe..0xe + guid_size].copy_from_slice(&id);
		let records = serialize_game_data(cx, &mut view[header_size as usize..], true);
		written = if records != 0 {
			header_size + records
		} else {
			0
		};
		mapped.close();
		if compress {
			let mut temp = TempFile::new();
			temp.compress_file(name.view(), None);
		}
	}
	civ3_window::input::set_cursor(old_cursor);
	mapped.destruct();
	written
}

// The menu's music, which a load fades out over two seconds.
const fade_ms: u32 = 2000;

/// The header from the view: the format and the GUID into their globals,
/// and where the records start; or why the game refuses it. A header that
/// the file cuts short, whose fields the original reads past the file's
/// view, is refused.
pub(crate) fn read_header(gs: &mut GameState, view: &[u8]) -> Result<usize, i32> {
	if !matches_magic(view) {
		return Err(load::bad_magic);
	}
	let field = |at: usize, n: usize| view.get(at..at + n).ok_or(load::refused);
	let mut at = magic_bytes;
	let major: i32 = load(field(at, 4)?, 0);
	at += 4;
	if major < SaveHeader::oldest_major {
		return Err(load::refused);
	}
	gs.save_major = major;
	let mut minor = 0;
	if major >= SaveHeader::first_major_with_minor {
		minor = load(field(at, 4)?, 0);
		at += 4;
		if minor == 1 {
			return Err(load::refused);
		}
	}
	gs.save_minor = minor;
	let guid: [u8; 16] = if minor >= SaveHeader::first_minor_with_guid {
		let mut guid = [0u8; 16];
		guid.copy_from_slice(field(at, guid_size)?);
		at += guid_size;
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
	let mut r = load::cannot_open;
	if let Some(view) = mapped.open(&mut cx.es.search_paths, &file, MappedFile::sequential) {
		let music = cx.gs.menu_music;
		if SoundProxy::wave_is_playing(cx.es, music) != 0 {
			SoundProxy::fade_out(cx.es, music, fade_ms);
		}
		map_music_stop(cx);
		match read_header(cx.gs, view) {
			Err(refusal) => r = refusal,
			Ok(records) => {
				r = load::loaded;
				cx.ui.select_unit(cx.gs, cx.es, None, 0);
				cx.ui.set_turn_waiting(false);
				cx.ui.set_loading(true);
				cx.ui.set_start_rates_pending(0);
				cx.ui.progress(cx.gs, cx.es, 1, b"");
				if serialize_game_data(cx, &mut view[records..], false) == 0 {
					r = load::bad_records;
				} else {
					cx.gs.game.ticks_at_save = civ3_core::timer::milliseconds();
					cx.ui.redraw_map();
					match cx.ui.selected_unit() {
						Some(unit) => {
							let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
							cx.ui.center_on(cx.gs, cx.es, x, y, 1, false);
						}
						None => cx.ui.scroll_back(cx.gs, cx.es),
					}
					units_set_animations(cx);
					let id = cx.ui.screen_player();
					// A screen player past the 32, from a corrupt console
					// record, has era 0.
					let era = cx.gs.players.get(id as u32 as usize).map_or(0, |p| p.era);
					initialize_map_music(cx, id as u32, era as u32, 0);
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
	buffer: &'a mut [u8; guid_size],
	size: usize,
) -> &'a [u8; guid_size] {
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
	if let Some(mut stream) = fopen(&file, source::str_rb.get()) {
		let mut buffer = [0u8; guid_size];
		present = matches_magic(read_header_bytes(&mut stream, &mut buffer, magic_bytes - 1))
			&& read_header_bytes(&mut stream, &mut buffer, 1)[0] == SaveHeader::end_of_text_mark
			&& load_i32(read_header_bytes(&mut stream, &mut buffer, 4), 0)
				>= SaveHeader::first_major_with_minor
			&& load_i32(read_header_bytes(&mut stream, &mut buffer, 4), 0)
				>= SaveHeader::first_minor_with_guid;
		if present {
			let saved = read_header_bytes(&mut stream, &mut buffer, guid_size);
			present = saved == guid;
		}
		fclose(stream);
	}
	present
}

// The Save dialog's path and its copy without the extension.
const path_size: u32 = 0x100;
const none: u32 = 0xffff_ffff;

/// The Save dialog's game, during the player's turn or a play-by-email game,
/// written compressed, its path without the extension kept as "Latest Save"; a
/// message where it cannot be.
pub fn save_game_dialog(cx: &mut Cx<'_>) {
	if !cx.ui.turn_waiting() && cx.gs.game.is_pbem == 0 {
		return;
	}
	let mut chosen = FixedString::<{ path_size as usize }>::new();
	if cx
		.ui
		.save_file_dialog(cx.gs, cx.es, chosen.data_mut(), path_size)
		!= 0
	{
		return;
	}
	let mut popup = Popup::new(cx, PopupKind::shared);
	let name = chosen.view().to_vec();
	let stem = match name.iter().position(|&b| b == b'.') {
		Some(dot) => &name[..dot],
		None => &name[..],
	};
	let mut latest = FixedString::<{ path_size as usize }>::new();
	latest.assign(stem);
	prefs::write_string(cx.gs, source::str_latest_save.get(), latest.view());
	if save_game(cx, &name, true, None) != 0 {
		popup.release(cx);
		return;
	}
	civ3_engine::graphics::snippets::text_param_string(cx.es, 0, &name, none as i32, none as i32);
	let flags = if is_multiplayer(cx.gs) {
		Popup::not_now
	} else {
		0
	};
	popup.text(cx, source_literals::str_savefailed.get(), -1, None, flags);
	popup.show(cx);
	cx.ui.flush_paint_messages(cx.gs, cx.es);
	popup.release(cx);
}

// ------------------------------------------------------------ the autosaves

const default_autosaves: i32 = 5;

/// saves\auto\Conquests <label> into the temporary string, for a date to
/// follow. A label that the labels' table does not hold reads as empty,
/// where the original copies from null.
fn autosave_prefix(cx: &mut Cx<'_>) {
	let label = crate::state::labels::get(cx.gs, cx.es, labels::autosave)
		.unwrap_or_default()
		.to_vec();
	let mut text = str_autosave_folder_text.get().to_vec();
	text.extend_from_slice(str_autosave_prefix_text.get());
	text.extend_from_slice(&label);
	text.extend_from_slice(source::str_space.get());
	cx.es.temp_str.assign(&text);
}

/// The extension after the date that the temporary string holds.
fn add_extension(cx: &mut Cx<'_>) {
	let mut text = cx.es.temp_str.view().to_vec();
	text.extend_from_slice(source::str_dot.get());
	text.extend_from_slice(cx.gs.save_extension.get());
	cx.es.temp_str.assign(&text);
}

fn autosaving(gs: &GameState) -> bool {
	gs.game.preferences & Game::autosaves != 0
}

/// With the game's autosave preference: the game written uncompressed to
/// saves\auto\Conquests <label> <date>.SAV, the date the current turn's, and
/// before it the autosave of the turn `Max Autosaves` (5) turns earlier
/// removed, by its name, where that turn is after the first.
pub fn autosave(cx: &mut Cx<'_>) {
	if !autosaving(cx.gs) {
		return;
	}
	let kept = prefs::read_int(
		cx,
		source_literals::str_max_autosaves.get(),
		default_autosaves,
		0,
	);
	// The turn whose autosave goes, as the original's subtraction wraps.
	let turn = cx.gs.game.turn as u32;
	let oldest = turn.wrapping_sub(kept as u32) as i32;
	if oldest > 0 {
		autosave_prefix(cx);
		let mut date = Date::new(cx.gs, BlockOwner::Frame, 0);
		date.set_turn(cx.gs, oldest);
		let mut out = *cx.es.temp_str;
		date_format(cx, out.data_mut(), &mut date);
		*cx.es.temp_str = out;
		add_extension(cx);
		remove(cx.es.temp_str.view());
	}
	autosave_prefix(cx);
	let mut out = *cx.es.temp_str;
	date_format_current(cx, out.data_mut());
	*cx.es.temp_str = out;
	add_extension(cx);
	let path = cx.es.temp_str.view().to_vec();
	save_game(cx, &path, false, None);
}

/// With the game's autosave preference: every file in saves\auto\ removed (a
/// new game's start). The search's table is this function's own: no other
/// search is under way while it runs.
pub fn remove_autosaves(cx: &mut Cx<'_>) {
	if !autosaving(cx.gs) {
		return;
	}
	let folder = str_autosave_folder_text.get();
	let mut pattern = folder.to_vec();
	pattern.extend_from_slice(source_literals::str_all_files.get());
	let mut searches = Searches::new();
	let mut data = FindData::default();
	let search = searches.findfirst(&pattern, &mut data);
	if search == -1 {
		return;
	}
	loop {
		let mut path = folder.to_vec();
		path.extend_from_slice(data.name.view());
		cx.es.temp_str.assign(&path);
		remove(cx.es.temp_str.view());
		if searches.findnext(search, &mut data) != 0 {
			break;
		}
	}
	searches.findclose(search);
}
