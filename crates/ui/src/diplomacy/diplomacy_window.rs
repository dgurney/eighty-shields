//! The diplomacy screen as a window: its opening and leaving, its poll and
//! its keys, the player's choices' own list, and its idle.

use civ3_base::literals::Text;
use civ3_base::text::cstr;
use civ3_core::timer::milliseconds;
use civ3_engine::audio::{Sound, SoundDevice, SoundDevicePlace, SoundProxy};
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::labels;
use civ3_game::net::message::{HEAD_SIZE, MessageHead, MessageKind, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::advisors::AdvisorAi;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::window::{window_hide, window_show};
use crate::diplomacy_form::{CommentList, CommentNode, DiplomacyWindow};
use crate::diplomacy_text::{form, form_mut, is_person, line_height, surface_of};
use crate::engine::form::{ModalPoll, SurfaceAt, Window};
use crate::engine::window::message_pump::do_all_tasks;
use crate::image_strings::*;
use crate::main::main_screen::{frame_popup, label_at};
use crate::popup::{BasePopup, Dialogs};
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::{dispatch, source_literals as ui_literals};
use civ3_base::literals::source as literals;

/// The diplomacy screen's tunes (diplomacy_music_names, 0x0072b1b0, which
/// only its initial value fills), by the player's era and war or peace,
/// then by the other's culture group: the original's table names the
/// eleventh and the sixteenth tune twice.
const DIPLOMACY_MUSIC_NAMES: [Text; 20] = [
	STR_DIPLOMACY_MUSIC_NAMES_0,
	STR_DIPLOMACY_MUSIC_NAMES_1,
	STR_DIPLOMACY_MUSIC_NAMES_2,
	STR_DIPLOMACY_MUSIC_NAMES_3,
	STR_DIPLOMACY_MUSIC_NAMES_4,
	STR_DIPLOMACY_MUSIC_NAMES_5,
	STR_DIPLOMACY_MUSIC_NAMES_6,
	STR_DIPLOMACY_MUSIC_NAMES_7,
	STR_DIPLOMACY_MUSIC_NAMES_8,
	STR_DIPLOMACY_MUSIC_NAMES_9,
	STR_DIPLOMACY_MUSIC_NAMES_10,
	STR_DIPLOMACY_MUSIC_NAMES_11,
	STR_DIPLOMACY_MUSIC_NAMES_11,
	STR_DIPLOMACY_MUSIC_NAMES_13,
	STR_DIPLOMACY_MUSIC_NAMES_14,
	STR_DIPLOMACY_MUSIC_NAMES_15,
	STR_DIPLOMACY_MUSIC_NAMES_16,
	STR_DIPLOMACY_MUSIC_NAMES_16,
	STR_DIPLOMACY_MUSIC_NAMES_18,
	STR_DIPLOMACY_MUSIC_NAMES_19,
];

const STR_PICK_WHOM: &[u8] = b"PICKWHOM";

/// Whether `player` is in the game.
fn in_game(cx: &UiCx<'_>, player: i32) -> bool {
	let player_id = cx.gs.players[player as usize].id;
	cx.gs.game.active_players & (1u32 << (player_id as u32 & 31)) != 0
}

/// The radio buttons' sprites' first's height (radio_button_sprites, the
/// round buttons' last three).
pub(crate) fn radio_height(cx: &UiCx<'_>) -> i32 {
	cx.es.sprites[cx.ui.round_button_sprites[6]].height
}

/// A popup's text from the game's script through its slot (0x170).
fn set_script_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], choice: i32, flags: u32) -> i32 {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(cx, popup, &script, key, choice, None, flags, None)
}

