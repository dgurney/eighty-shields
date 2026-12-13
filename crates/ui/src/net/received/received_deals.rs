//! The handlers of the network game's received messages of players'
//! research, techs, deals and espionage (`net::received`).

use civ3_game::city::find_city;
use civ3_game::player::{Espionage, Leader, OfferList};

use crate::advisor_espionage::EspionageWindow;
use crate::diplomacy_form::DiplomacyWindow;
use crate::main_screen::GameInterface;
use crate::net::messages::{
	CancelPeaceMessage, EspionageMissionMessage, NewDealMessage, StopDealMessage,
	TechAchievedMessage,
};
use crate::net::received::session_received::diplomacy_open;
use crate::net::received::{
	AcceptTradeMessage, LockedAlliancePeaceMessage, TechQueueChangeMessage, TradeUpdateMessage,
	offer_change, player_at,
};
use crate::state::UiCx;

/// The diplomacy screen's window.
fn form(cx: &UiCx<'_>) -> civ3_engine::regions::WindowId {
	cx.ui.diplomacy_window.id
}

/// The meeting over: the screen left where it is open, both marks of a
/// network game's deal on the table (while we, and while they, have not
/// accepted it) set.
fn end_meeting(cx: &mut UiCx<'_>) {
	if diplomacy_open(cx) {
		let id = form(cx);
		crate::dispatch::leave(cx, id, 0);
	}
	cx.gs.mp_peer.in_audience = 0;
	cx.gs.mp_peer.we_have_not_accepted = 1;
	cx.gs.mp_peer.they_have_not_accepted = 1;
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
const DEAL_OFFERS: usize = 0x264;
fn fill_list(list: &mut OfferList, items: &[i32]) {
	for k in 0..DEAL_OFFERS {
		let (kind, sub, amount) = (items[3 * k], items[3 * k + 1], items[3 * k + 2]);
		if kind < 0 {
			break;
		}
		list.insert_at_beginning(kind, sub, amount);
	}
}

/// (0x00477090, mp_receive_tech_queue_change) A player's research goals, as the science
/// advisor queued them, its research the first.
pub fn receive_tech_queue_change(cx: &mut UiCx<'_>, message: &TechQueueChangeMessage) {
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
	player.set_researching(first);
}

/// (0x00479c70, mp_receive_tech_achieved) A tech unlocked for a player,
/// this machine's flag of it cleared where the player is the screen
/// player's.
pub fn receive_tech_achieved(cx: &mut UiCx<'_>, message: &TechAchievedMessage) {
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
	Leader::tech_achieved(
		&mut cx.rules(),
		player as i32,
		tech,
		message.from_research != 0,
		u32::from(message.quiet),
		message.check_advancement != 0,
	);
}

/// (0x0047a640, mp_receive_locked_alliance_peace) An alliance's peace.
pub fn receive_locked_alliance_peace(cx: &mut UiCx<'_>, message: &LockedAlliancePeaceMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	Leader::ai_locked_alliance_peace(&mut cx.rules(), player as i32, message.other);
}

/// (0x0047a4c0, mp_receive_stop_deal) A deal's item ended.
pub fn receive_stop_deal(cx: &mut UiCx<'_>, message: &StopDealMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	Leader::stop_deal(
		&mut cx.rules(),
		player as i32,
		message.other,
		message.item_kind,
		message.id,
		message.amount,
	);
}

