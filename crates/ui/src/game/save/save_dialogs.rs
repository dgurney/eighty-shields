//! The Save dialog's file and the load of a saved game. Both keep the
//! Windows file box and the game's file window, which they make whether
//! they show them or not; the copy the load makes of the saved game's
//! search folder is the host's, as nothing but the code here reads it.

use civ3_base::FixedString;
use civ3_base::literals::source::{str_latest_save, str_windows_file_box};
use civ3_base::text::cstr;
use civ3_engine::files::search_path_set_folder;
use civ3_engine::snippets::{text_param_int, text_param_string};
use civ3_game::audio_policy::map_music_next_track;
use civ3_game::dates::date_append_text;
use civ3_game::interface::{FileWindowEnd, Interface, Popup as RulesPopup, PopupKind, Screen};
use civ3_game::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use civ3_game::player::Player;
use civ3_game::prefs;
use civ3_game::save::load;
use civ3_game::save::save::load_game;
use civ3_game::scenario::Scenario;

use crate::engine::file_dialog::FileDialog;
use crate::engine::window::message_pump::flush_paint_messages;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_loadgame = b"LOADGAME");
}

const none: u32 = 0xffff_ffff;
const path_size: usize = 0x100;

// Labels: the windows' captions, the default name's "of the" and the
// filter's "Save Files", and the LOADGAME popup's "Date".
const save_game_label: u32 = 0x2fc;
const of_the_label: u32 = 0x398;
const save_files_label: u32 = 0x3e0;
const load_game_label: u32 = 0x474;
const date_label: u32 = 0x310;

/// What the load gives where the player cancels: 1, as for a file that
/// cannot be opened.
const cancelled: i32 = 1;
// The message log's steps of the load.
const load_steps: u32 = 0x31;
const rules_steps: u32 = 0xd;
const view_steps: u32 = 4;

/// A label, checked in the text buffer as every reader of one checks it.
fn label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.map(<[u8]>::to_vec)
		.unwrap_or_default()
}

/// The save files' extension, "SAV".
fn extension(cx: &UiCx<'_>) -> Vec<u8> {
	cstr::view(cx.gs.save_extension.get()).to_vec()
}

/// Whether the Windows file box shows instead of the file window:
/// conquests.ini's WindowsFileBox, which is written back as it was read. A
/// host without file dialogs (iOS) would cancel every one, leaving no way
/// to save or load, so it shows the file window whatever WindowsFileBox
/// says.
fn windows_file_box(cx: &mut UiCx<'_>) -> bool {
	let windows = prefs::read_int(&mut cx.rules(), str_windows_file_box.get(), 0, 0);
	prefs::write_int(
		&mut cx.rules(),
		str_windows_file_box.get(),
		windows as u32,
		0,
	);
	windows != 0 && civ3_window::dialog::has_file_box()
}

/// The game's popup's text set to the script's `key`, not to be shown in a
/// network game's AI turn there.
fn popup_text(cx: &mut UiCx<'_>, popup: &mut RulesPopup, key: &[u8]) {
	let flags = if is_multiplayer(cx.gs) {
		RulesPopup::not_now
	} else {
		0
	};
	popup.text(&mut cx.rules(), key, none as i32, None, flags);
}

/// Whether the game's file window can show: over the main screen, in a
/// game.
fn window_can_show(cx: &UiCx<'_>) -> bool {
	cx.ui.shown(Screen::main) && cx.ui.in_game(cx.gs)
}

fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui.screen_player()
}

/// The temporary string with `text` appended.
fn temp_append(cx: &mut UiCx<'_>, text: &[u8]) {
	let mut s = cx.es.temp_str.view().to_vec();
	s.extend_from_slice(cstr::view(text));
	cx.es.temp_str.assign(&s);
}

/// lstrcpynA's copy: at most `n` - 1 bytes and a NUL.
fn put_at_most(to: &mut FixedString<path_size>, from: &[u8], n: usize) {
	let from = cstr::view(from);
	to.assign(&from[..from.len().min(n - 1)]);
}

