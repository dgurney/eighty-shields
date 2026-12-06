//! The diplomacy screen's deals: the AI's answers to what the player asks
//! and proposes, the deal made, and the foreign advisor's word on a
//! trade.

use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_game::interface::Network;
use civ3_game::net::message::{MessageHead, MessageKind, head_size, to_all};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;

use crate::advisors::WordAt;
use crate::advisors::advisors::{advisor_say_script, advisor_say_skipping};
use crate::controls::window::window_refresh;
use crate::diplomacy::diplomacy_form::surface_wrap_line;
use crate::diplomacy::diplomacy_messages::consider_trade;
use crate::diplomacy_form::DiplomacyForm;
use crate::diplomacy_text::{
	form, form_mut, is_person, items_of, offers, set_font, surface_of, temp,
};
use crate::state::UiCx;

civ3_base::string!(str_dipl_trade_land = b"DIPLOADVICETRADE_LAND");
civ3_base::string!(str_dipl_trade_our_embargo = b"DIPLOADVICETRADE_OUREMBARGO");
civ3_base::string!(str_dipl_trade_their_embargo = b"DIPLOADVICETRADE_THEIREMBARGO");
civ3_base::string!(str_dipl_trade_water = b"DIPLOADVICETRADE_WATER");

/// The width the other party's words wrap at.
const words_width: i32 = 0x1a8;
// The relations' counts toward another player that the deals raise: a
// demand it yielded to, one it refused, what it was given and the trades
// made [guess].
const relation_yielded: u32 = 7;
const relation_refused: u32 = 8;
const relation_given: u32 = 9;
const relation_trades: u32 = 10;
// The AI's answers to a deal (slot 0x94): its acceptance, and the first
// message that is not the AI's own.
const answer_accept: i32 = 0x24;
const first_other_message: i32 = 0x35;
// The messages: its peace, its terms for peace, its refusal of peace, its
// refusal of a threat, and its giving in to a demand and thanks for a gift.
const message_peace: i32 = 0x18;
const message_peace_terms: i32 = 0x15;
const message_no_peace: i32 = 0x19;
const message_reject_threat: i32 = 0x29;
const message_yield: i32 = 0x22;
const message_thanks: i32 = 0x23;
// What a proposal is: a demand, a trade or a gift.
const propose_demand: i32 = 0;
const propose_trade: i32 = 1;
const propose_gift: i32 = 2;
/// A network game's deal: the items of a side at most, as triples.
const mp_deal_items: usize = 0x264;

/// The other party's words `message` set, with the lines they take.
fn say(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
	let lines = DiplomacyForm::set_their_message(cx, id, message, arg, words_width);
	let f = form_mut(cx, id);
	f.their_message = message;
	f.their_message_arg = arg;
	f.their_message_lines = lines;
}

/// The same for the words that either party may say, each line wrapped by
/// itself.
fn say_any(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
	let surface = surface_of(id);
	set_font(cx, surface, 0);
	DiplomacyForm::print_any_message(cx, id, message, arg);
	let text = temp(cx);
	let mut at = Some(0usize);
	let mut lines = 0;
	while let Some(from) = at {
		at = surface_wrap_line(cx, surface, Some(&text[from..]), words_width).map(|n| from + n);
		lines += 1;
	}
	let f = form_mut(cx, id);
	f.their_message = message;
	f.their_message_arg = arg;
	f.their_message_lines = lines;
}

/// A count of a player's relations toward another raised by `add`: sent in
/// a network game, else set.
fn set_relation(cx: &mut UiCx<'_>, from: i32, to: i32, which: u32, add: i32) {
	let count = cx.gs.players[from as usize].relations[to as usize][which as usize];
	let value = (count as u32).wrapping_add(add as u32) as i32;
	if is_multiplayer(cx.gs) {
		cx.ui
			.send_relation(cx.gs, cx.es, from, to, which as i32, value);
	} else {
		cx.gs.players[from as usize].relations[to as usize][which as usize] = value;
	}
}

