//! The files a network game transfers (`net::session`): the host's saved
//! game, rules and scenario, each compressed into a temporary file of the
//! game's folder and sent whole as one message (`net::setup_messages`),
//! and each machine's writing of what it receives to a file of its own and
//! its load of it; and the scenario's writes and loads of a temporary copy
//! around them.
//!
//! The files go through the C runtime's streams and the compressor of the
//! saved games (`civ3_game::save::save::TempFile`), which open them on the
//! platform's file system by the game's paths.

use civ3_base::FixedString;
use civ3_base::crt::streams::{CrtFile, fclose, file_length, fopen, fread, fwrite};
use civ3_base::literals::Text;
use civ3_base::literals::source::{
	STR_CIV3F_BIX, STR_COLON_SPACE, STR_CONQUESTS_BIQ, STR_RB, STR_WB,
};
use civ3_engine::regions::WindowId;
use civ3_game::game::Game;
use civ3_game::labels;
use civ3_game::net::message::{GUARANTEED, HEAD_SIZE, MessageHead, MessageKind, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::save::TempFile;
use civ3_game::scenario::Scenario;

use crate::mp_setup_screen::NetSetupWindow;
use crate::net::image_strings::{
	STR_MP_RULES_TEMP_NAME_TEXT, STR_MP_SAVE_TEMP_NAME_TEXT, STR_MP_SCENARIO_TMP,
};
use crate::net::layer_state::message_send;
use crate::net::message::make;
use crate::net::setup::setup_records::{at_slot, local_slot};
use crate::net::setup_messages::{RulesFileMessage, ScenarioFileMessage};
use crate::state::UiCx;

const STR_MP_SAVE_TMP: &[u8] = b"MPSave.tmp";

// The temporary files' names: the pointers to them that the originals read
// at each use, which no code writes.
const MP_RULES_TEMP_NAME: Text = STR_MP_RULES_TEMP_NAME_TEXT;
const MP_SAVE_TEMP_NAME: Text = STR_MP_SAVE_TEMP_NAME_TEXT;
const MP_SCENARIO_TEMP_NAME: Text = STR_MP_SCENARIO_TMP;

fn save_temp() -> &'static [u8] {
	MP_SAVE_TEMP_NAME.get()
}
fn rules_temp() -> &'static [u8] {
	MP_RULES_TEMP_NAME.get()
}
fn scenario_temp() -> &'static [u8] {
	MP_SCENARIO_TEMP_NAME.get()
}

fn session_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut NetSetupWindow {
	cx.ui.windows.part_mut::<NetSetupWindow>(id)
}

/// The file at `name` compressed from `path` (decompressed first, as a
/// saved game is) through a temporary file, and opened for reading.
fn compress_to(temp: &mut TempFile, path: &[u8], name: &[u8]) -> Option<CrtFile> {
	let _ = civ3_io::file::remove(civ3_base::text::until_nul(name));
	let file = temp.decompress_file(path, Some(name)).to_vec();
	temp.compress_file(&file, Some(name));
	fopen(name, STR_RB.get())
}

/// `data` written to the file `name`, which is opened anew; whether it could
/// be.
fn write_file(name: &[u8], data: &[u8]) -> bool {
	let Some(mut stream) = fopen(name, STR_WB) else {
		return false;
	};
	fwrite(data, 1, data.len() as u32, &mut stream);
	fclose(stream);
	true
}

/// A file's bytes that its message carries: `size` of them from `data_at`,
/// as far as the message holds them; another machine's message whose size
/// runs past its bytes gives those it has, where the original reads on past
/// its block.
pub(crate) fn file_bytes(message: &[u8], data_at: u32, size: u32) -> &[u8] {
	let start = (data_at as usize).min(message.len());
	let end = start.saturating_add(size as usize).min(message.len());
	&message[start..end]
}

