//! The AI's offers at the start of its turn (player_turn.rs's ai_diplomacy_upkeep)
//! and what it keeps for a person of a hotseat game: a mutual protection
//! pact (with a right of passage, and gold to make up its value), an
//! alliance and an embargo against a third player, each with the deal's
//! items put on the two lists of offers; and the deal or the greeting queued
//! for a person, which the person meets at the start of their turn
//! (turn_loop.rs).

use crate::list_classes::OFFER_NODE_VTABLE;
use crate::player::{Leader, OfferList, OfferNode};
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{Cx, GameState, player, player_mut};

// The deal's items (diplomacy_deals.rs's Kind): a treaty (a pact, a right of
// passage), an alliance, an embargo, gold.
const ITEM_TREATY: i32 = 0;
const ITEM_ALLIANCE: i32 = 1;
const ITEM_EMBARGO: i32 = 2;
const ITEM_GOLD: i32 = 7;
const PACT: i32 = 1;
const PASSAGE: i32 = 2;
const GOLD_A_TURN: i32 = 0;
// A pact's gold a turn: a twentieth of the lump, rounded up.
const GOLD_TURNS: i32 = 20;
// The best value a third player's deal is taken below.
const NO_VALUE: i32 = 9999;
// The greetings' kinds.
const GREET_MEETING: i32 = 0;
const GREET_THREAT: i32 = 1;
const GREET_WARNING: i32 = 2;

/// A list emptied as the original inlines it: each node deleted (its slot 0
/// with 1), the next read first, then its head, tail and count cleared.
fn empty(offers: &mut OfferList) {
	let mut node = offers.head;
	while let Some(n) = node {
		let next = offers.nodes[n].next;
		OfferNode::delete_with(&mut offers.nodes, n, true);
		node = next;
	}
	offers.head = None;
	offers.tail = None;
	offers.count = 0;
}

fn append(offers: &mut OfferList, kind: i32, sub: i32, amount: i32) {
	offers.insert_at_end(kind, sub, amount);
}

fn prepend(offers: &mut OfferList, kind: i32, sub: i32, amount: i32) {
	offers.insert_at_beginning(kind, sub, amount);
}

/// The items of a list, from its head.
fn items(offers: &OfferList) -> Vec<crate::player::OfferRecord> {
	let mut out = Vec::new();
	let mut node = offers.head;
	while let Some(n) = node.and_then(|n| offers.nodes.get(n)) {
		out.push(n.item);
		node = n.next;
	}
	out
}

/// A copy of a list that lives in the game's state, for the diplomacy
/// screen, which reads it while the state stays lent to the screen.
fn copied(offers: &OfferList) -> OfferList {
	let mut copy = OfferList {
		vtable: offers.vtable,
		..OfferList::default()
	};
	for item in items(offers) {
		let n = copy.nodes.insert(OfferNode {
			vtable: OFFER_NODE_VTABLE,
			item,
			next: None,
			prev: copy.tail,
		});
		match copy.tail {
			Some(tail) => copy.nodes[tail].next = Some(n),
			None => copy.head = Some(n),
		}
		copy.tail = Some(n);
	}
	copy.count = offers.count;
	copy
}

/// What the AI makes of the other's value of a deal (ai_diplo_factor), with
/// the offer's two flags, their low bytes.
fn adjusted(gs: &mut GameState, player: i32, other: i32, value: i32, flag: u32, one: u32) -> i32 {
	Leader::ai_diplo_factor(gs, player, other, value, flag & 0xFF != 0, one & 0xFF != 0)
}

/// A target at war with `player_slot` that `other` knows and is at peace with.
/// Among deals `can` allows, take the smallest positive difference between
/// our value and their adjusted value. Return -1 if none qualifies.
fn third_player(
	gs: &mut GameState,
	player_slot: i32,
	other: i32,
	flag: u32,
	one: u32,
	can: impl Fn(&mut GameState, i32) -> bool,
	value: impl Fn(&mut GameState, i32, i32, i32) -> i32,
) -> i32 {
	let (mut best, mut third) = (NO_VALUE, -1);
	let pid = player(gs, player_slot as u32).id;
	for target in 1..Leader::COUNT as i32 {
		if target == pid || target == other || !player_in_game(gs, player(gs, target as u32).id) {
			continue;
		}
		if player(gs, player_slot as u32).at_war[target as usize] == 0
			|| player(gs, other as u32).at_war[target as usize] != 0
		{
			continue;
		}
		if player(gs, other as u32).contact[target as usize] & Leader::HAS_CONTACT == 0 {
			continue;
		}
		if !can(gs, target) {
			continue;
		}
		let ours = value(gs, player_slot, other, target);
		let theirs = value(gs, other, pid, target);
		let d = (ours as u32)
			.wrapping_sub(adjusted(gs, player_slot, other, theirs, flag, one) as u32)
			as i32;
		if d > 0 && d < best {
			best = d;
			third = target;
		}
	}
	third
}

