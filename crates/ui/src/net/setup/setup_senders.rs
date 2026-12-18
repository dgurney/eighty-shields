//! The setup's senders and the players' joining, leaving and chat
//! (`net::session`): each message made in the frame (`net::setup_messages`)
//! and sent to the machines of the records.

use civ3_base::literals::source::{
	STR_NONE, STR_SPACE, VERSION_LETTER, VERSION_MAJOR, VERSION_MINOR,
};
use civ3_base::text::cstr;
use civ3_engine::regions::WindowId;
use civ3_game::labels;
use civ3_game::net::message::{GUARANTEED, MessageKind, TO_ALL, TO_HOST};
use civ3_game::net::mp_player::{self, PlayerData};
use civ3_game::net::multiplayer::is_multiplayer_host;

use crate::list_box::{ListBox, ListBoxBase};
use crate::mp_setup_screen::{NetSetupComboBox, NetSetupWindow};
use crate::net::layer_state::message_send;
use crate::net::messages::Message;
use crate::net::mp_setup;
use crate::net::senders::make_message;
use crate::net::setup::setup_records::local_slot;
use crate::net::setup_messages::{
	SetupChatMessage, SetupGameMessage, SetupLeaveMessage, SetupPlayerMessage, SetupRecordsMessage,
};
use crate::picker::ComboBox;
use crate::state::UiCx;
use crate::text_field::EditBox;

const STR_CHAT_PROMPT: &[u8] = b":>  ";

fn session<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a NetSetupWindow {
	cx.ui.windows.part::<NetSetupWindow>(id)
}

fn session_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut NetSetupWindow {
	cx.ui.windows.part_mut::<NetSetupWindow>(id)
}

/// A label's text, as StringPool::check_ptr gives it.
fn label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// A message of the setup, which begins with its head, sent to `to`.
fn send_to<M: Message>(cx: &mut UiCx<'_>, to: i32, message: &mut M) {
	let body = message.body();
	message_send(cx, to, message.head(), &body, GUARANTEED);
}

/// A log's line to every machine but this one that has its record (kind 4),
/// each made anew in the frame, the text copied to its NUL.
fn line_to_machines(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], colour: u32) {
	for k in 1..=mp_player::MACHINES {
		if cx.ui.net.record(k).id == 0 || session(cx, id).joined[k as usize] == 0 {
			continue;
		}
		let mut message = SetupChatMessage::default();
		make_message(cx, &mut message);
		// The text and its NUL: what runs past the field's 0x104 bytes lands
		// on colour, set next, and then past the message on the frame.
		let capacity = message.text.chars.len();
		if text.len() < capacity {
			message.text.assign(text);
		} else {
			message.text.assign_n(text, capacity);
		}
		message.colour = colour;
		send_to(cx, k as i32, &mut message);
	}
}

/// "<name> <label>", as the screen's text holds it.
fn name_line(cx: &mut UiCx<'_>, id: WindowId, record: u32, offset: u32) -> Vec<u8> {
	let name = cx.ui.net.record(record).name;
	let label = label(cx, offset);
	let text = &mut session_mut(cx, id).text;
	text.chars[0] = 0;
	text.append(name.view());
	text.append(STR_SPACE.get());
	text.append(&label);
	text.view().to_vec()
}

impl NetSetupWindow {
	/// (0x0048fa60, mp_send_game_setup) On the host, the setup with this
	/// version to every machine, once for each record that has a machine.
	/// The argument is not read.
	pub fn send_game_setup(cx: &mut UiCx<'_>) {
		if !is_multiplayer_host(cx.gs) {
			return;
		}
		let mut message = SetupGameMessage::default();
		make_message(cx, &mut message);
		let setup = &mut cx.ui.net.mp_setup;
		setup.version_major = *VERSION_MAJOR.get();
		setup.version_minor = VERSION_MINOR;
		setup.version_letter = *VERSION_LETTER.get();
		crate::mp::mp_lobby::mp_session_describe(cx);
		message.setup = cx.ui.net.mp_setup.clone();
		// To every machine, once for each record that has a machine.
		for k in 1..=mp_player::MACHINES {
			if cx.ui.net.record(k).id != 0 {
				send_to(cx, TO_ALL, &mut message);
			}
		}
	}

