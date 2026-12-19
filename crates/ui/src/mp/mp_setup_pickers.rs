//! The setup screen's pickers' own slots and what their choices set: a
//! leader's names, a scenario loaded, a loaded game's players, a slot's
//! leader, the settings taken, and the game mode's choice.

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::literals::source::{STR_COLON_SPACE, STR_NONE};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::labels;
use civ3_game::net::message::{GUARANTEED, MessageKind};
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::is_multiplayer_host;
use civ3_game::scenario::Scenario;

use crate::controls::window::window_redraw;
use crate::edit_group::EditGroupState;
use crate::engine::form::{GraphicWindow, Window};
use crate::mp::mp_setup_session::mp_session_player_limit;
use crate::mp::{human_leader, label, leader, local_slot, picker_field_font, seek_rows, session};
use crate::mp_setup_screen::{NetSetupComboBox, NetSetupWindow};
use crate::net::messages::Message;
use crate::net::mp_setup;
use crate::net::setup_messages::SaveQueryMessage;
use crate::picker::{ComboBox, ComboBoxRef};
use crate::popup::popup::popup_form;
use crate::popup::{BasePopup, Dialogs};
use crate::source_literals::{STR_CUSTOMGENDER, STR_CUSTOMNAMES, STR_MP_NO_LOAD_WHILE_LOADING};
use crate::state::UiCx;

const STR_MP_TOURNAMENT: &[u8] = b"Scenarios\\MPTournament.biq";

/// Its pickers closed: the settings', then each slot's players' and
/// civilizations'.
fn close_pickers(cx: &mut UiCx<'_>, screen: civ3_engine::regions::WindowId) {
	let (settings, civs, players) = {
		let session_data = session(cx, screen);
		(
			session_data.settings.map(|p| p.picker),
			session_data.civs.map(|p| p.picker),
			session_data.players.map(|p| p.picker),
		)
	};
	for picker in settings {
		ComboBox::hide_list_box(cx, picker);
	}
	for k in 0..8 {
		ComboBox::hide_list_box(cx, players[k]);
		ComboBox::hide_list_box(cx, civs[k]);
	}
}

/// The text field of a popup's choices added: its label, its text and its
/// limit.
fn add_field(
	cx: &mut UiCx<'_>,
	popup: civ3_engine::regions::WindowId,
	name: &[u8],
	text: &[u8],
	limit: u32,
) {
	let choices = BasePopup::choices(cx, popup);
	EditGroupState::add_edit(cx, choices, Some(name), Some(text), limit);
}

