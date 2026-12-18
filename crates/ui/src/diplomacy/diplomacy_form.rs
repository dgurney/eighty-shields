//! The diplomacy screen's life, its words, the lists of what can be
//! traded and said, and its run with a player.

use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::text::cstr;
use civ3_base::x86::checked_div;
use civ3_core::timer::milliseconds;
use civ3_engine::flc::Sprite;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::{Spot, WindowId};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::city::find_city;
use civ3_game::interface::Network;
use civ3_game::labels;
use civ3_game::map::map::neighbor_offset;
use civ3_game::map::occupancy::combat_occupier_at;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::{Leader, OfferList};
use civ3_game::state::scenario;

use crate::advisors::AdvisorAi;
use crate::controls::window::window_redraw;
use crate::diplomacy::diplomacy_window::{IDLE, radio_height};
use crate::diplomacy_form::{CommentList, DiplomacyWindow, NegotiableLabel};
use crate::diplomacy_text::{
	form, form_mut, is_person, items_of, line_height, offers, offers_mut, set_font, surface_of,
	temp, temp_append, temp_clear,
};
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::main::main_screen::{frame_popup, label_at};
use crate::main_screen::GameInterface;
use crate::popup::BasePopup;
use crate::popup::popup::popup_form;
use crate::popup::popup_reset::close_popups;
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::{dispatch, source_literals as ui_literals};
use civ3_base::literals::source as literals;

/// The wrapping's width of the other party's words and the player's.
const WORDS_WIDTH: i32 = 0x1a8;

