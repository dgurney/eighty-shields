//! The diplomacy screen as a window: its opening and leaving, its poll and
//! its keys, the player's choices' own list, and its idle.

use civ3_base::literals::Text;
use civ3_base::text::cstr;
use civ3_core::timer::milliseconds;
use civ3_engine::audio::{Sound, SoundDevice, SoundDevicePlace, SoundProxy};
use civ3_engine::pcx::SurfaceOwner;
use civ3_engine::regions::WindowId;
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::interface::Network;
use civ3_game::labels;
use civ3_game::net::message::{MessageHead, MessageKind, head_size, to_all};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::advisors::AdvisorWords;
use crate::controls::context_menu_items::window_dismiss;
use crate::controls::window::{window_close, window_open};
use crate::diplomacy_form::{DiplomacyForm, MessageList, MessageNode, MessageNodeRef};
use crate::diplomacy_text::{form, form_mut, is_person, line_height, surface_of};
use crate::engine::form::{ModalPoll, SurfaceAt, Window};
use crate::engine::window::message_pump::pump_messages_idle;
use crate::image_strings::*;
use crate::main::main_screen::{frame_popup, label_at};
use crate::net::layer::hr;
use crate::popup::{Popup, PopupChoices};
use crate::state::UiCx;
use crate::text_field::TextField;
use crate::{dispatch, source_literals as ui_literals};
use civ3_base::literals::source as literals;

/// The diplomacy screen's tunes (diplomacy_music_names, 0x0072b1b0, which
/// only its initial value fills), by the player's era and war or peace,
/// then by the other's culture group: the original's table names the
/// eleventh and the sixteenth tune twice.
const diplomacy_music_names: [Text; 20] = [
	str_diplomacy_music_names_0,
	str_diplomacy_music_names_1,
	str_diplomacy_music_names_2,
	str_diplomacy_music_names_3,
	str_diplomacy_music_names_4,
	str_diplomacy_music_names_5,
	str_diplomacy_music_names_6,
	str_diplomacy_music_names_7,
	str_diplomacy_music_names_8,
	str_diplomacy_music_names_9,
	str_diplomacy_music_names_10,
	str_diplomacy_music_names_11,
	str_diplomacy_music_names_11,
	str_diplomacy_music_names_13,
	str_diplomacy_music_names_14,
	str_diplomacy_music_names_15,
	str_diplomacy_music_names_16,
	str_diplomacy_music_names_16,
	str_diplomacy_music_names_18,
	str_diplomacy_music_names_19,
];

civ3_base::string!(str_pick_whom = b"PICKWHOM");

/// Whether player `p` is in the game.
fn in_game(cx: &UiCx<'_>, p: i32) -> bool {
	let player_id = cx.gs.players[p as usize].id;
	cx.gs.game.player_bits & (1u32 << (player_id as u32 & 31)) != 0
}

/// The radio buttons' sprites' first's height (radio_button_sprites, the
/// round buttons' last three).
pub(crate) fn radio_height(cx: &UiCx<'_>) -> i32 {
	cx.es.sprites[cx.ui.round_button_sprites[6]].height
}

/// A popup's text from the game's script through its slot (0x170).
fn set_script_text(cx: &mut UiCx<'_>, popup: WindowId, key: &[u8], choice: i32, flags: u32) -> i32 {
	let script = cx.ui.script_path.view().to_vec();
	dispatch::set_script_text(cx, popup, &script, key, choice, None, flags, None)
}