/// A label's text, as StringPool::check_ptr gives it.
fn label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// The log's line of a label in the session's black (the originals' ask of
/// `JGLSys::screen_mask` before it answers 0: every surface is RGB555).
fn log_label(cx: &mut UiCx<'_>, id: WindowId, offset: u32) {
	let text = label(cx, offset);
	let session = session_mut(cx, id);
	session.text.chars[0] = 0;
	session.text.append(&text);
	let line = session.text.view().to_vec();
	NetSetupWindow::add_chat(cx, id, &line, NetSetupWindow::LOG_BLACK);
}

/// The scenario loaded from `path` with the mask the originals give a
/// network game's loads, which stays in the caller's frame.
fn load_scenario(cx: &mut UiCx<'_>, path: &[u8], folder: Option<&[u8]>, mask: [u32; 5]) -> i32 {
	Scenario::load_custom(&mut cx.rules(), Some(path), folder, &mask, 0)
}

/// The file of `size` bytes read from `stream` into a buffer of its own;
/// bytes a short read leaves are zero.
fn read_all(stream: &mut CrtFile, size: u32) -> Vec<u8> {
	let mut data = vec![0u8; size as usize];
	fread(&mut data, 1, size, stream);
	data
}

impl NetSetupWindow {
	/// (0x00493300, mp_send_save_file) The saved game `path`, compressed into
	/// iskeuvha.tmp, to the machine of record `to`, and this machine ready.
	pub fn send_save_file(cx: &mut UiCx<'_>, id: WindowId, to: i32, path: &[u8]) {
		let mut temp = TempFile::new();
		if let Some(mut stream) = compress_to(&mut temp, path, save_temp()) {
			let size = file_length(&stream);
			// The head made in a block of its own, which then grows to the
			// message's size.
			let mut head = MessageHead::default();
			make(
				cx,
				&mut head,
				MessageKind::SetupSave,
				size.wrapping_add(HEAD_SIZE),
				0,
				TO_ALL,
			);
			let data = read_all(&mut stream, size);
			message_send(cx, to, &mut head, &data, GUARANTEED);
			fclose(stream);
		}
		let _ = civ3_io::file::remove(save_temp());
		let local = local_slot(cx);
		if let Some(ready) = at_slot(&mut session_mut(cx, id).ready, local) {
			*ready = 1;
		}
	}
}

/// (0x00493480, mp_send_rules_file) The rules (conquests.biq, or civ3F.bix
/// for the scenario's default rules of kind 2), compressed into
/// MPRules.tmp, to the machine of record `to`: a head of its size and kind
/// alone, whether they are the defaults, the file's size and its bytes, and
/// a zero byte more.
pub fn send_rules_file(cx: &mut UiCx<'_>, to: i32) {
	let mut temp = TempFile::new();
	// civ3F.bix for a scenario of the Fantasy rules, else conquests.biq.
	let rules = if cx.gs.scenario.rules_kind == 2 {
		STR_CIV3F_BIX
	} else {
		STR_CONQUESTS_BIQ
	};
	let Some(mut stream) = compress_to(&mut temp, rules, rules_temp()) else {
		return;
	};
	let size = file_length(&stream);
	// Header padding and the trailing extra byte cleared, so that no unset
	// byte goes out.
	let mut message = RulesFileMessage::default();
	message.defaults = i32::from(!Game::is_mod(cx.gs, 2));
	message.head.size = size.wrapping_add(RulesFileMessage::EXTRA);
	message.head.kind = MessageKind::RulesFile as u32;
	message.size = size;
	let mut body = Vec::with_capacity(size as usize + 9);
	body.extend_from_slice(&message.defaults.to_le_bytes());
	body.extend_from_slice(&message.size.to_le_bytes());
	body.extend_from_slice(&read_all(&mut stream, size));
	body.push(0);
	fclose(stream);
	message_send(cx, to, &mut message.head, &body, GUARANTEED);
}