/// A text parameter `index` of `text`, the defaults' gender and plural.
fn param(cx: &mut UiCx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

/// The text of a line of the text buffer (the label of a list's item or a
/// mood's name), as the text buffer's check gives it: null its start, and
/// none for a pointer past it (the generated name's marker), which the
/// original then reads as a string.
pub(crate) fn buffer_text(cx: &UiCx<'_>, label: NegotiableLabel) -> Vec<u8> {
	let at = match label {
		NegotiableLabel::None => None,
		NegotiableLabel::Named(at) => Some(at),
		NegotiableLabel::Generated => return Vec::new(),
	};
	match cx.es.text_buffer.check_ptr(at) {
		Some(text) => cx.es.text_buffer.text(text).to_vec(),
		None => Vec::new(),
	}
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
	Buffer::wrap_text(cx, surface, text, &mut width, length)
}

impl DiplomacyWindow {
	/// The constructor (0x00504450), of the global diplomacy_form alone: the
	/// form, its members (the table's lists of offers, the player's choices,
	/// its list's constructor inlined in the original, the boxes, the art,
	/// the leader's surface and head and the text field), then its own
	/// vtables; no categories or items yet and no path read, then the
	/// reset.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		let form_data = form_mut(cx, id);
		for list in form_data
			.their_offers
			.iter_mut()
			.chain(form_data.our_offers.iter_mut())
		{
			*list = OfferList::new();
		}
		form_data.our_choices = CommentList {
			vtable: CommentList::CLASS_VTABLE,
			..CommentList::default()
		};
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<DiplomacyWindow>(id).boxes = Spot::new(graphics, calls);
		});
		for sprite in sprites(cx, id) {
			cx.es.sprites[sprite] = Sprite::new();
		}
		let leader_surface = form(cx, id).leader_surface.0;
		cx.engine(|calls, _| {
			let surface = Buffer::new(calls);
			calls.es().surfaces[leader_surface] = surface;
		});
		DiplomacyWindow::with_leader(cx, id, |cx, leader| leader.construct(cx));
		let chat = form(cx, id).chat.id;
		EditBox::construct(cx, chat);
		set_vtables(cx, id);
		let form_data = form_mut(cx, id);
		form_data.categories = None;
		form_data.items.fill(None);
		for path in &mut form_data.paths {
			path.chars[0] = 0;
		}
		DiplomacyWindow::reset_form(cx, id);
	}

	/// The destructor: the vtables, the tradable items' lists freed, its
	/// members from the last (the edit field, the leader, the surface, the
	/// sprites, the boxes, the messages the player can say, each node
	/// deleted, and the lists of offers), then the form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_vtables(cx, id);
		let form_data = form_mut(cx, id);
		form_data.categories = None;
		form_data.items.fill(None);
		let chat = form(cx, id).chat.id;
		EditBox::destruct(cx, chat);
		DiplomacyWindow::with_leader(cx, id, |cx, leader| leader.destruct(cx));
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
				.part_mut::<DiplomacyWindow>(id)
				.boxes
				.destruct(graphics, calls);
		});
		let form_data = form_mut(cx, id);
		form_data.our_choices.clear();
		for list in form_data.our_offers.iter_mut().rev() {
			list.destruct();
		}
		for list in form_data.their_offers.iter_mut().rev() {
			list.destruct();
		}
		GraphicWindow::destruct(cx, id);
	}

	/// The offers of `list` as the text parameter `index` (0x0050ea80): up to
	/// six items' texts (parse_offer_data), without peace's (kind 0, item 0)
	/// where `skip_peace`, joined by commas and the label "and": "a and b",
	/// "a, b, and c". The text is built in the frame's 0x100 bytes below the
	/// entry esp.
	pub fn parse_deal(
		cx: &mut UiCx<'_>,
		id: WindowId,
		index: u32,
		list: &OfferList,
		skip_peace: bool,
	) {
		// The text, where the original's frame has it. parse_offer_data appends
		// without a bound, as the original's does, so each item is made in a
		// buffer of its own past the text's 0x100 bytes, and the text taken
		// from it at once, cut to the text: the original's runs on over its
		// frame, which only long labels.txt texts make. Once the text is full
		// nothing after changes it, so no more is made.
		let mut text = FixedString::<0x100>::new();
		let mut room: Vec<u8> = Vec::new();
		let full = |text: &FixedString<0x100>| text.size() + 1 == FixedString::<0x100>::CAPACITY;
		let peace =
			|item: &civ3_game::player::OfferRecord| skip_peace && item[0] == 0 && item[1] == 0;
		let items = items_of(list);
		let peaces = items.iter().filter(|item| peace(item)).count() as i32;
		let count = (list.count - peaces).min(6);
		let mut shown = 0;
		for item in &items {
			if full(&text) {
				break;
			}
			if !peace(item) {
				DiplomacyWindow::parse_offer_data(cx, id, &mut room, item[0], item[1], item[2]);
				text.assign_truncated(&room);
				let mut append = |text: &mut FixedString<0x100>, s: &[u8]| {
					if full(text) {
						return;
					}
					room.extend_from_slice(s);
					text.assign_truncated(&room);
				};
				if count > 2 && shown != count - 1 {
					append(&mut text, literals::STR_COMMA_SPACE);
				}
				if count > 1 && shown == count - 2 {
					if count == 2 {
						append(&mut text, literals::STR_SPACE.get());
					}
					let and = label_at(cx, labels::AND_WORD);
					append(&mut text, &and);
					append(&mut text, literals::STR_SPACE.get());
				}
				shown += 1;
			}
			if shown == count {
				break;
			}
		}
		param(cx, index, text.view());
	}

	/// The other party's words or the player's by the message (0x005161a0):
	/// the AI's below 0x35, the player's from it.
	pub fn comment(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
		if message < 0x35 {
			DiplomacyWindow::ai_comment(cx, id, message, arg);
		} else {
			DiplomacyWindow::user_comment(cx, id, message, arg);
		}
	}

	/// Format the selected comment in the dialogue font and count the
	/// lines it occupies at `width` (0x005161c0).
	pub fn num_lines(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32, width: i32) -> i32 {
		let surface = surface_of(id);
		set_font(cx, surface, 0);
		DiplomacyWindow::comment(cx, id, message, arg);
		// Each line wrapped by itself, from the text's start until none is
		// left.
		let text = temp(cx);
		let mut at = Some(0usize);
		let mut lines = 0;
		while let Some(from) = at {
			at = surface_wrap_line(cx, surface, Some(&text[from..]), width).map(|n| from + n);
			lines += 1;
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
	pub fn end_diplomacy(cx: &mut UiCx<'_>, id: WindowId) {
		if form(cx, id).meeting != 0 {
			DiplomacyWindow::end_meeting(cx, id);
		}
		let other = form(cx, id).other;
		let outcome = form(cx, id).outcome;
		if outcome == 5 {
			let me = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				cx.ui.send_declare_war(cx.gs, cx.es, me, other);
			} else {
				Leader::declare_war(&mut cx.rules(), me, other, 0);
			}
		} else if outcome == 1 {
			let me = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				let n = cx.gs.players[other as usize].relations[me as usize]
					[Leader::TRIBUTE_REFUSED as usize];
				cx.ui.send_set_memory(
					cx.gs,
					cx.es,
					other,
					me,
					Leader::TRIBUTE_REFUSED as i32,
					n + 1,
				);
			} else {
				let offended = &mut cx.gs.players[other as usize].relations[me as usize]
					[Leader::TRIBUTE_REFUSED as usize];
				*offended += 1;
			}
			if is_multiplayer(cx.gs) {
				cx.gs.mp_peer.online_rand_noise = 1;
			}
			let me = cx.ui.screen_player();
			if Leader::ai_is_pissed_off_at(cx.gs, other, me) {
				if is_multiplayer(cx.gs) {
					cx.ui.send_declare_war(cx.gs, cx.es, other, me);
				} else {
					Leader::declare_war(&mut cx.rules(), other, me, 0);
				}
			}
			if is_multiplayer(cx.gs) {
				cx.gs.mp_peer.online_rand_noise = 0;
			}
		}
		if is_multiplayer(cx.gs) && is_person(cx, other) {
			let chat = form(cx, id).chat.id;
			EditBox::set_text(cx, chat, Some(&mut literals::STR_NONE.to_vec()));
		}
		if form(cx, id).mode != 2 {
			DiplomacyWindow::clear_table(cx, id);
		}
		dispatch::leave(cx, id, 0);
		let gui = cx.ui.game_interface();
		window_redraw(cx, gui);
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
		// A choice, measured by printing it as the other's words are. Some the
		// original measures by its own inline copy of that, which comes to
		// the same.
		let add = |cx: &mut UiCx<'_>, message: i32, arg: i32| {
			let lines = DiplomacyWindow::num_lines(cx, id, message, arg, WORDS_WIDTH);
			form_mut(cx, id)
				.our_choices
				.insert_at_end(message, arg, lines);
		};
		let me = |cx: &UiCx<'_>| cx.ui.screen_player();
		let other = form(cx, id).other;
		let at_peace_without_alliance = |cx: &UiCx<'_>| {
			let leader = &cx.gs.players[me(cx) as usize];
			leader.treaties[other as usize] & Leader::TREATY_LOCKED_ALLIANCE == 0
				&& leader.at_war[other as usize] == 0
		};
		match form(cx, id).mode {
			1 => {
				// Meeting.
				add(cx, 0x3f, 0);
				if cx.gs.players[me(cx) as usize].at_war[other as usize] == 0 {
					if form(cx, id).can_say[0] != 0 {
						let p = me(cx);
						let mut need = cx.gs.players[p as usize].city_count * 16;
						let wonders = Leader::count_wonders_with_small_flag(cx.gs, p, 8, None);
						if wonders > 0 {
							need += 1000 / wonders;
						}
						let player = &cx.gs.players[p as usize];
						if player.gold_rest + player.gold_key < need {
							add(cx, 0x41, 0);
						}
					}
					if form(cx, id).can_say[1] != 0 && Leader::can_trade_maps(cx.gs, me(cx), other)
					{
						let p = me(cx);
						if Leader::ai_map_value(cx.gs, p, other, false) > 0 {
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
				let form_data = form(cx, id);
				if form_data.outcome == 1 {
					add(cx, 0x48, 0);
					add(cx, 0x49, 0);
				} else if form_data.their_message == 5 {
					add(cx, 0x3f, 0);
					add(cx, 0x40, 0);
				} else {
					add(cx, 0x35, 0);
					add(cx, 0x36, 0);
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
						&& Leader::can_sign_right_of_passage_treaty(cx.gs, me(cx), other)
					{
						add(cx, 0x45, 0);
					}
				};
				let outcome = form(cx, id).outcome;
				if outcome == 4 {
					add(cx, 0x4a, 0);
					passage(cx);
				} else if outcome == 5 {
					add(cx, 0x4b, 0);
					passage(cx);
				}
				if at_peace_without_alliance(cx) {
					add(cx, 0x4c, 0);
				}
				add(cx, 0x4d, 0);
			}
			_ => {}
		}
		let person = is_person(cx, other);
		let form_data = form(cx, id);
		if !person
			&& form_data.mode == 2
			&& form_data.their_proposal == 0
			&& offers(cx, id, false).count != 0
			&& offers(cx, id, true).count != 0
		{
			DiplomacyWindow::advisor_assess_deal(cx, id);
		} else {
			form_mut(cx, id).advice_stays = 0;
			AdvisorAi::next_diplo_message(cx, other);
			play_civ_sound(&mut cx.rules(), 0x13);
			form_mut(cx, id).advice_time = milliseconds();
		}
		if !is_person(cx, other) {
			DiplomacyWindow::calculate_head(cx, id);
		}
	}

	/// One side's list of what it can trade (0x00518aa0, C3X's
	/// DiploForm_draw_tradeable_items), `ours` or theirs, in
	/// the font of size 0xe: the arrows where it scrolls; then from its first
	/// row shown, each of the 11 categories that is open (its name, the
	/// side's treasury for gold, its icon of expanded or not) and, under an
	/// expanded one, its items that the side has and has not offered (their
	/// names, a player's civilization's noun, or the side's copies of a
	/// resource to spare), grey where they cannot be traded or the trade
	/// ended, the selected row coloured; until the list's room, less the
	/// chat's lines in a network game with a person, is full.
	pub fn draw_trade_boxes(cx: &mut UiCx<'_>, id: WindowId, ours: bool) {
		const NAME: &str = "DiplomacyWindow::draw_trade_boxes";
		let surface = surface_of(id);
		// The side's columns: the text's and the icons'.
		let x = if ours { 0x319 } else { 0x2c };
		let icons_x = if ours { 0x3de } else { 0xf1 };
		let open = |cx: &UiCx<'_>, k: usize| {
			let form_data = form(cx, id);
			(if ours {
				form_data.our_open[k]
			} else {
				form_data.their_open[k]
			}) != 0
		};
		let expanded = |cx: &UiCx<'_>, k: usize| form(cx, id).expanded[k] != 0;
		let count = |cx: &UiCx<'_>, k: usize| {
			let form_data = form(cx, id);
			if ours {
				form_data.our_counts[k]
			} else {
				form_data.their_counts[k]
			}
		};
		let first = |cx: &UiCx<'_>| {
			let form_data = form(cx, id);
			if ours {
				form_data.first_ours
			} else {
				form_data.first_theirs
			}
		};
		let selected = |cx: &UiCx<'_>| {
			let form_data = form(cx, id);
			if ours {
				form_data.hovered_ours
			} else {
				form_data.hovered_theirs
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
		let full = room(cx, 0x182, 0x193);
		let height = line_height(cx, surface);
		if first(cx) < rows - checked_div(full, height, NAME) {
			let down = form(cx, id).down_arrow.0;
			draw_sprite(cx, down, surface, arrows_x, 0x24e);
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
						.map_or(NegotiableLabel::None, |item| item.label);
					let text = buffer_text(cx, label);
					temp_append(cx, &text);
					if k as i32 == DiplomacyWindow::GOLD {
						// Gold: the side's treasury.
						temp_append(cx, literals::STR_SPACE.get());
						temp_append(cx, literals::STR_OPEN_PAREN.get());
						let leader = &cx.gs.players[me_or_other(cx) as usize];
						let mut digits = FixedString::<0x50>::new();
						write_decimal(digits.data_mut(), leader.gold_rest + leader.gold_key);
						temp_append(cx, digits.view());
						temp_append(cx, literals::STR_SPACE.get());
						let label = label_at(cx, labels::IN_TREASURY);
						temp_append(cx, &label);
						temp_append(cx, literals::STR_CLOSE_PAREN.get());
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
							DiplomacyWindow::parse_subheading_string(
								cx,
								&mut text,
								k as i32,
								index as i32,
								item.label,
							);
							temp_append(cx, &text);
							let k = k as i32;
							if k == DiplomacyWindow::ALLIANCES
								|| k == DiplomacyWindow::EMBARGOES
								|| k == DiplomacyWindow::CONTACTS
							{
								// A player's: its civilization's noun.
								temp_append(cx, literals::STR_SPACE.get());
								let noun = Leader::civ_noun(&mut cx.rules(), index as i32);
								temp_append(cx, &noun);
							} else if k == DiplomacyWindow::STRATEGIC_RESOURCES
								|| k == DiplomacyWindow::LUXURIES
							{
								// A resource: the side's copies of it to spare.
								temp_append(cx, literals::STR_SPACE.get());
								temp_append(cx, literals::STR_OPEN_PAREN.get());
								let leader = &cx.gs.players[me_or_other(cx) as usize];
								// The array is by GOOD record, which the items
								// are too.
								let spare = leader
									.spare_resources
									.as_ref()
									.and_then(|s| s.get(index))
									.copied()
									.unwrap_or(0);
								let mut digits = FixedString::<0x50>::new();
								write_decimal(digits.data_mut(), i32::from(spare));
								temp_append(cx, digits.view());
								temp_append(cx, literals::STR_SPACE.get());
								let label = label_at(cx, labels::EXTRA);
								temp_append(cx, &label);
								temp_append(cx, literals::STR_CLOSE_PAREN.get());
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
	pub fn rebuild_table(cx: &mut UiCx<'_>, id: WindowId) {
		let me = |cx: &UiCx<'_>| cx.ui.screen_player();
		let other = |cx: &UiCx<'_>| form(cx, id).other;
		let in_game = |cx: &UiCx<'_>, player_slot: i32| {
			let player_id = cx.gs.players[player_slot as usize].id;
			cx.gs.game.active_players & (1u32 << (player_id as u32 & 31)) != 0
		};
		let contact = |cx: &UiCx<'_>, player_slot: i32, other_player: i32| {
			cx.gs.players[player_slot as usize].contact[other_player as usize] & 1 != 0
		};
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
			let form_data = form_mut(cx, id);
			if ours {
				form_data.our_open[k as usize] = 1;
				form_data.our_counts[k as usize] += 1;
			} else {
				form_data.their_open[k as usize] = 1;
				form_data.their_counts[k as usize] += 1;
			}
		};
		let reset = |cx: &mut UiCx<'_>, k: i32| {
			let form_data = form_mut(cx, id);
			let k = k as usize;
			form_data.our_open[k] = 0;
			form_data.their_open[k] = 0;
			form_data.our_counts[k] = 0;
			form_data.their_counts[k] = 0;
		};
		let both = |cx: &mut UiCx<'_>, k: i32, j: i32, ok: bool| {
			set(cx, k, j, ok, ok, ok, ok);
			if ok {
				add(cx, k, true);
				add(cx, k, false);
			}
		};
		'assemble: loop {
			// While at war or meeting, nothing but peace unless the player
			// offers it (an offer of kind 0, id 0).
			let talking = cx.gs.players[me(cx) as usize].at_war[other(cx) as usize] != 0
				|| form(cx, id).meeting != 0;
			let blocked = talking
				&& !items_of(offers(cx, id, true))
					.iter()
					.any(|item| item[0] == 0 && item[1] == 0);
			// 0: the treaties: peace, a pact and a right of passage.
			reset(cx, 0);
			both(cx, 0, 0, talking);
			clear_offered(cx, 0, 0);
			let other_is_ai = !is_person(cx, other(cx));
			let pact = !blocked
				&& Leader::can_sign_mutual_protection_pact(cx.gs, me(cx), other(cx), other_is_ai);
			both(cx, 0, 1, pact);
			clear_offered(cx, 0, 1);
			let passage =
				!blocked && Leader::can_sign_right_of_passage_treaty(cx.gs, me(cx), other(cx));
			both(cx, 0, 2, passage);
			clear_offered(cx, 0, 2);
			// 1, 2: alliances and embargoes against a third that both have
			// met.
			for k in 1..=2 {
				reset(cx, k);
				for player_slot in 1..32 {
					let ok = !blocked
						&& in_game(cx, player_slot)
						&& player_slot != me(cx)
						&& player_slot != other(cx)
						&& contact(cx, me(cx), player_slot)
						&& contact(cx, other(cx), player_slot)
						&& {
							let ai = !is_person(cx, other(cx));
							if k == 1 {
								Leader::can_sign_military_alliance(
									cx.gs,
									me(cx),
									other(cx),
									player_slot,
									ai,
								)
							} else {
								Leader::can_sign_trade_embargo(
									cx.gs,
									me(cx),
									other(cx),
									player_slot,
									ai,
								)
							}
						};
					both(cx, k, player_slot, ok);
					clear_offered(cx, k, player_slot);
				}
			}
			// 3: the maps, both of them.
			reset(cx, 3);
			for j in 0..2 {
				let ok = !blocked && Leader::can_trade_maps(cx.gs, me(cx), other(cx));
				both(cx, 3, j, ok);
				clear_offered(cx, 3, j);
			}
			// 4: the contact with a third that one has met and the other not.
			reset(cx, 4);
			for player_slot in 1..32 {
				if !blocked
					&& in_game(cx, player_slot)
					&& player_slot != me(cx)
					&& player_slot != other(cx)
					&& Leader::can_trade_communications(cx.gs, me(cx), other(cx))
				{
					let ours =
						contact(cx, me(cx), player_slot) && !contact(cx, other(cx), player_slot);
					set_side(cx, 4, player_slot, true, ours, ours);
					if ours {
						add(cx, 4, true);
					}
					let theirs =
						contact(cx, other(cx), player_slot) && !contact(cx, me(cx), player_slot);
					set_side(cx, 4, player_slot, false, theirs, theirs);
					if theirs {
						add(cx, 4, false);
					}
				} else {
					set(cx, 4, player_slot, false, false, false, false);
				}
				clear_offered(cx, 4, player_slot);
			}
			// 5, 6: the strategic and the luxury resources one can import
			// from the other (has, then can trade).
			for k in [
				DiplomacyWindow::STRATEGIC_RESOURCES,
				DiplomacyWindow::LUXURIES,
			] {
				reset(cx, k);
				for g in 0..cx.gs.scenario.resource_count {
					let good = scenario::resource(cx.gs, g);
					let kind = if k == DiplomacyWindow::STRATEGIC_RESOURCES {
						good.is_strategic()
					} else {
						good.is_luxury()
					};
					if !blocked && kind {
						let imports = |cx: &UiCx<'_>, to: i32, from: i32, routed: bool| {
							Leader::can_import_resource_from(
								cx.gs, to, from, g, false, false, routed,
							)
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
				}
			}
			// 7: gold: per turn (always) and a lump sum (where the side has
			// any), as the screen's question of the amount checks them.
			reset(cx, 7);
			for j in 0..2 {
				let treasury = |cx: &UiCx<'_>, player_slot: i32| {
					let player = &cx.gs.players[player_slot as usize];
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
			for tech in 0..cx.gs.scenario.tech_count {
				if !blocked {
					let gives = |cx: &mut UiCx<'_>, from: i32, to: i32| {
						Leader::has_tech(cx.gs, from, tech)
							&& Leader::tech_available(cx.gs, to, tech)
							&& Leader::tech_permissible(cx.gs, to, tech, from)
					};
					let (m, o) = (me(cx), other(cx));
					let ours = gives(cx, m, o);
					set_side(cx, 8, tech, true, ours, ours);
					if ours {
						add(cx, 8, true);
					}
					let theirs = gives(cx, o, m);
					set_side(cx, 8, tech, false, theirs, theirs);
					if theirs {
						add(cx, 8, false);
					}
				} else {
					set(cx, 8, tech, false, false, false, false);
				}
				clear_offered(cx, 8, tech);
			}
			// 9: the cities, but the capitals, unless the game's rules forbid
			// trading them (0x400).
			reset(cx, 9);
			if cx.gs.game.flags & 0x400 == 0 {
				for city_id in 0..0x200 {
					if !blocked {
						let city = cx.gs.city_list.object(city_id);
						let tradeable = |cx: &UiCx<'_>, player_slot: i32| {
							city.is_some_and(|city| {
								let city_data = &cx.gs.cities[city];
								u32::from(city_data.owner) == player_slot as u32
									&& city_data.id != cx.gs.players[player_slot as usize].capital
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
				let (m, o) = (me(cx), other(cx));
				if let Some(unit) = cx.gs.unit_list.object(unit_id)
					&& !blocked
					&& Leader::shares_landmass(cx.gs, m, o)
					&& cx.gs.units[unit].r#type == cx.gs.scenario.rules.captured_unit
				{
					let in_capital = |cx: &UiCx<'_>, player_slot: i32| {
						let capital = cx.gs.players[player_slot as usize].capital;
						let Some(capital) = cx.gs.city_list.object(capital) else {
							return false;
						};
						let (unit_data, city_data) = (&cx.gs.units[unit], &cx.gs.cities[capital]);
						if unit_data.x != i32::from(city_data.x)
							|| unit_data.y != i32::from(city_data.y)
						{
							return false;
						}
						let strategies = scenario::unit_type(cx.gs, unit_data.r#type).ai_strategies;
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
				} else {
					set(cx, 10, unit_id, false, false, false, false);
				}
				clear_offered(cx, 10, unit_id);
			}
			// The offers checked against what can be traded: each side's
			// marked offered (their bit 1, ours 2) and counted out of the
			// list, or taken off where it cannot; peace that cannot be
			// offered ends the trade and starts over.
			for ours in [false, true] {
				let bit = if ours {
					DiplomacyWindow::BY_US
				} else {
					DiplomacyWindow::BY_THEM
				};
				let mut node = offers(cx, id, ours).head;
				while let Some(offer) = node {
					let [kind, sub, _] = offers(cx, id, ours).nodes[offer].item;
					let form_data = form_mut(cx, id);
					let tradable = form_data.item(kind, sub).is_some_and(|item| {
						(if ours {
							item.ours_tradable
						} else {
							item.theirs_tradable
						}) != 0
					});
					if tradable {
						if let Some(item) = form_data.item_mut(kind, sub) {
							item.offered |= bit;
						}
						if ours {
							form_data.our_counts[kind as usize] -= 1;
						} else {
							form_data.their_counts[kind as usize] -= 1;
						}
						node = offers(cx, id, ours).nodes[offer].next;
					} else if kind == 0 && sub == 0 {
						DiplomacyWindow::clear_table(cx, id);
						continue 'assemble;
					} else {
						node = offers_mut(cx, id, ours).delete(offer);
					}
				}
			}
			break;
		}
		// A lump sum offered beyond the side's treasury taken off.
		for (ours, p) in [(false, other(cx)), (true, me(cx))] {
			let bit = if ours {
				DiplomacyWindow::BY_US
			} else {
				DiplomacyWindow::BY_THEM
			};
			let lump_sum = |cx: &UiCx<'_>| {
				form(cx, id)
					.item(DiplomacyWindow::GOLD, 1)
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
				if item[0] == DiplomacyWindow::GOLD && item[1] == 1 && item[2] > treasury {
					let form_data = form_mut(cx, id);
					if let Some(sum) = form_data.item_mut(DiplomacyWindow::GOLD, 1) {
						sum.offered &= !bit;
					}
					if ours {
						form_data.our_counts[DiplomacyWindow::GOLD as usize] -= 1;
					} else {
						form_data.their_counts[DiplomacyWindow::GOLD as usize] -= 1;
					}
					node = offers_mut(cx, id, ours).delete(offer);
				} else {
					node = offers(cx, id, ours).nodes[offer].next;
				}
			}
		}
		// In a hotseat game, an offer unlike what the two offered each other
		// (hotseat_their_offers) takes back both players' acceptance
		// (hotseat_accepted).
		if cx.gs.game.is_offline_mp == 0 {
			return;
		}
		let differs = [(false, other(cx), me(cx)), (true, me(cx), other(cx))]
			.into_iter()
			.any(|(ours, keeper, kept_for)| {
				let saved = items_of(
					&cx.gs.players[keeper as usize].hotseat_their_offers[kept_for as usize],
				);
				items_of(offers(cx, id, ours))
					.iter()
					.any(|offer| !saved.contains(offer))
			});
		if !differs {
			return;
		}
		for (p, q) in [(other(cx), me(cx)), (me(cx), other(cx))] {
			cx.gs.players[p as usize].hotseat_accepted[q as usize] = 0;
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
	pub fn start_diplomacy(
		cx: &mut UiCx<'_>,
		id: WindowId,
		mut message: i32,
		mut arg: i32,
		civ: i32,
		no_audience: u8,
		meeting: u8,
		their_proposal: u8,
		our_offers: Option<&mut OfferList>,
		their_offers: Option<&mut OfferList>,
	) {
		// The two game popups the original makes on its stack (a
		// confirmation of war, the AI's audience) are made in the blocks that
		// show them, and end where the original destroys them.
		let me = |cx: &UiCx<'_>| cx.ui.screen_player();
		let other = |cx: &UiCx<'_>| form(cx, id).other;
		const NONE: i32 = -1;
		// A paused network game (0x76743d) logs that it cannot.
		if is_multiplayer(cx.gs) && cx.gs.mp_peer.paused != 0 {
			let gui = cx.ui.game_interface();
			let text = label_at(cx, 0x84);
			GameInterface::add_message(cx, gui, &text, NONE, NONE);
			return;
		}
		let popup_form = popup_form(cx);
		let open = |cx: &UiCx<'_>| form(cx, id).is_open != 0;
		if open(cx) && is_multiplayer(cx.gs) {
			return;
		}
		if open(cx) {
			if other(cx) == civ {
				return;
			}
			let form_data = form(cx, id);
			if form_data.meeting != 0 || form_data.outcome == 5 {
				// Leaving a meeting with war declared: cannot where a treaty
				// of kind 4 [guess] binds, else ask.
				let leave = frame_popup(cx, |cx, war_popup| {
					let bound = cx.gs.players[me(cx) as usize].has_treaty(civ, 4) != 0;
					let script = cx.ui.script_path.view().to_vec();
					let key = if bound {
						ui_literals::STR_CANT_CONFIRM_WAR
					} else {
						ui_literals::STR_CONFIRM_WAR
					};
					BasePopup::form_set_text(cx, war_popup, &script, key, NONE, None, 0, None);
					let answer = BasePopup::exec(cx, war_popup, 0, None);
					!bound && answer != 1
				});
				if !leave {
					return;
				}
			}
			DiplomacyWindow::end_diplomacy(cx, id);
		}
		form_mut(cx, id).other = civ;
		if no_audience == 0 {
			if !is_person(cx, civ) {
				if is_multiplayer(cx.gs) {
					// The AI's audience queued for the network.
					let pending = &mut cx.gs.mp_peer.pending_deal;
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
							to.insert_at_end(item[0], item[1], item[2]);
						}
					}
					let other_player = form(cx, id).other;
					let network = &mut cx.gs.mp_peer;
					network.deferred_popup = 0x400;
					network.deferred_args[0] = arg;
					network.deferred_args[1] = message;
					network.deferred_args[2] = other_player;
					network.deferred_args[3] = NONE;
					return;
				}
				// The AI asks the player for an audience.
				let refused = frame_popup(cx, |cx, audience_popup| {
					let other_player = other(cx);
					let noun = Leader::civ_noun(&mut cx.rules(), other_player);
					param(cx, 0, &noun);
					let m = me(cx);
					let name = Leader::civ_formal_name(&mut cx.rules(), m);
					param(cx, 1, &name);
					let m = me(cx);
					text_param_int(cx.es, 0, m);
					let script = cx.ui.script_path.view().to_vec();
					dispatch::start_popup(
						cx,
						audience_popup,
						&script,
						literals::STR_CONFIRM_DIPLOMACY,
						-1,
						None,
						0,
						None,
					);
					BasePopup::exec(cx, audience_popup, 0, None) != 0
				});
				if refused {
					return;
				}
			}
		} else {
			if civ == -1 {
				// Whom the player meets, chosen from those met, contact
				// checked with the others first.
				for player in 1..32 {
					let player_id = cx.gs.players[player as usize].id;
					if player == me(cx)
						|| cx.gs.game.active_players & (1u32 << (player_id as u32 & 31)) == 0
						|| cx.gs.players[me(cx) as usize].contact[player as usize] & 1 != 0
					{
						continue;
					}
					let m = me(cx);
					Leader::check_met(&mut cx.rules(), m, player);
				}
				let m = me(cx);
				let chosen = DiplomacyWindow::choose_player(cx, m);
				form_mut(cx, id).other = chosen;
				if chosen == -1 || cx.gs.players[chosen as usize].id == 0 {
					return;
				}
			}
			let (other_player, m) = (other(cx), me(cx));
			if (!is_multiplayer(cx.gs) || !is_person(cx, other_player))
				&& !Leader::ai_is_willing_to_talk(cx.gs, other_player, m)
			{
				let noun = Leader::civ_noun(&mut cx.rules(), other_player);
				param(cx, 0, &noun);
				let script = cx.ui.script_path.view().to_vec();
				let flags = if is_multiplayer(cx.gs) { 0x4000 } else { 0 };
				BasePopup::form_set_text(
					cx,
					popup_form,
					&script,
					ui_literals::STR_NO_DIPLOMACY,
					NONE,
					None,
					flags,
					None,
				);
				BasePopup::exec(cx, popup_form, 0, None);
				return;
			}
		}
		// The meeting.
		if is_multiplayer(cx.gs) && is_person(cx, other(cx)) && no_audience != 0 {
			let (m, other_player) = (me(cx), other(cx));
			crate::net::senders::send_contact_civ(cx, m, other_player);
			return;
		}
		let (m, other_player) = (me(cx), other(cx));
		Leader::meet_civ(&mut cx.rules(), m, other_player, false);
		// The other's flag of a meeting with the player [guess], cleared.
		let (m, other_player) = (me(cx), other(cx));
		if cx.gs.players[other_player as usize].contact[m as usize] & 2 != 0 {
			if is_multiplayer(cx.gs) {
				cx.ui.send_set_history(cx.gs, cx.es, other_player, m, 2, 1);
			} else {
				cx.gs.players[other_player as usize].contact[m as usize] &= !2u32;
			}
			if message == -1 && !is_person(cx, other_player) {
				Leader::ai_first_contact(&mut cx.rules(), other_player, m, false);
				return;
			}
		}
		let chat = form(cx, id).chat.id;
		if !is_person(cx, other(cx)) || !is_multiplayer(cx.gs) {
			dispatch::hide(cx, chat);
		}
		if is_multiplayer(cx.gs) && is_person(cx, other(cx)) {
			EditBox::set_text(cx, chat, Some(&mut literals::STR_NONE.to_vec()));
		}
		if is_multiplayer(cx.gs) {
			crate::net::mp_screens::pump(cx);
		}
		// The offers copied in (ours to their side's list, theirs to ours, as
		// the screen sees them from the other side): treaties first, the rest
		// after.
		let copy_in = |cx: &mut UiCx<'_>| {
			for (from, to_ours) in [
				(our_offers.as_deref(), false),
				(their_offers.as_deref(), true),
			] {
				for [kind, sub, amount] in from.map_or_else(Vec::new, items_of) {
					let list = offers_mut(cx, id, to_ours);
					if kind == 0 || kind == 1 || kind == 2 {
						list.insert_at_beginning(kind, sub, amount);
					} else {
						list.insert_at_end(kind, sub, amount);
					}
				}
			}
		};
		let our_count = our_offers.as_deref().map_or(0, |list| list.count);
		let their_count = their_offers.as_deref().map_or(0, |list| list.count);
		if is_person(cx, other(cx)) && is_multiplayer(cx.gs) {
			form_mut(cx, id).mode = 2;
			dispatch::show(cx, chat, 0);
			dispatch::redraw(cx, chat);
		} else if is_person(cx, other(cx)) && cx.gs.game.is_offline_mp != 0 {
			DiplomacyWindow::clear_table(cx, id);
			form_mut(cx, id).mode = 2;
			copy_in(cx);
		} else if our_count != 0 || their_count != 0 {
			DiplomacyWindow::clear_table(cx, id);
			let form_data = form_mut(cx, id);
			form_data.mode = 3;
			form_data.their_proposal = 1;
			copy_in(cx);
		} else if their_proposal != 0 {
			DiplomacyWindow::clear_table(cx, id);
			let form_data = form_mut(cx, id);
			form_data.mode = 4;
			form_data.their_proposal = 0;
		} else {
			let any = offers(cx, id, false).count != 0 || offers(cx, id, true).count != 0;
			let form_data = form_mut(cx, id);
			form_data.mode = if any { 2 } else { 1 };
			form_data.their_proposal = 0;
		}
		let form_data = form_mut(cx, id);
		form_data.meeting = meeting;
		form_data.leader_time = milliseconds();
		// The leader's art.
		let other_player = form_data.other;
		let leader_time = form_data.leader_time;
		let leader_surface = SurfaceAt::Engine(form_data.leader_surface.0);
		DiplomacyWindow::with_leader(cx, id, |cx, leader| {
			leader.init(cx, other_player, false, -1);
			leader.animate_head(cx, leader_time, leader_surface);
			leader.reset();
		});
		let form_data = form_mut(cx, id);
		form_data.expression = 1;
		form_data.hovered_expression = NONE;
		if is_person(cx, other(cx)) {
			form_mut(cx, id).leader.set_happy_percent(0x32);
		}
		let form_data = form_mut(cx, id);
		form_data.first_ours = 0;
		form_data.first_theirs = 0;
		form_data.first_deal = 0;
		form_data.first_their_offer = 0;
		form_data.first_our_offer = 0;
		form_data.trade_state = 1;
		form_data.can_say = [1; 7];
		// Its words: at war, 0x21; without a message, a third the player is
		// at war with too and that is aggressive toward it, from one that
		// rand picks (0x1f with it), or 0x20.
		if message == -1 {
			let (m, other_player) = (me(cx), other(cx));
			if cx.gs.players[m as usize].at_war[other_player as usize] != 0 {
				message = 0x21;
			} else {
				let start = (cx.es.rand.rand() as i32 % 31) & 0xffff;
				message = 0x20;
				for k in 1..32 {
					let p = (start + k) % 31 + 1;
					let player_id = cx.gs.players[p as usize].id;
					if cx.gs.game.active_players & (1u32 << (player_id as u32 & 31)) == 0 {
						continue;
					}
					let mine = &cx.gs.players[m as usize];
					if mine.alliances[p as usize] & (1u32 << (other_player as u32 & 31)) == 0 {
						let treaties = mine.treaties[other_player as usize];
						if treaties & 4 == 0 && treaties & 1 == 0 {
							continue;
						}
					}
					if mine.at_war[p as usize] == 0
						|| cx.gs.players[other_player as usize].at_war[p as usize] == 0
					{
						continue;
					}
					let third = &cx.gs.players[p as usize];
					if third.relations[m as usize][Leader::INCIDENTS as usize] > 0
						|| third.relations[m as usize][Leader::AGGRESSION as usize] > 0
					{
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
		let lines = DiplomacyWindow::num_lines(cx, id, message, arg, WORDS_WIDTH);
		let form_data = form_mut(cx, id);
		form_data.their_message = message;
		form_data.their_message_arg = arg;
		form_data.their_message_lines = lines;
		// The outcome its words lead to.
		if message == 5 {
			form_data.their_proposal = 0;
		}
		form_data.outcome = match message {
			2 => 1,
			5 => 3,
			6 => 2,
			7 => 4,
			8 => 5,
			_ => 0,
		};
		DiplomacyWindow::rebuild_table(cx, id);
		DiplomacyWindow::reset_our_message_choices(cx, id);
		// Without the offers the words are about, the trade ends.
		let theirs = offers(cx, id, false).count;
		let ours = offers(cx, id, true).count;
		match form(cx, id).outcome {
			3 => {
				if theirs == 0 || ours == 0 {
					return DiplomacyWindow::clear_table(cx, id);
				}
			}
			1 => {
				if theirs == 0 && ours == 0 {
					return DiplomacyWindow::clear_table(cx, id);
				}
				// Its offence counted.
				let (m, other_player) = (me(cx), other(cx));
				if is_multiplayer(cx.gs) {
					let n = cx.gs.players[m as usize].relations[other_player as usize]
						[Leader::TRIBUTE_DEMANDED as usize];
					cx.ui.send_set_memory(
						cx.gs,
						cx.es,
						m,
						other_player,
						Leader::TRIBUTE_DEMANDED as i32,
						n + 1,
					);
				} else {
					cx.gs.players[m as usize].relations[other_player as usize]
						[Leader::TRIBUTE_DEMANDED as usize] += 1;
				}
			}
			_ => {}
		}
		let gui = cx.ui.game_interface();
		window_redraw(cx, gui);
		form_mut(cx, id).is_open = 1;
		close_popups(cx, false);
		dispatch::set_modal(cx, id, 0, Some(IDLE), None);
	}

	/// The AI's words (0x00510730): for each of its 53 messages, the names
	/// (the two players', a third's), offers, unit or city the words take
	/// as parameters, and the section of Text\diplomacy.txt that has them.
	/// The section's head groups its lines by the other's civilization, the
	/// players' power [guess] and the other's mood; its messages so far pick
	/// the line in its group, which becomes temp_str (and the section's name
	/// after it, with a debugging flag [guess] outside a network game).
	pub fn ai_comment(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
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
						b'L' => Leader::leader_name(&mut cx.rules(), p),
						b'F' => Leader::civ_formal_name(&mut cx.rules(), p),
						b'A' => Leader::civ_adjective(cx.gs, p),
						_ => Leader::civ_noun(&mut cx.rules(), p),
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
			DiplomacyWindow::parse_deal(cx, id, index, &list, skip_peace);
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
					let unit = Leader::ai_best_military_land_unit(cx.gs, other);
					if unit == -1 {
						temp_clear(cx);
						let troops = label_at(cx, labels::TROOPS);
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
				let war = at_war(cx);
				say(cx, "LM");
				name(if war {
					"AICOUNTERWAR"
				} else {
					"AICOUNTERPEACE"
				});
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
		DiplomacyWindow::print_section(cx, id, &section);
	}
}

/// The screen's sprites, in their order in it.
fn sprites(cx: &UiCx<'_>, id: WindowId) -> Vec<civ3_engine::flc::SpriteRef> {
	let form_data = form(cx, id);
	[
		form_data.talk_art,
		form_data.proposal_art,
		form_data.trade_art,
		form_data.up_arrow,
		form_data.down_arrow,
		form_data.person_art,
	]
	.iter()
	.chain(&form_data.expanded_icons)
	.chain(&form_data.icons)
	.chain([&form_data.advice_box])
	.map(|sprite| sprite.0)
	.collect()
}

/// The screen's vtables: its window's and its surface's.
fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
	cx.ui.windows.window_mut(id).vtable = DiplomacyWindow::CLASS_VTABLE;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable
		.vtable = DiplomacyWindow::SURFACE_CLASS;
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
			.target_city_by_landmass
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
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y), city_data.id)
		};
		for k in 1..25 {
			let (dx, _) = neighbor_offset(k);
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
			if i32::from(cx.gs.tiles[tile].continent()) != g {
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