	/// (0x0048fb30, mp_send_player) The record of `slot` to every machine, by
	/// this machine where it is its own or on the host, where the record has
	/// an id or a kind other than remote. The second argument is not read.
	pub fn send_player(cx: &mut UiCx<'_>, slot: i32) {
		let mut message = SetupPlayerMessage::default();
		make_message(cx, &mut message);
		if local_slot(cx) != slot && !is_multiplayer_host(cx.gs) {
			return;
		}
		// The session's lock is left out: no other thread shares the game's
		// state.
		let Some(record) = u32::try_from(slot).ok().filter(|&k| k < mp_player::COUNT) else {
			return;
		};
		let player_record = cx.ui.net.record(record);
		// A machine's record yet to come leaves the lock held, as the
		// original's return past its leave does (0x0048fc01).
		if player_record.id == 0 && player_record.kind == mp_player::REMOTE {
			return;
		}
		message.record = player_record.clone();
		message.record.slot = slot;
		for k in 1..=mp_player::MACHINES {
			if cx.ui.net.record(k).id != 0 {
				send_to(cx, k as i32, &mut message);
			}
		}
	}

	/// (0x0048f7d0, mp_send_records) `mode` 2 marks the records due; 1 sends
	/// them only where they were; otherwise, and then, the host's setup and
	/// every record to every machine, and on the host the files owed to
	/// those that joined (the rules for a new map, the scenario for a
	/// scenario's).
	pub fn update_all(cx: &mut UiCx<'_>, id: WindowId, mode: i32) {
		if mode == 2 {
			cx.ui.net.mp_records_pending = 1;
			return;
		}
		if mode == 1 {
			if cx.ui.net.mp_records_pending == 0 {
				return;
			}
			cx.ui.net.mp_records_pending = 0;
		}
		NetSetupWindow::send_game_setup(cx);
		for k in 1..=mp_player::MACHINES {
			if cx.ui.net.record(k).id == 0 {
				continue;
			}
			// The message's records are constructed with it, then every
			// record copied over them; the original constructs them just
			// before the copy and ends them after the send, with an empty
			// destructor.
			let mut message = SetupRecordsMessage::default();
			make_message(cx, &mut message);
			message.records = std::array::from_fn(|r| cx.ui.net.record(r as u32).clone());
			send_to(cx, k as i32, &mut message);
			if session(cx, id).owes_files[k as usize] == 0 || !is_multiplayer_host(cx.gs) {
				continue;
			}
			if cx.ui.net.record(k).id != cx.ui.net.mp_local_id {
				let kind = cx.ui.net.mp_setup.game_kind;
				if kind == mp_setup::NEW_MAP {
					crate::net::transfers::send_rules_file(cx, k as i32);
				} else if kind == mp_setup::SCENARIO || kind == mp_setup::TOURNAMENT {
					if session(cx, id).joined[k as usize] == 0 {
						session_mut(cx, id).owes_scenario[k as usize] = 1;
					} else {
						NetSetupWindow::send_scenario_file(cx, id, k as i32);
					}
				}
			}
			session_mut(cx, id).owes_files[k as usize] = 0;
		}
	}

