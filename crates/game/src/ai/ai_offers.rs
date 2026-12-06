//! The AI's offers at the start of its turn (player_turn.rs's begin_turn)
//! and what it keeps for a person of a hotseat game: a mutual protection
//! pact (with a right of passage, and gold to make up its value), an
//! alliance and an embargo against a third player, each with the deal's
//! items put on the two lists of offers; and the deal or the greeting queued
//! for a person, which the person meets at the start of their turn
//! (turn_loop.rs).

use crate::list_classes::triple_node_vtable;
use crate::player::{Player, TripleList, TripleNode};
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{Cx, GameState, player, player_mut};

// The deal's items (diplomacy_deals.rs's Kind): a treaty (a pact, a right of
// passage), an alliance, an embargo, gold.
const item_treaty: i32 = 0;
const item_alliance: i32 = 1;
const item_embargo: i32 = 2;
const item_gold: i32 = 7;
const pact: i32 = 1;
const passage: i32 = 2;
const gold_a_turn: i32 = 0;
// A pact's gold a turn: a twentieth of the lump, rounded up.
const gold_turns: i32 = 20;
// The best value a third player's deal is taken below.
const no_value: i32 = 9999;
// The greetings' kinds.
const greet_meeting: i32 = 0;
const greet_threat: i32 = 1;
const greet_warning: i32 = 2;

/// A list emptied as the original inlines it: each node deleted (its slot 0
/// with 1), the next read first, then its head, tail and count cleared.
fn empty(l: &mut TripleList) {
	let mut node = l.head;
	while let Some(n) = node {
		let next = l.nodes[n].next;
		TripleNode::delete_with(&mut l.nodes, n, 1);
		node = next;
	}
	l.head = None;
	l.tail = None;
	l.count = 0;
}

fn append(l: &mut TripleList, kind: i32, sub: i32, amount: i32) {
	l.append(kind, sub, amount);
}

fn prepend(l: &mut TripleList, kind: i32, sub: i32, amount: i32) {
	l.prepend(kind, sub, amount);
}

/// The items of a list, from its head.
fn items(l: &TripleList) -> Vec<[i32; 3]> {
	let mut out = Vec::new();
	let mut node = l.head;
	while let Some(n) = node.and_then(|n| l.nodes.get(n)) {
		out.push(n.item);
		node = n.next;
	}
	out
}