impl NetSetupWindow {
	/// (0x004935b0, mp_send_scenario_file) The scenario's file, compressed
	/// into MPScenario.tmp, to the machine of record `to`, and this machine
	/// ready.
	pub fn send_scenario_file(cx: &mut UiCx<'_>, id: WindowId, to: i32) {
		let mut temp = TempFile::new();
		let file = cx.gs.scenario.file;
		if let Some(mut stream) = compress_to(&mut temp, file.view(), scenario_temp()) {
			let size = file_length(&stream);
			// Header padding and the trailing extra byte cleared, so that no
			// unset byte goes out.
			let mut message = ScenarioFileMessage::default();
			message.head.kind = MessageKind::ScenarioFile as u32;
			// lstrcpynA's copy (0x104).
			message.path.assign_capped(file.view(), 0x104);
			message.size = size;
			message.head.size = size.wrapping_add(ScenarioFileMessage::EXTRA);
			let mut body = Vec::with_capacity(size as usize + 0x109);
			body.extend_from_slice(&message.path.chars);
			body.extend_from_slice(&message.size.to_le_bytes());
			body.extend_from_slice(&read_all(&mut stream, size));
			body.push(0);
			fclose(stream);
			message_send(cx, to, &mut message.head, &body, GUARANTEED);
		}
		let local = local_slot(cx);
		if let Some(ready) = at_slot(&mut session_mut(cx, id).ready, local) {
			*ready = 1;
		}
		let _ = civ3_io::file::remove(scenario_temp());
	}

	/// (0x00493730, mp_receive_rules_file) The host's rules written to
	/// MPRules.tmp: for the scenario's own rules (`defaults` 0) loaded as the
	/// scenario, else, for a scenario of default rules, the defaults loaded;
	/// with the log's line of which. `data` is the file's bytes.
	pub fn receive_rules_file(cx: &mut UiCx<'_>, id: WindowId, data: &[u8], defaults: i32) {
		// The scenario's load's mask, where the original's frame has it.
		if !write_file(rules_temp(), data) {
			return;
		}
		if defaults == 0 {
			log_label(cx, id, labels::RECEIVING_CUSTOM_RULES);
			load_scenario(cx, rules_temp(), None, [!0, 0, 0, 0, 0]);
			session_mut(cx, id).custom_rules = 1;
			return;
		}
		if !Game::is_mod(cx.gs, 2) {
			return;
		}
		log_label(cx, id, labels::RECEIVING_DEFAULT_RULES);
		Scenario::load_default(&mut cx.rules(), false);
		session_mut(cx, id).custom_rules = 0;
	}

	/// (0x004938d0, mp_receive_scenario_file) The host's scenario written to
	/// MPScenario.tmp and loaded as `path` (with MPRules.tmp's rules where
	/// the host sent the scenario's own), and the log's line of it.
	pub fn receive_scenario_file(cx: &mut UiCx<'_>, id: WindowId, data: &[u8], path: &[u8]) {
		// The log's line, where the original's frame has it.
		let mut line = FixedString::<0x104>::new();
		let _ = civ3_io::file::remove(scenario_temp());
		if !write_file(scenario_temp(), data) {
			return;
		}
		if cx.ui.windows.part::<NetSetupWindow>(id).custom_rules != 0 {
			cx.gs.scenario.rules_file.assign_capped(rules_temp(), 0x104);
		}
		load_scenario(cx, scenario_temp(), Some(path), [!0; 5]);
		// "Scenario: <its file>", cut to the line: a file name of over about
		// 0xf8 characters runs the original's on over its frame.
		line.assign_truncated(&label(cx, labels::SCENARIO));
		line.append_truncated(STR_COLON_SPACE);
		line.append_truncated(cx.gs.scenario.file.view());
		NetSetupWindow::add_chat(cx, id, &line.view().to_vec(), 0);
		let session = session_mut(cx, id);
		session.sends_scenario = 1;
		session.from_save = 0;
	}