impl DiplomacyWindow {
	/// A poll (0x0051b5e0, slot 0x118): the network's; a network game one of
	/// whose two players has left the game closes the screen; then the
	/// advisor's words, which fade out a step each 50 ms once they have
	/// stood their time, and at the last step are said anew, with the
	/// screen's sound and its paint.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) {
		crate::net::poll::poll(cx);
		let other = form(cx, id).other;
		let screen = cx.ui.screen_player();
		if is_multiplayer(cx.gs) && (!in_game(cx, other) || !in_game(cx, screen)) {
			DiplomacyWindow::end_diplomacy(cx, id);
			return;
		}
		let form_data = form(cx, id);
		if milliseconds().wrapping_sub(form_data.fade_time) > 0x32 && form_data.advice_fades != 0 {
			let shade = (form_data.advice_shade + 0x33).min(0xff);
			form_mut(cx, id).advice_shade = shade;
			if shade == 0xff {
				let form_data = form_mut(cx, id);
				form_data.advice_fades = 0;
				form_data.advice_shade = 0;
				form_data.advice_stays = 0;
				// The original reads the other party at the global form's.
				let global = cx.ui.diplomacy_window.id;
				let other = form(cx, global).other;
				AdvisorAi::next_diplo_message(cx, other);
				play_civ_sound(&mut cx.rules(), 0x13);
				dispatch::on_redraw(cx, id);
				form_mut(cx, id).advice_time = milliseconds();
			}
			form_mut(cx, id).drawn_advice = 1;
		}
		let form_data = form(cx, id);
		let stands = (form_data.advice_stays as u32)
			.wrapping_mul(10000)
			.wrapping_add(5000);
		if milliseconds().wrapping_sub(form_data.advice_time) > stands
			&& form_data.advice_fades == 0
		{
			let form_data = form_mut(cx, id);
			form_data.advice_fades = 1;
			form_data.fade_time = milliseconds();
		}
	}

	/// The window opened (0x00505bb0, slot 0x4): the menu bar dismissed, the
	/// map's music faded, and for another party than the barbarians its
	/// culture group's tune started: the early or the late one by the
	/// player's era, of war or of peace.
	pub fn open_form(cx: &mut UiCx<'_>, id: WindowId, how: u32) {
		let menu = cx.ui.right_click_menu.id;
		if Window::shown(cx, menu) != 0 {
			window_dismiss(cx, menu);
		}
		if let Some(music) = cx.gs.build_music {
			Sound::fade(cx.es, music, 0, !0, 3000);
		}
		form_mut(cx, id).book_cursor = 0;
		let other = form(cx, id).other;
		if other > 0 {
			// The tune of the other's culture group: the early or the late
			// one by the player's era, of war or of peace.
			let tune = cx.gs.diplomacy_music;
			SoundDevice::mixer_remove(cx.es, SoundDevicePlace::Wave, Some(tune));
			SoundProxy::wave_unload(cx.es, tune);
			let me = &cx.gs.players[cx.ui.screen_player() as usize];
			let late = me.era >= 2;
			let war = me.at_war[other as usize] != 0;
			let race = cx.gs.players[other as usize].race;
			let group = scenario::civilization(cx.gs, race).culture_group;
			let theme = 2 * u32::from(late) + u32::from(!war);
			// A culture group past the five that the table has is none of
			// its tunes.
			let name = 5u32.wrapping_mul(theme).wrapping_add(group as u32);
			let path = DIPLOMACY_MUSIC_NAMES
				.get(name as usize)
				.map(|name| Scenario::resolve(&mut cx.rules(), name.get(), true).to_vec());
			SoundProxy::wave_open(cx.es, tune, path.as_deref(), 0x102);
			if let Some(inner) = cx.es.sounds[tune].proxy().inner
				&& SoundProxy::library_call(cx.es, inner, |s, v| s.is_loaded(v)) != 0
			{
				SoundDevice::mixer_add(cx.es, SoundDevicePlace::Wave, 0, Some(tune));
			}
			SoundProxy::fade(cx.es, tune, !0, 0, 1500);
			SoundProxy::wave_play(cx.es, tune);
		}
		window_show(cx, id, how);
	}

	/// The window left (0x00505da0, slot 0x170, which close_form and the
	/// network's messages call): no longer open, its modal run ended and its
	/// window closed, the map's music back and the tune faded, the leader's
	/// art closed unless `keep_art`. In a network game also the table
	/// cleared, a meeting's deals ended, and the lists of what can be traded
	/// and said made anew.
	pub fn leave(cx: &mut UiCx<'_>, id: WindowId, keep_art: bool) {
		form_mut(cx, id).is_open = 0;
		dispatch::release_modal(cx, id);
		window_hide(cx, id);
		if let Some(music) = cx.gs.build_music {
			Sound::fade(cx.es, music, !0, 0, 2000);
		}
		let tune = cx.gs.diplomacy_music;
		SoundProxy::fade_out(cx.es, tune, 2000);
		if !keep_art {
			DiplomacyWindow::with_leader(cx, id, |cx, leader| leader.unload_flics(cx));
		}
		if !is_multiplayer(cx.gs) {
			return;
		}
		// A network game's screen stays as it is for the next audience: the
		// table cleared, the meeting's deals ended, and its lists made anew.
		let mp = &mut cx.gs.mp_peer;
		mp.in_audience = 0;
		mp.we_have_not_accepted = 1;
		mp.they_have_not_accepted = 1;
		DiplomacyWindow::clear_table(cx, id);
		DiplomacyWindow::rebuild_table(cx, id);
		DiplomacyWindow::reset_our_message_choices(cx, id);
	}

	/// Whether the player leaves a meeting, or with war declared, on
	/// `other` (0x0050dbc0): a popup says that it cannot where a treaty
	/// binds the two [guess: an alliance], else asks.
	pub fn confirm_war(cx: &mut UiCx<'_>, other: i32) -> bool {
		frame_popup(cx, |cx, popup| {
			let ask = |cx: &mut UiCx<'_>, key: &[u8]| {
				set_script_text(cx, popup, key, !0u32 as i32, 0);
				BasePopup::exec(cx, popup, 0, None)
			};
			// An alliance [guess: the treaties' bit 4] with the other forbids
			// it.
			let screen = cx.ui.screen_player();
			if cx.gs.players[screen as usize].treaties[other as usize]
				& Leader::TREATY_LOCKED_ALLIANCE
				!= 0
			{
				ask(cx, ui_literals::STR_CANT_CONFIRM_WAR);
				return false;
			}
			ask(cx, ui_literals::STR_CONFIRM_WAR) != 1
		})
	}

	/// The player whom `me` talks to, as a popup asks (0x0050df80, for the
	/// player's own command): of the others in the game that it has met,
	/// each with its formal name and whether the two are at war; the one
	/// chosen, or -1 where there is none to choose.
	pub fn choose_player(cx: &mut UiCx<'_>, me: i32) -> i32 {
		frame_popup(cx, |cx, popup| {
			cx.ui.popup_player_list = 6;
			let script = cx.ui.script_path.view().to_vec();
			BasePopup::form_set_text(cx, popup, &script, STR_PICK_WHOM, -1, None, 0x40, None);
			let mut any = false;
			// Each other player in the game whom it has met: the
			// civilization's formal name, then at war or at peace with it.
			for player in 1..32 {
				if player == me
					|| !in_game(cx, player)
					|| cx.gs.players[me as usize].contact[player as usize] & Leader::HAS_CONTACT
						== 0
				{
					continue;
				}
				cx.es.temp_str.chars[0] = 0;
				let name = Leader::civ_formal_name(&mut cx.rules(), player);
				cx.es.temp_str.append(&name);
				let war = cx.gs.players[me as usize].at_war[player as usize] != 0;
				cx.es.temp_str.append(literals::STR_SPACE.get());
				cx.es.temp_str.append(literals::STR_OPEN_PAREN.get());
				let label = label_at(
					cx,
					if war {
						labels::AT_WAR
					} else {
						labels::AT_PEACE
					},
				);
				cx.es.temp_str.append(&label);
				cx.es.temp_str.append(literals::STR_CLOSE_PAREN.get());
				let text = cx.es.temp_str.view().to_vec();
				let choices = cx.ui.windows.part::<BasePopup>(popup).choices_id();
				Dialogs::add_choice(cx, choices, Some(&text), player);
				any = true;
			}
			if !any {
				return -1;
			}
			let chosen = BasePopup::exec(cx, popup, 0, None);
			cx.ui.popup_player_list = 0;
			chosen
		})
	}

	/// The chat's line sent (0x0051c590), unless it is empty: the field
	/// emptied, and the line as a network message to the player's own slot
	/// and to the other's.
	pub fn send_chat(cx: &mut UiCx<'_>, id: WindowId) {
		// The field takes 0x104 characters, so the original's copies run
		// past both its buffers into the rest of its frame: the copy's NUL a
		// byte past its 0x104, the message's text up to five bytes past its
		// end. Both have room for that here; the message sent is its 0x134
		// bytes.
		const SIZE: usize = 0x134;
		let chat = form(cx, id).chat.id;
		let typed = cx.ui.windows.part::<EditBox>(chat).text_bytes().to_vec();
		if typed == literals::STR_NONE {
			return;
		}
		let mut copy = civ3_base::FixedString::<0x105>::new();
		copy.assign(&typed);
		EditBox::set_text(cx, chat, Some(&mut literals::STR_NONE.to_vec()));
		// The message (DialogMessage): its head, and past it the player and
		// the text, made once and made again for the second send.
		let mut head = MessageHead::default();
		let mut body = [0u8; SIZE - HEAD_SIZE as usize + 5];
		// To the player's own slot, then to the other's.
		for own in [true, false] {
			let me = cx.ui.screen_player();
			crate::net::message::make(cx, &mut head, MessageKind::Dialog, SIZE as u32, 0, TO_ALL);
			cstr::copy(&mut body[4..], copy.view());
			body[0..4].copy_from_slice(&me.to_le_bytes());
			let player = if own {
				cx.ui.screen_player()
			} else {
				form(cx, id).other
			};
			let slot = crate::net::mp_queries::slot_of_player(cx, player);
			let sent = SIZE - HEAD_SIZE as usize;
			crate::net::layer_state::message_send(cx, slot, &mut head, &body[..sent], 8);
		}
	}

	/// A key (0x005072f0, slot 0x8c). Escape and Return close the screen, a
	/// meeting or a declared war only once the player confirms it; with a
	/// person in a network game Escape ends the audience for both and
	/// Return sends the chat's line, as the character 0x60 does anywhere in
	/// a network game, and with those keys the characters h, a and n send
	/// an expression of the player's instead [guess].
	pub fn handle_key_click(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) {
		if key == 0x1b || key == 0xd {
			let other = form(cx, id).other;
			let send = |cx: &mut UiCx<'_>, expression: i32| {
				let me = cx.ui.screen_player();
				crate::net::senders::send_diplo_adjust_mood(cx, me, other, expression);
			};
			if is_person(cx, other) && cx.gs.game.is_offline_mp == 0 {
				// With a person of a network game: an expression of the
				// player's (happy, angry, neutral) [guess], Escape ends the
				// audience for both, Return sends the chat's line.
				if character == i32::from(b'h') || character == i32::from(b'H') {
					return send(cx, 0);
				}
				if character == i32::from(b'a') || character == i32::from(b'A') {
					return send(cx, 2);
				}
				if character == i32::from(b'n') {
					return send(cx, 1);
				}
				if key == 0x1b {
					if is_multiplayer(cx.gs) {
						crate::net::senders::send_diplo_exit(cx, other, true);
					} else {
						DiplomacyWindow::end_diplomacy(cx, id);
					}
					return;
				}
				if is_multiplayer(cx.gs) {
					return DiplomacyWindow::send_chat(cx, id);
				}
			} else {
				let form_data = form(cx, id);
				let asks = form_data.meeting != 0 || form_data.outcome == 5;
				// Leaving a meeting, or with war declared, asks first.
				if !asks || DiplomacyWindow::confirm_war(cx, other) {
					DiplomacyWindow::end_diplomacy(cx, id);
				}
			}
		}
		if character == 0x60 && is_multiplayer(cx.gs) {
			DiplomacyWindow::send_chat(cx, id);
		}
	}

	/// `void delete_instance(uint32_t)`, slot 0x0 (0x00504670): the
	/// destructor, and the storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		DiplomacyWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)` (0x0051c990): its surface's part's
	/// deleting destructor, which reaches the form's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		DiplomacyWindow::delete_instance(cx, id, free);
	}

	/// The screen set as at its start (0x00505670, which its constructor,
	/// the tables' load and a save's load call): no other party, meeting
	/// (1), every flag, hover and first row cleared, the offers and the
	/// player's choices deleted, the other's words none; the categories
	/// tradable on both sides, the lists' items on neither, as many as each
	/// kind's table holds.
	pub fn reset_form(cx: &mut UiCx<'_>, id: WindowId) {
		let resources = cx.gs.scenario.resource_count;
		let techs = cx.gs.scenario.tech_count;
		let form = form_mut(cx, id);
		form.mode = 1;
		form.trade_state = 1;
		form.other = -1;
		form.messages_said = 0;
		form.drawn = 0;
		form.drawn_choices = 0;
		form.drawn_theirs = 0;
		form.drawn_ours = 0;
		form.drawn_table = 0;
		form.drawn_advice = 0;
		form.drawn_expressions = 0;
		form.is_open = 0;
		form.meeting = 0;
		form.outcome = 0;
		form.hovered_choice = -1;
		form.hovered_ours = -1;
		form.hovered_theirs = -1;
		form.hovered_their_offer = -1;
		form.hovered_our_offer = -1;
		form.first_ours = 0;
		form.first_theirs = 0;
		form.first_their_offer = 0;
		form.first_our_offer = 0;
		form.first_deal = 0;
		form.fade_time = 0;
		form.advice_shade = 0;
		form.advice_time = 0;
		form.advice_fades = 0;
		form.their_proposal = 0;
		form.leader_time = 0;
		form.advice_stays = 0;
		form.can_say = [0; 7];
		form.expanded = [0; 11];
		form.our_open = [0; 11];
		form.their_open = [0; 11];
		form.our_counts = [0; 11];
		form.their_counts = [0; 11];
		for (theirs, ours) in form.their_offers.iter_mut().zip(&mut form.our_offers) {
			theirs.clear();
			ours.clear();
		}
		form.our_choices.clear();
		form.their_message = -1;
		form.their_message_arg = 0;
		form.their_message_lines = 0;
		// The categories' names, each tradable on both sides; each list's
		// items on neither and offered by none, as many as its kind has.
		let items = |list: &mut Option<Vec<crate::diplomacy_form::NegotiableItem>>,
		             count: i32,
		             tradable: u8| {
			let Some(list) = list else {
				return;
			};
			for item in list.iter_mut().take(count.max(0) as usize) {
				item.ours = tradable;
				item.ours_tradable = tradable;
				item.theirs = tradable;
				item.theirs_tradable = tradable;
				item.offered = 0;
			}
		};
		items(&mut form.categories, DiplomacyWindow::CATEGORY_COUNT, 1);
		const COUNTS: [i32; 11] = [3, 32, 32, 2, 32, 0, 0, 2, 0, 0x200, 0x2000];
		for k in 0..DiplomacyWindow::CATEGORY_COUNT {
			let count =
				if k == DiplomacyWindow::STRATEGIC_RESOURCES || k == DiplomacyWindow::LUXURIES {
					resources
				} else if k == DiplomacyWindow::TECHNOLOGIES {
					techs
				} else {
					COUNTS[k as usize]
				};
			items(&mut form.items[k as usize], count, 0);
		}
		form.book_cursor = 0;
	}

	/// The meeting ended (0x00517150): no longer meeting, and the deals
	/// between the two that it left ended on both sides, or in a network
	/// game sent to end.
	pub fn end_meeting(cx: &mut UiCx<'_>, id: WindowId) {
		form_mut(cx, id).meeting = 0;
		let other = form(cx, id).other;
		let screen = cx.ui.screen_player();
		if is_multiplayer(cx.gs) {
			crate::net::senders::send_cancel_peace(cx, screen, other);
			return;
		}
		Leader::stop_deal(&mut cx.rules(), screen, other, 0, 0, 0);
		let screen = cx.ui.screen_player();
		Leader::stop_deal(&mut cx.rules(), other, screen, 0, 0, 0);
	}

	/// The table cleared, as the original does it inline wherever a trade
	/// ends: the AI's proposal over, both sides' offers deleted, a meeting
	/// ended with its deals, and the table's first rows reset.
	pub fn clear_table(cx: &mut UiCx<'_>, id: WindowId) {
		let form = form_mut(cx, id);
		form.their_proposal = 0;
		let other = form.other as usize;
		form.their_offers[other].clear();
		form.our_offers[other].clear();
		if form.meeting != 0 {
			DiplomacyWindow::end_meeting(cx, id);
		}
		let form = form_mut(cx, id);
		form.first_their_offer = 0;
		form.first_our_offer = 0;
	}

	/// The screen's idle (0x0051b4e0, which the window's run takes): the
	/// global form's parts drawn since it last ran put on the screen
	/// (0x0051b270). Where the window is shown, the leader's art first drawn
	/// anew into its surface and that copied onto the form's; then the
	/// messages pumped. The whole window where it was drawn whole, else each
	/// part drawn again (the player's choices, taller in a trade, their
	/// list, ours, both shorter by the chat in a network game with a person,
	/// the table, the advisor's words and the expressions, whose height is
	/// the radio buttons') and always the leader's. The flags cleared.
	pub fn show_drawn(cx: &mut UiCx<'_>, id: WindowId) {
		if Window::shown(cx, id) != 0 {
			let leader_surface = SurfaceAt::Engine(form(cx, id).leader_surface.0);
			let since = form(cx, id).leader_time;
			let time = DiplomacyWindow::with_leader(cx, id, |cx, leader| {
				leader.animate_head(cx, since, leader_surface)
			});
			form_mut(cx, id).leader_time = time;
			copy_leader(cx, id);
		}
		do_all_tasks(cx);
		let surface = surface_of(id);
		let show = |cx: &mut UiCx<'_>, x: i32, y: i32, width: i32, height: i32| {
			Window::redraw_region(cx, id, x, y, width, height);
		};
		// A list's room, less the chat's lines in a network game with a
		// person.
		let list_room = |cx: &UiCx<'_>| {
			let chat = is_multiplayer(cx.gs) && crate::diplomacy_text::with_person(cx, id);
			if chat {
				0x193u32.wrapping_sub((radio_height(cx) as u32).wrapping_mul(4)) as i32
			} else {
				0x182
			}
		};
		if form(cx, id).drawn != 0 {
			dispatch::update(cx, id);
		} else {
			if form(cx, id).drawn_choices != 0 {
				let mode = form(cx, id).mode;
				let trading = if mode == 2 || mode == 3 { 0x8a } else { 0 };
				// The twelve lines under the other's words.
				let height = 12 * line_height(cx, surface);
				show(cx, 0x130, 0x15e, 0x1a8, height + trading);
			}
			if form(cx, id).drawn_theirs != 0 {
				let room = list_room(cx);
				show(cx, 0x2c, 0xe4, 0xc5, room);
			}
			if form(cx, id).drawn_ours != 0 {
				let room = list_room(cx);
				show(cx, 0x319, 0xe4, 0xc5, room);
			}
			if form(cx, id).drawn_table != 0 {
				show(cx, 0x13c, 0x1cc, 0x192, 0x50);
			}
			if form(cx, id).drawn_advice != 0 {
				show(cx, 0x32f, 0x6c, 0xc1, 0x5c);
			}
			if form(cx, id).drawn_expressions != 0 {
				let radio = radio_height(cx);
				show(cx, 0x31c, 0x280 - 3 * radio, 0xc5, 3 * radio + 6);
			}
			show(cx, 0x19b, 0x3b, 0xc8, 0xf0);
		}
		let form_data = form_mut(cx, id);
		form_data.drawn = 0;
		form_data.drawn_choices = 0;
		form_data.drawn_theirs = 0;
		form_data.drawn_ours = 0;
		form_data.drawn_table = 0;
		form_data.drawn_advice = 0;
		form_data.drawn_expressions = 0;
	}

	/// The leader's art lent out of the form to `f`, which takes the context
	/// beside it, and put back.
	pub(crate) fn with_leader<T>(
		cx: &mut UiCx<'_>,
		id: WindowId,
		f: impl FnOnce(&mut UiCx<'_>, &mut crate::leader_art::CivHead) -> T,
	) -> T {
		let mut leader = form(cx, id).leader.clone();
		let result = f(cx, &mut leader);
		form_mut(cx, id).leader = leader;
		result
	}
}

