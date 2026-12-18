//! The diplomacy screen's deals: the AI's answers to what the player asks
//! and proposes, the deal made, and the foreign advisor's word on a
//! trade.

use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_game::interface::Network;
use civ3_game::net::message::{HEAD_SIZE, MessageHead, MessageKind, TO_ALL};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;

use crate::advisors::AdvisorMessageAt;
use crate::advisors::advisors::{advisor_say_script, advisor_say_skipping};
use crate::controls::window::window_redraw;
use crate::diplomacy::diplomacy_messages::{TradeAnswer, consider_trade};
use crate::diplomacy_form::DiplomacyWindow;
use crate::diplomacy_text::{form, form_mut, is_person, items_of, offers};
use crate::state::UiCx;

civ3_base::string!(STR_DIPL_TRADE_LAND = b"DIPLOADVICETRADE_LAND");
const STR_DIPL_TRADE_OUR_EMBARGO: &[u8] = b"DIPLOADVICETRADE_OUREMBARGO";
civ3_base::string!(STR_DIPL_TRADE_THEIR_EMBARGO = b"DIPLOADVICETRADE_THEIREMBARGO");
civ3_base::string!(STR_DIPL_TRADE_WATER = b"DIPLOADVICETRADE_WATER");

/// The width the other party's words wrap at.
const WORDS_WIDTH: i32 = 0x1a8;
// The AI's answers to a deal (slot 0x94): its acceptance, and the first
// message that is not the AI's own.
const ANSWER_ACCEPT: i32 = 0x24;
const FIRST_OTHER_MESSAGE: i32 = 0x35;
// The messages: its peace, its terms for peace, its refusal of peace, its
// refusal of a threat, and its giving in to a demand and thanks for a gift.
const MESSAGE_PEACE: i32 = 0x18;
const MESSAGE_PEACE_TERMS: i32 = 0x15;
const MESSAGE_NO_PEACE: i32 = 0x19;
const MESSAGE_REJECT_THREAT: i32 = 0x29;
const MESSAGE_YIELD: i32 = 0x22;
const MESSAGE_THANKS: i32 = 0x23;
// What a proposal is: a demand, a trade or a gift.
const PROPOSE_DEMAND: i32 = 0;
const PROPOSE_TRADE: i32 = 1;
const PROPOSE_GIFT: i32 = 2;
/// A network game's deal: the items of a side at most, as triples.
const MP_DEAL_ITEMS: usize = 0x264;

/// The other party's words `message` set, with the lines they take. Some
/// the original measures by its own inline copy of that, which comes to the
/// same.
fn say(cx: &mut UiCx<'_>, id: WindowId, message: i32, arg: i32) {
	let lines = DiplomacyWindow::num_lines(cx, id, message, arg, WORDS_WIDTH);
	let form = form_mut(cx, id);
	form.their_message = message;
	form.their_message_arg = arg;
	form.their_message_lines = lines;
}