impl NetSetupWindow {
	/// The names of a record's leader (0x0048e6a0, "Customize Your Tribe"),
	/// asked until they are not empty and no other machine's player has
	/// the same name; then the machine's name in the session set to it. The
	/// names' texts are where the original's frame has them, which the
	/// popup's fields start from, the renamed name and the name as it was;
	/// a name of 0x102 or 0x103 bytes, which the layer carries, and "_1"
	/// run past the original's 0x104 bytes of its frame, so the renamed
	/// name has room for both.
	pub fn set_custom_leader_info(
		record_index: &mut UiCx<'_>,
		id: civ3_engine::regions::WindowId,
		player_slot: i32,
	) {
		let mut name_at = FixedString::<32>::new();
		let mut title_at = FixedString::<24>::new();
		let mut formal_at = FixedString::<40>::new();
		let mut noun_at = FixedString::<40>::new();
		let mut adjective_at = FixedString::<40>::new();
		let mut renamed_at = FixedString::<{ 0x104 + 2 }>::new();
		let mut old_at = FixedString::<0x104>::new();
		if session(record_index, id).from_save != 0 {
			return;
		}
		let r = player_slot as u32;
		let mut named = false;
		old_at.assign(record_index.ui.net.record(r).name.view());
		loop {
			let form = popup_form(record_index);
			let script = record_index.ui.script_path.view().to_vec();
			BasePopup::form_set_text(
				record_index,
				form,
				&script,
				STR_CUSTOMNAMES,
				-1,
				None,
				BasePopup::CANCEL | 0x4,
				None,
			);
			// The names shown: with a civilization chosen, this machine's
			// player's (the original tests the address of the record's own
			// field, never null, where it means the field's text, and takes
			// the local record's; the civilization's names are never
			// reached), else the record's own.
			let shown = if record_index.ui.net.record(r).civ
				< record_index.gs.scenario.civilization_count
			{
				record_index
					.ui
					.net
					.record(local_slot(record_index) as u32)
					.clone()
			} else {
				record_index.ui.net.record(r).clone()
			};
			adjective_at.assign(shown.adjective.view());
			formal_at.assign(shown.formal_name.view());
			name_at.assign(shown.name.view());
			noun_at.assign(shown.noun.view());
			title_at.assign(shown.title.view());
			let gender = shown.gender;
			for (offset, text, limit) in [
				(0x388, name_at.view(), 0x14),
				(0x38c, formal_at.view(), 0x14),
				(0x390, noun_at.view(), 0x14),
				(0x394, adjective_at.view(), 0xf),
				(0x3ec, title_at.view(), 0x17),
			] {
				let name = label(record_index, offset);
				add_field(record_index, form, &name, text, limit);
			}
			let shown = BasePopup::exec(record_index, form, 0, None);
			let result = session(record_index, id).result;
			if result == 3 || result == 2 {
				return;
			}
			// Cancelled: the name as it was, and a hotseat or e-mail game's
			// slot opened.
			if shown < 0 {
				let kind = record_index.ui.net.mp_setup.game_type;
				let record = record_index.ui.net.record_mut(r);
				if kind == 3 || kind == 4 {
					record.kind = mp_player::OPEN;
				}
				record.name.assign(old_at.view());
				return;
			}
			if record_index
				.ui
				.windows
				.part::<BasePopup>(form)
				.answer_button
				!= 0
			{
				// [guess] The script's reset button: the names cleared.
				let none = STR_NONE;
				let record = record_index.ui.net.record_mut(r);
				record.adjective.assign(none);
				record.formal_name.assign(none);
				record.name.assign(none);
				record.noun.assign(none);
				record.title.assign(none);
				record.gender = 0;
			} else {
				// The names the player changed taken, the leader's with its
				// spaces made underscores; a new leader's name asks for its
				// gender too.
				let mut renamed = false;
				if name_at.view() != record_index.es.entered_text[0].view() {
					let name = &mut record_index.es.entered_text[0];
					let mut i = 0;
					while name.data()[i] != 0 {
						if name.data()[i] == b' ' {
							name.data_mut()[i] = b'_';
						}
						i += 1;
					}
					let name = record_index.es.entered_text[0].view().to_vec();
					record_index.ui.net.record_mut(r).name.assign(&name);
					renamed = true;
				}
				let entered = |cx: &UiCx<'_>, k: usize| cx.es.entered_text[k].view().to_vec();
				let formal = entered(record_index, 1);
				if formal_at.view() != formal.as_slice() {
					record_index
						.ui
						.net
						.record_mut(r)
						.formal_name
						.assign(&formal);
				}
				let noun = entered(record_index, 2);
				if noun_at.view() != noun.as_slice() {
					record_index.ui.net.record_mut(r).noun.assign(&noun);
				}
				let adjective = entered(record_index, 3);
				if adjective_at.view() != adjective.as_slice() {
					record_index
						.ui
						.net
						.record_mut(r)
						.adjective
						.assign(&adjective);
				}
				let title = entered(record_index, 4);
				if title_at.view() != title.as_slice() {
					record_index.ui.net.record_mut(r).title.assign(&title);
				}
				if renamed {
					let name = record_index.ui.net.record(r).name.view().to_vec();
					civ3_engine::graphics::snippets::text_param_string(
						record_index.es,
						0,
						&name,
						-1,
						-1,
					);
					crate::dispatch::start_popup(
						record_index,
						form,
						&script,
						STR_CUSTOMGENDER,
						-1,
						None,
						0,
						None,
					);
					let choices = BasePopup::choices(record_index, form);
					let male = label(record_index, 0x41c);
					Dialogs::add_choice(record_index, choices, Some(&male), 0);
					let female = label(record_index, 0x420);
					Dialogs::add_choice(record_index, choices, Some(&female), 1);
					record_index.ui.windows.part_mut::<BasePopup>(form).preset = gender;
					let chosen = BasePopup::exec(record_index, form, 0, None);
					record_index.ui.net.record_mut(r).gender = chosen.max(0);
				}
			}
			// Asked again until the name is not empty and no other
			// machine's player has it: a name taken gets "_1" added, and
			// asks again.
			if record_index.ui.net.record(r).name.view() != STR_NONE {
				named = true;
			}
			if !named {
				continue;
			}
			for m in 1..=mp_player::MACHINES as i32 {
				let name = record_index.ui.net.record(r).name;
				if m != player_slot
					&& record_index.ui.net.record(m as u32).name.view() == name.view()
				{
					named = false;
					renamed_at.assign(name.view());
					renamed_at.append(b"_1");
					// The strcpy back into the record: a name past its 0x104
					// bytes puts the rest, its NUL included, at the start of
					// formal_name, which the record's message carries.
					let renamed = renamed_at.view();
					let record = record_index.ui.net.record_mut(r);
					if renamed.len() < 0x104 {
						record.name.assign(renamed);
					} else {
						record.name.assign_n(renamed, 0x104);
						let rest = &renamed[0x104..];
						record.formal_name.data_mut()[..rest.len()].copy_from_slice(rest);
						record.formal_name.data_mut()[rest.len()] = 0;
					}
				}
				if !named {
					break;
				}
			}
			if !named {
				continue;
			}
			let name = record_index.ui.net.record(r).name.view().to_vec();
			crate::net::layer::set_peer_info(record_index, &name);
			session(record_index, id).set_owes_record(player_slot as usize);
			return;
		}
	}