/// (0x00478710, mp_receive_cancel_peace) Every deal between two players ended,
/// and their meeting where the diplomacy screen shows one of them.
pub fn receive_cancel_peace(cx: &mut UiCx<'_>, message: &CancelPeaceMessage) {
	let (Some(a), Some(b)) = (player_at(message.player), player_at(message.other)) else {
		return;
	};
	Leader::stop_deal(&mut cx.rules(), a as i32, b as i32, 0, 0, 0);
	Leader::stop_deal(&mut cx.rules(), b as i32, a as i32, 0, 0, 0);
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

/// (0x00478110, mp_receive_espionage_mission) A spy's mission carried out, and the
/// espionage screen opened again where it asked to be and the screens are
/// free, else closed.
pub fn receive_espionage_mission(cx: &mut UiCx<'_>, message: &EspionageMissionMessage) {
	let Some(player) = player_at(message.player) else {
		return;
	};
	player_carry_out_espionage(
		cx,
		player as i32,
		message.chance,
		message.city,
		message.reserved_mission_arg,
		message.cost,
		message.mission,
		message.spy_kind,
	);
	let screen = cx.ui.espionage_window.id;
	let restart = cx.ui.windows.part::<EspionageWindow>(screen).restart;
	if restart != 0 {
		cx.ui.windows.part_mut::<EspionageWindow>(screen).restart = 0;
		if crate::net::mp_screens::screens_free(cx, false, true) {
			let selected = cx.ui.windows.part::<EspionageWindow>(screen).selected;
			EspionageWindow::open_on(cx, screen, selected);
			return;
		}
	}
	cx.ui.windows.part_mut::<EspionageWindow>(screen).open = 0;
}

/// (0x00477c70, mp_receive_accept_trade) A side's acceptance of the deal on
/// the table, or its withdrawal where it had accepted: where both have, the
/// lower of the two players sends the deal, the trade logged and the
/// meeting over. The screen drawn again where it is open.
pub fn receive_accept_trade(cx: &mut UiCx<'_>, message: &AcceptTradeMessage) {
	let screen = cx.ui.screen_player();
	// The mark of the side that accepted, and the other side's.
	let ours = message.player == screen;
	let mp = &mut cx.gs.mp_peer;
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
			if screen < cx.ui.windows.part::<DiplomacyWindow>(id).other {
				DiplomacyWindow::seal_deal(cx, id);
			}
			cx.gs.mp_peer.we_have_not_accepted = 1;
			cx.gs.mp_peer.they_have_not_accepted = 1;
			cx.es.temp_str.chars[0] = 0;
			let text =
				civ3_game::state::labels::get(cx.gs, cx.es, civ3_game::labels::TRADE_COMPLETED)
					.unwrap_or_default()
					.to_vec();
			cx.es.temp_str.append(&text);
			let text = cx.es.temp_str.view().to_vec();
			let gui = cx.ui.game_interface();
			GameInterface::add_message(cx, gui, &text, -1, -1);
			end_meeting(cx);
		}
	}
	if diplomacy_open(cx) {
		let id = form(cx);
		crate::dispatch::on_redraw(cx, id);
	}
}

/// (0x00477df0, mp_receive_trade_update) A change of the diplomacy screen's table
/// where it is open, and the deal accepted by neither side again.
pub fn receive_trade_update(cx: &mut UiCx<'_>, message: &TradeUpdateMessage) {
	if !diplomacy_open(cx) {
		return;
	}
	let id = form(cx);
	match message.change {
		offer_change::PUT => DiplomacyWindow::net_trade_add(
			cx,
			id,
			message.player,
			message.category,
			message.sub,
			message.amount,
		),
		offer_change::CLEAR => DiplomacyWindow::net_trade_clear_all(cx, id, message.player),
		_ => DiplomacyWindow::net_trade_remove(
			cx,
			id,
			message.player,
			message.category,
			message.sub,
			message.index,
		),
	}
	cx.gs.mp_peer.they_have_not_accepted = 1;
	cx.gs.mp_peer.we_have_not_accepted = 1;
}

/// (0x00477e90, mp_receive_new_deal) A trade agreed, applied both ways: each
/// side's offers in a list of the frame, as the original's, which their
/// destructors end.
pub fn receive_new_deal(cx: &mut UiCx<'_>, message: &NewDealMessage) {
	let (Some(p), Some(q)) = (player_at(message.player), player_at(message.other)) else {
		return;
	};
	let mut players_offers = OfferList::new();
	let mut others_offers = OfferList::new();
	fill_list(&mut players_offers, &message.ours[..]);
	fill_list(&mut others_offers, &message.theirs[..]);
	Leader::accept_offer(
		&mut cx.rules(),
		p as i32,
		q as i32,
		&others_offers,
		&players_offers,
	);
	Leader::accept_offer(
		&mut cx.rules(),
		q as i32,
		p as i32,
		&players_offers,
		&others_offers,
	);
}

/// (0x004780f0, mp_receive_end_deals) The diplomacy screen's offers
/// cleared where it is open.
pub fn receive_end_deals(cx: &mut UiCx<'_>) {
	if diplomacy_open(cx) {
		let id = form(cx);
		DiplomacyWindow::clear_deal(cx, id);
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
	reserved_mission_arg: i32,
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
	Espionage::set_mission_parameters(
		cx.gs,
		player,
		agent - 1,
		chance,
		city,
		reserved_mission_arg,
		cost,
		mission,
	);
	Espionage::continue_mission(&mut cx.rules(), player, agent - 1);
}
