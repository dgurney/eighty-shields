//! The diplomacy screen's life, its words, the lists of what can be
//! traded and said, and its run with a player.

use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::text::cstr;
use civ3_base::x86::divide_error;
use civ3_core::timer::milliseconds;
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::{RegionMap, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::city::find_city;
use civ3_game::interface::Network;
use civ3_game::labels;
use civ3_game::map::map::neighbor_offset;
use civ3_game::map::occupancy::combat_occupier_at;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::{Player, TripleList};
use civ3_game::state::scenario;

use crate::advisors::AdvisorWords;
use crate::controls::window::window_refresh;
use crate::diplomacy::diplomacy_window::{idle, message_list_append, radio_height};
use crate::diplomacy_form::{DiplomacyForm, MessageList, TradableLabel};
use crate::diplomacy_text::{
	form, form_mut, is_person, items_of, line_height, offers, offers_mut, set_font, surface_of,
	temp, temp_append, temp_clear,
};
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::main::main_screen::{frame_popup, label_at};
use crate::main_screen::MainGui;
use crate::popup::Popup;
use crate::popup::popup::get_popup_form;
use crate::popup::popup_reset::close_popups;
use crate::state::UiCx;
use crate::text_field::TextField;
use crate::{dispatch, source_literals as ui_literals};
use civ3_base::literals::source as literals;

/// The wrapping's width of the other party's words and the player's.
const words_width: i32 = 0x1a8;

/// A text parameter `index` of `text`, the defaults' gender and plural.
fn param(cx: &mut UiCx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

/// The text of a line of the text buffer (the label of a list's item or a
/// mood's name), as the text buffer's check gives it: null its start, and
/// none for a pointer past it (the generated name's marker), which the
/// original then reads as a string.
pub(crate) fn buffer_text(cx: &UiCx<'_>, label: TradableLabel) -> Vec<u8> {
	let at = match label {
		TradableLabel::None => None,
		TradableLabel::Named(at) => Some(at),
		TradableLabel::Generated => return Vec::new(),
	};
	match cx.es.text_buffer.check_ptr(at) {
		Some(text) => cx.es.text_buffer.text(text).to_vec(),
		None => Vec::new(),
	}
}

/// The lines that the text buffer's text takes at the words' width, each
/// wrapped by itself (surface_wrap_line from its start until none is left).
fn wrapped_lines(cx: &mut UiCx<'_>, surface: SurfaceAt) -> i32 {
	let text = temp(cx);
	let mut at = Some(0usize);
	let mut lines = 0;
	while let Some(from) = at {
		at = surface_wrap_line(cx, surface, Some(&text[from..]), words_width).map(|n| from + n);
		lines += 1;
	}
	lines
}

/// The next line of `text` that fits in `width` (0x0050ea50), or none for no
/// text: the surface's wrapping from the text's start, with the width's own
/// argument slot for the wrapping to write its line's width back to. It
/// answers where the next line starts in `text`.
pub fn surface_wrap_line(
	cx: &mut UiCx<'_>,
	surface: SurfaceAt,
	text: Option<&[u8]>,
	input_width: i32,
) -> Option<usize> {
	let text = text?;
	cx.ui.text_flow.used = 0;
	let mut width = input_width;
	let length = cstr::len(text) as u32;
	Surface::wrap_text(cx, surface, text, &mut width, length)
}

impl DiplomacyForm {
	/// The constructor (0x00504450), of the global diplomacy_form alone: the
	/// form, its members (the table's lists of offers, the player's choices,
	/// its list's constructor inlined in the original, the boxes, the art,
	/// the leader's surface and head and the text field), then its own
	/// vtables; no categories or items yet and no path read, then the
	/// reset.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		let f = form_mut(cx, id);
		for list in f.their_offers.iter_mut().chain(f.our_offers.iter_mut()) {
			*list = TripleList::new();
		}
		f.our_choices = MessageList {
			vtable: MessageList::class_vtable,
			..MessageList::default()
		};
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<DiplomacyForm>(id).boxes = RegionMap::new(graphics, calls);
		});
		for sprite in sprites(cx, id) {
			cx.es.sprites[sprite] = Sprite::new();
		}
		let leader_surface = form(cx, id).leader_surface.0;
		cx.engine(|calls, _| {
			let surface = Surface::new(calls);
			calls.es().surfaces[leader_surface] = surface;
		});
		DiplomacyForm::with_leader(cx, id, |cx, leader| leader.construct(cx));
		let chat = form(cx, id).chat.id;
		TextField::construct(cx, chat);
		set_vtables(cx, id);
		let f = form_mut(cx, id);
		f.categories = None;
		for items in f.items.iter_mut() {
			*items = None;
		}
		for path in f.paths.iter_mut() {
			path.chars[0] = 0;
		}
		DiplomacyForm::reset_form(cx, id);
	}

	/// The destructor: the vtables, the tradable items' lists freed, its
	/// members from the last (the edit field, the leader, the surface, the
	/// sprites, the boxes, the messages the player can say, each node
	/// deleted, and the lists of offers), then the form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		let f = form_mut(cx, id);
		f.categories = None;
		for items in f.items.iter_mut() {
			*items = None;
		}
		let chat = form(cx, id).chat.id;
		TextField::destruct(cx, chat);
		DiplomacyForm::with_leader(cx, id, |cx, leader| leader.destruct(cx));
		let leader_surface = form(cx, id).leader_surface.0;
		cx.engine(|calls, _| {
			calls.with_surface(leader_surface, |calls, s| s.destruct(calls));
		});
		for sprite in sprites(cx, id).into_iter().rev() {
			let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
			lent.destruct(cx.es);
			cx.es.sprites[sprite] = lent;
		}
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<DiplomacyForm>(id)
				.boxes
				.destruct(graphics, calls);
		});
		let f = form_mut(cx, id);
		f.our_choices.clear();
		for list in f.our_offers.iter_mut().rev() {
			list.destruct();
		}
		for list in f.their_offers.iter_mut().rev() {
			list.destruct();
		}
		Form::destruct(cx, id);
	}

	/// The offers of `list` as the text parameter `index` (0x0050ea80): up to
	/// six items' texts (deal_item_text), without peace's (kind 0, item 0)
	/// where `skip_peace`, joined by commas and the label "and": "a and b",
	/// "a, b, and c". The text is built in the frame's 0x100 bytes below the
	/// entry esp.
	pub fn param_offers(
		cx: &mut UiCx<'_>,
		id: WindowId,
		index: u32,
		list: &TripleList,
		skip_peace: u8,
	) {
		// The text, where the original's frame has it. deal_item_text appends
		// without a bound, as the original's does, so each item is made in a
		// buffer of its own past the text's 0x100 bytes, and the text taken
		// from it at once, cut to the text: the original's runs on over its
		// frame, which only long labels.txt texts make. Once the text is full
		// nothing after changes it, so no more is made.
		let mut text = FixedString::<0x100>::new();
		let mut room: Vec<u8> = Vec::new();
		let full = |text: &FixedString<0x100>| text.size() + 1 == FixedString::<0x100>::CAPACITY;
		let peace = |item: &[i32; 3]| skip_peace != 0 && item[0] == 0 && item[1] == 0;
		let items = items_of(list);
		let mut count = list.count;
		if skip_peace != 0 {
			for item in &items {
				if peace(item) {
					count -= 1;
				}
			}
		}
		count = count.min(6);
		let mut shown = 0;
		for item in &items {
			if full(&text) {
				break;
			}
			if !peace(item) {
				DiplomacyForm::deal_item_text(cx, id, &mut room, item[0], item[1], item[2]);
				text.assign_truncated(&room);
				let mut append = |text: &mut FixedString<0x100>, s: &[u8]| {
					if full(text) {
						return;
					}
					room.extend_from_slice(s);
					text.assign_truncated(&room);
				};
				if count > 2 && shown != count - 1 {
					append(&mut text, literals::str_comma_space.get());
				}
				if count > 1 && shown == count - 2 {
					if count == 2 {
						append(&mut text, literals::str_space.get());
					}
					let and = label_at(cx, labels::and_word);
					append(&mut text, &and);
					append(&mut text, literals::str_space.get());
				}
				shown += 1;
			}
			if shown == count {
				break;
			}
		}
		param(cx, index, &text.view().to_vec());
	}

	/// The other party's words or the player's by the message (0x005161a0):
	/// the AI's below 0x35, the player's from it.
	pub fn print_any_message(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
		if message < 0x35 {
			DiplomacyForm::print_ai_message(cx, id, message, arg);
		} else {
			DiplomacyForm::print_message(cx, id, message, arg);
		}
	}

	/// The other party's words (0x005161c0, C3X's
	/// DiploForm_set_their_message) in the text buffer, in the screen's font
	/// of size 0xe: the AI's line for a message below 0x35, the others' for
	/// the rest; it returns the lines they take at `width`.
	pub fn set_their_message(
		cx: &mut UiCx<'_>,
		id: WindowId,
		message: i32,
		arg: i32,
		width: i32,
	) -> i32 {
		let surface = surface_of(id);
		set_font(cx, surface, 0);
		if message < 0x35 {
			DiplomacyForm::print_ai_message(cx, id, message, arg);
		} else {
			DiplomacyForm::print_message(cx, id, message, arg);
		}
		// Each line's width goes in the argument's slot, whose address the
		// wrapping takes (the original's; thiscall pops it).
		let text = temp(cx);
		let mut at = Some(0usize);
		let mut lines = 0;
		loop {
			let mut room = width;
			if let Some(from) = at {
				cx.ui.text_flow.used = 0;
				let rest = &text[from..];
				at = Surface::wrap_text(cx, surface, rest, &mut room, rest.len() as u32)
					.map(|n| from + n);
			}
			lines += 1;
			if at.is_none() {
				break;
			}
		}
		lines
	}

	/// The screen closed (0x0050d830, C3X's DiploForm_close): the two
	/// parties' deals in progress ended (sent in a network game), the war
	/// the player declared declared, or, where the other took offence, its
	/// count of that raised and its roll to declare war made; in a network
	/// game with a person on the other side, the chat field emptied; unless
	/// its mode is 2, the offers of both sides deleted; then the window
	/// closed and the message log refreshed.
	pub fn close_form(cx: &mut UiCx<'_>, id: WindowId) {
		if form(cx, id).meeting != 0 {
			DiplomacyForm::end_meeting(cx, id);
		}
		let other = form(cx, id).other;
		let outcome = form(cx, id).outcome;
		if outcome == 5 {
			let me = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				cx.ui.send_war(cx.gs, cx.es, me, other);
			} else {
				Player::declare_war(&mut cx.rules(), me, other, 0);
			}
		} else if outcome == 1 {
			let me = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				let n = cx.gs.players[other as usize].relations[me as usize][8];
				cx.ui.send_relation(cx.gs, cx.es, other, me, 8, n + 1);
			} else {
				let offended = &mut cx.gs.players[other as usize].relations[me as usize][8];
				*offended += 1;
			}
			if is_multiplayer(cx.gs) {
				cx.gs.mp_object.online_rand_noise = 1;
			}
			let me = cx.ui.screen_player();
			if Player::roll_to_declare_war(cx.gs, other, me) != 0 {
				if is_multiplayer(cx.gs) {
					cx.ui.send_war(cx.gs, cx.es, other, me);
				} else {
					Player::declare_war(&mut cx.rules(), other, me, 0);
				}
			}
			if is_multiplayer(cx.gs) {
				cx.gs.mp_object.online_rand_noise = 0;
			}
		}
		if is_multiplayer(cx.gs) && is_person(cx, other) {
			let chat = form(cx, id).chat.id;
			TextField::set_text(cx, chat, Some(&mut literals::str_none.get().to_vec()));
		}
		if form(cx, id).mode != 2 {
			let f = form_mut(cx, id);
			f.their_proposal = 0;
			// Each side's offers to the other deleted, the lists emptied.
			let other = f.other as usize;
			f.their_offers[other].clear();
			f.our_offers[other].clear();
			if f.meeting != 0 {
				DiplomacyForm::end_meeting(cx, id);
			}
			let f = form_mut(cx, id);
			f.first_their_offer = 0;
			f.first_our_offer = 0;
		}
		dispatch::leave(cx, id, 0);
		let gui = cx.ui.main_gui();
		window_refresh(cx, gui);
	}

	/// The player's choices of what to say anew (0x00516260, C3X's
	/// DiploForm_reset_our_message_choices), each with the lines its text
	/// takes at the width of 0x1a8, by the screen's mode: meeting (1),
	/// trading (2), the other's proposal (3) or its demand (4). Then, unless
	/// the other is a person: in a trade of two filled sides that the screen
	/// has not yet asked about, the AI's answer; otherwise the foreign
	/// advisor's word, the screen's sound (0x13) and the time it opened; and
	/// the AI's mood.
	pub fn reset_our_message_choices(cx: &mut UiCx<'_>, id: WindowId) {
		form_mut(cx, id).our_choices.clear();
		let surface = surface_of(id);
		// A choice measured by the words' own setting, or, for some, by
		// printing it in the font of size 0xe and counting the lines it wraps
		// to.
		let add = |cx: &mut UiCx<'_>, message: i32, arg: i32| {
			let lines = DiplomacyForm::set_their_message(cx, id, message, arg, words_width);
			message_list_append(&mut form_mut(cx, id).our_choices, message, arg, lines);
		};
		let add_counted = |cx: &mut UiCx<'_>, message: i32| {
			set_font(cx, surface, 0);
			DiplomacyForm::print_any_message(cx, id, message, 0);
			let lines = wrapped_lines(cx, surface);
			message_list_append(&mut form_mut(cx, id).our_choices, message, 0, lines);
		};
		let me = |cx: &UiCx<'_>| cx.ui.screen_player();
		let other = form(cx, id).other;
		let at_peace_without_alliance = |cx: &UiCx<'_>| {
			let p = &cx.gs.players[me(cx) as usize];
			p.treaties[other as usize] & 4 == 0 && p.at_war[other as usize] == 0
		};
		match form(cx, id).mode {
			1 => {
				// Meeting.
				add(cx, 0x3f, 0);
				if cx.gs.players[me(cx) as usize].at_war[other as usize] == 0 {
					if form(cx, id).can_say[0] != 0 {
						let p = me(cx);
						let mut need = cx.gs.players[p as usize].city_count * 16;
						let wonders = Player::count_wonders_with_small_flag(cx.gs, p, 8, None);
						if wonders > 0 {
							need += 1000 / wonders;
						}
						let player = &cx.gs.players[p as usize];
						if player.gold_rest + player.gold_key < need {
							add(cx, 0x41, 0);
						}
					}
					if form(cx, id).can_say[1] != 0 && Player::can_trade_maps(cx.gs, me(cx), other)
					{
						let p = me(cx);
						if Player::map_value(cx.gs, p, other, false) > 0 {
							add(cx, 0x42, 0);
						}
					}
					if form(cx, id).can_say[6] != 0 {
						let contact = cx.gs.players[me(cx) as usize].contact[other as usize];
						if contact & 0x10 != 0 {
							add(cx, 0x47, 0);
						} else if form(cx, id).can_say[5] != 0 && contact & 8 != 0 {
							add(cx, 0x46, 0);
						}
					}
				} else {
					if form(cx, id).can_say[2] != 0 {
						let found = threatened_city(cx, me(cx), other);
						add(cx, 0x43, found);
					}
					if form(cx, id).can_say[3] != 0 {
						add(cx, 0x44, 0);
					}
				}
				if at_peace_without_alliance(cx) {
					add(cx, 0x4c, 0);
				}
				add(cx, 0x4d, 0);
			}
			2 => {
				// Trading.
				if form(cx, id).trade_state == 1 {
					if offers(cx, id, false).count != 0 {
						if offers(cx, id, true).count == 0 {
							add(cx, 0x38, 0);
							add(cx, 0x39, 0);
						} else if form(cx, id).their_proposal != 0 {
							add(cx, 0x35, 0);
							add(cx, 0x36, 0);
						} else {
							add(cx, 0x3a, 0);
							// Only items of the kinds below 3 on both sides.
							let small = [false, true].iter().all(|&ours| {
								items_of(offers(cx, id, ours))
									.iter()
									.all(|item| item[0] < 3)
							});
							if small {
								add(cx, 0x3b, 0);
							}
						}
					} else if offers(cx, id, true).count != 0 {
						add(cx, 0x3c, 0);
						add(cx, 0x3d, 0);
					}
				}
				add(cx, 0x3e, 0);
			}
			3 => {
				// Their proposal.
				let f = form(cx, id);
				if f.outcome == 1 {
					add_counted(cx, 0x48);
					add(cx, 0x49, 0);
				} else if f.their_message == 5 {
					add(cx, 0x3f, 0);
					add(cx, 0x40, 0);
				} else {
					add(cx, 0x35, 0);
					add_counted(cx, 0x36);
					if form(cx, id).outcome == 0 {
						add(cx, 0x37, 0);
					}
				}
				add(cx, 0x4d, 0);
			}
			4 => {
				// Their demand.
				let passage = |cx: &mut UiCx<'_>| {
					if form(cx, id).can_say[4] != 0
						&& Player::can_sign_passage(cx.gs, me(cx), other, 1)
					{
						add_counted(cx, 0x45);
					}
				};
				let outcome = form(cx, id).outcome;
				if outcome == 4 {
					add(cx, 0x4a, 0);
					passage(cx);
				} else if outcome == 5 {
					add_counted(cx, 0x4b);
					passage(cx);
				}
				if at_peace_without_alliance(cx) {
					add_counted(cx, 0x4c);
				}
				add_counted(cx, 0x4d);
			}
			_ => {}
		}
		let person = is_person(cx, other);
		let f = form(cx, id);
		if !person
			&& f.mode == 2
			&& f.their_proposal == 0
			&& offers(cx, id, false).count != 0
			&& offers(cx, id, true).count != 0
		{
			DiplomacyForm::ai_answer(cx, id);
		} else {
			form_mut(cx, id).advice_stays = 0;
			AdvisorWords::say(cx, other);
			play_sound_effect(&mut cx.rules(), 0x13);
			form_mut(cx, id).advice_time = milliseconds();
		}
		if !is_person(cx, other) {
			DiplomacyForm::ai_mood(cx, id);
		}
	}

	/// One side's list of what it can trade (0x00518aa0, C3X's
	/// DiploForm_draw_tradeable_items), ours for `whose` 2, theirs else, in
	/// the font of size 0xe: the arrows where it scrolls; then from its first
	/// row shown, each of the 11 categories that is open (its name, the
	/// side's treasury for gold, its icon of expanded or not) and, under an
	/// expanded one, its items that the side has and has not offered (their
	/// names, a player's civilization's noun, or the side's copies of a
	/// resource to spare), grey where they cannot be traded or the trade
	/// ended, the selected row coloured; until the list's room, less the
	/// chat's lines in a network game with a person, is full.
	pub fn draw_tradeable_items(cx: &mut UiCx<'_>, id: WindowId, whose: i32) {
		const name: &str = "DiplomacyForm::draw_tradeable_items";
		let surface = surface_of(id);
		let ours = whose == 2;
		// The side's columns: the text's and the icons'.
		let x = if ours { 0x319 } else { 0x2c };
		let icons_x = if ours { 0x3de } else { 0xf1 };
		let open = |cx: &UiCx<'_>, k: usize| {
			let f = form(cx, id);
			(if ours { f.our_open[k] } else { f.their_open[k] }) != 0
		};
		let expanded = |cx: &UiCx<'_>, k: usize| form(cx, id).expanded[k] != 0;
		let count = |cx: &UiCx<'_>, k: usize| {
			let f = form(cx, id);
			if ours {
				f.our_counts[k]
			} else {
				f.their_counts[k]
			}
		};
		let first = |cx: &UiCx<'_>| {
			let f = form(cx, id);
			if ours { f.first_ours } else { f.first_theirs }
		};
		let selected = |cx: &UiCx<'_>| {
			let f = form(cx, id);
			if ours {
				f.hovered_ours
			} else {
				f.hovered_theirs
			}
		};
		// The room of the list, less where a network game with a person
		// shows the expressions, four radio buttons high.
		let room = |cx: &UiCx<'_>, full: i32, with_expressions: i32| {
			if is_multiplayer(cx.gs) && crate::diplomacy_text::with_person(cx, id) {
				(with_expressions as u32).wrapping_sub((radio_height(cx) as u32).wrapping_mul(4))
					as i32
			} else {
				full
			}
		};
		set_font(cx, surface, 0);
		let mut rows = 0;
		for k in 0..11 {
			if !open(cx, k) {
				continue;
			}
			rows += 1;
			if expanded(cx, k) {
				rows += count(cx, k);
			}
		}
		// The arrows: up where it scrolled, down where rows are left below.
		let arrows_x = if ours { 0x2e7 } else { 0x105 };
		if first(cx) > 0 {
			let up = form(cx, id).up_arrow.0;
			draw_sprite(cx, up, surface, arrows_x, 0x236);
		}
		{
			let full = room(cx, 0x182, 0x193);
			let height = line_height(cx, surface);
			if height == 0 || (height == -1 && full == i32::MIN) {
				divide_error(name);
			}
			rows -= full / height;
			if first(cx) < rows {
				let down = form(cx, id).down_arrow.0;
				draw_sprite(cx, down, surface, arrows_x, 0x24e);
			}
		}
		let overflows = |cx: &mut UiCx<'_>, y: i32| {
			let limit = room(cx, 0x266, 0x277);
			y > limit - line_height(cx, surface)
		};
		// A row's colour: grey in a trade that ended (trade_state 2) or
		// where it cannot be traded, blue where selected, else black.
		let color = |cx: &mut UiCx<'_>, grey: bool, row: i32| {
			let colour = if grey {
				0x8000_4210
			} else if selected(cx) == row - first(cx) {
				0x8000_001f
			} else {
				0x8000_0000
			};
			crate::diplomacy_text::style(cx, surface, colour);
		};
		let mut y = 0xe4;
		let mut row = 0;
		let me_or_other = |cx: &UiCx<'_>| {
			if ours {
				cx.ui.screen_player()
			} else {
				form(cx, id).other
			}
		};
		for k in 0..11usize {
			if open(cx, k) {
				if row >= first(cx) {
					let ended = form(cx, id).trade_state == 2;
					let none = count(cx, k) == 0;
					color(cx, ended || none, row);
					let (icon, at_x) = if expanded(cx, k) && count(cx, k) > 0 {
						(form(cx, id).expanded_icons[k].0, icons_x - 0x25)
					} else {
						(form(cx, id).icons[k].0, icons_x - 0x1c)
					};
					draw_sprite(cx, icon, surface, at_x, y - 2);
					temp_clear(cx);
					let label = form(cx, id)
						.categories
						.as_ref()
						.and_then(|c| c.get(k))
						.map_or(TradableLabel::None, |item| item.label);
					let text = buffer_text(cx, label);
					temp_append(cx, &text);
					if k as i32 == DiplomacyForm::gold {
						// Gold: the side's treasury.
						temp_append(cx, literals::str_space.get());
						temp_append(cx, literals::str_open_paren.get());
						let p = &cx.gs.players[me_or_other(cx) as usize];
						let mut digits = FixedString::<0x50>::new();
						write_decimal(digits.data_mut(), p.gold_rest + p.gold_key);
						temp_append(cx, digits.view());
						temp_append(cx, literals::str_space.get());
						let label = label_at(cx, labels::in_treasury);
						temp_append(cx, &label);
						temp_append(cx, literals::str_close_paren.get());
					}
					crate::diplomacy_text::draw_text(cx, surface, x, y);
					y += line_height(cx, surface);
				}
				row += 1;
				if expanded(cx, k) && !overflows(cx, y) {
					// Its items (12 bytes each: their name at 0, ours and
					// theirs to trade at 4 and 6, tradeable by us and them
					// at 5 and 7, and the bits of the sides that offered
					// them at 8). An item past the category's list ends it.
					let mut j = 0usize;
					let mut shown = 0;
					while shown < count(cx, k) {
						let Some(item) = form(cx, id).item(k as i32, j as i32).copied() else {
							break;
						};
						let index = j;
						j += 1;
						let has = if ours { item.ours } else { item.theirs };
						let bit = if ours { 2 } else { 1 };
						if has == 0 || item.offered & bit != 0 {
							continue;
						}
						if row >= first(cx) {
							let tradable = if ours {
								item.ours_tradable
							} else {
								item.theirs_tradable
							};
							let ended = form(cx, id).trade_state == 2;
							color(cx, ended || tradable == 0, row);
							temp_clear(cx);
							let mut text = Vec::new();
							DiplomacyForm::print_tradable_item_name(
								cx,
								&mut text,
								k as i32,
								index as i32,
								item.label,
							);
							temp_append(cx, &text);
							let k = k as i32;
							if k == DiplomacyForm::alliances
								|| k == DiplomacyForm::embargoes
								|| k == DiplomacyForm::contacts
							{
								// A player's: its civilization's noun.
								temp_append(cx, literals::str_space.get());
								let noun = Player::civ_noun(&mut cx.rules(), index as i32);
								temp_append(cx, &noun);
							} else if k == DiplomacyForm::strategic_resources
								|| k == DiplomacyForm::luxuries
							{
								// A resource: the side's copies of it to spare.
								temp_append(cx, literals::str_space.get());
								temp_append(cx, literals::str_open_paren.get());
								let p = &cx.gs.players[me_or_other(cx) as usize];
								// The array is by GOOD record, which the items
								// are too.
								let spare = p
									.spare_resources
									.as_ref()
									.and_then(|s| s.get(index))
									.copied()
									.unwrap_or(0);
								let mut digits = FixedString::<0x50>::new();
								write_decimal(digits.data_mut(), i32::from(spare));
								temp_append(cx, digits.view());
								temp_append(cx, literals::str_space.get());
								let label = label_at(cx, labels::extra);
								temp_append(cx, &label);
								temp_append(cx, literals::str_close_paren.get());
							}
							crate::diplomacy_text::draw_text(cx, surface, x + 10, y);
							y += line_height(cx, surface);
						}
						row += 1;
						if overflows(cx, y) {
							break;
						}
						shown += 1;
					}
				}
			}
			if overflows(cx, y) {
				return;
			}
		}
	}

	/// What each side can trade assembled (0x0050ec10, C3X's
	/// DiploForm_assemble_tradable_items): of the 11 categories (the
	/// treaties, alliances and embargoes against a third, the maps, contact
	/// with a third, the strategic and the luxury resources, gold, the
	/// technologies, the cities but the capitals, and the units of the
	/// captured type in a capital [guess]), each item's having and being able
	/// to trade it on both sides, by the players' rules; while at war or
	/// meeting, only peace unless the player offers it. Then the offers
	/// checked against them (marked offered and counted out, or taken off;
	/// peace that cannot be offered ends the trade and starts over), gold
	/// beyond a treasury taken off, and in a hotseat game an offer unlike
	/// the deals the two keep clears their flags of each other.
	///
	/// An item that its category's list does not hold reads as had and
	/// tradable by neither, and is written nowhere.
	pub fn assemble_tradable_items(cx: &mut UiCx<'_>, id: WindowId) {
		let me = |cx: &UiCx<'_>| cx.ui.screen_player();
		let other = |cx: &UiCx<'_>| form(cx, id).other;
		let in_game = |cx: &UiCx<'_>, p: i32| {
			let player_id = cx.gs.players[p as usize].id;
			cx.gs.game.player_bits & (1u32 << (player_id as u32 & 31)) != 0
		};
		let contact =
			|cx: &UiCx<'_>, p: i32, q: i32| cx.gs.players[p as usize].contact[q as usize] & 1 != 0;
		// An item's four flags: the player has it and can trade it, the other
		// has it and can trade it.
		let set = |cx: &mut UiCx<'_>,
		           k: i32,
		           j: i32,
		           ours: bool,
		           ours_ok: bool,
		           theirs: bool,
		           theirs_ok: bool| {
			if let Some(item) = form_mut(cx, id).item_mut(k, j) {
				item.ours = u8::from(ours);
				item.ours_tradable = u8::from(ours_ok);
				item.theirs = u8::from(theirs);
				item.theirs_tradable = u8::from(theirs_ok);
			}
		};
		// One side's two flags.
		let set_side = |cx: &mut UiCx<'_>, k: i32, j: i32, ours: bool, has: bool, ok: bool| {
			if let Some(item) = form_mut(cx, id).item_mut(k, j) {
				if ours {
					item.ours = u8::from(has);
					item.ours_tradable = u8::from(ok);
				} else {
					item.theirs = u8::from(has);
					item.theirs_tradable = u8::from(ok);
				}
			}
		};
		let clear_offered = |cx: &mut UiCx<'_>, k: i32, j: i32| {
			if let Some(item) = form_mut(cx, id).item_mut(k, j) {
				item.offered = 0;
			}
		};
		// A category's side opened, its count raised.
		let add = |cx: &mut UiCx<'_>, k: i32, ours: bool| {
			let f = form_mut(cx, id);
			if ours {
				f.our_open[k as usize] = 1;
				f.our_counts[k as usize] += 1;
			} else {
				f.their_open[k as usize] = 1;
				f.their_counts[k as usize] += 1;
			}
		};
		let reset = |cx: &mut UiCx<'_>, k: i32| {
			let f = form_mut(cx, id);
			let k = k as usize;
			f.our_open[k] = 0;
			f.their_open[k] = 0;
			f.our_counts[k] = 0;
			f.their_counts[k] = 0;
		};
		let both = |cx: &mut UiCx<'_>, k: i32, j: i32, ok: bool| {
			set(cx, k, j, ok, ok, ok, ok);
			if ok {
				add(cx, k, true);
				add(cx, k, false);
			}
		};
		loop {
			// While at war or meeting, nothing but peace unless the player
			// offers it (an offer of kind 0, id 0).
			let talking = cx.gs.players[me(cx) as usize].at_war[other(cx) as usize] != 0
				|| form(cx, id).meeting != 0;
			let mut blocked = talking;
			if talking
				&& items_of(offers(cx, id, true))
					.iter()
					.any(|item| item[0] == 0 && item[1] == 0)
			{
				blocked = false;
			}
			// 0: the treaties: peace, a pact and a right of passage.
			reset(cx, 0);
			let peace = cx.gs.players[me(cx) as usize].at_war[other(cx) as usize] != 0
				|| form(cx, id).meeting != 0;
			both(cx, 0, 0, peace);
			clear_offered(cx, 0, 0);
			let other_is_ai = !is_person(cx, other(cx));
			let pact = !blocked && Player::can_sign_pact(cx.gs, me(cx), other(cx), other_is_ai);
			both(cx, 0, 1, pact);
			clear_offered(cx, 0, 1);
			let passage = !blocked
				&& Player::can_sign_passage(
					cx.gs,
					me(cx),
					other(cx),
					i32::from(!is_person(cx, other(cx))),
				);
			both(cx, 0, 2, passage);
			clear_offered(cx, 0, 2);
			// 1, 2: alliances and embargoes against a third that both have
			// met.
			for k in 1..=2 {
				reset(cx, k);
				for p in 1..32 {
					let mut ok = false;
					if !blocked
						&& in_game(cx, p)
						&& p != me(cx)
						&& p != other(cx)
						&& contact(cx, me(cx), p)
						&& contact(cx, other(cx), p)
					{
						let ai = !is_person(cx, other(cx));
						ok = if k == 1 {
							Player::can_sign_alliance(cx.gs, me(cx), other(cx), p, ai)
						} else {
							Player::can_sign_embargo(cx.gs, me(cx), other(cx), p, ai)
						};
					}
					both(cx, k, p, ok);
					clear_offered(cx, k, p);
				}
			}
			// 3: the maps, both of them.
			reset(cx, 3);
			for j in 0..2 {
				let ok = !blocked && Player::can_trade_maps(cx.gs, me(cx), other(cx));
				both(cx, 3, j, ok);
				clear_offered(cx, 3, j);
			}
			// 4: the contact with a third that one has met and the other not.
			reset(cx, 4);
			for p in 1..32 {
				if !blocked
					&& in_game(cx, p)
					&& p != me(cx)
					&& p != other(cx)
					&& Player::can_trade_communications(cx.gs, me(cx), other(cx))
				{
					let ours = contact(cx, me(cx), p) && !contact(cx, other(cx), p);
					set_side(cx, 4, p, true, ours, ours);
					if ours {
						add(cx, 4, true);
					}
					let theirs = contact(cx, other(cx), p) && !contact(cx, me(cx), p);
					set_side(cx, 4, p, false, theirs, theirs);
					if theirs {
						add(cx, 4, false);
					}
				} else {
					set(cx, 4, p, false, false, false, false);
				}
				clear_offered(cx, 4, p);
			}
			// 5, 6: the strategic and the luxury resources one can import
			// from the other (has, then can trade).
			for k in [DiplomacyForm::strategic_resources, DiplomacyForm::luxuries] {
				reset(cx, k);
				let mut g = 0;
				while g < cx.gs.scenario.resource_count {
					let good = scenario::resource(cx.gs, g);
					let kind = if k == DiplomacyForm::strategic_resources {
						good.is_strategic()
					} else {
						good.is_luxury()
					};
					if !blocked && kind {
						let imports = |cx: &UiCx<'_>, to: i32, from: i32, routed: bool| {
							Player::can_import_from(cx.gs, to, from, g, false, 0, routed)
						};
						let (m, o) = (me(cx), other(cx));
						let ours = imports(cx, o, m, false);
						if let Some(item) = form_mut(cx, id).item_mut(k, g) {
							item.ours = u8::from(ours);
						}
						if ours {
							add(cx, k, true);
						}
						let ours_ok = imports(cx, o, m, true);
						if let Some(item) = form_mut(cx, id).item_mut(k, g) {
							item.ours_tradable = u8::from(ours_ok);
						}
						let theirs = imports(cx, m, o, false);
						if let Some(item) = form_mut(cx, id).item_mut(k, g) {
							item.theirs = u8::from(theirs);
						}
						if theirs {
							add(cx, k, false);
						}
						let theirs_ok = imports(cx, m, o, true);
						if let Some(item) = form_mut(cx, id).item_mut(k, g) {
							item.theirs_tradable = u8::from(theirs_ok);
						}
					} else {
						set(cx, k, g, false, false, false, false);
					}
					clear_offered(cx, k, g);
					g += 1;
				}
			}
			// 7: gold: per turn (always) and a lump sum (where the side has
			// any), as the screen's question of the amount checks them.
			reset(cx, 7);
			for j in 0..2 {
				let treasury = |cx: &UiCx<'_>, p: i32| {
					let player = &cx.gs.players[p as usize];
					player.gold_rest + player.gold_key
				};
				let ours = !blocked && (j == 0 || treasury(cx, me(cx)) > 0);
				set_side(cx, 7, j, true, ours, ours);
				if ours {
					add(cx, 7, true);
				}
				let theirs = !blocked && (j == 0 || treasury(cx, other(cx)) > 0);
				set_side(cx, 7, j, false, theirs, theirs);
				if theirs {
					add(cx, 7, false);
				}
				clear_offered(cx, 7, j);
			}
			// 8: the technologies one knows that the other can research and
			// would take [guess].
			reset(cx, 8);
			let mut t = 0;
			while t < cx.gs.scenario.tech_count {
				if !blocked {
					let gives = |cx: &mut UiCx<'_>, from: i32, to: i32| {
						Player::has_tech(cx.gs, from, t)
							&& Player::can_research(cx.gs, to, t)
							&& Player::would_trade_tech(cx.gs, to, t, from) != 0
					};
					let (m, o) = (me(cx), other(cx));
					let ours = gives(cx, m, o);
					set_side(cx, 8, t, true, ours, ours);
					if ours {
						add(cx, 8, true);
					}
					let theirs = gives(cx, o, m);
					set_side(cx, 8, t, false, theirs, theirs);
					if theirs {
						add(cx, 8, false);
					}
				} else {
					set(cx, 8, t, false, false, false, false);
				}
				clear_offered(cx, 8, t);
				t += 1;
			}
			// 9: the cities, but the capitals, unless the game's rules forbid
			// trading them (0x400).
			reset(cx, 9);
			if cx.gs.game.flags & 0x400 == 0 {
				for city_id in 0..0x200 {
					if !blocked {
						let city = cx.gs.city_list.object(city_id);
						let tradeable = |cx: &UiCx<'_>, p: i32| {
							city.is_some_and(|city| {
								let c = &cx.gs.cities[city];
								u32::from(c.owner) == p as u32
									&& c.id != cx.gs.players[p as usize].capital
							})
						};
						let ours = tradeable(cx, me(cx));
						set_side(cx, 9, city_id, true, ours, ours);
						if ours {
							add(cx, 9, true);
						}
						let theirs = tradeable(cx, other(cx));
						set_side(cx, 9, city_id, false, theirs, theirs);
						if theirs {
							add(cx, 9, false);
						}
					} else {
						set(cx, 9, city_id, false, false, false, false);
					}
					clear_offered(cx, 9, city_id);
				}
			}
			// 10: the units of the captured type [guess: workers] in a
			// capital, whose type has not the AI strategy 1, where the two
			// share a landmass.
			reset(cx, 10);
			for unit_id in 0..0x2000 {
				let unit = cx.gs.unit_list.object(unit_id);
				let mut done = false;
				if let Some(unit) = unit
					&& !blocked
				{
					let (m, o) = (me(cx), other(cx));
					if Player::shares_landmass(cx.gs, m, o)
						&& cx.gs.units[unit].r#type == cx.gs.scenario.rules.captured_unit
					{
						let in_capital = |cx: &UiCx<'_>, p: i32| {
							let capital = cx.gs.players[p as usize].capital;
							let Some(capital) = cx.gs.city_list.object(capital) else {
								return false;
							};
							let (u, c) = (&cx.gs.units[unit], &cx.gs.cities[capital]);
							if u.x != i32::from(c.x) || u.y != i32::from(c.y) {
								return false;
							}
							let strategies = scenario::unit_type(cx.gs, u.r#type).ai_strategies;
							(strategies >> 1) & 1 == 0
						};
						let ours = in_capital(cx, m);
						set_side(cx, 10, unit_id, true, ours, ours);
						if ours {
							add(cx, 10, true);
						}
						let theirs = in_capital(cx, o);
						set_side(cx, 10, unit_id, false, theirs, theirs);
						if theirs {
							add(cx, 10, false);
						}
						done = true;
					}
				}
				if !done {
					set(cx, 10, unit_id, false, false, false, false);
				}
				clear_offered(cx, 10, unit_id);
			}
			// The offers checked against what can be traded: each side's
			// marked offered (their bit 1, ours 2) and counted out of the
			// list, or taken off where it cannot; peace that cannot be
			// offered ends the trade and starts over.
			let mut restart = false;
			for ours in [false, true] {
				let bit = if ours {
					DiplomacyForm::by_us
				} else {
					DiplomacyForm::by_them
				};
				let mut node = offers(cx, id, ours).head;
				while let Some(offer) = node {
					let [kind, sub, _] = offers(cx, id, ours).nodes[offer].item;
					let f = form_mut(cx, id);
					let tradable = f.item(kind, sub).is_some_and(|item| {
						(if ours {
							item.ours_tradable
						} else {
							item.theirs_tradable
						}) != 0
					});
					if tradable {
						if let Some(item) = f.item_mut(kind, sub) {
							item.offered |= bit;
						}
						if ours {
							f.our_counts[kind as usize] -= 1;
						} else {
							f.their_counts[kind as usize] -= 1;
						}
						node = offers(cx, id, ours).nodes[offer].next;
					} else if kind == 0 && sub == 0 {
						restart = true;
						break;
					} else {
						node = offers_mut(cx, id, ours).remove(offer);
					}
				}
				if restart {
					break;
				}
			}
			if restart {
				let f = form_mut(cx, id);
				f.their_proposal = 0;
				let o = f.other as usize;
				f.their_offers[o].clear();
				f.our_offers[o].clear();
				if f.meeting != 0 {
					DiplomacyForm::end_meeting(cx, id);
				}
				let f = form_mut(cx, id);
				f.first_their_offer = 0;
				f.first_our_offer = 0;
				continue;
			}
			break;
		}
		// A lump sum offered beyond the side's treasury taken off.
		for (ours, p) in [(false, other(cx)), (true, me(cx))] {
			let bit = if ours {
				DiplomacyForm::by_us
			} else {
				DiplomacyForm::by_them
			};
			let lump_sum = |cx: &UiCx<'_>| {
				form(cx, id)
					.item(DiplomacyForm::gold, 1)
					.map_or(0, |item| item.offered)
			};
			if lump_sum(cx) & bit == 0 {
				continue;
			}
			let mut node = offers(cx, id, ours).head;
			while let Some(offer) = node {
				let player = &cx.gs.players[p as usize];
				let treasury = player.gold_rest + player.gold_key;
				let item = offers(cx, id, ours).nodes[offer].item;
				if item[0] == DiplomacyForm::gold && item[1] == 1 && item[2] > treasury {
					let f = form_mut(cx, id);
					if let Some(sum) = f.item_mut(DiplomacyForm::gold, 1) {
						sum.offered &= !bit;
					}
					if ours {
						f.our_counts[DiplomacyForm::gold as usize] -= 1;
					} else {
						f.their_counts[DiplomacyForm::gold as usize] -= 1;
					}
					node = offers_mut(cx, id, ours).remove(offer);
				} else {
					node = offers(cx, id, ours).nodes[offer].next;
				}
			}
		}
		// In a hotseat game, an offer unlike what the two offered each other
		// (hotseat_offers) takes back both players' acceptance
		// (hotseat_accepted).
		if cx.gs.game.is_offline_mp == 0 {
			return;
		}
		let mut differs = false;
		for (ours, keeper, kept_for) in [(false, other(cx), me(cx)), (true, me(cx), other(cx))] {
			if differs {
				break;
			}
			let saved = items_of(&cx.gs.players[keeper as usize].hotseat_offers[kept_for as usize]);
			for offer in items_of(offers(cx, id, ours)) {
				if differs {
					break;
				}
				let found = saved.iter().any(|candidate| {
					candidate[2] == offer[2] && candidate[0] == offer[0] && candidate[1] == offer[1]
				});
				if !found {
					differs = true;
				}
			}
		}
		if !differs {
			return;
		}
		for (p, q) in [(other(cx), me(cx)), (me(cx), other(cx))] {
			let accepted = &mut cx.gs.players[p as usize].hotseat_accepted;
			if accepted[q as usize] != 0 {
				accepted[q as usize] = 0;
			}
		}
	}

	/// The screen opened with a player (0x00505f40, C3X's
	/// DiploForm_do_diplomacy): a war the player starts confirmed first (and
	/// refused while a pending deal of a network game is busy), an AI's
	/// audience asked for (and refused when it won't meet), the offers
	/// copied in, the leader's art loaded and the message set; for message
	/// -1 a third civ the AI talks of chosen by a random draw among those it
	/// knows. Then the window runs until it closes.
	#[allow(clippy::too_many_arguments)]
	pub fn do_diplomacy(
		cx: &mut UiCx<'_>,
		id: WindowId,
		message: i32,
		arg: i32,
		civ: i32,
		no_audience: u8,
		meeting: u8,
		their_proposal: u8,
		our_offers: Option<&mut TripleList>,
		their_offers: Option<&mut TripleList>,
	) {
		let mut message = message;
		let mut arg = arg;
		// The two game popups the original makes on its stack (a
		// confirmation of war, the AI's audience) are made in the blocks that
		// show them, and end where the original destroys them.
		let me = |cx: &UiCx<'_>| cx.ui.screen_player();
		let other = |cx: &UiCx<'_>| form(cx, id).other;
		const none: i32 = -1;
		// A paused network game (0x76743d) logs that it cannot.
		if is_multiplayer(cx.gs) && cx.gs.mp_object.paused != 0 {
			let gui = cx.ui.main_gui();
			let text = label_at(cx, 0x84);
			MainGui::log_add(cx, gui, &text, none, none);
			return;
		}
		let popup_form = get_popup_form(cx);
		let open = |cx: &UiCx<'_>| form(cx, id).is_open != 0;
		if open(cx) && is_multiplayer(cx.gs) {
			return;
		}
		if open(cx) {
			if other(cx) == civ {
				return;
			}
			let f = form(cx, id);
			if f.meeting != 0 || f.outcome == 5 {
				// Leaving a meeting with war declared: cannot where a treaty
				// of kind 4 [guess] binds, else ask.
				let leave = frame_popup(cx, |cx, war_popup| {
					let bound = cx.gs.players[me(cx) as usize].has_treaty(civ, 4) != 0;
					let script = cx.ui.script_path.view().to_vec();
					let key = if bound {
						ui_literals::str_cant_confirm_war.get()
					} else {
						ui_literals::str_confirm_war.get()
					};
					Popup::form_set_text(cx, war_popup, &script, key, none, None, 0, None);
					let answer = Popup::show(cx, war_popup, 0, None);
					!bound && answer != 1
				});
				if !leave {
					return;
				}
			}
			DiplomacyForm::close_form(cx, id);
		}
		form_mut(cx, id).other = civ;
		if no_audience == 0 {
			if !is_person(cx, civ) {
				if is_multiplayer(cx.gs) {
					// The AI's audience queued for the network.
					let pending = &mut cx.gs.mp_object.pending_deal;
					if pending.open != 0 {
						return;
					}
					pending.their_proposal = their_proposal;
					pending.open = 1;
					pending.message = message;
					pending.arg = arg;
					pending.civ = civ;
					pending.no_audience = 0;
					pending.meeting = meeting;
					pending.our_offers.clear();
					pending.their_offers.clear();
					for (from, ours) in [
						(our_offers.as_deref(), true),
						(their_offers.as_deref(), false),
					] {
						let Some(from) = from else {
							continue;
						};
						let to = if ours {
							&mut pending.our_offers
						} else {
							&mut pending.their_offers
						};
						for item in items_of(from) {
							to.append(item[0], item[1], item[2]);
						}
					}
					let o = form(cx, id).other;
					let network = &mut cx.gs.mp_object;
					network.deferred_popup = 0x400;
					network.deferred_args[0] = arg;
					network.deferred_args[1] = message;
					network.deferred_args[2] = o;
					network.deferred_args[3] = none;
					return;
				}
				// The AI asks the player for an audience.
				let refused = frame_popup(cx, |cx, audience_popup| {
					let o = other(cx);
					let noun = Player::civ_noun(&mut cx.rules(), o);
					param(cx, 0, &noun);
					let m = me(cx);
					let name = Player::civ_formal_name(&mut cx.rules(), m);
					param(cx, 1, &name);
					let m = me(cx);
					text_param_int(cx.es, 0, m);
					let script = cx.ui.script_path.view().to_vec();
					dispatch::set_script_text(
						cx,
						audience_popup,
						&script,
						literals::str_confirm_diplomacy.get(),
						-1,
						None,
						0,
						None,
					);
					Popup::show(cx, audience_popup, 0, None) as u32 != 0
				});
				if refused {
					return;
				}
			}
		} else {
			if civ == -1 {
				// Whom the player meets, chosen from those met, contact
				// checked with the others first.
				for p in 1..32 {
					let player_id = cx.gs.players[p as usize].id;
					if p == me(cx)
						|| cx.gs.game.player_bits & (1u32 << (player_id as u32 & 31)) == 0
						|| cx.gs.players[me(cx) as usize].contact[p as usize] & 1 != 0
					{
						continue;
					}
					let m = me(cx);
					Player::check_contact(&mut cx.rules(), m, p);
				}
				let m = me(cx);
				let chosen = DiplomacyForm::choose_player(cx, id, m);
				form_mut(cx, id).other = chosen;
				if chosen == -1 || cx.gs.players[chosen as usize].id == 0 {
					return;
				}
			}
			let (o, m) = (other(cx), me(cx));
			if !(is_multiplayer(cx.gs) && is_person(cx, o)) && !Player::would_meet_with(cx.gs, o, m)
			{
				let noun = Player::civ_noun(&mut cx.rules(), o);
				param(cx, 0, &noun);
				let script = cx.ui.script_path.view().to_vec();
				let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
				Popup::form_set_text(
					cx,
					popup_form,
					&script,
					ui_literals::str_no_diplomacy.get(),
					none,
					None,
					flags,
					None,
				);
				Popup::show(cx, popup_form, 0, None);
				return;
			}
		}
		// The meeting.
		if is_multiplayer(cx.gs) && is_person(cx, other(cx)) && no_audience != 0 {
			let (m, o) = (me(cx), other(cx));
			crate::net::senders::send_audience(cx, m, o);
			return;
		}
		let (m, o) = (me(cx), other(cx));
		Player::make_contact(&mut cx.rules(), m, o, false);
		// The other's flag of a meeting with the player [guess], cleared.
		let (m, o) = (me(cx), other(cx));
		if cx.gs.players[o as usize].contact[m as usize] & 2 != 0 {
			if is_multiplayer(cx.gs) {
				cx.ui.send_diplomacy(cx.gs, cx.es, o, m, 2, 1);
			} else {
				cx.gs.players[o as usize].contact[m as usize] &= !2u32;
			}
			if message == -1 && !is_person(cx, o) {
				Player::hold_meeting(&mut cx.rules(), o, m, false);
				return;
			}
		}
		let chat = form(cx, id).chat.id;
		if !is_person(cx, other(cx)) || !is_multiplayer(cx.gs) {
			dispatch::close(cx, chat);
		}
		if is_multiplayer(cx.gs) && is_person(cx, other(cx)) {
			TextField::set_text(cx, chat, Some(&mut literals::str_none.get().to_vec()));
		}
		if is_multiplayer(cx.gs) {
			crate::net::mp_screens::pump(cx);
		}
		// The offers copied in (ours to their side's list, theirs to ours, as
		// the screen sees them from the other side): treaties first, the rest
		// after.
		let copy = |cx: &mut UiCx<'_>, from: &TripleList, to_ours: bool| {
			for [kind, sub, amount] in items_of(from) {
				let list = offers_mut(cx, id, to_ours);
				if kind == 0 || kind == 1 || kind == 2 {
					list.prepend(kind, sub, amount);
				} else {
					list.append(kind, sub, amount);
				}
			}
		};
		let start_trade = |cx: &mut UiCx<'_>| {
			let f = form_mut(cx, id);
			f.their_proposal = 0;
			let o = f.other as usize;
			f.their_offers[o].clear();
			f.our_offers[o].clear();
			if f.meeting != 0 {
				DiplomacyForm::end_meeting(cx, id);
			}
			let f = form_mut(cx, id);
			f.first_their_offer = 0;
			f.first_our_offer = 0;
		};
		let our_count = our_offers.as_deref().map_or(0, |list| list.count);
		let their_count = their_offers.as_deref().map_or(0, |list| list.count);
		if is_person(cx, other(cx)) && is_multiplayer(cx.gs) {
			form_mut(cx, id).mode = 2;
			dispatch::open(cx, chat, 0);
			dispatch::refresh(cx, chat);
		} else if is_person(cx, other(cx)) && cx.gs.game.is_offline_mp != 0 {
			start_trade(cx);
			form_mut(cx, id).mode = 2;
			if let Some(list) = our_offers.as_deref() {
				copy(cx, list, false);
			}
			if let Some(list) = their_offers.as_deref() {
				copy(cx, list, true);
			}
		} else if our_count != 0 || their_count != 0 {
			start_trade(cx);
			let f = form_mut(cx, id);
			f.mode = 3;
			f.their_proposal = 1;
			if let Some(list) = our_offers.as_deref() {
				copy(cx, list, false);
			}
			if let Some(list) = their_offers.as_deref() {
				copy(cx, list, true);
			}
		} else if their_proposal != 0 {
			start_trade(cx);
			let f = form_mut(cx, id);
			f.mode = 4;
			f.their_proposal = 0;
		} else {
			let any = offers(cx, id, false).count != 0 || offers(cx, id, true).count != 0;
			let f = form_mut(cx, id);
			f.mode = if any { 2 } else { 1 };
			f.their_proposal = 0;
		}
		let f = form_mut(cx, id);
		f.meeting = meeting;
		f.leader_time = milliseconds();
		// The leader's art.
		let o = f.other;
		let leader_time = f.leader_time;
		let leader_surface = SurfaceAt::Engine(f.leader_surface.0);
		DiplomacyForm::with_leader(cx, id, |cx, leader| {
			leader.load(cx, o, false, -1);
			leader.draw(cx, leader_time, leader_surface);
			leader.reset();
		});
		let f = form_mut(cx, id);
		f.expression = 1;
		f.hovered_expression = none;
		if is_person(cx, other(cx)) {
			form_mut(cx, id).leader.set_mood(0x32);
		}
		let f = form_mut(cx, id);
		f.first_ours = 0;
		f.first_theirs = 0;
		f.first_deal = 0;
		f.first_their_offer = 0;
		f.first_our_offer = 0;
		f.trade_state = 1;
		f.can_say = [1; 7];
		// Its words: at war, 0x21; without a message, a third the player is
		// at war with too and that is aggressive toward it, from one that
		// rand picks (0x1f with it), or 0x20.
		if message == -1 {
			let (m, o) = (me(cx), other(cx));
			if cx.gs.players[m as usize].at_war[o as usize] != 0 {
				message = 0x21;
			} else {
				let start = (cx.es.rand.rand() as i32 % 31) & 0xffff;
				message = 0x20;
				for k in 1..32 {
					let p = (start + k) % 31 + 1;
					let player_id = cx.gs.players[p as usize].id;
					if cx.gs.game.player_bits & (1u32 << (player_id as u32 & 31)) == 0 {
						continue;
					}
					let mine = &cx.gs.players[m as usize];
					if mine.alliances[p as usize] & (1u32 << (o as u32 & 31)) == 0 {
						let treaties = mine.treaties[o as usize];
						if treaties & 4 == 0 && treaties & 1 == 0 {
							continue;
						}
					}
					if mine.at_war[p as usize] == 0
						|| cx.gs.players[o as usize].at_war[p as usize] == 0
					{
						continue;
					}
					let third = &cx.gs.players[p as usize];
					if third.relations[m as usize][5] > 0 || third.relations[m as usize][13] > 0 {
						message = 0x1f;
						arg = p;
						break;
					}
				}
			}
			form_mut(cx, id).messages_said += 1;
		} else if message < 0x35 {
			form_mut(cx, id).messages_said += 1;
		}
		let surface = surface_of(id);
		set_font(cx, surface, 0);
		if message < 0x35 {
			DiplomacyForm::print_ai_message(cx, id, message, arg);
		} else {
			DiplomacyForm::print_message(cx, id, message, arg);
		}
		let lines = wrapped_lines(cx, surface);
		let f = form_mut(cx, id);
		f.their_message = message;
		f.their_message_arg = arg;
		f.their_message_lines = lines;
		// The outcome its words lead to.
		match message {
			2 => f.outcome = 1,
			5 => {
				f.their_proposal = 0;
				f.outcome = 3;
			}
			6 => f.outcome = 2,
			7 => f.outcome = 4,
			8 => f.outcome = 5,
			_ => f.outcome = 0,
		}
		DiplomacyForm::assemble_tradable_items(cx, id);
		DiplomacyForm::reset_our_message_choices(cx, id);
		// The trade ended, its lists emptied inline (each offer deleted).
		let ends = |cx: &mut UiCx<'_>| {
			let f = form_mut(cx, id);
			f.their_proposal = 0;
			let o = f.other as usize;
			f.their_offers[o].clear();
			f.our_offers[o].clear();
			if f.meeting != 0 {
				DiplomacyForm::end_meeting(cx, id);
			}
			let f = form_mut(cx, id);
			f.first_their_offer = 0;
			f.first_our_offer = 0;
		};
		let theirs = offers(cx, id, false).count;
		let ours = offers(cx, id, true).count;
		match form(cx, id).outcome {
			3 => {
				if theirs == 0 || ours == 0 {
					ends(cx);
					return;
				}
			}
			1 => {
				if theirs == 0 && ours == 0 {
					ends(cx);
					return;
				}
				// Its offence counted.
				let (m, o) = (me(cx), other(cx));
				if is_multiplayer(cx.gs) {
					let n = cx.gs.players[m as usize].relations[o as usize][6];
					cx.ui.send_relation(cx.gs, cx.es, m, o, 6, n + 1);
				} else {
					cx.gs.players[m as usize].relations[o as usize][6] += 1;
				}
			}
			_ => {}
		}
		let gui = cx.ui.main_gui();
		window_refresh(cx, gui);
		form_mut(cx, id).is_open = 1;
		close_popups(cx, false);
		dispatch::run(cx, id, 0, Some(idle), None);
	}

	/// The AI's words (0x00510730): for each of its 53 messages, the names
	/// (the two players', a third's), offers, unit or city the words take
	/// as parameters, and the section of Text\diplomacy.txt that has them.
	/// The section's head groups its lines by the other's civilization, the
	/// players' power [guess] and the other's mood; its messages so far pick
	/// the line in its group, which becomes temp_str (and the section's name
	/// after it, with a debugging flag [guess] outside a network game).
	pub fn print_ai_message(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
		// The name of the script's section, made where the original's frame
		// has it.
		let mut section = FixedString::<0x100>::new();
		let me = cx.ui.screen_player();
		let other = form(cx, id).other;
		// The parameters of the words, from `first`: a name (L its leader's,
		// F the formal one, A the adjective, N the noun) of whom (M the
		// player, O the other, T the third that `arg` names) for each pair of
		// letters, and for "--" one that `special` makes.
		let words = |cx: &mut UiCx<'_>,
		             first: u32,
		             spec: &str,
		             special: &mut dyn FnMut(&mut UiCx<'_>, u32)| {
			let mut spec = spec.as_bytes();
			let mut index = first;
			while spec.len() >= 2 {
				if spec[0] == b'-' {
					special(cx, index);
				} else {
					let p = match spec[1] {
						b'M' => me,
						b'O' => other,
						_ => arg,
					};
					let text = match spec[0] {
						b'L' => Player::leader_name(&mut cx.rules(), p),
						b'F' => Player::civ_formal_name(&mut cx.rules(), p),
						b'A' => Player::civ_adjective(cx.gs, p),
						_ => Player::civ_noun(&mut cx.rules(), p),
					};
					param(cx, index, &text);
				}
				index += 1;
				spec = &spec[spec.len().min(3)..];
			}
		};
		let say = |cx: &mut UiCx<'_>, spec: &str| words(cx, 0, spec, &mut |_, _| {});
		let mut name = |text: &str| section.assign(text.as_bytes());
		// The offers of the other's list to the player (theirs) or the
		// player's to it, as a parameter.
		let offers_param = |cx: &mut UiCx<'_>, index: u32, ours: bool, skip_peace: bool| {
			let list = offers(cx, id, ours).clone();
			DiplomacyForm::param_offers(cx, id, index, &list, u8::from(skip_peace));
		};
		let at_war = |cx: &UiCx<'_>| cx.gs.players[me as usize].at_war[other as usize] != 0;
		match message {
			0x00 => {
				say(cx, "LO FO AO NO");
				name("AIFIRSTCONTACT");
			}
			0x01 => {
				words(cx, 0, "-- -- LM FM LO FO AO NO", &mut |cx, i| {
					offers_param(cx, i, i != 0, false)
				});
				name("AIFIRSTDEAL");
			}
			0x02 => {
				// The tribute: what the player gives, and the other's best unit
				// [guess], or its troops.
				words(cx, 0, "LM FM AM -- -- LO FO AO NO", &mut |cx, i| {
					if i == 3 {
						return offers_param(cx, i, true, false);
					}
					let unit = Player::best_unit(cx.gs, other);
					if unit == -1 {
						temp_clear(cx);
						let troops = label_at(cx, labels::troops);
						cx.es.temp_str.assign(&troops);
						let text = temp(cx);
						param(cx, i, &text);
					} else {
						let text = scenario::unit_type(cx.gs, unit).name.view().to_vec();
						param(cx, i, &text);
					}
				});
				name("AIDEMANDTRIBUTE");
			}
			0x03 => {
				say(cx, "LM LO FO AO NO");
				name("AIACCEPTTRIBUTE");
			}
			0x04 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AIBLUFFISCALLED");
			}
			0x05 => {
				say(cx, "LM FM AM LO FO");
				name("AIRENEGOTIATE");
			}
			0x06 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AIRENEGOTIATEPEACE");
			}
			0x07 => {
				// The city that `arg` names (none's name where there is no
				// such city).
				words(cx, 0, "LM FM AM -- LO FO AO NO", &mut |cx, i| {
					let text = city_name(cx, arg);
					param(cx, i, &text);
				});
				name("AIBORDERWARNING");
			}
			0x08 => {
				say(cx, "LM FO AO");
				name("AIBORDERWAR");
			}
			0x09 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AIDONTTEST");
			}
			0x0a => {
				say(cx, "LM FO");
				name("AIOVERLOOK");
			}
			0x0b => name("AIWILLACCEPT"),
			0x0c => {
				if at_war(cx) {
					say(cx, "LM");
					name("AICOUNTERWAR");
				} else {
					say(cx, "LM");
					name("AICOUNTERPEACE");
				}
			}
			0x0d => {
				if at_war(cx) {
					say(cx, "LM FM AM FO AO");
					name("AINOCOUNTERWAR");
				} else {
					say(cx, "LM FM AM FO AO NM NO");
					name("AINOCOUNTERPEACE");
				}
			}
			0x0e | 0x0f => {
				words(cx, 0, "LM FM AM FO AO -- --", &mut |cx, i| {
					offers_param(cx, i, i != 5, false)
				});
				name(if message == 0x0e {
					"AITECHTRADE"
				} else {
					"AILUXURYTRADE"
				});
			}
			0x10 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AILOANOFFER");
			}
			0x11 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AINOLOANOFFER");
			}
			0x12 => {
				say(cx, "LM FM AM FO AO");
				name("AIMAPTRADE");
			}
			0x13 => {
				say(cx, "LM FM AM FO AO");
				name("AINOMAPTRADE");
			}
			0x14 => {
				words(cx, 0, "LM FM AM FO AO FT --", &mut |cx, i| {
					offers_param(cx, i, true, false)
				});
				name("AICOMMUNICATIONS");
			}
			0x15 => {
				words(cx, 0, "LM FM AM -- LO FO AO NO", &mut |cx, i| {
					offers_param(cx, i, true, true)
				});
				name("AIGIVEPEACETREATY");
			}
			0x16 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AIPEACETREATYTHREAT");
			}
			0x17 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AINOPEACETREATYTHREAT");
			}
			0x18 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AIPEACETREATY");
			}
			0x19 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AINOPEACETREATY");
			}
			0x1a => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AIMUTUALPROTECTION");
			}
			0x1b => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AIRIGHTOFPASSAGE");
			}
			0x1c => name("AINORIGHTOFPASSAGE"),
			0x1d => {
				say(cx, "LM FM AM FT NT LO FO AO NO");
				name("AIMILITARYALLIANCE");
			}
			0x1e => {
				say(cx, "LM FM AM FT LO FO AO NO");
				name("AITRADEEMBARGO");
			}
			0x1f => {
				say(cx, "LM FM AM FT AT NM LO FO AO NO");
				name("AIALLIANCEGREETINGS");
			}
			0x20 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AIPEACEGREETINGS");
			}
			0x21 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AIWARGREETINGS");
			}
			0x22 => {
				words(cx, 0, "LM FM AM -- LO FO AO NO", &mut |cx, i| {
					offers_param(cx, i, false, false)
				});
				name("AIGIVETRIBUTE");
			}
			0x23 => {
				say(cx, "LM FM AM FO AO");
				name("AIRECEIVEGIFT");
			}
			0x24 => {
				if at_war(cx) {
					say(cx, "LM FM AM FO AO");
					name("AIACCEPTWAR");
				} else {
					name("AIACCEPTPEACE");
				}
			}
			0x25 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AIWEAKREJECT");
			}
			0x26 => {
				say(cx, "LM FM AM NM LO FO AO NO");
				name("AINEUTRALREJECT");
			}
			0x27 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AISTRONGREJECT");
			}
			0x28 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AITOTALREJECT");
			}
			0x29 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AIREJECTTHREAT");
			}
			// A broken deal, a violation of passage or a military presence
			// the player retracts [guess], the other's own, or a third's it
			// was told of.
			0x2a => {
				if arg == other {
					say(cx, "LM FM AM FO AO NM NO");
					name("AIREJECTBROKENDEAL");
				} else {
					say(cx, "LM FM AM FO AO FT NO");
					name("AIREJECTINFORMEDOFBROKENDEAL");
				}
			}
			0x2b => {
				if arg == other {
					say(cx, "LM FM AM FO AO NM NO");
					name("AIREJECTPASSAGEVIOLATION");
				} else {
					say(cx, "LM FM AM FO AO FT");
					name("AIREJECTINFORMEDOFPASSAGEVIOLATION");
				}
			}
			0x2c => {
				if arg == other {
					say(cx, "LM FM AM FO AO NM NO");
					name("AIREJECTMILITARYRETRACT");
				} else {
					say(cx, "LM FM AM FO AO FT");
					name("AIREJECTINFORMEDOFMILITARYRETRACT");
				}
			}
			0x2d => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AITHANKS");
			}
			0x2e => name("AIWHATEVER"),
			0x2f => {
				say(cx, "LM FM AM");
				name("AIPROPOSALRESPONSE");
			}
			0x30 => {
				say(cx, "LM FM AM");
				name("AICOUNTERRESPONSE");
			}
			0x31 => {
				say(cx, "LM FM AM");
				name("AIREJECTRESPONSE");
			}
			0x32 => {
				say(cx, "LM FM AM FO AO NM");
				name("AIUNDERSTANDRESPONSE");
			}
			0x33 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AIWILLRETREAT");
			}
			0x34 => {
				say(cx, "LM FM AM LO FO AO NO");
				name("AIWILLRETURNHOME");
			}
			_ => {}
		}
		DiplomacyForm::print_section(cx, id, &section);
	}
}