/// The table's two lists lent to `f` (ours, then theirs) and put back.
fn with_offers<T>(
	cx: &mut UiCx<'_>,
	id: WindowId,
	f: impl FnOnce(
		&mut UiCx<'_>,
		&mut civ3_game::player::TripleList,
		&mut civ3_game::player::TripleList,
	) -> T,
) -> T {
	let form = form_mut(cx, id);
	let at = form.other as usize;
	let mut ours = std::mem::take(&mut form.our_offers[at]);
	let mut theirs = std::mem::take(&mut form.their_offers[at]);
	let result = f(cx, &mut ours, &mut theirs);
	let form = form_mut(cx, id);
	form.our_offers[at] = ours;
	form.their_offers[at] = theirs;
	result
}

/// A side's offers as a network game's deal sends them: 0x264 items of
/// three dwords, -1 past the side's. A side of more items than that sends
/// its first 0x264, where the original's copy runs past its frame's array.
pub(crate) fn deal_items(list: &civ3_game::player::TripleList) -> Vec<[i32; 3]> {
	let mut items = vec![[-1; 3]; mp_deal_items];
	for (to, item) in items.iter_mut().zip(items_of(list)) {
		*to = item;
	}
	items
}

impl DiplomacyForm {
	/// The player asks for peace (0x00516e80): the AI's peace as it offers
	/// it (its words 0x18, the screen showing its proposal unless trading),
	/// else its terms for peace (0x15, as a proposal to accept or refuse),
	/// each with what can be traded and the player's choices anew and the
	/// leader's mood up; or its refusal (0x19), after which the player
	/// cannot ask again [guess], with the mood down.
	pub fn ask_peace(cx: &mut UiCx<'_>, id: WindowId) {
		let proposed = |cx: &mut UiCx<'_>, message: i32| {
			say(cx, id, message, 0);
			DiplomacyForm::assemble_tradable_items(cx, id);
			DiplomacyForm::reset_our_message_choices(cx, id);
			form_mut(cx, id).leader.mood_up();
		};
		let other = form(cx, id).other;
		let screen = cx.ui.screen_player();
		let offers_peace = with_offers(cx, id, |cx, ours, theirs| {
			Player::ai_offer_peace(cx.gs, other, ours, theirs, screen, true)
		});
		if offers_peace {
			let f = form_mut(cx, id);
			if f.mode != 2 {
				f.mode = 3;
			}
			f.their_proposal = 1;
			f.messages_said += 1;
			proposed(cx, message_peace);
			return;
		}
		let screen = cx.ui.screen_player();
		let terms = with_offers(cx, id, |cx, ours, theirs| {
			Player::peace_terms(cx.gs, other, ours, theirs, screen)
		});
		if terms {
			let f = form_mut(cx, id);
			f.their_proposal = 1;
			f.mode = 3;
			f.outcome = 2;
			f.messages_said += 1;
			proposed(cx, message_peace_terms);
		} else {
			let f = form_mut(cx, id);
			f.can_say[(0x44 - DiplomacyForm::first_refusable) as usize] = 0;
			f.messages_said += 1;
			say(cx, id, message_no_peace, 0);
			DiplomacyForm::reset_our_message_choices(cx, id);
			form_mut(cx, id).leader.mood_down();
		}
	}

	/// The deal on the table made (0x005171f0): `counted`, each side's
	/// count of trades with the other raised; the two sides' offers applied
	/// to both players (in a network game sent, as copies of at most 0x264
	/// items a side); with peace among the other's offers, peace between
	/// the alliances (player_make_alliance_peace); the offers deleted and,
	/// unless peace was offered, the two's deals in progress ended; then
	/// what can be traded anew, for an AI the player's choices and the
	/// leader's mood up, and the message log refreshed.
	pub fn accept_deal(cx: &mut UiCx<'_>, id: WindowId, counted: bool) {
		let other = form(cx, id).other;
		if counted {
			// Both parts are read before either is sent, as the original
			// does in a network game; outside one the second is raised after
			// the first, which is the same.
			let screen = cx.ui.screen_player();
			set_relation(cx, screen, other, relation_trades, 1);
			set_relation(cx, other, screen, relation_trades, 1);
		}
		// The rules read the two lists, which stay the table's.
		let ours = offers(cx, id, true).clone();
		let theirs = offers(cx, id, false).clone();
		let screen = cx.ui.screen_player();
		if is_multiplayer(cx.gs) {
			let their_copy = deal_items(&theirs);
			let our_copy = deal_items(&ours);
			crate::net::senders::send_deal(cx, screen, other, &their_copy, &our_copy);
		} else {
			Player::apply_trade(&mut cx.rules(), screen, other, &theirs, &ours);
			let screen = cx.ui.screen_player();
			Player::apply_trade(&mut cx.rules(), other, screen, &ours, &theirs);
		}
		// With peace among what the other gives, peace between the
		// alliances.
		for item in items_of(&theirs) {
			if item[0] != 0 || item[1] != 0 {
				continue;
			}
			let screen = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				mp_send_alliance_peace(cx, screen, other);
			} else {
				Player::make_alliance_peace(&mut cx.rules(), screen, other);
			}
			break;
		}
		// Peace offered ends the meeting without ending the deals. The
		// treaties' list holds peace where the start-up read its names.
		let f = form_mut(cx, id);
		if f.item(DiplomacyForm::treaties, 0)
			.is_some_and(|peace| peace.offered != 0)
		{
			f.meeting = 0;
		}
		f.their_proposal = 0;
		let at = f.other as usize;
		f.their_offers[at].clear();
		f.our_offers[at].clear();
		if f.meeting != 0 {
			f.meeting = 0;
			let screen = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				crate::net::senders::send_end_deals(cx, screen, other);
			} else {
				Player::end_deal_item(&mut cx.rules(), screen, other, 0, 0, 0);
				let screen = cx.ui.screen_player();
				Player::end_deal_item(&mut cx.rules(), other, screen, 0, 0, 0);
			}
		}
		let f = form_mut(cx, id);
		f.first_their_offer = 0;
		f.first_our_offer = 0;
		DiplomacyForm::assemble_tradable_items(cx, id);
		if !is_person(cx, other) {
			DiplomacyForm::reset_our_message_choices(cx, id);
			form_mut(cx, id).leader.mood_up();
		}
		let gui = cx.ui.main_gui();
		window_refresh(cx, gui);
	}

	/// The player's proposal put to the AI (0x00517610), a demand (`how`
	/// 0), a trade (1) or a gift (2), by its answer to the deal (slot 0x94).
	/// Accepted: a gift's value counted in its relations; its words (0x22 to
	/// a demand, 0x23 to a gift, else the answer) and the deal made, counted
	/// for a trade. A demand refused that it yields to
	/// (player_would_yield_to_demand) is accepted so, with its relations'
	/// count of that; one it does not yield to counts there too and gets
	/// 0x29; anything else refused gets the answer as its words, about the
	/// third player the answer names. A refusal turns the leader's mood
	/// down.
	pub fn propose_deal(cx: &mut UiCx<'_>, id: WindowId, how: i32) {
		// The deal's shortfall and the third player the AI's answer names,
		// where the original's frame has them.
		let (mut shortfall, mut third) = (0, 0);
		let other = form(cx, id).other;
		let answer = consider_trade(cx, id, &mut shortfall, &mut third);
		let refused = |cx: &mut UiCx<'_>, message: i32, arg: i32| {
			say(cx, id, message, arg);
			form_mut(cx, id).leader.mood_down();
		};
		let accepted = answer == answer_accept;
		if accepted {
			if how == propose_gift && shortfall > 0 {
				let screen = cx.ui.screen_player();
				set_relation(cx, other, screen, relation_given, shortfall);
			}
		} else if how != propose_demand {
			let named = third;
			if answer < first_other_message {
				form_mut(cx, id).messages_said += 1;
			}
			return refused(cx, answer, named);
		} else {
			let screen = cx.ui.screen_player();
			if !Player::would_yield_to_demand(cx.gs, other, screen, shortfall) {
				set_relation(cx, screen, other, relation_refused, 1);
				form_mut(cx, id).messages_said += 1;
				return refused(cx, message_reject_threat, 0);
			}
		}
		form_mut(cx, id).mode = 1;
		if how == propose_demand {
			let screen = cx.ui.screen_player();
			set_relation(cx, screen, other, relation_yielded, 1);
			form_mut(cx, id).messages_said += 1;
			say_any(cx, id, message_yield, 0);
		} else if how == propose_gift {
			form_mut(cx, id).messages_said += 1;
			say_any(cx, id, message_thanks, 0);
		} else {
			let named = third;
			if answer < first_other_message {
				form_mut(cx, id).messages_said += 1;
			}
			say_any(cx, id, answer, named);
		}
		DiplomacyForm::accept_deal(cx, id, how == propose_trade);
	}

	/// The foreign advisor's word on trade with the other party
	/// (0x00517ee0), into the advisors' words: none at war;
	/// DIPLOADVICETRADE_OUREMBARGO or _THEIREMBARGO where one has an embargo
	/// against the other; none with a trade route to it; else _LAND or
	/// _WATER by whether the capitals share a landmass.
	pub fn advise_trade(cx: &mut UiCx<'_>, id: WindowId) {
		// The script's parse position and its conditions' results, where the
		// original's frame has them.
		let mut line_at = Vec::new();
		let mut value_at = 0;
		let mut other_at = 0;
		let other = form(cx, id).other;
		let begin = |cx: &mut UiCx<'_>| {
			cx.ui.advisor_words.trade_word.chars[0] = 0;
			let noun = Player::civ_noun(&mut cx.rules(), other);
			text_param_string(cx.es, 0, &noun, -1, -1);
			WordAt::Trade
		};
		let mine = cx.ui.screen_player();
		if cx.gs.players[mine as usize].at_war[other as usize] != 0 {
			return;
		}
		if cx.gs.players[mine as usize].embargoes[other as usize] != 0 {
			let into = begin(cx);
			advisor_say_skipping(cx, str_dipl_trade_our_embargo.get(), into);
			return;
		}
		let mut section = str_dipl_trade_their_embargo;
		if cx.gs.players[other as usize].embargoes[mine as usize] == 0 {
			if Player::trade_route_to(cx.gs, mine, other, true) {
				return;
			}
			section = if player_capitals_share_landmass(cx, mine, other) {
				str_dipl_trade_land
			} else {
				str_dipl_trade_water
			};
		}
		let into = begin(cx);
		advisor_say_script(
			cx,
			section.get(),
			into,
			&mut line_at,
			&mut other_at,
			&mut value_at,
		);
	}
}