	/// (0x004917c0, mp_session_add_player) On the host, a machine's joining as
	/// `name` with DirectPlay id `player`: the first free slot from 2 (1 for
	/// the host's own id) made its record, "<name> has joined the game." in
	/// the log and to the other machines, and the records due; where no slot
	/// is free or the countdown runs, the machine told the session is full
	/// by the layer (0x0049b290) instead.
	pub fn add_player(cx: &mut UiCx<'_>, id: WindowId, name: &[u8], player: u32) {
		if !is_multiplayer_host(cx.gs) {
			return;
		}
		// The first slot from 2 that no machine holds and nobody plays, or 9.
		let mut slot = 2;
		while slot <= mp_player::MACHINES {
			let record = cx.ui.net.record(slot);
			if record.kind == mp_player::OPEN && record.id == 0 {
				break;
			}
			slot += 1;
		}
		if cx.ui.net.mp_local_id == player {
			slot = 1;
		}
		if slot > mp_player::MACHINES || session(cx, id).counting_down != 0 {
			// The session full: a head alone of kind 8, from slot 1, to the
			// machine itself through the layer, past mp_message_send. The
			// original makes it of kind 0 and writes the kind after.
			let mut head = civ3_game::net::message::MessageHead::default();
			crate::net::message::make(cx, &mut head, MessageKind::SetupFull, 0, 0, TO_ALL);
			head.kind = MessageKind::SetupFull as u32;
			head.from = 1;
			head.to = TO_HOST;
			head.send_flags = 0;
			head.peer_id = player;
			crate::net::layer::send(cx, &mut head, &[]);
			return;
		}
		let civilizations = cx.gs.scenario.civilization_count;
		let r: &mut PlayerData = cx.ui.net.record_mut(slot);
		r.slot = slot as i32;
		r.player = slot as i32;
		r.civ = civilizations;
		r.reserved = PlayerData::DEFAULT_RESERVED;
		r.unused_text.assign(STR_NONE);
		r.ready = 0;
		r.kind = mp_player::REMOTE;
		// strcpy: a name of 0x104 bytes, the most the layer carries (the
		// layer's text), puts its NUL on formal_name's first byte.
		let joined = cstr::view(name);
		let capacity = r.name.chars.len();
		if joined.len() < capacity {
			r.name.assign(joined);
		} else {
			r.name.assign_n(joined, capacity);
			r.formal_name.chars[0] = 0;
		}
		r.id = player;
		session_mut(cx, id).owes_files[slot as usize] = 1;
		let line = name_line(cx, id, slot, labels::HAS_JOINED);
		if slot == 1 {
			NetSetupWindow::add_chat(cx, id, &line, NetSetupWindow::LOG_BLACK);
		} else {
			line_to_machines(cx, id, &line, NetSetupWindow::LOG_BLACK);
		}
		session_mut(cx, id).joined_at[slot as usize] = civ3_core::timer::milliseconds() as i32;
		if slot as i32 == local_slot(cx) {
			let own = local_slot(cx);
			if own > 0 {
				let marker = &mut session_mut(cx, id).own_row;
				marker.left = 0x3c9;
				marker.top = 0x23 * own + 0x56;
				marker.right = 0x3e1;
				marker.bottom = 0x23 * own + 0x56 + 0x17;
			}
		}
		let session_data = session_mut(cx, id);
		if session_data.from_save != 0 {
			session_data.owes_save_query[slot as usize] = 1;
		}
		if session_data.sends_scenario != 0 {
			session_data.owes_scenario[slot as usize] = 1;
		}
		cx.ui.net.mp_setup.machine_count += 1;
		let session_data = session_mut(cx, id);
		session_data.owes_record = [1; mp_player::RECORDS as usize];
		session_data.hosting = 1;
	}

	/// (0x00491be0, mp_session_player_left) A machine of id `player` gone:
	/// "<name> has left the game." in the log or to the other machines, and
	/// its slot to every machine (kind 5).
	pub fn player_left(cx: &mut UiCx<'_>, id: WindowId, player: u32) {
		let mut slot = 0;
		for k in 1..=mp_player::MACHINES {
			if cx.ui.net.record(k).id == player {
				slot = k as i32;
				break;
			}
		}
		if slot <= 0 {
			return;
		}
		let line = name_line(cx, id, slot as u32, labels::HAS_LEFT);
		if slot == 1 {
			NetSetupWindow::add_chat(cx, id, &line, NetSetupWindow::LOG_BLACK);
		} else {
			line_to_machines(cx, id, &line, NetSetupWindow::LOG_BLACK);
		}
		let mut message = SetupLeaveMessage::default();
		make_message(cx, &mut message);
		message.slot = slot;
		send_to(cx, TO_ALL, &mut message);
	}