impl DiplomacyForm {
	/// A poll (0x0051b5e0, slot 0x118): the network's; a network game one of
	/// whose two players has left the game closes the screen; then the
	/// advisor's words, which fade out a step each 50 ms once they have
	/// stood their time, and at the last step are said anew, with the
	/// screen's sound and its paint. 1.
	pub fn poll(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		crate::net::poll::poll(cx);
		let other = form(cx, id).other;
		let screen = cx.ui.screen_player();
		if is_multiplayer(cx.gs) && (!in_game(cx, other) || !in_game(cx, screen)) {
			DiplomacyForm::close_form(cx, id);
			return 1;
		}
		let f = form(cx, id);
		if milliseconds().wrapping_sub(f.fade_time) > 0x32 && f.advice_fades != 0 {
			let shade = if f.advice_shade + 0x33 > 0xff {
				0xff
			} else {
				f.advice_shade + 0x33
			};
			form_mut(cx, id).advice_shade = shade;
			if shade == 0xff {
				let f = form_mut(cx, id);
				f.advice_fades = 0;
				f.advice_shade = 0;
				f.advice_stays = 0;
				// The original reads the other party at the global form's.
				let global = cx.ui.diplomacy_form.id;
				let other = form(cx, global).other;
				AdvisorWords::say(cx, other);
				play_sound_effect(&mut cx.rules(), 0x13);
				dispatch::paint(cx, id);
				form_mut(cx, id).advice_time = milliseconds();
			}
			form_mut(cx, id).drawn_advice = 1;
		}
		let f = form(cx, id);
		let stands = (f.advice_stays as u32)
			.wrapping_mul(10000)
			.wrapping_add(5000);
		if milliseconds().wrapping_sub(f.advice_time) > stands && f.advice_fades == 0 {
			let f = form_mut(cx, id);
			f.advice_fades = 1;
			f.fade_time = milliseconds();
		}
		1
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
		if let Some(music) = cx.gs.map_music {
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
			let theme = (if late { 2u32 } else { 0 }) + (if war { 0 } else { 1 });
			// A culture group past the five that the table has is none of
			// its tunes.
			let name = 5u32.wrapping_mul(theme).wrapping_add(group as u32);
			let path = diplomacy_music_names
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
		window_open(cx, id, how);
	}

	/// The window left (0x00505da0, slot 0x170, which close_form and the
	/// network's messages call): no longer open, its modal run ended and its
	/// window closed, the map's music back and the tune faded, the leader's
	/// art closed unless `keep_art`. In a network game also the table
	/// cleared, a meeting's deals ended, and the lists of what can be traded
	/// and said made anew.
	pub fn leave(cx: &mut UiCx<'_>, id: WindowId, keep_art: u8) {
		form_mut(cx, id).is_open = 0;
		dispatch::end_modal(cx, id);
		window_close(cx, id);
		if let Some(music) = cx.gs.map_music {
			Sound::fade(cx.es, music, !0, 0, 2000);
		}
		let tune = cx.gs.diplomacy_music;
		SoundProxy::fade_out(cx.es, tune, 2000);
		if keep_art == 0 {
			DiplomacyForm::with_leader(cx, id, |cx, leader| leader.close(cx));
		}
		if !is_multiplayer(cx.gs) {
			return;
		}
		// A network game's screen stays as it is for the next audience: the
		// table cleared, the meeting's deals ended, and its lists made anew.
		let mp = &mut cx.gs.mp_object;
		mp.in_audience = 0;
		mp.we_have_not_accepted = 1;
		mp.they_have_not_accepted = 1;
		let f = form_mut(cx, id);
		f.their_proposal = 0;
		let other = f.other as usize;
		f.their_offers[other].clear();
		f.our_offers[other].clear();
		if f.meeting != 0 {
			DiplomacyForm::end_meeting(cx, id);
		}
		let f = form_mut(cx, id);
		f.first_their_offer = 0;
		f.first_our_offer = 0;
		DiplomacyForm::assemble_tradable_items(cx, id);
		DiplomacyForm::reset_our_message_choices(cx, id);
	}

	/// Whether the player leaves a meeting, or with war declared, on
	/// `other` (0x0050dbc0): a popup says that it cannot where a treaty
	/// binds the two [guess: an alliance], else asks.
	pub fn confirm_war(cx: &mut UiCx<'_>, id: WindowId, other: i32) -> bool {
		let _ = id;
		frame_popup(cx, |cx, popup| {
			let ask = |cx: &mut UiCx<'_>, key: &[u8]| {
				set_script_text(cx, popup, key, !0u32 as i32, 0);
				Popup::show(cx, popup, 0, None)
			};
			// An alliance [guess: the treaties' bit 4] with the other forbids
			// it.
			let screen = cx.ui.screen_player();
			if cx.gs.players[screen as usize].treaties[other as usize] & 4 != 0 {
				ask(cx, ui_literals::str_cant_confirm_war.get());
				return false;
			}
			ask(cx, ui_literals::str_confirm_war.get()) != 1
		})
	}