	/// The scenario at `path` loaded for the session (0x00493b40), with its
	/// five choices none (-1): where it loads, each other machine's record
	/// (2 to 8) of a person there gets the scenario's file, sent now where
	/// the machine has joined and marked to send where not, and the log
	/// says "Scenario: <the scenario's file>". Whether it loaded.
	pub fn load_scenario(
		cx: &mut UiCx<'_>,
		id: civ3_engine::regions::WindowId,
		path: &[u8],
	) -> bool {
		let choices = [u32::MAX; 5];
		let previous = cx.gs.scenario.civilization_count;
		let failed = Scenario::load_custom(&mut cx.rules(), Some(path), None, &choices, 1);
		if failed != 0 {
			return false;
		}
		NetSetupWindow::change_roster(cx, id, previous);
		NetSetupWindow::refresh_world_sizes(cx, id);
		for k in 2..=mp_player::MACHINES {
			if cx.ui.net.record(k).kind != mp_player::REMOTE {
				continue;
			}
			if session(cx, id).joined[k as usize] == 0 {
				session(cx, id).owes_scenario[k as usize] = 1;
			} else {
				NetSetupWindow::send_scenario_file(cx, id, k as i32);
			}
		}
		let label = label(cx, labels::SCENARIO);
		// Cut to the line, which a long label or file name runs the
		// original's on past.
		let mut line = FixedString::<260>::new();
		line.assign_truncated(&label);
		line.append_truncated(STR_COLON_SPACE);
		let file = cx.gs.scenario.file;
		line.append_truncated(file.view());
		NetSetupWindow::add_chat(cx, id, line.view(), 0);
		true
	}

	/// A loaded game's players taken (0x0048dd40): each slot's
	/// civilization its player's, and its kind a person's where a person
	/// plays it and no machine does, the AI's where none does, closed where
	/// the player is out of the game.
	pub fn take_loaded_players(cx: &mut UiCx<'_>, id: civ3_engine::regions::WindowId) {
		let kind = cx.ui.net.mp_setup.game_type;
		cx.gs.game.is_offline_mp = 1;
		let types = session(cx, id).settings[NetSetupComboBox::GAME_TYPE as usize].picker;
		ComboBox::set_selected_id(cx, types, kind);
		for k in 1..=8 {
			let (race, player_id) = {
				let leader = &cx.gs.players[k];
				(leader.race, leader.id)
			};
			let slot = session(cx, id).players[k - 1].picker;
			cx.ui.net.record_mut(k as u32).civ = race;
			let bit = 1u32 << (player_id as u32 & 31);
			if cx.gs.game.active_players & bit == 0 {
				ComboBox::hide(cx, slot);
			} else if cx.gs.game.human_players & bit != 0 {
				if cx.ui.net.record(k as u32).id == 0 {
					cx.ui.net.record_mut(k as u32).kind = mp_player::PERSON;
					ComboBox::set_selected_id(cx, slot, mp_player::PERSON);
				}
			} else {
				cx.ui.net.record_mut(k as u32).kind = mp_player::AI;
				ComboBox::set_selected_id(cx, slot, mp_player::AI);
			}
		}
	}

	/// A slot's leader of a scenario (0x00490280): the first of the
	/// scenario's human leaders and the first of its AI's that no other
	/// open slot plays, the AI's for the AI's slot; without the scenario's
	/// human leaders, random's civilization.
	pub fn take_leader(cx: &mut UiCx<'_>, id: civ3_engine::regions::WindowId, slot: i32) {
		let r = slot as u32;
		if !human_leader(cx) {
			let count = cx.gs.scenario.civilization_count;
			cx.ui.net.record_mut(r).civ = count;
			return;
		}
		let (mut human, mut ai) = (-1, -1);
		for d in 0..cx.gs.scenario.leader_count {
			if human >= 0 && ai >= 0 {
				break;
			}
			let is_human = leader(cx, d).human != 0;
			if (if is_human { human } else { ai }) >= 0 {
				continue;
			}
			let mut taken = false;
			for j in 0..8 {
				if taken {
					break;
				}
				let other_record = cx.ui.net.record(j as u32 + 1);
				if other_record.kind != mp_player::CLOSED
					&& j + 1 != slot
					&& other_record.player - 1 == d
				{
					taken = true;
				}
			}
			if taken {
				continue;
			}
			if is_human {
				human = d;
			} else {
				ai = d;
			}
		}
		let mut p = if cx.ui.net.record(r).kind == mp_player::AI {
			if ai >= 0 { ai + 1 } else { human + 1 }
		} else if human >= 0 {
			human + 1
		} else if ai >= 0 {
			ai + 1
		} else {
			human + 1
		};
		if p <= 1 {
			p = 1;
		}
		cx.ui.net.record_mut(r).player = p;
		let civ = leader(cx, p - 1).civ;
		cx.ui.net.record_mut(r).civ = civ;
		let picker = session(cx, id).civs[(slot - 1) as usize].picker;
		ComboBox::set_selected_id(cx, picker, civ);
	}