	/// (0x00492c10, mp_session_send_chat) The chat's field, where it is not
	/// empty, sent as "<name>:> <text>" to every machine with its record,
	/// and the field emptied.
	pub fn send_dialog(cx: &mut UiCx<'_>, id: WindowId) {
		let field = session(cx, id).chat_field.id;
		let chat = cx
			.ui
			.windows
			.part::<EditBox>(field)
			.text
			.as_deref()
			.map(|text| cstr::view(text).to_vec())
			.unwrap_or_default();
		if chat.is_empty() {
			return;
		}
		// "<name>:> <text>", the text cut to make 0x103 characters at most.
		let local = local_slot(cx);
		let mut line = u32::try_from(local)
			.ok()
			.filter(|&k| k < mp_player::COUNT)
			.map(|k| cx.ui.net.record(k).name.view().to_vec())
			.unwrap_or_default();
		line.extend_from_slice(STR_CHAT_PROMPT);
		let room = 0x103usize.wrapping_sub(line.len());
		line.extend_from_slice(&chat[..room.min(chat.len())]);
		let mut none = STR_NONE.to_vec();
		EditBox::set_text(cx, field, Some(&mut none));
		// The chat's colour, RGB555's (the original asks `JGLSys::screen_mask` for
		// each, which answers 0).
		line_to_machines(cx, id, &line, 0x8000_7fd9);
	}

	/// (0x0048aaf0, mp_session_make_speed_picker) On the host, the picker of
	/// the game's speed offers Slow, Normal, and Fast. Only turnless play
	/// excludes None. The current setup supplies the initial selection.
	pub fn initialize_speed_combo_box(cx: &mut UiCx<'_>, id: WindowId) {
		if !is_multiplayer_host(cx.gs) {
			return;
		}
		let session_data = session(cx, id).speed_picker();
		// The drop list's choices emptied.
		let list = cx.ui.windows.pickers[session_data].picker.list_box.id;
		let base = cx.ui.windows.part_mut::<ListBoxBase>(list);
		base.rows.clear_names(cx.es);
		base.selected = 0;
		let list_box = cx.ui.windows.part_mut::<ListBox>(list);
		list_box.top = 0;
		list_box.lines = 0;
		let mut choice = 0;
		let mut l = labels::SPEED_SLOW;
		while l < labels::SPEED_END {
			let text = label(cx, l);
			session_mut(cx, id).text.assign(&text);
			let text = session(cx, id).text.view().to_vec();
			ComboBox::add_item(cx, session_data, Some(&text), choice);
			l += 4;
			choice += 1;
		}
		if cx.ui.net.mp_setup.game_type != mp_setup::TURNLESS {
			let text = label(cx, labels::NONE);
			session_mut(cx, id).text.assign(&text);
			let text = session(cx, id).text.view().to_vec();
			ComboBox::add_item(cx, session_data, Some(&text), choice);
		}
		ComboBox::init(cx, session_data, 0x2c, 0x104, 0x111, 0x96, Some(id), 0);
		let font = crate::controls::ui_styles::font_get(cx, 0xe, 0);
		let field = cx.ui.windows.pickers[session_data].picker.top_bar.id;
		crate::advisor_text::set_font(cx, crate::engine::form::SurfaceAt::Form(field), font);
		// The dword after the picker, of the screen's slot of it.
		NetSetupComboBox::set_id(&mut cx.ui.windows, session_data, 2);
		let timer = cx.ui.net.mp_setup.turn_timer;
		ComboBox::set_selected_id(cx, session_data, timer);
		ComboBox::show(cx, session_data);
	}
}
