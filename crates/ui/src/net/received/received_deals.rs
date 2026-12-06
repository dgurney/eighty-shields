//! The handlers of the network game's received messages of players'
//! research, techs, deals and espionage (`net::received`).

use civ3_game::city::find_city;
use civ3_game::player::{Espionage, Player, TripleList};

use crate::advisor_espionage::EspionageState;
use crate::diplomacy_form::DiplomacyForm;
use crate::main_screen::MainGui;
use crate::net::messages::{
	DealMessage, EndDealItemMessage, EndDealsMessage, EspionageMessage, UnlockTechnologyMessage,
};
use crate::net::received::session_received::diplomacy_open;
use crate::net::received::{
	AcceptDealMessage, AlliancePeaceMessage, GoalsMessage, OfferMessage, offer_change, player_at,
};
use crate::state::UiCx;

/// The diplomacy screen's window.
fn form(cx: &UiCx<'_>) -> civ3_engine::regions::WindowId {
	cx.ui.diplomacy_form.id
}

/// The meeting over: the screen left where it is open, both marks of a
/// network game's deal on the table (while we, and while they, have not
/// accepted it) set.
fn end_meeting(cx: &mut UiCx<'_>) {
	if diplomacy_open(cx) {
		let id = form(cx);
		crate::dispatch::leave(cx, id, 0);
	}
	cx.gs.mp_object.in_audience = 0;
	cx.gs.mp_object.we_have_not_accepted = 1;
	cx.gs.mp_object.they_have_not_accepted = 1;
}

/// The ring of goals' index of its i'th: (start + i) % 256, as the
/// original's `and 0x800000ff` and its fix of a negative remainder give it.
/// Another machine's start below 0 gives a remainder below 0, where the
/// original reads before the ring; here the ring's entry of that place
/// modulo 256.
fn ring_index(start: i32, i: i32) -> usize {
	start.wrapping_add(i).rem_euclid(256) as usize
}

/// The deal's offers, 0x264 items of three dwords that end at one of a
/// negative kind, each put in front of the list's nodes, as the original's
/// inlined prepend does.
const deal_offers: usize = 0x264;
fn fill_list(list: &mut TripleList, items: &[i32]) {
	for k in 0..deal_offers {
		let (kind, sub, amount) = (items[3 * k], items[3 * k + 1], items[3 * k + 2]);
		if kind < 0 {
			break;
		}
		list.prepend(kind, sub, amount);
	}
}

/// (0x00477090, mp_receive_goals) A player's research goals, as the science
/// advisor queued them, its research the first.
pub fn receive_goals(cx: &mut UiCx<'_>, message: &GoalsMessage) {
	let Some(p) = player_at(message.player) else {
		return;
	};
	let player = &mut cx.gs.players[p];
	let goals = &mut player.research_goals;
	goals.start = 0;
	goals.count = 0;
	// The original reads each count and goal of a copy of the message's ring
	// (mp_goals_message_ring), which holds the message's.
	let mut i = 0;
	loop {
		goals.changed = 1;
		if message.count <= i {
			break;
		}
		goals.items[ring_index(goals.start.wrapping_add(goals.count), 0)] =
			message.items[ring_index(message.start, i)];
		goals.count += 1;
		i += 1;
	}
	let first = goals.items[ring_index(goals.start, 0)];
	player.set_research(first);
}

/// (0x00479c70, mp_receive_unlock_technology) A tech unlocked for a player,
/// this machine's flag of it cleared where the player is the screen
/// player's.
pub fn receive_unlock_technology(cx: &mut UiCx<'_>, message: &UnlockTechnologyMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	let tech = message.tech;
	if message.player == cx.ui.screen_player()
		&& let Some(flag) = usize::try_from(tech)
			.ok()
			.and_then(|k| cx.ui.net.mp_tech_flags.get_mut(k))
	{
		*flag = 0;
	}
	let [researched, silent, era_check] = message.flags;
	Player::unlock_technology(
		&mut cx.rules(),
		player as i32,
		tech,
		u32::from(researched),
		u32::from(silent),
		u32::from(era_check),
	);
}

/// (0x0047a640, mp_receive_alliance_peace) An alliance's peace.
pub fn receive_alliance_peace(cx: &mut UiCx<'_>, message: &AlliancePeaceMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	Player::make_alliance_peace(&mut cx.rules(), player as i32, message.other);
}

/// (0x0047a4c0, mp_receive_end_deal_item) A deal's item ended.
pub fn receive_end_deal_item(cx: &mut UiCx<'_>, message: &EndDealItemMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	Player::end_deal_item(
		&mut cx.rules(),
		player as i32,
		message.other,
		message.item_kind,
		message.id,
		message.amount,
	);
}

/// (0x00478710, mp_receive_end_deals) Every deal between two players ended,
/// and their meeting where the diplomacy screen shows one of them.
pub fn receive_end_deals(cx: &mut UiCx<'_>, message: &EndDealsMessage) {
	let (Some(a), Some(b)) = (player_at(message.player), player_at(message.other)) else {
		return;
	};
	Player::end_deal_item(&mut cx.rules(), a as i32, b as i32, 0, 0, 0);
	Player::end_deal_item(&mut cx.rules(), b as i32, a as i32, 0, 0, 0);
	let id = form(cx);
	if crate::engine::form::Window::shown(cx, id) == 0 {
		return;
	}
	let screen = cx.ui.screen_player();
	if message.player != screen && message.other != screen {
		return;
	}
	end_meeting(cx);
}