	/// The settings taken on a picker's choice (0x0048fc80): on the host,
	/// the game's type (the speed's picker made anew, and the slots' kinds
	/// for it), its timer and the map's choices; this machine's
	/// civilization from its picker; and on the host the others'
	/// civilizations and the slots' kinds with their leaders, the host
	/// asked again after each slot as the original does.
	pub fn check_combo_box_changes(
		cx: &mut UiCx<'_>,
		id: civ3_engine::regions::WindowId,
		picker_id: i32,
	) {
		let chosen = |cx: &UiCx<'_>, k: i32| {
			let picker = cx.ui.windows.part::<NetSetupWindow>(id).settings[k as usize].picker;
			cx.ui.windows.pickers[picker].picker.selected_id
		};
		let mut changed = false;
		if is_multiplayer_host(cx.gs) {
			let kind = chosen(cx, NetSetupComboBox::GAME_TYPE);
			if kind != cx.ui.net.mp_setup.game_type {
				cx.ui.net.mp_setup.game_type = kind;
				NetSetupWindow::initialize_speed_combo_box(cx, id);
				let kind = cx.ui.net.mp_setup.game_type;
				if (kind == 3 || kind == 4) && session(cx, id).from_save != 0 {
					NetSetupWindow::take_loaded_players(cx, id);
				} else {
					// Every machine's slot its host's, and a person's slot
					// the AI's where no machine has it.
					for k in 1..=8 {
						if cx.ui.net.record(k).id != 0 {
							cx.ui.net.record_mut(k).kind = mp_player::REMOTE;
						}
					}
					for k in 1..=8u32 {
						let record = cx.ui.net.record_mut(k);
						if record.kind != mp_player::PERSON {
							continue;
						}
						record.kind = if record.id != 0 {
							mp_player::REMOTE
						} else {
							mp_player::AI
						};
						session(cx, id).owes_record[k as usize] = 1;
					}
				}
				NetSetupWindow::reinitialize_player_combo_boxes(cx, id);
				changed = true;
			}
			// The turn timer, none (-1) for its last choice.
			let timer = chosen(cx, NetSetupComboBox::TURN_TIMER);
			let game = &mut cx.ui.net.mp_setup;
			if timer != game.turn_timer && !(game.turn_timer == -1 && timer == 3) {
				game.turn_timer = timer;
				if timer >= 3 {
					game.turn_timer = -1;
				}
				changed = true;
			}
			let values = [
				chosen(cx, NetSetupComboBox::WORLD_SIZE),
				chosen(cx, NetSetupComboBox::BARBARIANS) - 1,
				chosen(cx, NetSetupComboBox::LAND_MASS),
				chosen(cx, NetSetupComboBox::WATER),
				chosen(cx, NetSetupComboBox::CLIMATE),
				chosen(cx, NetSetupComboBox::TEMPERATURE),
				chosen(cx, NetSetupComboBox::AGE),
				chosen(cx, NetSetupComboBox::DIFFICULTY),
			];
			let game = &mut cx.ui.net.mp_setup;
			for (setting, value) in [
				&mut game.world_size,
				&mut game.barbarians,
				&mut game.landmass,
				&mut game.ocean_coverage,
				&mut game.aridity,
				&mut game.temperature,
				&mut game.age,
				&mut game.difficulty,
			]
			.into_iter()
			.zip(values)
			{
				if value == *setting {
					continue;
				}
				*setting = value;
				changed = true;
			}
			if changed {
				let session_data = session(cx, id);
				session_data.hosting = 1;
				session_data.redraw = 1;
			}
		}
		// The local player's civilization from its picker, where it shows.
		let local = local_slot(cx);
		if let Some(civ_picker) = civ_picker(cx, id, local).filter(|_| local != 0) {
			let field = cx.ui.windows.pickers[civ_picker].picker.top_bar.id;
			if Window::shown(cx, field) != 0 {
				let civ = cx.ui.windows.pickers[civ_picker].picker.selected_id;
				if civ != cx.ui.net.record(local as u32).civ {
					cx.ui.net.record_mut(local as u32).civ = civ;
					session(cx, id).set_owes_record(local as usize);
					session(cx, id).redraw = 1;
				}
			}
		}
		// The host's: the others' civilizations, then the slots' kinds with
		// their leaders, the host asked again after each slot as the
		// original does.
		if is_multiplayer_host(cx.gs) {
			for k in 0..8 {
				if k + 1 != local_slot(cx) {
					let slot = k as u32 + 1;
					let kind = cx.ui.net.record(slot).kind;
					if kind == mp_player::AI || kind == mp_player::PERSON {
						let picker = session(cx, id).civs[k as usize].picker;
						let civ = cx.ui.windows.pickers[picker].picker.selected_id;
						let had = cx.ui.net.record(slot).civ;
						if had != civ && had >= 0 {
							cx.ui.net.record_mut(slot).civ = civ;
							let session_data = session(cx, id);
							session_data.owes_record[slot as usize] = 1;
							session_data.redraw = 1;
						}
					}
				}
				if !is_multiplayer_host(cx.gs) {
					break;
				}
			}
		}
		let mut kinds = false;
		if is_multiplayer_host(cx.gs) {
			for k in 0..8 {
				let slot = k as u32 + 1;
				let kind = cx.ui.net.record(slot).kind;
				let picker = session(cx, id).players[k as usize].picker;
				let to = cx.ui.windows.pickers[picker].picker.selected_id;
				if kind != mp_player::REMOTE && to != kind {
					let count = cx.gs.scenario.civilization_count;
					let record = cx.ui.net.record_mut(slot);
					record.civ = count;
					record.kind = to;
					kinds = true;
					NetSetupWindow::take_leader(cx, id, k + 1);
					let mut kind = cx.ui.net.mp_setup.game_type;
					if (kind == 3 || kind == 4)
						&& cx.ui.net.record(slot).kind == mp_player::PERSON
						&& picker_id - NetSetupComboBox::FIRST_PLAYER == k
					{
						NetSetupWindow::set_custom_leader_info(cx, id, k + 1);
						NetSetupWindow::reinitialize_player_combo_boxes(cx, id);
						kind = cx.ui.net.mp_setup.game_type;
					}
					if (kind == 3 || kind == 4) && session(cx, id).from_save != 0 {
						let picker = session(cx, id).players[k as usize].picker;
						let shown = cx.ui.windows.pickers[picker].picker.selected_id;
						if cx.ui.net.record(slot).kind != shown {
							session(cx, id).owes_record[slot as usize] = 1;
						}
					} else if picker_id > 1 {
						session(cx, id).owes_record[slot as usize] = 1;
					}
				}
				if !is_multiplayer_host(cx.gs) {
					break;
				}
			}
		}
		if kinds {
			session(cx, id).hosting = 1;
		}
	}
}