/// A right of passage put first on both lists, where neither side's third
/// player turns on it and `player_slot` may sign one with `other`.
fn add_passage(
	gs: &mut GameState,
	player_slot: i32,
	other: i32,
	theirs: &mut OfferList,
	ours: &mut OfferList,
) {
	let pid = player(gs, player_slot as u32).id;
	if Leader::most_passage_violations_known_by(gs, other, pid) != -1 {
		return;
	}
	if !Leader::can_sign_right_of_passage_treaty(gs, player_slot, other) {
		return;
	}
	prepend(ours, ITEM_TREATY, PASSAGE, 0);
	prepend(theirs, ITEM_TREATY, PASSAGE, 0);
}

impl Leader {
	/// A mutual protection pact with `other`, where no third player's regard turns
	/// on it and `player` may sign one: its value to `player`, made up with gold where the
	/// other's (adjusted) is more, not below it; the pact (and a right of
	/// passage) put on both lists, `theirs` taking the gold a turn. The
	/// original keeps the values and the gold in its own argument slots,
	/// which ai_sweeten_deal_with_gold takes.
	pub fn ai_create_mutual_protection_offer(
		gs: &mut GameState,
		player: i32,
		theirs: &mut OfferList,
		ours: &mut OfferList,
		other: i32,
		flag: u32,
		one: u32,
	) -> bool {
		let pid = crate::state::player(gs, player as u32).id;
		if Leader::most_military_retractions_known_by(gs, other, pid) != -1 {
			return false;
		}
		if !Leader::can_sign_mutual_protection_pact(gs, player, other, false) {
			return false;
		}
		let mut have = Leader::ai_mutual_protection_pact_value(gs, player, other);
		let value = Leader::ai_mutual_protection_pact_value(gs, other, pid);
		let wanted = adjusted(gs, player, other, value, flag, one);
		let mut need = wanted;
		let mut gold = 0;
		Leader::ai_sweeten_deal_with_gold(gs, other, &mut gold, &mut have, &mut need, true, true);
		if have < wanted {
			return false;
		}
		empty(theirs);
		empty(ours);
		append(ours, ITEM_TREATY, PACT, 0);
		append(theirs, ITEM_TREATY, PACT, 0);
		add_passage(gs, player, other, theirs, ours);
		let lump = gold;
		let a_turn = lump / GOLD_TURNS + i32::from(lump % GOLD_TURNS > 0);
		if a_turn > 0 {
			append(theirs, ITEM_GOLD, GOLD_A_TURN, a_turn);
		}
		true
	}

	/// An alliance with `other` against the third player third_player picks, into
	/// `third`; with lists to put it on, the alliance on both (and a right of
	/// passage).
	pub fn ai_create_military_alliance_offer(
		gs: &mut GameState,
		player: i32,
		theirs: &mut OfferList,
		ours: &mut OfferList,
		other: i32,
		flag: u32,
		one: u32,
		third: &mut i32,
	) -> bool {
		let pid = crate::state::player(gs, player as u32).id;
		if Leader::most_military_retractions_known_by(gs, other, pid) != -1 {
			return false;
		}
		let target = third_player(
			gs,
			player,
			other,
			flag,
			one,
			|gs, e| Leader::can_sign_military_alliance(gs, player, other, e, false),
			|gs, a, b, e| Leader::ai_military_alliance_against_value(gs, a, b, e),
		);
		if target == -1 {
			return false;
		}
		empty(theirs);
		empty(ours);
		append(ours, ITEM_ALLIANCE, target, 0);
		append(theirs, ITEM_ALLIANCE, target, 0);
		add_passage(gs, player, other, theirs, ours);
		*third = target;
		true
	}

	/// An embargo with `other` against a third player, likewise, without the
	/// passage.
	pub fn ai_create_trade_embargo_offer(
		gs: &mut GameState,
		player: i32,
		theirs: &mut OfferList,
		ours: &mut OfferList,
		other: i32,
		flag: u32,
		one: u32,
		third: &mut i32,
	) -> bool {
		let target = third_player(
			gs,
			player,
			other,
			flag,
			one,
			|gs, e| Leader::can_sign_trade_embargo(gs, player, other, e, false),
			|gs, a, b, e| Leader::ai_trade_embargo_against_value(gs, a, b, e),
		);
		if target == -1 {
			return false;
		}
		empty(theirs);
		empty(ours);
		append(ours, ITEM_EMBARGO, target, 0);
		append(theirs, ITEM_EMBARGO, target, 0);
		*third = target;
		true
	}