/// A copy of a list that lives in the game's state, for the diplomacy
/// screen, which reads it while the state stays lent to the screen.
fn copied(l: &TripleList) -> TripleList {
	let mut copy = TripleList {
		vtable: l.vtable,
		..TripleList::default()
	};
	for item in items(l) {
		let n = copy.nodes.insert(TripleNode {
			vtable: triple_node_vtable,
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
	copy.count = l.count;
	copy
}

/// What the AI makes of the other's value of a deal (ai_adjust_value), with
/// the offer's two flags, their low bytes.
fn adjusted(gs: &mut GameState, p: i32, q: i32, value: i32, flag: u32, one: u32) -> i32 {
	Player::ai_adjust_value(gs, p, q, value, flag & 0xFF != 0, one & 0xFF != 0)
}

/// The third player p is at war with whom q is not, in contact with q, for a
/// deal `can` allows, whose value to p less the other's (adjusted) is the
/// least above none; -1 for none.
fn third_player(
	gs: &mut GameState,
	p: i32,
	q: i32,
	flag: u32,
	one: u32,
	can: impl Fn(&mut GameState, i32) -> bool,
	value: impl Fn(&mut GameState, i32, i32, i32) -> i32,
) -> i32 {
	let (mut best, mut third) = (no_value, -1);
	let pid = player(gs, p as u32).id;
	for k in 1..Player::count as i32 {
		if k == pid || k == q || !player_in_game(gs, player(gs, k as u32).id) {
			continue;
		}
		if player(gs, p as u32).at_war[k as usize] == 0
			|| player(gs, q as u32).at_war[k as usize] != 0
		{
			continue;
		}
		if player(gs, q as u32).contact[k as usize] & Player::has_contact == 0 {
			continue;
		}
		if !can(gs, k) {
			continue;
		}
		let ours = value(gs, p, q, k);
		let theirs = value(gs, q, pid, k);
		let d = (ours as u32).wrapping_sub(adjusted(gs, p, q, theirs, flag, one) as u32) as i32;
		if d > 0 && d < best {
			best = d;
			third = k;
		}
	}
	third
}

/// A right of passage put first on both lists, where neither side's third
/// player turns on it and p may sign one with q.
fn add_passage(gs: &mut GameState, p: i32, q: i32, theirs: &mut TripleList, ours: &mut TripleList) {
	let pid = player(gs, p as u32).id;
	if Player::third_of_relation_3(gs, q, pid) != -1 {
		return;
	}
	if !Player::can_sign_passage(gs, p, q, 0) {
		return;
	}
	prepend(ours, item_treaty, passage, 0);
	prepend(theirs, item_treaty, passage, 0);
}

impl Player {
	/// A mutual protection pact with q, where no third player's regard turns
	/// on it and p may sign one: its value to p, made up with gold where the
	/// other's (adjusted) is more, not below it; the pact (and a right of
	/// passage) put on both lists, `theirs` taking the gold a turn. The
	/// original keeps the values and the gold in its own argument slots,
	/// which ai_add_gold takes.
	pub fn ai_offer_pact(
		gs: &mut GameState,
		player: i32,
		theirs: &mut TripleList,
		ours: &mut TripleList,
		q: i32,
		flag: u32,
		one: u32,
	) -> bool {
		let p = player;
		let pid = crate::state::player(gs, p as u32).id;
		if Player::third_of_relation_2(gs, q, pid) != -1 {
			return false;
		}
		if !Player::can_sign_pact(gs, p, q, false) {
			return false;
		}
		let mut have = Player::pact_value(gs, p, q);
		let value = Player::pact_value(gs, q, pid);
		let wanted = adjusted(gs, p, q, value, flag, one);
		let mut need = wanted;
		let mut gold = 0;
		Player::ai_add_gold(gs, p, q, &mut gold, &mut have, &mut need, true, true);
		if have < wanted {
			return false;
		}
		empty(theirs);
		empty(ours);
		append(ours, item_treaty, pact, 0);
		append(theirs, item_treaty, pact, 0);
		add_passage(gs, p, q, theirs, ours);
		let lump = gold;
		let a_turn = lump / gold_turns + if lump % gold_turns > 0 { 1 } else { 0 };
		if a_turn > 0 {
			append(theirs, item_gold, gold_a_turn, a_turn);
		}
		true
	}

	/// An alliance with q against the third player third_player picks, into
	/// `third`; with lists to put it on, the alliance on both (and a right of
	/// passage).
	pub fn ai_offer_alliance(
		gs: &mut GameState,
		player: i32,
		theirs: &mut TripleList,
		ours: &mut TripleList,
		q: i32,
		flag: u32,
		one: u32,
		third: &mut i32,
	) -> bool {
		let p = player;
		let pid = crate::state::player(gs, p as u32).id;
		if Player::third_of_relation_2(gs, q, pid) != -1 {
			return false;
		}
		let k = third_player(
			gs,
			p,
			q,
			flag,
			one,
			|gs, e| Player::can_sign_alliance(gs, p, q, e, false),
			|gs, a, b, e| Player::alliance_value(gs, a, b, e),
		);
		if k == -1 {
			return false;
		}
		empty(theirs);
		empty(ours);
		append(ours, item_alliance, k, 0);
		append(theirs, item_alliance, k, 0);
		add_passage(gs, p, q, theirs, ours);
		*third = k;
		true
	}

	/// An embargo with q against a third player, likewise, without the
	/// passage.
	pub fn ai_offer_embargo(
		gs: &mut GameState,
		player: i32,
		theirs: &mut TripleList,
		ours: &mut TripleList,
		q: i32,
		flag: u32,
		one: u32,
		third: &mut i32,
	) -> bool {
		let p = player;
		let k = third_player(
			gs,
			p,
			q,
			flag,
			one,
			|gs, e| Player::can_sign_embargo(gs, p, q, e, false),
			|gs, a, b, e| Player::embargo_value(gs, a, b, e),
		);
		if k == -1 {
			return false;
		}
		empty(theirs);
		empty(ours);
		append(ours, item_embargo, k, 0);
		append(theirs, item_embargo, k, 0);
		*third = k;
		true
	}

	/// A greeting of `kind` from the AI `from` for a person (none for an AI).
	pub fn queue_ai_contact(gs: &mut GameState, player: i32, from: i32, kind: i32) {
		if player_is_human(gs, crate::state::player(gs, from as u32).id) {
			return;
		}
		let p = player_mut(gs, player as u32);
		p.contact_waiting[from as usize] = 1;
		p.contact_kind[from as usize] = kind;
	}

	/// A deal from the AI `from` for a person, where none waits from it yet:
	/// the diplomacy screen's message, argument and flags, and its offers
	/// copied from `ours` and `theirs` into the lists kept for it.
	pub fn queue_ai_deal(
		&mut self,
		message: i32,
		arg: i32,
		from: i32,
		no_audience: u8,
		meeting: u8,
		their_proposal: u8,
		ours: &mut TripleList,
		theirs: &mut TripleList,
	) {
		let p = self;
		if !(0..Player::count as i32).contains(&from) || p.deal_waiting[from as usize] != 0 {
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
		empty(&mut p.lists_1ed0[f]);
		empty(&mut p.hotseat_offers[f]);
		for item in items(ours) {
			append(&mut p.lists_1ed0[f], item[0], item[1], item[2]);
		}
		for item in items(theirs) {
			append(&mut p.hotseat_offers[f], item[0], item[1], item[2]);
		}
	}

	/// The greeting `from` keeps for it, where `from` is in the game: a
	/// meeting, a threat or a warning toward it, then none.
	pub fn ai_greet(cx: &mut Cx<'_>, player: i32, from: i32) {
		let f = from as usize;
		if crate::state::player(cx.gs, player as u32).contact_waiting[f] == 0
			|| !player_in_game(cx.gs, crate::state::player(cx.gs, from as u32).id)
		{
			return;
		}
		let id = crate::state::player(cx.gs, player as u32).id;
		match crate::state::player(cx.gs, player as u32).contact_kind[f] {
			greet_meeting => Player::hold_meeting(cx, from, id, true),
			greet_threat => Player::threaten_intruder(cx, from, id),
			greet_warning => Player::warn_intruder(cx, from, id),
			_ => {}
		}
		let p = player_mut(cx.gs, player as u32);
		p.contact_waiting[f] = 0;
		p.contact_kind[f] = -1;
	}

	/// The deal `from` keeps for it, where `from` is in the game: the
	/// diplomacy screen opened with it and its offers (none for empty
	/// lists), then the deal and its lists none.
	pub fn ai_propose(cx: &mut Cx<'_>, player: i32, from: i32) {
		let f = from as usize;
		if crate::state::player(cx.gs, player as u32).deal_waiting[f] == 0
			|| !player_in_game(cx.gs, crate::state::player(cx.gs, from as u32).id)
		{
			return;
		}
		let p = crate::state::player(cx.gs, player as u32);
		let kept_theirs = &p.hotseat_offers[f];
		let kept_ours = &p.lists_1ed0[f];
		let mut theirs = kept_theirs.head.map(|_| copied(kept_theirs));
		let mut ours = kept_ours.head.map(|_| copied(kept_ours));
		let (message, arg, deal_from) = (p.deal_message[f], p.deal_arg[f], p.deal_from[f]);
		let (no_audience, meeting, their_proposal) = (
			p.deal_no_audience[f],
			p.deal_meeting[f],
			p.deal_their_proposal[f],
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
		let p = player_mut(cx.gs, player as u32);
		p.deal_waiting[f] = 0;
		p.deal_message[f] = -1;
		p.deal_arg[f] = -1;
		p.deal_from[f] = -1;
		p.deal_no_audience[f] = 0;
		p.deal_meeting[f] = 0;
		p.deal_their_proposal[f] = 0;
		empty(&mut p.hotseat_offers[f]);
		empty(&mut p.lists_1ed0[f]);
	}
}