/// The leader's surface copied onto the form's at the leader's place.
pub(crate) fn copy_leader(cx: &mut UiCx<'_>, id: WindowId) {
	let leader = SurfaceAt::Engine(form(cx, id).leader_surface.0);
	cx.with_surfaces(leader, surface_of(id), |calls, from, onto| {
		from.draw(calls.es(), Some(onto), 0x19b, 0x3b)
	});
}

/// (0x0051b4e0) The diplomacy screen's modal loop's poll: the global form
/// shown drawn; 1.
pub fn diplomacy_modal_callback(cx: &mut UiCx<'_>) -> u32 {
	let form = cx.ui.diplomacy_window.id;
	DiplomacyWindow::show_drawn(cx, form);
	1
}

/// The modal loop's poll of the diplomacy screen's run.
pub(crate) const IDLE: ModalPoll = ModalPoll::DiplomacyModalCallback;

impl CommentList {
	/// A choice appended (0x0051c860): a node of the message, its argument
	/// and its lines, of the screen's node class.
	pub fn insert_at_end(&mut self, message: i32, arg: i32, lines: i32) {
		let node = self.nodes.insert(CommentNode {
			vtable: CommentNode::CLASS_VTABLE,
			item: [message, arg, lines],
			next: None,
			prev: None,
		});
		if let Some(tail) = self.tail {
			self.nodes[tail].next = Some(node);
			self.nodes[node].prev = self.tail;
		} else {
			self.head = Some(node);
		}
		self.tail = Some(node);
		self.count += 1;
	}

	/// Its nodes deleted (each node's deleting destructor, 0x0051c8d0, frees
	/// it from the list's nodes), and it emptied, as the screen does it
	/// inline.
	pub fn clear(&mut self) {
		let mut node = self.head;
		while let Some(at) = node {
			node = self.nodes[at].next;
			self.nodes.remove(at);
		}
		self.head = None;
		self.tail = None;
		self.count = 0;
	}

	/// The list's items in its order, from its head.
	pub fn items(&self) -> Vec<[i32; 3]> {
		let mut items = Vec::new();
		let mut node = self.head;
		while let Some(at) = node {
			items.push(self.nodes[at].item);
			node = self.nodes[at].next;
		}
		items
	}
}