/// A count of a player's relations toward another raised by `add`: sent in
/// a network game, else set.
fn set_relation(cx: &mut UiCx<'_>, from: i32, to: i32, which: u32, add: i32) {
	let count = cx.gs.players[from as usize].relations[to as usize][which as usize];
	let value = (count as u32).wrapping_add(add as u32) as i32;
	if is_multiplayer(cx.gs) {
		cx.ui
			.send_set_memory(cx.gs, cx.es, from, to, which as i32, value);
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
		&mut civ3_game::player::OfferList,
		&mut civ3_game::player::OfferList,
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
pub(crate) fn deal_items(
	list: &civ3_game::player::OfferList,
) -> Vec<civ3_game::player::OfferRecord> {
	let mut items = vec![[-1; 3]; MP_DEAL_ITEMS];
	for (to, item) in items.iter_mut().zip(items_of(list)) {
		*to = item;
	}
	items
}

impl DiplomacyWindow {
	/// The player asks for peace (0x00516e80): the AI's peace as it offers
	/// it (its words 0x18, the screen showing its proposal unless trading),
	/// else its terms for peace (0x15, as a proposal to accept or refuse),
	/// each with what can be traded and the player's choices anew and the
	/// leader's mood up; or its refusal (0x19), after which the player
	/// cannot ask again [guess], with the mood down.
	pub fn create_peace_treaty_offer(cx: &mut UiCx<'_>, id: WindowId) {
		let proposed = |cx: &mut UiCx<'_>, message: i32| {
			say(cx, id, message, 0);
			DiplomacyWindow::rebuild_table(cx, id);
			DiplomacyWindow::reset_our_message_choices(cx, id);
			form_mut(cx, id).leader.quick_smile();
		};
		let other = form(cx, id).other;
		let screen = cx.ui.screen_player();
		let offers_peace = with_offers(cx, id, |cx, ours, theirs| {
			Leader::ai_create_peace_treaty_offer(cx.gs, other, ours, theirs, screen, true)
		});
		if offers_peace {
			let form_data = form_mut(cx, id);
			if form_data.mode != 2 {
				form_data.mode = 3;
			}
			form_data.their_proposal = 1;
			form_data.messages_said += 1;
			proposed(cx, MESSAGE_PEACE);
			return;
		}
		let screen = cx.ui.screen_player();
		let terms = with_offers(cx, id, |cx, ours, theirs| {
			Leader::ai_give_peace_treaty_offer(cx.gs, other, ours, theirs, screen)
		});
		if terms {
			let form_data = form_mut(cx, id);
			form_data.their_proposal = 1;
			form_data.mode = 3;
			form_data.outcome = 2;
			form_data.messages_said += 1;
			proposed(cx, MESSAGE_PEACE_TERMS);
		} else {
			let form_data = form_mut(cx, id);
			form_data.can_say[(0x44 - DiplomacyWindow::FIRST_REFUSABLE) as usize] = 0;
			form_data.messages_said += 1;
			say(cx, id, MESSAGE_NO_PEACE, 0);
			DiplomacyWindow::reset_our_message_choices(cx, id);
			form_mut(cx, id).leader.quick_frown();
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
	pub fn implement_offer(cx: &mut UiCx<'_>, id: WindowId, counted: bool) {
		let other = form(cx, id).other;
		if counted {
			// Both parts are read before either is sent, as the original
			// does in a network game; outside one the second is raised after
			// the first, which is the same.
			let screen = cx.ui.screen_player();
			set_relation(cx, screen, other, Leader::TRADES, 1);
			set_relation(cx, other, screen, Leader::TRADES, 1);
		}
		// The rules read the two lists, which stay the table's.
		let ours = offers(cx, id, true).clone();
		let theirs = offers(cx, id, false).clone();
		let screen = cx.ui.screen_player();
		if is_multiplayer(cx.gs) {
			let their_copy = deal_items(&theirs);
			let our_copy = deal_items(&ours);
			crate::net::senders::send_new_deal(cx, screen, other, &their_copy, &our_copy);
		} else {
			Leader::accept_offer(&mut cx.rules(), screen, other, &theirs, &ours);
			let screen = cx.ui.screen_player();
			Leader::accept_offer(&mut cx.rules(), other, screen, &ours, &theirs);
		}
		// With peace among what the other gives, peace between the
		// alliances.
		for item in items_of(&theirs) {
			if item[0] != 0 || item[1] != 0 {
				continue;
			}
			let screen = cx.ui.screen_player();
			if is_multiplayer(cx.gs) {
				mp_send_locked_alliance_peace(cx, screen, other);
			} else {
				Leader::ai_locked_alliance_peace(&mut cx.rules(), screen, other);
			}
			break;
		}
		// Peace offered ends the meeting without ending the deals. The
		// treaties' list holds peace where the start-up read its names.
		let form_data = form_mut(cx, id);
		if form_data
			.item(DiplomacyWindow::TREATIES, 0)
			.is_some_and(|peace| peace.offered != 0)
		{
			form_data.meeting = 0;
		}
		DiplomacyWindow::clear_table(cx, id);
		DiplomacyWindow::rebuild_table(cx, id);
		if !is_person(cx, other) {
			DiplomacyWindow::reset_our_message_choices(cx, id);
			form_mut(cx, id).leader.quick_smile();
		}
		let gui = cx.ui.game_interface();
		window_redraw(cx, gui);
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
		let other = form(cx, id).other;
		let TradeAnswer {
			answer,
			shortfall,
			third,
		} = consider_trade(cx, id);
		let refused = |cx: &mut UiCx<'_>, message: i32, arg: i32| {
			say(cx, id, message, arg);
			form_mut(cx, id).leader.quick_frown();
		};
		if answer == ANSWER_ACCEPT {
			if how == PROPOSE_GIFT && shortfall > 0 {
				let screen = cx.ui.screen_player();
				set_relation(cx, other, screen, Leader::GIFT_VALUE, shortfall);
			}
		} else if how != PROPOSE_DEMAND {
			if answer < FIRST_OTHER_MESSAGE {
				form_mut(cx, id).messages_said += 1;
			}
			return refused(cx, answer, third);
		} else {
			let screen = cx.ui.screen_player();
			if !Leader::ai_give_tribute(cx.gs, other, screen, shortfall) {
				set_relation(cx, screen, other, Leader::TRIBUTE_REFUSED, 1);
				form_mut(cx, id).messages_said += 1;
				return refused(cx, MESSAGE_REJECT_THREAT, 0);
			}
		}
		form_mut(cx, id).mode = 1;
		if how == PROPOSE_DEMAND {
			let screen = cx.ui.screen_player();
			set_relation(cx, screen, other, Leader::TRIBUTE_PAID, 1);
			form_mut(cx, id).messages_said += 1;
			say(cx, id, MESSAGE_YIELD, 0);
		} else if how == PROPOSE_GIFT {
			form_mut(cx, id).messages_said += 1;
			say(cx, id, MESSAGE_THANKS, 0);
		} else {
			if answer < FIRST_OTHER_MESSAGE {
				form_mut(cx, id).messages_said += 1;
			}
			say(cx, id, answer, third);
		}
		DiplomacyWindow::implement_offer(cx, id, how == PROPOSE_TRADE);
	}

	/// The foreign advisor's word on trade with the other party
	/// (0x00517ee0), into the advisors' words: none at war;
	/// DIPLOADVICETRADE_OUREMBARGO or _THEIREMBARGO where one has an embargo
	/// against the other; none with a trade route to it; else _LAND or
	/// _WATER by whether the capitals share a landmass.
	pub fn advisor_no_trade(cx: &mut UiCx<'_>, id: WindowId) {
		let other = form(cx, id).other;
		let begin = |cx: &mut UiCx<'_>| {
			cx.ui.advisor_ai.diplo_message.chars[0] = 0;
			let noun = Leader::civ_noun(&mut cx.rules(), other);
			text_param_string(cx.es, 0, &noun, -1, -1);
			AdvisorMessageAt::Diplomacy
		};
		let mine = cx.ui.screen_player();
		if cx.gs.players[mine as usize].at_war[other as usize] != 0 {
			return;
		}
		if cx.gs.players[mine as usize].embargoes[other as usize] != 0 {
			let into = begin(cx);
			advisor_say_skipping(cx, STR_DIPL_TRADE_OUR_EMBARGO, into);
			return;
		}
		let section = if cx.gs.players[other as usize].embargoes[mine as usize] != 0 {
			STR_DIPL_TRADE_THEIR_EMBARGO
		} else if Leader::can_trade_with(cx.gs, mine, other, true) {
			return;
		} else if player_capitals_share_landmass(cx, mine, other) {
			STR_DIPL_TRADE_LAND
		} else {
			STR_DIPL_TRADE_WATER
		};
		let into = begin(cx);
		// The script's parse position and its conditions' results, where the
		// original's frame has them.
		let (mut line_at, mut other_at, mut value_at) = (Vec::new(), 0, 0);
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

/// Whether `player`'s capital and `other`'s are on one landmass (0x00501390);
/// not without both.
pub fn player_capitals_share_landmass(cx: &UiCx<'_>, player: i32, other: i32) -> bool {
	let cities = &cx.gs.city_list;
	let mine = cities.object(cx.gs.players[player as usize].capital);
	let theirs = cities.object(cx.gs.players[other as usize].capital);
	let (Some(mine), Some(theirs)) = (mine, theirs) else {
		return false;
	};
	let map = &cx.gs.scenario.map;
	let tile = |city: civ3_game::city::CityRef| {
		let city_data = &cx.gs.cities[city];
		let index = ((map.width >> 1) as u32)
			.wrapping_mul(i32::from(city_data.y) as u32)
			.wrapping_add((i32::from(city_data.x) as u32 & 0xffff) >> 1)
			& 0xffff;
		map.tile(cx.gs, index as i32)
	};
	let here = tile(mine);
	let there = tile(theirs);
	let theirs_landmass = cx.gs.tiles[there].continent();
	cx.gs.tiles[here].continent() == theirs_landmass
}

/// A network game's message of peace between two players' alliances
/// (0x00476040, kind 0x72), on the network object: its head, made for its
/// kind and size, and the two players, sent past the network object's
/// second step since its reset. Its kind is none of the few that go out in
/// any state of the connection.
pub fn mp_send_locked_alliance_peace(cx: &mut UiCx<'_>, from: i32, to: i32) {
	// The message, in the original's frame (TwoPlayersMessage, 0x38 bytes):
	// its head, and past it the player and the other.
	const SIZE: u32 = 0x38;
	let mut head = MessageHead::default();
	crate::net::message::make(
		cx,
		&mut head,
		MessageKind::LockedAlliancePeace,
		SIZE,
		0,
		TO_ALL,
	);
	let mut body = [0u8; (SIZE - HEAD_SIZE) as usize];
	body[0..4].copy_from_slice(&from.to_le_bytes());
	body[4..8].copy_from_slice(&to.to_le_bytes());
	if cx.gs.mp_peer.turn_slices_since_reset > 2 {
		crate::net::layer_state::message_send(cx, 0, &mut head, &body, 8);
	}
}