/// (0x00592380) The Save dialog's file: the game's file window, where the
/// main screen shows in a game and conquests.ini has no WindowsFileBox, or
/// else the Windows file box, starting at saves\<leader> of the
/// <civilization>, <date>.SAV. 0 with the file's path in `out`, or 1 where
/// the player cancels. The second argument, the buffer's size, nothing
/// reads.
pub fn save_file_dialog(cx: &mut UiCx<'_>, out: &mut [u8], unread: u32) -> i32 {
	let _ = unread;
	let mut dialog = FileDialog::new();
	cx.ui.file_window_open(cx.gs, cx.es);
	if window_can_show(cx) {
		cx.ui.file_window_create(cx.gs, cx.es, save_game_label);
	}
	// The name it starts with: saves\<leader> of the <civilization>,
	// <date>.SAV.
	cx.es.temp_str.assign(b"saves\\");
	let player = screen_player(cx);
	let leader = Player::leader_name(&mut cx.rules(), player);
	temp_append(cx, &leader);
	temp_append(cx, b" ");
	let of_the = label(cx, of_the_label);
	temp_append(cx, &of_the);
	temp_append(cx, b" ");
	let noun = Player::civ_noun(&mut cx.rules(), player);
	temp_append(cx, &noun);
	temp_append(cx, b", ");
	date_append_text(&mut cx.rules());
	temp_append(cx, b".");
	let ext = extension(cx);
	temp_append(cx, &ext);
	let temp = cx.es.temp_str.view().to_vec();
	dialog.set_title(Some(&temp));
	cx.ui.file_window_set_file(cx.gs, cx.es, &temp);
	dialog.set_extension(Some(&ext));
	let mut scratch = b"*.".to_vec();
	scratch.extend_from_slice(&ext);
	let files = label(cx, save_files_label);
	dialog.add_filter(Some(&scratch), Some(&files));
	let mut scratch = b".".to_vec();
	scratch.extend_from_slice(&ext);
	cx.ui.file_window_add_extension(cx.gs, cx.es, &scratch);
	let windows = windows_file_box(cx);
	let chosen = if window_can_show(cx) && !windows {
		cx.ui.file_window_choose(cx.gs, cx.es, true)
	} else {
		dialog.save(false, 1)
	};
	flush_paint_messages(cx);
	if let Some(chosen) = &chosen {
		cstr::copy(out, cstr::view(chosen));
	}
	cx.ui.file_window_close(cx.gs, cx.es, FileWindowEnd::saved);
	if chosen.is_some() { 0 } else { 1 }
}

/// The load's result's popup's key: "LOAD" and the result's word.
fn failure_key(r: i32) -> &'static [u8] {
	match r {
		load::cannot_open => b"LOADNONE",
		load::bad_magic => b"LOADNOT",
		load::refused => b"LOADOLD",
		load::bad_records => b"LOADERROR",
		// The original has "LOADSECURITY" for a 5, which load_game never
		// gives.
		_ => b"LOAD",
	}
}

/// The saved game's maps' views set up anew after a load in a game, each a
/// step of the progress; outside a game, their steps at once.
fn views_steps(cx: &mut UiCx<'_>) {
	if cx.ui.in_game(cx.gs) {
		cx.ui.lay_out_loaded_views(cx.gs, cx.es);
	} else {
		cx.ui.progress(cx.gs, cx.es, view_steps, b"");
	}
}

/// The LOADGAME popup's parameters: "Date <date>" (4), the game's
/// difficulty (0) and the screen player's leader's title (1), name (2) and
/// civilization (3).
fn loaded_texts(cx: &mut UiCx<'_>) {
	let date = label(cx, date_label);
	cx.es.temp_str.assign(&date);
	temp_append(cx, b" ");
	date_append_text(&mut cx.rules());
	let temp = cx.es.temp_str.view().to_vec();
	text_param_string(cx.es, 4, &temp, none as i32, none as i32);
	let difficulty = cx.gs.game.difficulty;
	let name = civ3_game::state::scenario::difficulty(cx.gs, difficulty)
		.name
		.view()
		.to_vec();
	text_param_string(cx.es, 0, &name, none as i32, none as i32);
	let player = screen_player(cx);
	let title = Player::leader_title(&mut cx.rules(), player);
	text_param_string(cx.es, 1, &title, -1, -1);
	let leader = Player::leader_name(&mut cx.rules(), player);
	text_param_string(cx.es, 2, &leader, -1, -1);
	let noun = Player::civ_noun(&mut cx.rules(), player);
	text_param_string(cx.es, 3, &noun, -1, -1);
}