/// Whether player `p`'s capital and q's are on one landmass (0x00501390);
/// not without both.
pub fn player_capitals_share_landmass(cx: &UiCx<'_>, p: i32, q: i32) -> bool {
	let cities = &cx.gs.city_list;
	let mine = cities.object(cx.gs.players[p as usize].capital);
	let theirs = cities.object(cx.gs.players[q as usize].capital);
	let (Some(mine), Some(theirs)) = (mine, theirs) else {
		return false;
	};
	let map = &cx.gs.scenario.map;
	let tile = |city: civ3_game::city::CityRef| {
		let c = &cx.gs.cities[city];
		let index = ((map.width >> 1) as u32)
			.wrapping_mul(i32::from(c.y) as u32)
			.wrapping_add((i32::from(c.x) as u32 & 0xffff) >> 1)
			& 0xffff;
		map.tile(cx.gs, index as i32)
	};
	let here = tile(mine);
	let there = tile(theirs);
	let theirs_landmass = cx.gs.tiles[there].get_landmass();
	cx.gs.tiles[here].get_landmass() == theirs_landmass
}

/// A network game's message of peace between two players' alliances
/// (0x00476040, kind 0x72), on the network object: its head, made for its
/// kind and size, and the two players, sent past the network object's
/// second step since its reset. Its kind is none of the few that go out in
/// any state of the connection.
pub fn mp_send_alliance_peace(cx: &mut UiCx<'_>, from: i32, to: i32) {
	// The message, in the original's frame (TwoPlayersMessage, 0x38 bytes):
	// its head, and past it the player and the other.
	const size: u32 = 0x38;
	let mut head = MessageHead::default();
	crate::net::message::make(cx, &mut head, MessageKind::alliance_peace, size, 0, to_all);
	let mut body = [0u8; (size - head_size) as usize];
	body[0..4].copy_from_slice(&from.to_le_bytes());
	body[4..8].copy_from_slice(&to.to_le_bytes());
	if cx.gs.mp_object.steps_since_reset > 2 {
		crate::net::layer_state::message_send(cx, 0, &mut head, &body, 8);
	}
}