	/// The player whom `me` talks to, as a popup asks (0x0050df80, for the
	/// player's own command): of the others in the game that it has met,
	/// each with its formal name and whether the two are at war; the one
	/// chosen, or -1 where there is none to choose.
	pub fn choose_player(cx: &mut UiCx<'_>, id: WindowId, me: i32) -> i32 {
		let _ = id;
		frame_popup(cx, |cx, popup| {
			cx.ui.popup_player_list = 6;
			let script = cx.ui.script_path.view().to_vec();
			Popup::form_set_text(
				cx,
				popup,
				&script,
				str_pick_whom.get(),
				-1,
				None,
				0x40,
				None,
			);
			let mut any = false;
			// Each other player in the game whom it has met: the
			// civilization's formal name, then at war or at peace with it.
			for p in 1..32 {
				if p == me {
					continue;
				}
				if !in_game(cx, p) {
					continue;
				}
				if cx.gs.players[me as usize].contact[p as usize] & Player::has_contact == 0 {
					continue;
				}
				cx.es.temp_str.chars[0] = 0;
				let name = Player::civ_formal_name(&mut cx.rules(), p);
				cx.es.temp_str.append(&name);
				let war = cx.gs.players[me as usize].at_war[p as usize] != 0;
				cx.es.temp_str.append(literals::str_space.get());
				cx.es.temp_str.append(literals::str_open_paren.get());
				let label = label_at(
					cx,
					if war {
						labels::at_war
					} else {
						labels::at_peace
					},
				);
				cx.es.temp_str.append(&label);
				cx.es.temp_str.append(literals::str_close_paren.get());
				let text = cx.es.temp_str.view().to_vec();
				let choices = cx.ui.windows.part::<Popup>(popup).choices_id();
				PopupChoices::add_choice(cx, choices, Some(&text), p);
				any = true;
			}
			if !any {
				return -1;
			}
			let chosen = Popup::show(cx, popup, 0, None);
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
		const size: usize = 0x134;
		let chat = form(cx, id).chat.id;
		let typed = cx.ui.windows.part::<TextField>(chat).text_bytes().to_vec();
		if typed == literals::str_none.get() {
			return;
		}
		let mut copy = civ3_base::FixedString::<0x105>::new();
		copy.assign(&typed);
		TextField::set_text(cx, chat, Some(&mut literals::str_none.get().to_vec()));
		// The message (ChatMessage): its head, and past it the player and
		// the text, made once and made again for the second send.
		let mut head = MessageHead::default();
		let mut body = [0u8; size - head_size as usize + 5];
		// To the player's own slot, then to the other's.
		for own in [true, false] {
			let me = cx.ui.screen_player();
			crate::net::message::make(cx, &mut head, MessageKind::chat, size as u32, 0, to_all);
			cstr::copy(&mut body[4..], copy.view());
			body[0..4].copy_from_slice(&me.to_le_bytes());
			let player = if own {
				cx.ui.screen_player()
			} else {
				form(cx, id).other
			};
			let slot = crate::net::mp_queries::slot_of_player(cx, player);
			let sent = size - head_size as usize;
			crate::net::layer_state::message_send(cx, slot, &mut head, &body[..sent], 8);
		}
	}

	/// A key (0x005072f0, slot 0x8c). Escape and Return close the screen, a
	/// meeting or a declared war only once the player confirms it; with a
	/// person in a network game Escape ends the audience for both and
	/// Return sends the chat's line, as the character 0x60 does anywhere in
	/// a network game, and with those keys the characters h, a and n send
	/// an expression of the player's instead [guess]. 1.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: i32, key: i32) -> i32 {
		if key == 0x1b || key == 0xd {
			let other = form(cx, id).other;
			let send = |cx: &mut UiCx<'_>, expression: i32| {
				let me = cx.ui.screen_player();
				crate::net::senders::send_expression(cx, me, other, expression);
				1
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
						crate::net::senders::send_end_audience(cx, other, true);
					} else {
						DiplomacyForm::close_form(cx, id);
					}
					return 1;
				}
				if is_multiplayer(cx.gs) {
					DiplomacyForm::send_chat(cx, id);
					return 1;
				}
			} else {
				let f = form(cx, id);
				let asks = f.meeting != 0 || f.outcome == 5;
				// Leaving a meeting, or with war declared, asks first.
				if !asks || DiplomacyForm::confirm_war(cx, id, other) {
					DiplomacyForm::close_form(cx, id);
				}
			}
		}
		if character == 0x60 && is_multiplayer(cx.gs) {
			DiplomacyForm::send_chat(cx, id);
		}
		1
	}

	/// A key's press or release (0x00507290, slot 0x148): Tab's, the voice
	/// chat's key, starts the player's transmission to the other and ends
	/// it; then the window's.
	pub fn route_key(cx: &mut UiCx<'_>, id: WindowId, key: i32, down: u32) {
		// Tab is the voice chat's key: held, the player talks to the other.
		if key == 9 {
			if down != 0 {
				let other = form(cx, id).other;
				let player = cx.ui.mp_player_record(other as u32).id;
				voice_transmit_to(player);
				Window::route_key(cx, id, 9, down);
				return;
			}
			crate::net::layer_state::voice_transmit_stop();
		}
		Window::route_key(cx, id, key as u32, down);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0 (0x00504670): the
	/// destructor, and the storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		DiplomacyForm::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)` (0x0051c990): its surface's part's
	/// deleting destructor, which reaches the form's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		DiplomacyForm::delete_instance(cx, id, flags);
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
		let f = form_mut(cx, id);
		f.mode = 1;
		f.trade_state = 1;
		f.other = -1;
		f.messages_said = 0;
		f.drawn = 0;
		f.drawn_choices = 0;
		f.drawn_theirs = 0;
		f.drawn_ours = 0;
		f.drawn_table = 0;
		f.drawn_advice = 0;
		f.drawn_expressions = 0;
		f.is_open = 0;
		f.meeting = 0;
		f.outcome = 0;
		f.hovered_choice = -1;
		f.hovered_ours = -1;
		f.hovered_theirs = -1;
		f.hovered_their_offer = -1;
		f.hovered_our_offer = -1;
		f.first_ours = 0;
		f.first_theirs = 0;
		f.first_their_offer = 0;
		f.first_our_offer = 0;
		f.first_deal = 0;
		f.fade_time = 0;
		f.advice_shade = 0;
		f.advice_time = 0;
		f.advice_fades = 0;
		f.their_proposal = 0;
		f.leader_time = 0;
		f.advice_stays = 0;
		f.can_say = [0; 7];
		for k in 0..DiplomacyForm::category_count as usize {
			f.expanded[k] = 0;
			f.our_open[k] = 0;
			f.their_open[k] = 0;
			f.our_counts[k] = 0;
			f.their_counts[k] = 0;
		}
		for p in 0..32 {
			f.their_offers[p].clear();
			f.our_offers[p].clear();
		}
		f.our_choices.clear();
		f.their_message = -1;
		f.their_message_arg = 0;
		f.their_message_lines = 0;
		// The categories' names, each tradable on both sides; each list's
		// items on neither and offered by none, as many as its kind has.
		let items = |list: &mut Option<Vec<crate::diplomacy_form::TradableItem>>,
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
		items(&mut f.categories, DiplomacyForm::category_count, 1);
		const counts: [i32; 11] = [3, 32, 32, 2, 32, 0, 0, 2, 0, 0x200, 0x2000];
		for k in 0..DiplomacyForm::category_count {
			let count = if k == DiplomacyForm::strategic_resources || k == DiplomacyForm::luxuries {
				resources
			} else if k == DiplomacyForm::technologies {
				techs
			} else {
				counts[k as usize]
			};
			items(&mut f.items[k as usize], count, 0);
		}
		f.book_cursor = 0;
	}

	/// The meeting ended (0x00517150): no longer meeting, and the deals
	/// between the two that it left ended on both sides, or in a network
	/// game sent to end.
	pub fn end_meeting(cx: &mut UiCx<'_>, id: WindowId) {
		form_mut(cx, id).meeting = 0;
		let other = form(cx, id).other;
		let screen = cx.ui.screen_player();
		if is_multiplayer(cx.gs) {
			crate::net::senders::send_end_deals(cx, screen, other);
			return;
		}
		Player::end_deal_item(&mut cx.rules(), screen, other, 0, 0, 0);
		let screen = cx.ui.screen_player();
		Player::end_deal_item(&mut cx.rules(), other, screen, 0, 0, 0);
	}

	/// The screen's idle (0x0051b4e0, which the window's run takes): the
	/// global form's parts drawn since it last ran put on the screen
	/// (0x0051b270). Where the window is shown, the leader's art first drawn
	/// anew into its surface and that copied onto the form's; then the
	/// messages pumped. The whole window where it was drawn whole, else each
	/// part drawn again (the player's choices, taller in a trade, their
	/// list, ours, both shorter by the chat in a network game with a person,
	/// the table, the advisor's words and the expressions, whose height is
	/// the radio buttons') and always the leader's. The flags cleared; 1.
	pub fn show_drawn(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		if Window::shown(cx, id) != 0 {
			let leader_surface = SurfaceAt::Engine(form(cx, id).leader_surface.0);
			let since = form(cx, id).leader_time;
			let time = DiplomacyForm::with_leader(cx, id, |cx, leader| {
				leader.draw(cx, since, leader_surface)
			});
			form_mut(cx, id).leader_time = time;
			copy_leader(cx, id);
		}
		pump_messages_idle(cx);
		let surface = surface_of(id);
		let show = |cx: &mut UiCx<'_>, x: i32, y: i32, width: i32, height: i32| {
			Window::redraw(cx, id, x, y, width, height, 0);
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
			dispatch::present(cx, id);
		} else {
			if form(cx, id).drawn_choices != 0 {
				let mode = form(cx, id).mode;
				let trading = if mode == 2 || mode == 3 { 0x8a } else { 0 };
				let first = line_height(cx, surface);
				let rows = 3 * first + line_height(cx, surface);
				show(cx, 0x130, 0x15e, 0x1a8, 3 * rows + trading);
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
		let f = form_mut(cx, id);
		f.drawn = 0;
		f.drawn_choices = 0;
		f.drawn_theirs = 0;
		f.drawn_ours = 0;
		f.drawn_table = 0;
		f.drawn_advice = 0;
		f.drawn_expressions = 0;
		1
	}

	/// The leader's art lent out of the form to `f`, which takes the context
	/// beside it, and put back.
	pub(crate) fn with_leader<T>(
		cx: &mut UiCx<'_>,
		id: WindowId,
		f: impl FnOnce(&mut UiCx<'_>, &mut crate::leader_art::LeaderArt) -> T,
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
		from.copy_at(calls.es(), Some(onto), 0x19b, 0x3b)
	});
}