/// (0x00478110, mp_receive_espionage) A spy's mission carried out, and the
/// espionage screen opened again where it asked to be and the screens are
/// free, else closed.
pub fn receive_espionage(cx: &mut UiCx<'_>, message: &EspionageMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	player_carry_out_espionage(
		cx,
		player as i32,
		message.chance,
		message.city,
		message.unknown_3c,
		message.cost,
		message.mission,
		message.spy_kind,
	);
	let screen = cx.ui.espionage_screen.id;
	let restart = cx.ui.windows.part::<EspionageState>(screen).restart;
	if restart != 0 {
		cx.ui.windows.part_mut::<EspionageState>(screen).restart = 0;
		if crate::net::mp_screens::screens_free(cx, false, true) {
			let selected = cx.ui.windows.part::<EspionageState>(screen).selected;
			EspionageState::open_on(cx, screen, selected);
			return;
		}
	}
	cx.ui.windows.part_mut::<EspionageState>(screen).open = 0;
}

/// (0x00477c70, mp_receive_accept_deal) A side's acceptance of the deal on
/// the table, or its withdrawal where it had accepted: where both have, the
/// lower of the two players sends the deal, the trade logged and the
/// meeting over. The screen drawn again where it is open.
pub fn receive_accept_deal(cx: &mut UiCx<'_>, message: &AcceptDealMessage) {
	let screen = cx.ui.screen_player();
	// The mark of the side that accepted, and the other side's.
	let ours = message.player == screen;
	let mp = &mut cx.gs.mp_object;
	let (mark, other) = if ours {
		(&mut mp.they_have_not_accepted, mp.we_have_not_accepted)
	} else {
		(&mut mp.we_have_not_accepted, mp.they_have_not_accepted)
	};
	if *mark == 0 {
		*mark = 1;
	} else {
		*mark = 0;
		if other == 0 {
			// Both have accepted: the lower of the two players sends the
			// deal.
			let id = form(cx);
			if screen < cx.ui.windows.part::<DiplomacyForm>(id).other {
				DiplomacyForm::send_deal(cx, id);
			}
			cx.gs.mp_object.we_have_not_accepted = 1;
			cx.gs.mp_object.they_have_not_accepted = 1;
			cx.es.temp_str.chars[0] = 0;
			let text =
				civ3_game::state::labels::get(cx.gs, cx.es, civ3_game::labels::trade_completed)
					.unwrap_or_default()
					.to_vec();
			cx.es.temp_str.append(&text);
			let text = cx.es.temp_str.view().to_vec();
			let gui = cx.ui.main_gui();
			MainGui::log_add(cx, gui, &text, -1, -1);
			end_meeting(cx);
		}
	}
	if diplomacy_open(cx) {
		let id = form(cx);
		crate::dispatch::paint(cx, id);
	}
}

/// (0x00477df0, mp_receive_offer) A change of the diplomacy screen's table
/// where it is open, and the deal accepted by neither side again.
pub fn receive_offer(cx: &mut UiCx<'_>, message: &OfferMessage) {
	if !diplomacy_open(cx) {
		return;
	}
	let id = form(cx);
	match message.change {
		offer_change::put => DiplomacyForm::receive_put(
			cx,
			id,
			message.player,
			message.category,
			message.sub,
			message.amount,
		),
		offer_change::clear => DiplomacyForm::receive_clear(cx, id, message.player),
		_ => DiplomacyForm::receive_withdraw(
			cx,
			id,
			message.player,
			message.category,
			message.sub,
			message.amount,
			message.index,
		),
	}
	cx.gs.mp_object.they_have_not_accepted = 1;
	cx.gs.mp_object.we_have_not_accepted = 1;
}

/// (0x00477e90, mp_receive_deal) A trade agreed, applied both ways: each
/// side's offers in a list of the frame, as the original's, which their
/// destructors end.
pub fn receive_deal(cx: &mut UiCx<'_>, message: &DealMessage) {
	let (Some(p), Some(q)) = (player_at(message.player), player_at(message.other)) else {
		return;
	};
	let mut players_offers = TripleList::new();
	let mut others_offers = TripleList::new();
	fill_list(&mut players_offers, &message.ours[..]);
	fill_list(&mut others_offers, &message.theirs[..]);
	Player::apply_trade(
		&mut cx.rules(),
		p as i32,
		q as i32,
		&others_offers,
		&players_offers,
	);
	Player::apply_trade(
		&mut cx.rules(),
		q as i32,
		p as i32,
		&players_offers,
		&others_offers,
	);
}

/// (0x004780f0, mp_receive_clear_deal) The diplomacy screen's offers
/// cleared where it is open.
pub fn receive_clear_deal(cx: &mut UiCx<'_>) {
	if diplomacy_open(cx) {
		let id = form(cx);
		DiplomacyForm::clear_deal(cx, id);
	}
}

/// (0x0056aa40, player_carry_out_espionage) A mission of the agent of a kind
/// (1 or 2) set up and carried out, where the city list holds the city.
#[allow(clippy::too_many_arguments)]
pub fn player_carry_out_espionage(
	cx: &mut UiCx<'_>,
	player: i32,
	chance: i32,
	city: i32,
	unknown_34: i32,
	cost: i32,
	mission: i32,
	agent: i32,
) {
	if find_city(&cx.gs.city_list, city).is_none() {
		return;
	}
	if agent != 1 && agent != 2 {
		return;
	}
	Espionage::set_up(
		cx.gs,
		player,
		agent - 1,
		chance,
		city,
		unknown_34,
		cost,
		mission,
	);
	Espionage::carry_out(&mut cx.rules(), player, agent - 1);
}