/// The civilization's picker of slot `local` (1 to 8), `civs[local - 1]`:
/// the original's index past the eight runs on into the players' pickers,
/// which follow the civilizations'; past those, none.
fn civ_picker(
	cx: &mut UiCx<'_>,
	id: civ3_engine::regions::WindowId,
	local: i32,
) -> Option<ComboBoxRef> {
	let session_data = session(cx, id);
	match local - 1 {
		k @ 0..=7 => Some(session_data.civs[k as usize].picker),
		k @ 8..=15 => Some(session_data.players[(k - 8) as usize].picker),
		_ => None,
	}
}

/// The setup screen's picker's id.
fn picker_id(cx: &UiCx<'_>, picker: ComboBoxRef) -> i32 {
	NetSetupComboBox::id_of(&cx.ui.windows, picker)
}

impl NetSetupComboBox {
	pub(crate) fn fill_civilizations(cx: &mut UiCx<'_>, picker: ComboBoxRef, slot: i32) {
		let mut text = FixedString::<0x104>::new();
		let count = cx.gs.scenario.civilization_count;
		let mut taken = 0u64;
		for k in 1..=8 {
			let civ = cx.ui.net.record(k as u32).civ;
			if civ < count && k != slot {
				taken |= cx.gs.civ_bit(civ);
			}
		}
		crate::mp::clear_choices(cx, picker);
		let mut civ = 0;
		while cx.gs.scenario.civilization_count >= 0 && civ <= cx.gs.scenario.civilization_count {
			let count = cx.gs.scenario.civilization_count;
			if civ == 0 {
				civ += 1;
				continue;
			}
			if civ == count {
				let random = label(cx, 0x884);
				ComboBox::add_item(cx, picker, Some(&random), civ);
				civ += 1;
				continue;
			}
			if !taken & cx.gs.civ_bit(civ) == 0 || !cx.gs.scenario.game_setup.is_playable(civ) {
				civ += 1;
				continue;
			}
			text.data_mut()[0] = 0;
			if human_leader(cx) {
				for k in 0..cx.gs.scenario.leader_count {
					let l = leader(cx, k);
					if l.civ == civ && l.human == 0 {
						let ai = label(cx, 0xd80);
						text.append(&ai);
					}
				}
			}
			let name = civ3_game::state::scenario::civilization(cx.gs, civ)
				.name(cx.es)
				.to_vec();
			text.append(&name);
			ComboBox::add_item(cx, picker, Some(text.view()), civ);
			civ += 1;
		}
	}