/// (0x0051b4e0) The diplomacy screen's modal loop's poll: the global form
/// shown drawn.
pub fn diplomacy_form_idle(cx: &mut UiCx<'_>) -> u32 {
	let form = cx.ui.diplomacy_form.id;
	DiplomacyForm::show_drawn(cx, form) as u32
}

/// The modal loop's poll of the diplomacy screen's run.
pub(crate) const idle: ModalPoll = ModalPoll::diplomacy_form_idle;

/// The voice chat's transmission aimed at the session's player `id`
/// (0x0049bd20): DVERR_NOTINITIALIZED, as voice is never up in the
/// remaster.
pub fn voice_transmit_to(id: u32) -> u32 {
	let _ = id;
	hr::voice_not_initialized
}

impl MessageNode {
	/// Slot 0 (0x0051c8d0), its scalar deleting destructor: the node's
	/// destructor does nothing; with bit 0 it is freed from its list's
	/// nodes.
	pub fn delete_with(list: &mut MessageList, node: MessageNodeRef, flags: u32) {
		message_node_delete(list, node, flags);
	}
}

/// The node's deleting destructor (0x0051c8d0): freed for bit 0.
pub fn message_node_delete(list: &mut MessageList, node: MessageNodeRef, flags: u32) {
	if flags & 1 != 0 {
		list.nodes.remove(node);
	}
}

/// The list's deleting destructor (0x0051c8f0), which deletes its nodes; a
/// list is always its form's member, which the form's storage frees.
pub fn message_list_delete(list: &mut MessageList, flags: u32) {
	list.clear();
	let _ = flags;
}

/// A choice appended to the list (0x0051c860): a node of the message, its
/// argument and its lines, of the screen's node class.
pub fn message_list_append(list: &mut MessageList, message: i32, arg: i32, lines: i32) {
	let node = list.nodes.insert(MessageNode {
		vtable: MessageNode::class_vtable,
		item: [message, arg, lines],
		next: None,
		prev: None,
	});
	if let Some(tail) = list.tail {
		list.nodes[tail].next = Some(node);
		list.nodes[node].prev = list.tail;
		list.tail = Some(node);
	} else {
		list.head = Some(node);
		list.tail = Some(node);
	}
	list.count += 1;
}

impl MessageList {
	/// Its nodes deleted through their vtable, and it emptied, as the screen
	/// does it inline.
	pub fn clear(&mut self) {
		let mut node = self.head;
		while let Some(at) = node {
			let next = self.nodes[at].next;
			MessageNode::delete_with(self, at, 1);
			node = next;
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