	/// A greeting of `kind` from the AI `from` for a person (none for an AI).
	pub fn queue_hotseat_contact(gs: &mut GameState, player: i32, from: i32, kind: i32) {
		if player_is_human(gs, crate::state::player(gs, from as u32).id) {
			return;
		}
		let leader = player_mut(gs, player as u32);
		leader.contact_waiting[from as usize] = 1;
		leader.contact_kind[from as usize] = kind;
	}

	/// A deal from the AI `from` for a person, where none waits from it yet:
	/// the diplomacy screen's message, argument and flags, and its offers
	/// copied from `ours` and `theirs` into the lists kept for it.
	pub fn queue_hotseat_ai_diplomacy(
		&mut self,
		message: i32,
		arg: i32,
		from: i32,
		no_audience: u8,
		meeting: u8,
		their_proposal: u8,
		ours: &mut OfferList,
		theirs: &mut OfferList,
	) {
		let p = self;
		if !(0..Leader::COUNT as i32).contains(&from) || p.deal_waiting[from as usize] != 0 {
			return;
		}
		let f = from as usize;
		p.deal_waiting[f] = 1;
		p.deal_message[f] = message;
		p.deal_arg[f] = arg;
		p.deal_from[f] = from;
		p.deal_no_audience[f] = no_audience;
		p.deal_meeting[f] = meeting;
		p.deal_their_proposal[f] = their_proposal;
		empty(&mut p.hotseat_our_offers[f]);
		empty(&mut p.hotseat_their_offers[f]);
		for item in items(ours) {
			append(&mut p.hotseat_our_offers[f], item[0], item[1], item[2]);
		}
		for item in items(theirs) {
			append(&mut p.hotseat_their_offers[f], item[0], item[1], item[2]);
		}
	}

	/// The greeting `from` keeps for it, where `from` is in the game: a
	/// meeting, a threat or a warning toward it, then none.
	pub fn handle_queued_ai_contact(cx: &mut Cx<'_>, player: i32, from: i32) {
		let f = from as usize;
		if crate::state::player(cx.gs, player as u32).contact_waiting[f] == 0
			|| !player_in_game(cx.gs, crate::state::player(cx.gs, from as u32).id)
		{
			return;
		}
		let id = crate::state::player(cx.gs, player as u32).id;
		match crate::state::player(cx.gs, player as u32).contact_kind[f] {
			GREET_MEETING => Leader::ai_first_contact(cx, from, id, true),
			GREET_THREAT => Leader::ai_border_war(cx, from, id),
			GREET_WARNING => Leader::ai_border_warning(cx, from, id),
			_ => {}
		}
		let leader = player_mut(cx.gs, player as u32);
		leader.contact_waiting[f] = 0;
		leader.contact_kind[f] = -1;
	}

	/// The deal `from` keeps for it, where `from` is in the game: the
	/// diplomacy screen opened with it and its offers (none for empty
	/// lists), then the deal and its lists none.
	pub fn handle_queued_ai_diplomacy(cx: &mut Cx<'_>, player: i32, from: i32) {
		let f = from as usize;
		if crate::state::player(cx.gs, player as u32).deal_waiting[f] == 0
			|| !player_in_game(cx.gs, crate::state::player(cx.gs, from as u32).id)
		{
			return;
		}
		let leader = crate::state::player(cx.gs, player as u32);
		let kept_theirs = &leader.hotseat_their_offers[f];
		let kept_ours = &leader.hotseat_our_offers[f];
		let mut theirs = kept_theirs.head.map(|_| copied(kept_theirs));
		let mut ours = kept_ours.head.map(|_| copied(kept_ours));
		let (message, arg, deal_from) = (
			leader.deal_message[f],
			leader.deal_arg[f],
			leader.deal_from[f],
		);
		let (no_audience, meeting, their_proposal) = (
			leader.deal_no_audience[f],
			leader.deal_meeting[f],
			leader.deal_their_proposal[f],
		);
		cx.ui.diplomacy(
			cx.gs,
			cx.es,
			message,
			arg,
			deal_from,
			no_audience,
			meeting,
			their_proposal,
			ours.as_mut(),
			theirs.as_mut(),
		);
		let leader = player_mut(cx.gs, player as u32);
		leader.deal_waiting[f] = 0;
		leader.deal_message[f] = -1;
		leader.deal_arg[f] = -1;
		leader.deal_from[f] = -1;
		leader.deal_no_audience[f] = 0;
		leader.deal_meeting[f] = 0;
		leader.deal_their_proposal[f] = 0;
		empty(&mut leader.hotseat_their_offers[f]);
		empty(&mut leader.hotseat_our_offers[f]);
	}
}