/// The screen's sprites, in their order in it.
fn sprites(cx: &UiCx<'_>, id: WindowId) -> Vec<civ3_engine::flc::SpriteRef> {
	let f = form(cx, id);
	[
		f.talk_art,
		f.proposal_art,
		f.trade_art,
		f.up_arrow,
		f.down_arrow,
		f.person_art,
	]
	.iter()
	.chain(&f.expanded_icons)
	.chain(&f.icons)
	.chain([&f.advice_box])
	.map(|sprite| sprite.0)
	.collect()
}

/// The screen's vtables: its window's and its surface's.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = DiplomacyForm::class_vtable;
	cx.ui
		.windows
		.part_mut::<Form>(id)
		.surface
		.surface_vtable
		.vtable = DiplomacyForm::surface_class;
}

/// A sprite drawn at (x, y) of the surface (Sprite::draw, no palette).
pub(crate) fn draw_sprite(
	cx: &mut UiCx<'_>,
	sprite: civ3_engine::flc::SpriteRef,
	surface: SurfaceAt,
	x: i32,
	y: i32,
) {
	crate::art_loader::draw_sprite(cx, sprite, surface, x as u32, y as u32, None);
}

/// The name of the city that `id` names, or none's where the game has no
/// such city, where the original reads past null.
pub(crate) fn city_name(cx: &UiCx<'_>, id: i32) -> Vec<u8> {
	match find_city(&cx.gs.city_list, id) {
		Some(city) => cx.gs.cities[city].name.view().to_vec(),
		None => Vec::new(),
	}
}