	/// A picker's open (slot 0 of net_setup_combo_box_vtable, 0x00484a00): the
	/// others closed, and a civilization's choices made anew: the
	/// civilizations that no other slot has, playable, each with the AI's
	/// mark of a scenario's leader of it, and random. The text of a
	/// civilization's choice is where the original's frame has it.
	pub fn open_slot(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let screen = cx.ui.net_setup_window.id;
		close_pickers(cx, screen);
		let own = picker_id(cx, picker);
		session(cx, screen).open_picker_id = own;
		if own < NetSetupComboBox::FIRST_CIV {
			ComboBox::show_list_box(cx, picker);
			play_civ_sound(&mut cx.rules(), 0x27);
			return;
		}
		Self::fill_civilizations(cx, picker, local_slot(cx));
		let k = own - NetSetupComboBox::FIRST_CIV;
		let civ_slot = session(cx, screen).civs[k as usize].picker;
		ComboBox::init(
			cx,
			civ_slot,
			0x2ae,
			0x78 + NetSetupWindow::ROW_HEIGHT * k,
			0xea,
			0x12c,
			Some(screen),
			0,
		);
		picker_field_font(cx, civ_slot, 0xe);
		NetSetupComboBox::set_id(
			&mut cx.ui.windows,
			civ_slot,
			k + NetSetupComboBox::FIRST_CIV,
		);
		// The rows' cursor on random's, inlined.
		let random = cx.gs.scenario.civilization_count;
		seek_rows(cx, civ_slot, random);
		ComboBox::show(cx, civ_slot);
		let count = cx.gs.scenario.civilization_count;
		ComboBox::set_selected_id(cx, civ_slot, count);
		ComboBox::show_list_box(cx, picker);
		play_civ_sound(&mut cx.rules(), 0x27);
	}