/// The Load command (load_game_dialog): a saved game chosen in the file
/// window (or the Windows file box), or the path given in a network game,
/// loaded, its result told in a popup: load_game's result, or 1 where the
/// player cancels.
pub fn load_game_dialog(cx: &mut UiCx<'_>, mut path: Option<&mut [u8]>) -> i32 {
	let mut dialog = FileDialog::new();
	let mut chosen = FixedString::<path_size>::new();
	cx.ui.file_window_open(cx.gs, cx.es);
	let mut popup = RulesPopup::new(&mut cx.rules(), PopupKind::shared);
	let given = path
		.as_deref()
		.is_some_and(|p| p.first().is_some_and(|&b| b != 0));
	// The saved game's search folder as it was, which the dialog takes. A
	// network game's path given compares with what the original's frame
	// holds there, unset; but the comparison's result is cleared after the
	// load, as is_multiplayer, which chose that path, still holds.
	let mut folder_before = Vec::new();
	if !is_multiplayer(cx.gs) || (is_multiplayer_host(cx.gs) && !given) {
		cx.ui.file_window_create(cx.gs, cx.es, load_game_label);
		let ext = extension(cx);
		let mut fallback = b"saves\\*.".to_vec();
		fallback.extend_from_slice(&ext);
		let mut filter = b"*.".to_vec();
		filter.extend_from_slice(&ext);
		let latest = prefs::read_string(&mut cx.rules(), str_latest_save.get(), &fallback, 0);
		put_at_most(&mut chosen, &latest, path_size);
		if chosen.is_empty() {
			chosen.assign(&fallback);
		}
		let title = chosen.view().to_vec();
		dialog.set_title(Some(&title));
		dialog.set_extension(Some(&ext));
		let files = label(cx, save_files_label);
		dialog.add_filter(Some(&filter), Some(&files));
		let mut dot = b".".to_vec();
		dot.extend_from_slice(&ext);
		cx.ui.file_window_set_file(cx.gs, cx.es, &title);
		cx.ui.file_window_add_extension(cx.gs, cx.es, &dot);
		let file = if windows_file_box(cx) {
			dialog.open(false, 1)
		} else {
			let file = cx.ui.file_window_choose(cx.gs, cx.es, false);
			cx.ui.file_window_reset(cx.gs, cx.es);
			file
		};
		flush_paint_messages(cx);
		let Some(file) = file else {
			cx.ui
				.file_window_close(cx.gs, cx.es, FileWindowEnd::cancelled);
			popup.release(&mut cx.rules());
			return cancelled;
		};
		let name = cstr::view(&file).to_vec();
		chosen.assign(&name);
		// "Latest Save": the path without its extension, unless an
		// autosave's.
		let latest = &name[..name.iter().position(|&b| b == b'.').unwrap_or(name.len())];
		if !latest.windows(5).any(|w| w == b"auto\\") {
			prefs::write_string(cx.gs, str_latest_save.get(), latest);
		}
		folder_before = cx.gs.saved_search_folder.view().to_vec();
		if is_multiplayer(cx.gs) && cx.gs.mp_object.running == 0 {
			cx.ui.net.mp_setup.load_path.assign(&name);
			cx.ui.send_session_setup(cx.gs, cx.es);
			if let Some(path) = path.as_deref_mut() {
				cstr::copy(path, &name);
			}
		}
	}
	// A network game's path is the one given; the host's its choice, which
	// the players are given.
	if is_multiplayer(cx.gs) && (!is_multiplayer_host(cx.gs) || given) {
		let given_path = path
			.as_deref()
			.map(|p| cstr::view(p).to_vec())
			.unwrap_or_default();
		chosen.assign(&given_path);
	}
	if is_multiplayer(cx.gs) && is_multiplayer_host(cx.gs) {
		let text = chosen.view().to_vec();
		if let Some(path) = path.as_deref_mut() {
			cstr::copy(path, &text);
		}
		cx.ui.net.mp_setup.load_path.assign(&text);
	}
	cx.ui.progress_begin(cx.gs, cx.es, load_steps);
	let file = chosen.view().to_vec();
	let r = load_game(&mut cx.rules(), &file);
	// Whether the saved game's files are searched for elsewhere than
	// before, as strcmp's sign.
	cx.gs.start_pending = match cx.gs.saved_search_folder.view().cmp(&folder_before[..]) {
		std::cmp::Ordering::Less => -1,
		std::cmp::Ordering::Greater => 1,
		std::cmp::Ordering::Equal => 0,
	};
	let folder = cx.gs.saved_search_folder.view().to_vec();
	search_path_set_folder(cx.es, Some(&folder));
	if is_multiplayer(cx.gs) {
		cx.gs.start_pending = 0;
		cx.gs.saved_search_folder.data_mut()[0] = 0;
	}
	if r != load::loaded {
		Scenario::clear_loaded(&mut cx.gs.scenario);
		text_param_string(cx.es, 0, &file, none as i32, none as i32);
		text_param_int(cx.es, 0, r);
		cx.es.temp_str.assign(failure_key(r));
		cx.ui.end_busy(cx.gs, cx.es);
		let key = cx.es.temp_str.view().to_vec();
		popup_text(cx, &mut popup, &key);
		popup.show(&mut cx.rules());
	} else {
		// The original first reloads the default rules for a save of a
		// format before 0x0d, unless the game is a scenario's; no load
		// leaves such a format, as load_game refuses the formats before
		// 0x0e before it sets save_major.
		cx.ui.progress(cx.gs, cx.es, rules_steps, b"");
		views_steps(cx);
		loaded_texts(cx);
		if !is_multiplayer(cx.gs) {
			popup_text(cx, &mut popup, source_literals::str_loadgame.get());
			cx.ui.end_busy(cx.gs, cx.es);
			flush_paint_messages(cx);
			popup.show(&mut cx.rules());
		} else {
			cx.ui.end_busy(cx.gs, cx.es);
			flush_paint_messages(cx);
		}
		map_music_next_track(&mut cx.rules());
	}
	flush_paint_messages(cx);
	cx.ui.file_window_close(cx.gs, cx.es, FileWindowEnd::loaded);
	popup.release(&mut cx.rules());
	r
}

/// The scenario's loaded flag cleared, of a load that failed.
pub trait ScenarioLoaded {
	fn clear_loaded(scenario: &mut Scenario);
}

impl ScenarioLoaded for Scenario {
	fn clear_loaded(scenario: &mut Scenario) {
		scenario.loaded = 0;
	}
}

/// A save's magic word copied: its length and 2.
pub fn save_read_magic(to: &mut [u8], from: &[u8]) -> i32 {
	let s = cstr::view(from);
	cstr::copy(to, s);
	s.len() as i32 + 2
}