/// The city of the other on one of the player's landmasses [guess] that
/// the player's units stand beside alone, or -1 (the threat of a city in
/// reset_our_message_choices).
fn threatened_city(cx: &mut UiCx<'_>, me: i32, other: i32) -> i32 {
	let mut found = -1;
	let continents = cx.gs.scenario.map.continent_count();
	for g in 0..continents {
		// The player's array is by landmass, which the map's continents
		// size, so it holds every one.
		let city_id = cx.gs.players[me as usize]
			.unknown_1608
			.as_ref()
			.and_then(|cities| cities.get(g as usize))
			.copied()
			.unwrap_or(-1);
		let Some(city) = cx.gs.city_list.object(city_id) else {
			continue;
		};
		if u32::from(cx.gs.cities[city].owner) != other as u32 {
			continue;
		}
		let (city_x, city_y, city_id) = {
			let c = &cx.gs.cities[city];
			(i32::from(c.x), i32::from(c.y), c.id)
		};
		for k in 1..25 {
			let (mut dx, mut dy) = (0, 0);
			neighbor_offset(k, &mut dx, &mut dy);
			let map = &cx.gs.scenario.map;
			let x = map.wrap_x(city_x + dx);
			// The original adds the x offset to y too (it reads the first
			// output twice): the tiles it checks are on a diagonal through
			// the city, not its neighbours.
			let y = map.wrap_y(city_y + dx);
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				continue;
			}
			let index = (((map.width >> 1) as u32).wrapping_mul(y as u32)
				+ ((x as u32 & 0xffff) >> 1))
				& 0xffff;
			let tile = map.tile(cx.gs, index as i32);
			if i32::from(cx.gs.tiles[tile].get_landmass()) != g {
				continue;
			}
			let mine = cx.ui.screen_player();
			if combat_occupier_at(cx.gs, x, y, other, true) != mine {
				continue;
			}
			if found != -1 {
				found = -1;
				break;
			}
			found = city_id;
		}
	}
	found
}