	/// A picker's choice (slot 8, 0x00484dc0): the settings taken
	/// (0x0048fc80), and the game mode's: a standard game, a scenario, a
	/// saved game asked of every machine, or the tournament. The path of a
	/// loaded game, the request sent for it and a message's text are where
	/// the original's frame has them.
	pub fn choice_changed(cx: &mut UiCx<'_>, picker: ComboBoxRef) {
		let screen = cx.ui.net_setup_window.id;
		let old_choice = cx.ui.net.mp_setup.game_kind;
		let own = picker_id(cx, picker);
		NetSetupWindow::check_combo_box_changes(cx, screen, own);
		let end = |cx: &mut UiCx<'_>| {
			play_civ_sound(&mut cx.rules(), 0x1b);
			session(cx, screen).open_picker_id = -1;
		};
		let refresh_end = |cx: &mut UiCx<'_>| {
			window_redraw(cx, screen);
			session(cx, screen).hosting = 1;
			end(cx);
		};
		// The machines' marks of having this machine's setup cleared.
		let unsent = |cx: &mut UiCx<'_>| {
			for k in 0..=8 {
				if cx.ui.net.record(k).id != 0 {
					session(cx, screen).ready[k as usize] = 0;
				}
			}
		};
		// The scenario's leaders' settings, where it has a human's, its
		// limits and its rules.
		let take_scenario = |cx: &mut UiCx<'_>| {
			if human_leader(cx) {
				crate::net::session::setup_scenario_leader_info(cx);
				NetSetupWindow::setup_scenario_players(cx, screen);
				crate::net::session::setup_scenario_difficulty(cx);
			}
			crate::net::session::setup_scenario_game_rules(cx);
			NetSetupWindow::take_rules_flags(cx, screen);
		};
		let reset_game = |cx: &mut UiCx<'_>| {
			let previous = cx.gs.scenario.civilization_count;
			Scenario::load_default(&mut cx.rules(), false);
			NetSetupWindow::change_roster(cx, screen, previous);
			NetSetupWindow::refresh_world_sizes(cx, screen);
			civ3_game::new_game::reset_game(&mut cx.rules());
			crate::net::civ3_peer::initialize(cx);
		};
		let clamp_civs = |cx: &mut UiCx<'_>| {
			cx.gs.scenario.map.civ_count = civ3_game::game::clamp_int(8, 1, 0x1f);
		};
		// A new game of the default rules, the scenario's settings taken.
		let new_game = |cx: &mut UiCx<'_>| {
			crate::net::setup_resets::game_type_reset(cx, false);
			NetSetupWindow::reinitialize_player_combo_boxes(cx, screen);
			let session_data = session(cx, screen);
			session_data.use_random_map = 1;
			session_data.from_save = 0;
			session_data.sends_scenario = 0;
			if old_choice != 0 {
				unsent(cx);
			}
		};
		if own != NetSetupComboBox::GAME_MODE || !is_multiplayer_host(cx.gs) {
			return end(cx);
		}
		// Not while a machine loads, nor within 7 s of Launch.
		let session_data = session(cx, screen);
		let ok = (2..=8).all(|k| {
			!(session_data.ready[k] == 0
				&& (session_data.from_save != 0 || session_data.sends_scenario != 0))
		});
		let late = session_data.counting_down != 0
			&& civ3_core::timer::milliseconds().wrapping_sub(session_data.countdown_began as u32)
				> 7000;
		if late || !ok {
			let popup = popup_form(cx);
			let script = cx.ui.script_path.view().to_vec();
			BasePopup::form_set_text(
				cx,
				popup,
				&script,
				STR_MP_NO_LOAD_WHILE_LOADING,
				-1,
				None,
				0,
				None,
			);
			BasePopup::exec(cx, popup, 0, None);
			let mode = session(cx, screen).settings[NetSetupComboBox::GAME_MODE as usize].picker;
			let kind = cx.ui.net.mp_setup.game_kind;
			ComboBox::set_selected_id(cx, mode, kind);
			return;
		}
		let mode = session(cx, screen).settings[NetSetupComboBox::GAME_MODE as usize].picker;
		let choice = cx.ui.windows.pickers[mode].picker.selected_id;
		cx.ui.net.mp_setup.game_kind = choice;
		if choice == 0 {
			// Standard: the victories' mode of the rules (clicked_on_rules's), the
			// old choice's where they set none.
			let game = &mut cx.ui.net.mp_setup;
			let rules = game.rules;
			let victories = rules & 0x1001f != 0;
			let (mut mode, mut count) = (old_choice, 0);
			for bit in 0..5 {
				if rules & (0x400 << bit) != 0 {
					mode = 4 + bit;
					count += 1;
				}
			}
			game.game_rules = if victories {
				match count {
					0 => 0,
					1 => mode,
					_ => 9,
				}
			} else if count == 1 {
				mode
			} else {
				9
			};
			reset_game(cx);
			clamp_civs(cx);
			cx.ui.net.record_mut(1).kind = mp_player::REMOTE;
			session(cx, screen).unused_scenario_state = 0;
			take_scenario(cx);
			new_game(cx);
			cx.ui.net.record_mut(1).kind = mp_player::REMOTE;
			session(cx, screen).hosting = 1;
			window_redraw(cx, screen);
			return end(cx);
		}
		cx.ui.net.mp_setup.game_rules = choice;
		if choice == 1 || choice == 3 {
			// A scenario, or the tournament's.
			crate::net::civ3_peer::initialize(cx);
			let file = if choice == 1 {
				STR_NONE
			} else {
				STR_MP_TOURNAMENT
			};
			let loaded = NetSetupWindow::load_scenario(cx, screen, file);
			if choice == 1 && !loaded {
				cx.ui.net.mp_setup.game_kind = 0;
				reset_game(cx);
				clamp_civs(cx);
				session(cx, screen).unused_scenario_state = 0;
				take_scenario(cx);
				new_game(cx);
				return refresh_end(cx);
			}
			session(cx, screen).unused_scenario_state = 0;
			take_scenario(cx);
			let session_data = session(cx, screen);
			session_data.use_random_map = 0;
			session_data.from_save = 0;
			session_data.sends_scenario = 1;
			if choice == 1 {
				for k in 1..=8 {
					if cx.ui.net.record(k).player > mp_session_player_limit(cx) {
						cx.ui.net.record_mut(k).player = 1;
					}
				}
			}
			unsent(cx);
			return refresh_end(cx);
		}
		if choice != 2 || !is_multiplayer_host(cx.gs) {
			return end(cx);
		}
		// A saved game, which every other machine is asked for.
		let mut path = FixedString::<260>::new();
		crate::game::save::save_dialogs::load_game_dialog(cx, Some(path.data_mut()));
		close_pickers(cx, screen);
		if path.is_empty() {
			cx.ui.net.mp_setup.game_kind = 0;
			reset_game(cx);
			cx.gs.scenario.map.civ_count = 8;
			session(cx, screen).unused_scenario_state = 0;
			if human_leader(cx) {
				// mp_records_take_leaders inlined: each leader's name and
				// gender where the dword at its 0x70, the next leader's
				// second, is set (kept); past the last leader it is taken
				// as 0.
				for d in 0..cx.gs.scenario.leader_count {
					let next_custom = cx
						.gs
						.scenario
						.leaders
						.as_ref()
						.and_then(|leaders| leaders.get((d + 1) as usize))
						.map_or(0, |l| l.custom_civ_data);
					if next_custom == 0 {
						continue;
					}
					let l = leader(cx, d).clone();
					let record = cx.ui.net.record_mut((d + 1) as u32);
					if !l.name.is_empty() {
						record.name.assign(l.name.view());
					}
					record.gender = l.gender;
				}
				NetSetupWindow::setup_scenario_players(cx, screen);
				let first = cx.gs.scenario.first_human_player;
				let difficulty = leader(cx, first).difficulty;
				if difficulty != -2 {
					cx.ui.net.mp_setup.difficulty = difficulty;
				}
			}
			crate::net::session::setup_scenario_game_rules(cx);
			NetSetupWindow::take_rules_flags(cx, screen);
			new_game(cx);
			return refresh_end(cx);
		}
		// The loaded game's limits.
		let time_limit = cx.gs.game.time_limit;
		let game = &mut cx.ui.net.mp_setup;
		game.turn_limit = 0x21c;
		game.victory_points = 50000;
		game.time_limit = (time_limit / 60000) as i32;
		game.victory = [1, 20000, 100000, 0x42, 0x42, 10, 10, 5, 100, 25, 1000];
		game.gold_for_capture = 0;
		// Each slot's kind but the hosts' and the AI's open, shown in its
		// own picker. The original shows each in the next slot's picker,
		// and the last past the slots, over the chat field's mouse-move
		// sound, so the field's next mouse move crashes. reinitialize_player_combo_boxes below
		// chooses every picker again from its record, so the own picker
		// changes only that.
		for k in 0..8 {
			let record = cx.ui.net.record_mut(k as u32 + 1);
			if record.kind != mp_player::REMOTE && record.kind != mp_player::AI {
				record.kind = mp_player::OPEN;
			}
			let kind = record.kind;
			let slot = session(cx, screen).players[k].picker;
			ComboBox::set_selected_id(cx, slot, kind);
		}
		let session_data = session(cx, screen);
		session_data.from_save = 1;
		session_data.sends_scenario = 0;
		unsent(cx);
		NetSetupWindow::take_save_players(cx, screen);
		for k in 2..=8 {
			if cx.ui.net.record(k as u32).id == 0 {
				continue;
			}
			let format = label(cx, 0xc);
			let text = sprintf(&format, &[Arg::Int(k as u32)]);
			let mut line = FixedString::<0x104>::new();
			line.assign_truncated(&text);
			NetSetupWindow::add_chat(cx, screen, line.view(), 0x80000000);
			window_redraw(cx, screen);
			GraphicWindow::present_window(cx, screen);
			NetSetupWindow::send_player(cx, k);
			let guid = cx.gs.save_guid;
			let mut request = SaveQueryMessage::default();
			let size = SaveQueryMessage::size();
			crate::net::message::make(cx, &mut request.head, MessageKind::SaveQuery, size, 0, 0);
			request.path.assign(path.view());
			request.guid = guid;
			let body = request.body();
			crate::net::layer_state::message_send(cx, k, &mut request.head, &body, GUARANTEED);
		}
		let text = label(cx, 0x8);
		let mut line = FixedString::<0x104>::new();
		line.assign(&text);
		NetSetupWindow::add_chat(cx, screen, line.view(), 0x80000000);
		window_redraw(cx, screen);
		// The loaded game's players: the AI's where no person plays, closed
		// where none does.
		for k in 1..=8 {
			let (player_id, bits, humans) = {
				let player_data = &cx.gs.players[k];
				(
					player_data.id,
					cx.gs.game.active_players,
					cx.gs.game.human_players,
				)
			};
			let (players, civs) = {
				let session_data = session(cx, screen);
				(
					session_data.players[k - 1].picker,
					session_data.civs[k - 1].picker,
				)
			};
			let bit = 1u32 << (player_id as u32 & 31);
			let kind = cx.ui.net.record(k as u32).kind;
			if bits & bit != 0 && player_id != 0 && humans & bit == 0 && kind != mp_player::REMOTE {
				cx.ui.net.record_mut(k as u32).kind = mp_player::AI;
				ComboBox::set_selected_id(cx, players, mp_player::AI);
				let civ = cx.ui.net.record(k as u32).civ;
				ComboBox::set_selected_id(cx, civs, civ);
			}
			let kind = cx.ui.net.record(k as u32).kind;
			if bits & bit == 0 && kind != mp_player::REMOTE {
				cx.ui.net.record_mut(k as u32).kind = mp_player::CLOSED;
				ComboBox::set_selected_id(cx, players, mp_player::CLOSED);
				let civ = cx.ui.net.record(k as u32).civ;
				ComboBox::set_selected_id(cx, civs, civ);
			}
		}
		let mut loaded_players = true;
		if cx.gs.game.is_pbem != 0 {
			cx.ui.net.mp_setup.game_type = mp_setup::EMAIL;
		} else if cx.gs.game.is_offline_mp != 0 {
			cx.ui.net.mp_setup.game_type = mp_setup::HOTSEAT;
		} else {
			let kind = cx.ui.net.mp_setup.game_type;
			if kind == 3 || kind == 4 {
				cx.ui.net.record_mut(1).kind = mp_player::REMOTE;
			}
			cx.ui.net.mp_setup.game_type = cx.gs.mp_peer.game_type;
			NetSetupWindow::initialize_speed_combo_box(cx, screen);
			cx.ui.net.mp_setup.turn_timer = cx.gs.mp_peer.turn_timer;
			loaded_players = false;
		}
		if loaded_players {
			NetSetupWindow::take_loaded_players(cx, screen);
		}
		cx.ui.net.mp_setup.rules = cx.gs.game.flags;
		NetSetupWindow::reinitialize_player_combo_boxes(cx, screen);
		for k in 0..8 {
			if cx.ui.net.record(k as u32 + 1).kind == mp_player::AI {
				let slot = session(cx, screen).players[k].picker;
				ComboBox::set_selected_id(cx, slot, mp_player::AI);
			}
		}
		let timer = cx.ui.net.mp_setup.turn_timer;
		let slot = session(cx, screen).settings[NetSetupComboBox::TURN_TIMER as usize].picker;
		ComboBox::set_selected_id(cx, slot, if timer == -1 { 3 } else { timer });
		refresh_end(cx);
	}
}