	/// (0x00493a30, mp_receive_save_file) The host's saved game written to
	/// MPSave.tmp and loaded, the default rules loaded again where neither
	/// the save nor the scenario before it had a setup of kind 2, on a
	/// machine that does not host; the game's preferences kept. A file that
	/// cannot be made is not written, where the original writes through its
	/// null stream.
	pub fn receive_save_file(cx: &mut UiCx<'_>, id: WindowId, data: &[u8]) {
		let had_no_setup = !Game::is_mod(cx.gs, 2);
		let preferences = cx.gs.game.preferences;
		let name = STR_MP_SAVE_TMP;
		let _ = civ3_io::file::remove(civ3_base::text::until_nul(name));
		write_file(name, data);
		NetSetupWindow::close_setup_pickers(cx, id);
		let mut path = name.to_vec();
		path.push(0);
		crate::game::save::save_dialogs::load_game_dialog(cx, Some(&mut path));
		session_mut(cx, id).redraw = 1;
		let has_no_setup = !Game::is_mod(cx.gs, 2);
		if had_no_setup && has_no_setup && !is_multiplayer_host(cx.gs) {
			Scenario::load_default(&mut cx.rules(), false);
		}
		cx.gs.game.preferences = preferences;
		let session = session_mut(cx, id);
		session.sends_scenario = 0;
		session.from_save = 1;
		let _ = civ3_io::file::remove(civ3_base::text::until_nul(name));
	}
}

/// `Scenario::hasValidTournamentChecksum` (0x0059aa50) accepts the
/// Adler-32 of any of the five tournament scenarios.
pub fn has_valid_tournament_checksum() -> bool {
	const CHUNK: u32 = 0x1000;
	// The five scenarios' Adler-32s.
	const KNOWN: [u32; 5] = [0x2e908e3a, 0x3c950bb0, 0xc2faa1a3, 0x974bfb87, 0x28ff4386];
	let mut sum = 1u32;
	let mut buffer = vec![0u8; CHUNK as usize];
	if let Some(mut stream) = fopen(STR_MP_SCENARIO_TMP.get(), STR_RB.get()) {
		loop {
			let n = fread(&mut buffer, 1, CHUNK, &mut stream);
			if n == 0 {
				break;
			}
			let (mut a, mut b) = (sum & 0xffff, sum >> 16);
			for &byte in &buffer[..n as usize] {
				a = (u32::from(byte) + a) % 0xfff1;
				b = (b + a) % 0xfff1;
			}
			sum = b << 16 | a;
		}
		fclose(stream);
	}
	KNOWN.contains(&sum)
}

/// (0x0059b3b0, scenario_write_temp) The scenario written to `path`, or to
/// bic__out.tmp without one, its LEAD records left out unless it has its
/// own default rules that it loaded.
pub fn scenario_write_temp(cx: &mut UiCx<'_>, path: Option<&[u8]>) {
	// The writer's mask, where the original's frame has it: the LEAD records
	// left out (its first word clear) where the scenario loaded default
	// rules of its own kind.
	let scenario = &cx.gs.scenario;
	let own_rules = scenario.loaded != 0
		&& scenario.rules_kind != 0
		&& scenario.default_rules_kind == scenario.rules_kind;
	let mask = [if own_rules { 0 } else { !0 }, 0, !0, !0, !0];
	let to = match path {
		Some(path) if path.first().is_some_and(|&b| b != 0) => path.to_vec(),
		_ => cx.es.bic_out_tmp_name.get().to_vec(),
	};
	Scenario::write_file(cx.gs, &to, mask);
}

/// (0x0059b420, scenario_load_temp) The scenario loaded from `path`, or
/// from bic__in_.tmp without one.
pub fn scenario_load_temp(cx: &mut UiCx<'_>, path: Option<&[u8]>) {
	let mask = [!0, 0, !0, !0, !0];
	let from = match path {
		Some(path) if path.first().is_some_and(|&b| b != 0) => path.to_vec(),
		_ => cx.es.bic_in_tmp_name.get().to_vec(),
	};
	Scenario::load_custom(&mut cx.rules(), Some(&from), None, &mask, 0);
}
