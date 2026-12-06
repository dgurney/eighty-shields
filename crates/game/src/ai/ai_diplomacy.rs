//! The AI's negotiations: its trades and treaties with the other AIs each
//! turn, the end and renewal of its deals, its proposals and demands to a
//! person, and its warnings to a person's units in its territory. These are
//! the player vtable's slots 0x70 to 0x80 and 0xa0 and the functions they
//! and the start of its turn call.

use civ3_base::x86::{bit, checked_rem, divide_error};

use crate::ai::ai_player::landmass_entry;
use crate::biq::unit_type::UnitType;
use crate::city::CityRef;
use crate::game::Game;
use crate::list_classes::{triple_list_vtable, triple_node_vtable};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{combat_occupier_at, count_units_at};
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::player_economy::split_treasury;
use crate::player::{Player, TripleList, TripleNode, TripleNodeRef};
use crate::state::game::{player_in_game, player_is_human};
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, player_mut, scenario};
use crate::unit::Unit;

mod source_literals {
	civ3_base::string!(pub str_tech_traded = b"Tech traded!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!\n");
}

// The contact's bit of units of the other's that it has seen come into its
// territory (begin_turn's contact_new), which the warning and the threat
// clear.
const contact_new: u32 = 4;
// The diplomacy screen's modes: the warning about a unit near a city, and
// the threat.
const screen_warning: i32 = 7;
const screen_threat: i32 = 8;
// The meeting's: the contact's bit of a meeting it holds at the start of
// its turn, and the wait before the next meeting with a person.
const contact_meeting: u32 = 2;
const meeting_wait: i32 = 0x20;
// A deal's items: peace, a map, communications, a luxury, gold (of
// sub-kind 0 a sum a turn, 1 a lump), a tech and a unit.
const item_peace: i32 = 0;
const item_map: i32 = 3;
const item_communications: i32 = 4;
const item_strategic: i32 = 5;
const item_luxury: i32 = 6;
const item_gold: i32 = 7;
const item_tech: i32 = 8;
const item_unit: i32 = 0xa;
const gold_a_turn: i32 = 0;
const gold_lump: i32 = 1;
// The turns a sum a turn is paid over, by which a lump is cut into it.
const deal_turns: i32 = 20;
// The proposals' kinds for the diplomacy screen: a luxury, a tech, a map
// and communications, and the kind of one forced on the meeting.
const proposal_luxury: u32 = 0xf;
const proposal_tech: u32 = 0xe;
const proposal_map: u32 = 0x12;
const proposal_communications: u32 = 0x14;
const proposal_forced: u32 = 1;
// The demand of tribute's worth, and its gold at most.
const tribute_worth: i32 = 20;
const tribute_gold_most: i32 = 100;
// The relation field that a trade counts up [guess: the trades made].
const relation_trades: usize = 10;
// A deal's treaties (item_treaty's sub-kinds) and the alliance and embargo
// against a third player.
const item_treaty: i32 = 0;
const item_alliance: i32 = 1;
const item_embargo: i32 = 2;
const treaty_peace: i32 = 0;
const treaty_pact: i32 = 1;
const treaty_passage: i32 = 2;
// The power rank's top (unknown_24's), the war weariness's count below
// which a war counts as young, the game's flags that make peace likelier
// (Game::flags), and the mood in which it treats with no one.
const rank_top: i32 = 0x20;
const weary_war: i32 = 0x3c;
const mood_hostile: i32 = 4;
const peace_easier: u32 = 0x16;
// The answer of slot 0x94 that accepts a deal, the preference that ends
// every deal with a person at its turn [guess], and the diplomacy screen's
// kinds of a deal offered anew: refused by the AI as it was, accepted, and
// peace.
const answer_accept: i32 = 0x24;
const preference_renew_all: u32 = 0x8000000;
const renewal_refused: u32 = 5;
const renewal_offered: u32 = 0x20;
const renewal_peace: u32 = 6;
// The value the AIs' searches for the cheapest item start from.
const dear: i32 = 9999;
// The warning's distance of a unit that is not military, by which it
// counts less, and the distance above every other.
const civilian_shift: u32 = 4;
const far: i32 = 9999;
// The treasury below which it lends nothing: 16 a city, and the least it
// lends.
const loan_reserve_per_city: u32 = 16;
const loan_least: i32 = 0x19;
// The answer of slot 0x94 to a deal it will not hear of, and a deal's item
// of a city.
const answer_never: i32 = 0x28;
const item_city: i32 = 9;

/// The list emptied as the game does it inline: each node deleted through
/// its vtable, then the list's fields zeroed.
fn clear(list: &mut TripleList) {
	let mut node = list.head;
	while let Some(n) = node {
		let next = list.nodes[n].next;
		TripleNode::delete_with(&mut list.nodes, n, 1);
		node = next;
	}
	list.head = None;
	list.tail = None;
	list.count = 0;
}

fn append(list: &mut TripleList, kind: i32, sub_kind: i32, amount: i32) {
	list.append(kind, sub_kind, amount);
}

/// A node put at the head of the list, as the game inlines it where it adds
/// a right of passage to a deal (triple_list_append's node, linked first).
fn prepend(list: &mut TripleList, kind: i32, sub_kind: i32, amount: i32) {
	let node = list.nodes.insert(TripleNode {
		vtable: triple_node_vtable,
		item: [kind, sub_kind, amount],
		next: None,
		prev: None,
	});
	if let Some(head) = list.head {
		list.nodes[head].prev = Some(node);
		list.nodes[node].next = Some(head);
		list.head = Some(node);
	} else {
		list.head = Some(node);
		list.tail = Some(node);
	}
	list.count += 1;
}

/// A deal's list, empty, as its constructor leaves it.
fn new_list() -> TripleList {
	TripleList {
		vtable: triple_list_vtable,
		..TripleList::default()
	}
}

/// The items of a list, from its head.
fn items(list: &TripleList) -> Vec<[i32; 3]> {
	let mut out = Vec::new();
	let mut node = list.head;
	while let Some(n) = node.and_then(|n| list.nodes.get(n)) {
		out.push(n.item);
		node = n.next;
	}
	out
}

/// One chance in n of the C runtime's rand, as the original tests its
/// remainder's low word.
fn one_in(cx: &mut Cx<'_>, n: i32) -> bool {
	(cx.es.rand.rand() as i32 % n) as i16 == 0
}

/// The value it needs for what it gives other, marked up with haggling and
/// by its attitude; then the tech and gold of other's that make up what it
/// gets (have) to that (need), which it adds to its demands.
fn markup(
	gs: &mut GameState,
	p: i32,
	other: i32,
	value: i32,
	haggle: bool,
	by_attitude: bool,
) -> i32 {
	Player::ai_adjust_value(gs, p, other, value, haggle, by_attitude)
}

fn add_tech(
	gs: &mut GameState,
	p: i32,
	other: i32,
	tech: &mut i32,
	have: &mut i32,
	need: &mut i32,
) {
	Player::tech_to_make_up(gs, p, other, tech, have, need, true);
}

fn add_gold(
	gs: &mut GameState,
	p: i32,
	other: i32,
	gold: &mut i32,
	have: &mut i32,
	need: &mut i32,
	a_turn: bool,
) {
	Player::ai_add_gold(gs, p, other, gold, have, need, true, a_turn);
}

fn id_of(gs: &GameState, p: i32) -> i32 {
	player(gs, p as u32).id
}

/// The rounded-up turns of payments of a sum a turn.
fn turns_of(gold: i32) -> i32 {
	gold / deal_turns + if gold % deal_turns > 0 { 1 } else { 0 }
}

/// A map proposal (propose_map_0, propose_map_1): its map and the other's
/// map of the sub-kind, where both value the other's, and the tech and gold
/// of the other's that make up its markup.
fn propose_map(
	gs: &mut GameState,
	p: i32,
	first: &mut TripleList,
	second: &mut TripleList,
	other: i32,
	haggle: bool,
	by_attitude: bool,
	sub_kind: i32,
) -> bool {
	if !Player::can_trade_maps(gs, p, other) {
		return false;
	}
	let mut have = Player::map_value(gs, p, other, sub_kind as u8 != 0);
	let pid = id_of(gs, p);
	let theirs = Player::map_value(gs, other, pid, sub_kind as u8 != 0);
	if have == 0 || theirs == 0 {
		return false;
	}
	let mut need = markup(gs, p, other, theirs, haggle, by_attitude);
	let mut tech = -1;
	let mut gold = 0;
	add_tech(gs, p, other, &mut tech, &mut have, &mut need);
	add_gold(gs, p, other, &mut gold, &mut have, &mut need, false);
	if have < need {
		return false;
	}
	clear(first);
	clear(second);
	append(second, item_map, sub_kind, 0);
	append(first, item_map, sub_kind, 0);
	if tech != -1 {
		append(first, item_tech, tech, 0);
	}
	if gold > 0 {
		append(first, item_gold, gold_lump, gold);
	}
	true
}

fn researchable(gs: &GameState, who: i32, tech: i32) -> bool {
	Player::can_research(gs, who, tech)
}

fn luxury(gs: &GameState, i: i32) -> bool {
	scenario::resource(gs, i).is_luxury()
}

fn strategic(gs: &GameState, i: i32) -> bool {
	scenario::resource(gs, i).is_strategic()
}

fn can_export_good(gs: &GameState, p: i32, other: i32, good: i32) -> bool {
	Player::can_import_from(gs, p, other, good, true, 1, true)
}

// A third player outside the players (one a turn below 0, which only an
// edited save gives, starts the negotiations before) is in contact with no
// one, where the original reads before the array.
fn knows(gs: &GameState, q: i32, third: i32) -> bool {
	let contact = player(gs, q as u32).contact.get(third as u32 as usize);
	contact.is_some_and(|&c| c & Player::has_contact != 0)
}

fn has_contact(gs: &GameState, p: i32, third: i32) -> bool {
	let contact = player(gs, p as u32).contact.get(third as u32 as usize);
	contact.is_some_and(|&c| c & Player::has_contact != 0)
}

fn in_game(gs: &GameState, q: i32) -> bool {
	player_in_game(gs, player(gs, q as u32).id)
}

fn human(gs: &GameState, q: i32) -> bool {
	player_is_human(gs, player(gs, q as u32).id)
}

/// The end of a warning or a threat toward q: in a network game where
/// either is a person, its contact's bit of new units cleared on all
/// machines, else here.
fn clear_contact_new(cx: &mut Cx<'_>, p: i32, q: i32) {
	let pid = id_of(cx.gs, p);
	if is_multiplayer(cx.gs) && (player_is_human(cx.gs, pid) || human(cx.gs, q)) {
		cx.ui
			.send_diplomacy(cx.gs, cx.es, pid, q, contact_new as i32, 1);
		return;
	}
	player_mut(cx.gs, p as u32).contact[q as usize] &= !contact_new;
}

/// The items of `from` appended to `to`.
fn copy_items(from: &TripleList, to: &mut TripleList) {
	for item in items(from) {
		append(to, item[0], item[1], item[2]);
	}
}

/// A deal offered to this machine's person in a network game, where none
/// waits yet: the diplomacy screen's message, argument and flags, and the
/// two lists' items.
fn pend_deal(
	gs: &mut GameState,
	message: i32,
	arg: i32,
	civ: i32,
	no_audience: u8,
	meeting: u8,
	ours: &TripleList,
	theirs: &TripleList,
) {
	let pending = &mut gs.mp_object.pending_deal;
	if pending.open != 0 {
		return;
	}
	pending.open = 1;
	pending.message = message;
	pending.arg = arg;
	pending.civ = civ;
	pending.no_audience = no_audience;
	pending.meeting = meeting;
	pending.their_proposal = 0;
	clear(&mut pending.our_offers);
	clear(&mut pending.their_offers);
	copy_items(ours, &mut pending.our_offers);
	copy_items(theirs, &mut pending.their_offers);
}

/// A deal's list toward another: `owner`'s list toward `other`.
fn list_of(gs: &GameState, owner: i32, other: i32) -> &TripleList {
	&player(gs, owner as u32).lists[other as usize]
}

/// A node's item of a deal's list, none where the node is none or has been
/// taken out of the list.
fn item_of(
	gs: &GameState,
	owner: i32,
	other: i32,
	node: Option<TripleNodeRef>,
) -> Option<[i32; 3]> {
	let list = list_of(gs, owner, other);
	node.and_then(|n| list.nodes.get(n)).map(|n| n.item)
}

fn next_of(
	gs: &GameState,
	owner: i32,
	other: i32,
	node: Option<TripleNodeRef>,
) -> Option<TripleNodeRef> {
	let list = list_of(gs, owner, other);
	node.and_then(|n| list.nodes.get(n)).and_then(|n| n.next)
}

/// A node taken out of its list and deleted: the node after it, none for
/// none.
fn remove_node(
	gs: &mut GameState,
	owner: i32,
	other: i32,
	node: Option<TripleNodeRef>,
) -> Option<TripleNodeRef> {
	let list = &mut player_mut(gs, owner as u32).lists[other as usize];
	match node {
		Some(n) if list.nodes.get(n).is_some() => list.remove(n),
		_ => None,
	}
}

fn peace_item(item: Option<[i32; 3]>) -> bool {
	item.is_some_and(|n| n[0] == item_treaty && n[1] == treaty_peace)
}

impl Player {
	/// Slot 0x80: negotiate_with each AI in the game it has contact with,
	/// from the one after the game's turn modulo the players' count
	/// (last_player), which it reads again after each.
	pub fn negotiate_all(cx: &mut Cx<'_>, player: i32) {
		let p = player;
		let start = checked_rem(
			cx.gs.game.turn,
			cx.gs.game.last_player,
			"Player::negotiate_all",
		);
		let mut i = 0;
		while i < cx.gs.game.last_player {
			let q = checked_rem(i + start, cx.gs.game.last_player, "Player::negotiate_all") + 1;
			i += 1;
			if q == id_of(cx.gs, p)
				|| !in_game(cx.gs, q)
				|| human(cx.gs, q)
				|| !has_contact(cx.gs, p, q)
			{
				continue;
			}
			Player::negotiate_with(cx, p, q);
		}
	}

	/// The warning to a person q about its units in its territory: of the
	/// units of q's it sees on its own tiles, the one nearest a city of its
	/// (a unit that is not military counts 16 times as far), whose city's id
	/// the diplomacy screen's warning names for the screen's person. Then the
	/// contact's bit of new units cleared.
	pub fn warn_intruder(cx: &mut Cx<'_>, player: i32, q: i32) {
		let p = player;
		if human(cx.gs, q) {
			let mut best = far;
			let mut city: Option<CityRef> = None;
			let gs = &mut *cx.gs;
			let id = id_of(gs, p);
			for i in 0..=gs.unit_list.last {
				let Some(u) = find_unit(gs, i) else {
					continue;
				};
				if !Unit::is_visible_to(gs, u, id, 0) {
					continue;
				}
				let unit_owner = gs.units[u].owner;
				let owner = if Unit::has_ability(gs, u, UnitType::hidden_nationality as i32)
					&& id != -1 && id != 0
					&& id != unit_owner
				{
					0
				} else {
					unit_owner
				};
				if owner != q {
					continue;
				}
				let (ux, uy) = (gs.units[u].x, gs.units[u].y);
				let tile = gs.scenario.map.tile_at(gs, ux, uy);
				if u32::from(gs.tiles[tile].get_territory()) & 0xFF != id as u32 {
					continue;
				}
				let Some(nearest) = nearest_city(gs, ux, uy, id, -1, -1, -1, None) else {
					continue;
				};
				let mut distance = gs.nearest_city_distance;
				// A bombard counts whether or not it is a cruise missile, but
				// the original asks which before and after a nuclear weapon's
				// ability.
				let bombards = |gs: &GameState, missile: bool| {
					scenario::unit_type(gs, gs.units[u].r#type).bombard_strength > 0
						&& Unit::has_ability(gs, u, UnitType::cruise_missile as i32) == missile
				};
				let military = Unit::attack_strength(gs, u) > 0
					|| Unit::defence_strength(gs, u) > 0
					|| bombards(gs, false)
					|| Unit::has_ability(gs, u, UnitType::nuclear as i32)
					|| bombards(gs, true);
				if !military {
					distance = ((distance as u32) << civilian_shift) as i32;
				}
				if distance < best {
					best = distance;
					city = Some(nearest);
				}
			}
			if let Some(city) = city
				&& q == cx.ui.screen_player()
			{
				let city_id = cx.gs.cities[city].id;
				let pid = id_of(cx.gs, p);
				cx.ui.diplomacy(
					cx.gs,
					cx.es,
					screen_warning,
					city_id,
					pid,
					1,
					0,
					1,
					None,
					None,
				);
			}
		}
		clear_contact_new(cx, p, q);
	}

	/// The threat to a person q: q's count of threats (its relation 18
	/// toward it) up by one, on all machines in a network game, the
	/// diplomacy screen's threat for the screen's person, and the contact's
	/// bit of new units cleared.
	pub fn threaten_intruder(cx: &mut Cx<'_>, player: i32, q: i32) {
		let p = player;
		if human(cx.gs, q) {
			let pid = id_of(cx.gs, p);
			let threats = crate::state::player(cx.gs, q as u32).relations[pid as usize]
				[Player::threats as usize];
			if is_multiplayer(cx.gs) {
				cx.ui
					.send_relation(cx.gs, cx.es, q, pid, Player::threats as i32, threats + 1);
			} else {
				player_mut(cx.gs, q as u32).relations[pid as usize][Player::threats as usize] =
					(threats as u32).wrapping_add(1) as i32;
			}
			if q == cx.ui.screen_player() {
				cx.ui
					.diplomacy(cx.gs, cx.es, screen_threat, 0, pid, 1, 0, 1, None, None);
			}
		}
		clear_contact_new(cx, p, q);
	}

	/// A luxury proposal to other: of the luxuries other could export, the
	/// one other values least (but above 0) on the second list; of its own,
	/// the one it values least above what other's markup needs short of
	/// other's treasury, on the first, with gold a turn that makes up the
	/// rest.
	pub fn propose_luxury(
		gs: &mut GameState,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		q: i32,
		haggle: bool,
		by_attitude: bool,
	) -> bool {
		let p = player;
		let other = q;
		let pid = id_of(gs, p);
		let (mut cheapest, mut theirs) = (dear, -1);
		for i in 0..gs.scenario.resource_count {
			if !luxury(gs, i) || !can_export_good(gs, other, pid, i) {
				continue;
			}
			let v = Player::luxury_value(gs, other, i, true, false);
			if v > 0 && v < cheapest {
				cheapest = v;
				theirs = i;
			}
		}
		if theirs == -1 {
			return false;
		}
		let mut need = markup(gs, p, other, cheapest, haggle, by_attitude);
		cheapest = dear;
		let mut ours = -1;
		for i in 0..gs.scenario.resource_count {
			if !luxury(gs, i) || !can_export_good(gs, p, other, i) {
				continue;
			}
			let v = Player::luxury_value(gs, p, i, true, false);
			let them = crate::state::player(gs, other as u32);
			let short = (need as u32)
				.wrapping_sub(them.gold_rest as u32)
				.wrapping_sub(them.gold_key as u32) as i32;
			if v > 0 && v > short && v < cheapest {
				cheapest = v;
				ours = i;
			}
		}
		if ours == -1 {
			return false;
		}
		let mut have = cheapest;
		let mut gold = 0;
		add_gold(gs, p, other, &mut gold, &mut have, &mut need, true);
		if have < need {
			return false;
		}
		clear(first);
		clear(second);
		append(second, item_luxury, theirs, 0);
		append(first, item_luxury, ours, 0);
		let turns = turns_of(gold);
		if turns > 0 {
			append(first, item_gold, gold_a_turn, turns);
		}
		true
	}

	/// A tech proposal to other: of its techs that other can research and
	/// whose flavours suit it, the one other values least (or other's
	/// current research once it has one) where it would trade it to other
	/// (slot 0xa4), on the second list; the tech and gold of other's that
	/// make up its markup on the first.
	pub fn propose_tech(
		gs: &mut GameState,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		q: i32,
		haggle: bool,
		by_attitude: bool,
	) -> bool {
		let p = player;
		let other = q;
		let mut have = 0;
		let mut need: i32 = 0;
		let (mut cheapest, mut best) = (dear, -1);
		for t in 0..gs.scenario.tech_count {
			if !Player::has_tech(gs, p, t) || !researchable(gs, other, t) {
				continue;
			}
			let tech_flavours = scenario::tech(gs, t).flavours;
			let civ_flavours =
				scenario::civilization(gs, crate::state::player(gs, p as u32).race).flavours;
			let Some(flavors) = gs.scenario.flavors.as_deref() else {
				civ3_core::log::fatal(format_args!(
					"the flavours read before the scenario's set-up"
				));
			};
			let affinity = flavors.affinity(tech_flavours, civ_flavours);
			if affinity < gs.tech_trade_flavor_min {
				continue;
			}
			let research = crate::state::player(gs, other as u32).research;
			if best != -1 && research == t {
				continue;
			}
			let v = Player::tech_value(gs, other, t, false, false);
			if Player::would_trade_tech(gs, p, t, other) == 0 {
				continue;
			}
			let research = crate::state::player(gs, other as u32).research;
			if v < cheapest || research == best {
				cheapest = v;
				best = t;
			}
		}
		if best == -1 {
			return false;
		}
		need = (need as u32).wrapping_add(cheapest as u32) as i32;
		need = markup(gs, p, other, need, haggle, by_attitude);
		let mut tech = -1;
		let mut gold = 0;
		add_tech(gs, p, other, &mut tech, &mut have, &mut need);
		add_gold(gs, p, other, &mut gold, &mut have, &mut need, false);
		if have < need {
			return false;
		}
		clear(first);
		clear(second);
		append(second, item_tech, best, 0);
		if tech != -1 {
			append(first, item_tech, tech, 0);
		}
		if gold > 0 {
			append(first, item_gold, gold_lump, gold);
		}
		true
	}

	pub fn propose_map_0(
		gs: &mut GameState,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		q: i32,
		haggle: bool,
		by_attitude: bool,
	) -> bool {
		propose_map(gs, player, first, second, q, haggle, by_attitude, 0)
	}

	pub fn propose_map_1(
		gs: &mut GameState,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		q: i32,
		haggle: bool,
		by_attitude: bool,
	) -> bool {
		propose_map(gs, player, first, second, q, haggle, by_attitude, 1)
	}

	/// A proposal of communications to other: the first player in the game
	/// it has contact with and other has not, whose value it marks up, on the
	/// second list and in `third`; the first that other has contact with and
	/// it has not, and the tech and gold of other's that make up the rest, on
	/// the first.
	pub fn propose_communications(
		gs: &mut GameState,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		q: i32,
		haggle: bool,
		by_attitude: bool,
		third: &mut i32,
	) -> bool {
		let p = player;
		let other = q;
		if !Player::can_trade_communications(gs, p, other) {
			return false;
		}
		let pid = id_of(gs, p);
		let mut have: i32 = 0;
		let mut ours = 1;
		loop {
			if ours >= Player::count as i32 {
				return false;
			}
			if in_game(gs, ours)
				&& ours != pid
				&& ours != other
				&& has_contact(gs, p, ours)
				&& !knows(gs, other, ours)
			{
				break;
			}
			ours += 1;
		}
		let mut need = (Player::communications_value(gs, other, ours) as u32) as i32;
		need = markup(gs, p, other, need, haggle, by_attitude);
		let mut theirs = -1;
		for r in 1..Player::count as i32 {
			if in_game(gs, r)
				&& r != pid && r != other
				&& knows(gs, other, r)
				&& !has_contact(gs, p, r)
			{
				theirs = r;
				have = (have as u32).wrapping_add(Player::communications_value(gs, p, r) as u32)
					as i32;
				break;
			}
		}
		let mut tech = -1;
		let mut gold = 0;
		add_tech(gs, p, other, &mut tech, &mut have, &mut need);
		add_gold(gs, p, other, &mut gold, &mut have, &mut need, false);
		if have < need {
			return false;
		}
		clear(first);
		clear(second);
		append(second, item_communications, ours, 0);
		if theirs != -1 {
			append(first, item_communications, theirs, 0);
		}
		if tech != -1 {
			append(first, item_tech, tech, 0);
		}
		if gold > 0 {
			append(first, item_gold, gold_lump, gold);
		}
		*third = ours;
		true
	}

	/// The AI's proposal to a person q: a luxury, a tech, a map of each kind
	/// or communications, the first that it can make (and but for a forced
	/// one, with chances of a half, a quarter, a third and a half, the
	/// communications with a draw that changes nothing), which goes to the
	/// hotseat queue, the screen's person (through the diplomacy screen, or
	/// in a network game the pending deal), then a wait before the next
	/// meeting. Whether it made one.
	pub fn propose(cx: &mut Cx<'_>, player: i32, q: i32, forced: u32) -> bool {
		let p = player;
		let mut first = new_list();
		let mut second = new_list();
		let asked = forced as u8 != 0;
		let haggle = !asked;
		let offline = |gs: &GameState| !is_multiplayer(gs);
		let done = |first: &mut TripleList, second: &mut TripleList, made: bool| {
			clear(second);
			clear(first);
			made
		};
		let deliver = |cx: &mut Cx<'_>,
		               first: &mut TripleList,
		               second: &mut TripleList,
		               mut kind: u32,
		               amount: u32| {
			if asked {
				kind = proposal_forced;
			}
			let pid = id_of(cx.gs, p);
			if human(cx.gs, q) && cx.gs.game.is_offline_mp != 0 {
				player_mut(cx.gs, q as u32).queue_ai_deal(
					kind as i32,
					amount as i32,
					pid,
					forced as u8,
					0,
					0,
					second,
					first,
				);
			} else if q == cx.ui.screen_player() {
				if !offline(cx.gs) {
					pend_deal(
						cx.gs,
						kind as i32,
						amount as i32,
						pid,
						forced as u8,
						0,
						second,
						first,
					);
				} else {
					cx.ui.diplomacy(
						cx.gs,
						cx.es,
						kind as i32,
						amount as i32,
						pid,
						forced as u8,
						0,
						0,
						Some(second),
						Some(first),
					);
				}
			}
			player_mut(cx.gs, p as u32).unknown_b30[q as usize] = meeting_wait;
			done(first, second, true)
		};
		let by_attitude = offline(cx.gs);
		if Player::propose_luxury(cx.gs, p, &mut first, &mut second, q, haggle, by_attitude)
			&& (asked || one_in(cx, 2))
		{
			return deliver(cx, &mut first, &mut second, proposal_luxury, 0);
		}
		let by_attitude = offline(cx.gs);
		if Player::propose_tech(cx.gs, p, &mut first, &mut second, q, haggle, by_attitude)
			&& (asked || one_in(cx, 4))
		{
			return deliver(cx, &mut first, &mut second, proposal_tech, 0);
		}
		let by_attitude = offline(cx.gs);
		if Player::propose_map_1(cx.gs, p, &mut first, &mut second, q, haggle, by_attitude)
			&& (asked || one_in(cx, 3))
		{
			return deliver(cx, &mut first, &mut second, proposal_map, 0);
		}
		let by_attitude = offline(cx.gs);
		if Player::propose_map_0(cx.gs, p, &mut first, &mut second, q, haggle, by_attitude)
			&& (asked || one_in(cx, 2))
		{
			return deliver(cx, &mut first, &mut second, proposal_map, 0);
		}
		let mut third: i32 = 0;
		let by_attitude = offline(cx.gs);
		if Player::propose_communications(
			cx.gs,
			p,
			&mut first,
			&mut second,
			q,
			haggle,
			by_attitude,
			&mut third,
		) {
			if !asked {
				cx.es.rand.rand();
			}
			return deliver(
				cx,
				&mut first,
				&mut second,
				proposal_communications,
				third as u32,
			);
		}
		done(&mut first, &mut second, false)
	}

	/// The AI's demand of tribute from q, as the start of its turn makes it:
	/// worth 20 at most, the communications with the player q has contact
	/// with and it has not that it values most, its best valued strategic
	/// resource and luxury that q could export, a tech of q's, q's map (of
	/// sub-kind 1 where it values it, else 0) and gold, each while the sum
	/// falls short of 20, the gold up to 100 and the rest of the shortfall's
	/// twentieth of what q has beyond it. The items go to `demands` (and
	/// `cleared` is emptied). Whether anything is demanded.
	pub fn demand_tribute(
		gs: &mut GameState,
		player: i32,
		demands: &mut TripleList,
		cleared: &mut TripleList,
		q: i32,
	) -> bool {
		let p = player;
		let pid = id_of(gs, p);
		let mut sum: i32 = 0;
		let mut need = tribute_worth;
		let mut third = -1;
		if Player::can_trade_communications(gs, p, q) && sum < need {
			let (mut best, mut found) = (0, -1);
			for r in 1..Player::count as i32 {
				if !in_game(gs, r)
					|| r == pid || r == q
					|| !knows(gs, q, r)
					|| has_contact(gs, p, r)
				{
					continue;
				}
				let v = Player::communications_value(gs, p, r);
				if v > best {
					best = v;
					found = r;
				}
			}
			if found != -1 {
				third = found;
				sum = (sum as u32).wrapping_add(best as u32) as i32;
			}
		}
		// The best valued resource of a kind that q could export.
		let best_good =
			|gs: &mut GameState, sum: &mut i32, need: i32, strategic: bool, good: &mut i32| {
				if *sum >= need {
					return;
				}
				let (mut best, mut found) = (0, -1);
				for i in 0..gs.scenario.resource_count {
					let resource = scenario::resource(gs, i);
					let kind = if strategic {
						resource.is_strategic()
					} else {
						resource.is_luxury()
					};
					if !kind || !can_export_good(gs, p, q, i) {
						continue;
					}
					let v = if strategic {
						Player::strategic_value(gs, p, i, true, false)
					} else {
						Player::luxury_value(gs, p, i, true, false)
					};
					if v > best {
						best = v;
						found = i;
					}
				}
				if found != -1 {
					*good = found;
					*sum = (*sum as u32).wrapping_add(best as u32) as i32;
				}
			};
		let (mut strategic, mut luxury) = (-1, -1);
		best_good(gs, &mut sum, need, true, &mut strategic);
		best_good(gs, &mut sum, need, false, &mut luxury);
		let mut tech = -1;
		add_tech(gs, p, q, &mut tech, &mut sum, &mut need);
		let (mut map_0, mut map_1) = (false, false);
		if Player::can_trade_maps(gs, p, q) && sum < need {
			let mut v = Player::map_value(gs, p, q, true);
			if v > 0 {
				map_1 = true;
			} else {
				v = Player::map_value(gs, p, q, false);
				if v > 0 {
					map_0 = true;
				}
			}
			if map_0 || map_1 {
				sum = (sum as u32).wrapping_add(v as u32) as i32;
			}
		}
		let mut gold = 0;
		if sum < need {
			let shortfall = (need as u32).wrapping_sub(sum as u32) as i32;
			let them = crate::state::player(gs, q as u32);
			let has = (them.gold_rest as u32).wrapping_add(them.gold_key as u32) as i32;
			gold = if has > shortfall {
				(((has as u32).wrapping_sub(shortfall as u32) as i32 / deal_turns) as u32)
					.wrapping_add(shortfall as u32) as i32
			} else {
				has
			};
			if gold >= tribute_gold_most {
				gold = tribute_gold_most;
			}
			sum = (sum as u32).wrapping_add(gold as u32) as i32;
		}
		if sum == 0 {
			return false;
		}
		clear(demands);
		clear(cleared);
		if third != -1 {
			append(demands, item_communications, third, 0);
		}
		if strategic != -1 {
			append(demands, item_strategic, strategic, 0);
		}
		if luxury != -1 {
			append(demands, item_luxury, luxury, 0);
		}
		if map_0 {
			append(demands, item_map, 0, 0);
		} else if map_1 {
			append(demands, item_map, 1, 0);
		}
		if tech != -1 {
			append(demands, item_tech, tech, 0);
		}
		if gold > 0 {
			append(demands, item_gold, gold_lump, gold);
		}
		true
	}

	/// Slot 0x7c, its trades with q while at peace. First resources, one each
	/// way at a time, while either has one the other lacks: of those it could
	/// export the one it values most, and of q's the one q values most (where
	/// one side has none, gold 1 a turn takes its place, so long as the other
	/// already trades a resource both ways with it); both apply the deal.
	/// Then, while a round trades: the techs each has that the other can
	/// research and that it would trade (slot 0xa4), the one it values least
	/// each way, and the communications each has that the other lacks,
	/// valued both ways; the side that gets less makes up the gap with its
	/// map (q's value of its map, or its own of q's), then a lump of gold up
	/// to its treasury, then gold a turn up to its income less one; and the
	/// deal is made where each side's value is within the difficulty's margin
	/// of the other's: the techs given, the maps revealed, the gold moved,
	/// the gold a turn applied as a deal, and the contacts made. Last the
	/// maps of their territories, where they can trade maps.
	pub fn negotiate_with(cx: &mut Cx<'_>, player: i32, q: i32) {
		let p = player;
		let mut ours_list = new_list();
		let mut theirs_list = new_list();
		let done = |ours_list: &mut TripleList, theirs_list: &mut TripleList| {
			clear(theirs_list);
			clear(ours_list);
		};
		if crate::state::player(cx.gs, p as u32).at_war[q as usize] != 0 {
			return done(&mut ours_list, &mut theirs_list);
		}
		let pid = id_of(cx.gs, p);
		let good_value = |gs: &mut GameState, who: i32, i: i32| {
			if strategic(gs, i) {
				Player::strategic_value(gs, who, i, true, false)
			} else {
				Player::luxury_value(gs, who, i, true, false)
			}
		};
		let item_of_good = |gs: &GameState, i: i32| {
			if strategic(gs, i) {
				item_strategic
			} else {
				item_luxury
			}
		};
		let apply = |cx: &mut Cx<'_>, ours_list: &TripleList, theirs_list: &TripleList| {
			Player::apply_trade(cx, p, q, ours_list, theirs_list);
			let pid = id_of(cx.gs, p);
			Player::apply_trade(cx, q, pid, theirs_list, ours_list);
		};
		loop {
			let (mut ours, mut theirs, mut best_ours, mut best_theirs) = (-1, -1, 0, 0);
			for i in 0..cx.gs.scenario.resource_count {
				if !scenario::resource(cx.gs, i).is_tradable() {
					continue;
				}
				if can_export_good(cx.gs, p, q, i) {
					let v = good_value(cx.gs, p, i);
					if v > best_ours {
						ours = i;
						best_ours = v;
					}
				} else if can_export_good(cx.gs, q, pid, i) {
					let v = good_value(cx.gs, q, i);
					if v > best_theirs {
						theirs = i;
						best_theirs = v;
					}
				}
			}
			if ours == -1 && theirs == -1 {
				break;
			}
			if ours == -1 && !Player::exchanges_resource_with(cx.gs, p, q) {
				break;
			}
			if ours != -1 && theirs == -1 && !Player::exchanges_resource_with(cx.gs, q, pid) {
				break;
			}
			clear(&mut ours_list);
			clear(&mut theirs_list);
			if ours == -1 {
				append(&mut ours_list, item_gold, gold_a_turn, 1);
			} else {
				append(&mut ours_list, item_of_good(cx.gs, ours), ours, 0);
			}
			if theirs == -1 {
				append(&mut theirs_list, item_gold, gold_a_turn, 1);
			} else {
				append(&mut theirs_list, item_of_good(cx.gs, theirs), theirs, 0);
			}
			apply(cx, &ours_list, &theirs_list);
		}
		let income = |gs: &mut GameState, who: i32| Player::compute_income(gs, who);
		let treasury_of =
			|gs: &GameState, who: i32| crate::state::player(gs, who as u32).treasury();
		loop {
			let (mut tech_in, mut tech_out, mut value_in, mut value_out) = (-1, -1, 0, 0);
			let (mut map_in, mut map_out) = (false, false);
			let (mut gold_in, mut gold_out, mut turns_in, mut turns_out) = (0, 0, 0, 0);
			for t in 0..cx.gs.scenario.tech_count {
				let consider =
					|gs: &mut GameState, has: i32, lacks: i32, best: &mut i32, value: &mut i32| {
						if !Player::has_tech(gs, has, t) || !researchable(gs, lacks, t) {
							return;
						}
						let v = Player::tech_value(gs, p, t, false, false);
						if Player::would_trade_tech(gs, p, t, q) == 0 {
							return;
						}
						if *best == -1 || v < *value {
							*best = t;
							*value = v;
						}
					};
				consider(cx.gs, q, p, &mut tech_in, &mut value_in);
				consider(cx.gs, p, q, &mut tech_out, &mut value_out);
			}
			// What it gets (in) and gives (out).
			let (mut gets, mut gives) = (value_in, value_out);
			if Player::can_trade_communications(cx.gs, p, q) {
				for r in 1..Player::count as i32 {
					if !in_game(cx.gs, r) || r == pid || r == q {
						continue;
					}
					if knows(cx.gs, q, r) && !has_contact(cx.gs, p, r) {
						gets = (gets as u32)
							.wrapping_add(Player::communications_value(cx.gs, p, r) as u32)
							as i32;
					}
					if has_contact(cx.gs, p, r) && !knows(cx.gs, q, r) {
						gives = (gives as u32)
							.wrapping_add(Player::communications_value(cx.gs, q, r) as u32)
							as i32;
					}
				}
			}
			let rest = |gs: &mut GameState,
			            gets: &mut i32,
			            gives: &mut i32,
			            gold_in: &mut i32,
			            gold_out: &mut i32,
			            turns_in: &mut i32,
			            turns_out: &mut i32| {
				// A lump of gold, then gold a turn, from the side that gives
				// less.
				if *gives < *gets {
					*gold_out = *gets - *gives;
					if *gold_out >= treasury_of(gs, p) {
						*gold_out = treasury_of(gs, p);
					}
					*gives += *gold_out;
				} else if *gives > *gets {
					*gold_in = *gives - *gets;
					let has = treasury_of(gs, q);
					if *gold_in >= has {
						*gold_in = has;
					}
					*gets += *gold_in;
				}
				if *gives < *gets {
					let gap = *gets - *gives;
					*turns_out = gap / deal_turns;
					if *turns_out >= income(gs, p) - 1 {
						*turns_out = income(gs, p) - 1;
					}
					let sum = *turns_out * deal_turns;
					*gives += if gap < sum { gap } else { sum };
				} else if *gives > *gets {
					let gap = *gives - *gets;
					*turns_in = gap / deal_turns;
					if *turns_in >= income(gs, q) - 1 {
						*turns_in = income(gs, q) - 1;
					}
					let sum = *turns_in * deal_turns;
					*gets += if gap < sum { gap } else { sum };
				}
			};
			if Player::can_trade_maps(cx.gs, p, q) && gives != gets {
				if gives < gets {
					map_out = true;
					if Player::map_value(cx.gs, q, pid, false) + gives >= gets {
						gives = gets;
					} else {
						gives += Player::map_value(cx.gs, q, pid, false);
						rest(
							cx.gs,
							&mut gets,
							&mut gives,
							&mut gold_in,
							&mut gold_out,
							&mut turns_in,
							&mut turns_out,
						);
					}
				} else {
					map_in = true;
					if Player::map_value(cx.gs, p, q, false) + gets >= gives {
						gets = gives;
					} else {
						gets += Player::map_value(cx.gs, p, q, false);
						rest(
							cx.gs,
							&mut gets,
							&mut gives,
							&mut gold_in,
							&mut gold_out,
							&mut turns_in,
							&mut turns_out,
						);
					}
				}
			} else {
				rest(
					cx.gs,
					&mut gets,
					&mut gives,
					&mut gold_in,
					&mut gold_out,
					&mut turns_in,
					&mut turns_out,
				);
			}
			let margin = |gs: &GameState| Game::ai_trade_margin(gs);
			if (margin(cx.gs) as u32).wrapping_mul(gets as u32) as i32 / 100 <= gives
				|| (margin(cx.gs) as u32).wrapping_mul(gives as u32) as i32 / 100 <= gets
			{
				break;
			}
			let mut traded = true;
			if gets > 0 {
				let mine = &mut player_mut(cx.gs, p as u32).relations[q as usize][relation_trades];
				*mine += 1;
				let theirs =
					&mut player_mut(cx.gs, q as u32).relations[pid as usize][relation_trades];
				*theirs += 1;
			}
			let mut give_tech = |cx: &mut Cx<'_>, tech: i32, to: i32, to_id: i32| {
				if tech == -1 {
					return;
				}
				civ3_core::process::debug_output(source_literals::str_tech_traded.get());
				if is_multiplayer(cx.gs) {
					traded = false;
					if is_multiplayer_host(cx.gs) {
						cx.ui.unlock_technology(cx.gs, cx.es, to_id, tech, 0, 1, 1);
					}
				} else {
					Player::unlock_technology(cx, to, tech, 0, 1, 1);
				}
			};
			give_tech(cx, tech_in, p, pid);
			give_tech(cx, tech_out, q, q);
			if map_in {
				Player::reveal_map(cx, q, pid, false);
			}
			if map_out {
				Player::reveal_map(cx, p, q, false);
			}
			if gold_in > 0 {
				let them = player_mut(cx.gs, q as u32);
				let total = them.gold_rest + them.gold_key - gold_in;
				split_treasury(&mut them.gold_key, &mut them.gold_rest, total);
				let me = player_mut(cx.gs, p as u32);
				let total = me.gold_rest + gold_in + me.gold_key;
				split_treasury(&mut me.gold_key, &mut me.gold_rest, total);
			}
			if gold_out > 0 {
				let me = player_mut(cx.gs, p as u32);
				let total = me.gold_rest - gold_out + me.gold_key;
				split_treasury(&mut me.gold_key, &mut me.gold_rest, total);
				let them = player_mut(cx.gs, q as u32);
				let total = them.gold_rest + them.gold_key + gold_out;
				split_treasury(&mut them.gold_key, &mut them.gold_rest, total);
			}
			if turns_in > 0 || turns_out > 0 {
				clear(&mut ours_list);
				clear(&mut theirs_list);
				if turns_in > 0 {
					append(&mut ours_list, item_gold, gold_a_turn, turns_in);
				}
				if turns_out > 0 {
					append(&mut theirs_list, item_gold, gold_a_turn, turns_out);
				}
				apply(cx, &ours_list, &theirs_list);
			}
			if Player::can_trade_communications(cx.gs, p, q) {
				for r in 1..Player::count as i32 {
					if r == pid || r == q || !in_game(cx.gs, r) {
						continue;
					}
					if knows(cx.gs, q, r) && !has_contact(cx.gs, p, r) {
						Player::make_contact(cx, p, r, true);
					}
					if has_contact(cx.gs, p, r) && !knows(cx.gs, q, r) {
						Player::make_contact(cx, q, r, true);
					}
				}
			}
			if !traded {
				break;
			}
		}
		if Player::can_trade_maps(cx.gs, p, q) {
			Player::reveal_map(cx, q, pid, true);
			Player::reveal_map(cx, p, q, true);
		}
		done(&mut ours_list, &mut theirs_list);
	}

	/// Slot 0x70: its deals whose turn has come end. A deal is a record in
	/// both sides' `lists` toward each other: a header of the count of items
	/// and the turn it ends, then the items, its own record beside the
	/// other's, which it walks together. One ends where its turn has come
	/// and one side gives nothing, or between AIs once its turn has passed
	/// where its deal_ends says so: each item ends on its side (but a peace
	/// between two players in the game, which stays, and with it the rest of
	/// that side), on all machines in a network game. Toward a person, once
	/// its turn has passed, the AI weighs it again (slot 0x94): unless it
	/// holds peace (then only where either side has more than peace) and the
	/// AI would take it as it is, every item ends, and the person is offered
	/// it anew, or peace again, through the hotseat queue, the diplomacy
	/// screen or the network's pending deal; the other deals with that person
	/// wait.
	///
	/// A header whose count runs past its list's items (a corrupt save's),
	/// or a node an item's end took out of its list, ends there: the
	/// original reads through the null after the last, or the freed node.
	pub fn expire_deals(cx: &mut Cx<'_>, player: i32) {
		let p = player;
		let mut offer_a = new_list();
		let mut offer_b = new_list();
		let pid = id_of(cx.gs, p);
		// An item of a deal ended on the side of `who` toward `other` (on all
		// machines in a network game, from `from` to `to`).
		let end_item =
			|cx: &mut Cx<'_>, who: i32, other: i32, from: i32, to: i32, item: Option<[i32; 3]>| {
				let Some(n) = item else {
					return;
				};
				if is_multiplayer(cx.gs) {
					if pid == cx.ui.screen_player()
						|| (!player_is_human(cx.gs, pid) && is_multiplayer_host(cx.gs))
					{
						cx.ui
							.send_end_deal_item(cx.gs, cx.es, from, to, n[0], n[1], n[2]);
					}
				} else {
					Player::end_deal_item(cx, who, other, n[0], n[1], n[2]);
				}
			};
		let mut peace = false;
		for k in 1..Player::count as i32 {
			if !in_game(cx.gs, k) || k == pid {
				continue;
			}
			// Their list toward it is k's lists[pid]; its own, its lists[k].
			let (their_owner, their_other) = (k, pid);
			let (mine_owner, mine_other) = (p, k);
			let mut theirs = list_of(cx.gs, their_owner, their_other).head;
			let mut mine = list_of(cx.gs, mine_owner, mine_other).head;
			let (mut renewed, mut refused) = (false, false);
			if theirs.is_none() {
				continue;
			}
			loop {
				let Some(mine_header) = item_of(cx.gs, mine_owner, mine_other, mine) else {
					break;
				};
				let Some(their_header) = item_of(cx.gs, their_owner, their_other, theirs) else {
					break;
				};
				let (turn, mine_count, their_count) =
					(mine_header[2], mine_header[1], their_header[1]);
				let now = cx.gs.game.turn;
				let ends = (turn == now && (their_count == 0 || mine_count == 0))
					|| (!player_is_human(cx.gs, pid)
						&& !human(cx.gs, k)
						&& turn <= cx.gs.game.turn
						&& match (theirs, mine) {
							(Some(t), Some(m)) => Player::deal_ends(cx.gs, p, t, m, k) != 0,
							_ => false,
						});
				if ends {
					theirs = remove_node(cx.gs, their_owner, their_other, theirs);
					mine = remove_node(cx.gs, mine_owner, mine_other, mine);
					let stays = |gs: &GameState, item: Option<[i32; 3]>| {
						peace_item(item) && in_game(gs, k) && in_game(gs, pid)
					};
					for _ in 0..their_count.max(0) {
						let item = item_of(cx.gs, their_owner, their_other, theirs);
						let keep = !stays(cx.gs, item);
						end_item(cx, p, k, pid, k, item);
						theirs = if keep {
							remove_node(cx.gs, their_owner, their_other, theirs)
						} else {
							None
						};
					}
					for _ in 0..mine_count.max(0) {
						let item = item_of(cx.gs, mine_owner, mine_other, mine);
						let keep = !stays(cx.gs, item);
						end_item(cx, k, pid, k, pid, item);
						mine = if keep {
							remove_node(cx.gs, mine_owner, mine_other, mine)
						} else {
							None
						};
					}
				} else if player_is_human(cx.gs, pid)
					|| !human(cx.gs, k)
					|| renewed || turn > cx.gs.game.turn
				{
					for _ in 0..((their_count as u32).wrapping_add(1) as i32).max(0) {
						theirs = next_of(cx.gs, their_owner, their_other, theirs);
					}
					for _ in 0..((mine_count as u32).wrapping_add(1) as i32).max(0) {
						mine = next_of(cx.gs, mine_owner, mine_other, mine);
					}
				} else {
					peace = false;
					clear(&mut offer_a);
					clear(&mut offer_b);
					// The items, but the header, copied to the offer's lists.
					let mut copy = |gs: &GameState,
					                owner: i32,
					                other: i32,
					                mut node: Option<TripleNodeRef>,
					                count: i32,
					                to: &mut TripleList| {
						for i in 0..((count as u32).wrapping_add(1) as i32).max(0) {
							if i > 0 {
								let item = item_of(gs, owner, other, node);
								if peace_item(item) {
									peace = true;
								}
								if let Some(n) = item {
									append(to, n[0], n[1], n[2]);
								}
							}
							node = next_of(gs, owner, other, node);
						}
						node
					};
					let theirs_after = copy(
						cx.gs,
						their_owner,
						their_other,
						theirs,
						their_count,
						&mut offer_a,
					);
					let mine_after = copy(
						cx.gs,
						mine_owner,
						mine_other,
						mine,
						mine_count,
						&mut offer_b,
					);
					let end_all = if peace {
						their_count > 1 || mine_count > 1
					} else {
						let (mut shortfall, mut lasting, mut third) = (0, 0, 0);
						refused = Player::consider_trade(
							cx,
							p,
							&mut offer_a,
							&mut offer_b,
							k,
							0,
							1,
							true,
							false,
							&mut shortfall,
							&mut lasting,
							&mut third,
						) != answer_accept;
						refused || cx.gs.game.preferences & preference_renew_all != 0
					};
					if !end_all {
						theirs = theirs_after;
						mine = mine_after;
					} else {
						renewed = true;
						theirs = remove_node(cx.gs, their_owner, their_other, theirs);
						mine = remove_node(cx.gs, mine_owner, mine_other, mine);
						for _ in 0..their_count.max(0) {
							let item = item_of(cx.gs, their_owner, their_other, theirs);
							if !peace_item(item) {
								end_item(cx, p, k, pid, k, item);
							}
							theirs = remove_node(cx.gs, their_owner, their_other, theirs);
						}
						for _ in 0..mine_count.max(0) {
							let item = item_of(cx.gs, mine_owner, mine_other, mine);
							if !peace_item(item) {
								end_item(cx, k, pid, k, pid, item);
							}
							mine = remove_node(cx.gs, mine_owner, mine_other, mine);
						}
					}
				}
				if theirs.is_none() {
					break;
				}
			}
			if !renewed {
				continue;
			}
			let mut kind = if refused {
				renewal_refused
			} else {
				renewal_offered
			};
			let mut again = 0;
			if peace {
				clear(&mut offer_a);
				clear(&mut offer_b);
				append(&mut offer_b, item_treaty, treaty_peace, 0);
				append(&mut offer_a, item_treaty, treaty_peace, 0);
				kind = renewal_peace;
				again = 1;
			}
			if human(cx.gs, k) && cx.gs.game.is_offline_mp != 0 {
				player_mut(cx.gs, k as u32).queue_ai_deal(
					kind as i32,
					0,
					pid,
					1,
					again as u8,
					0,
					&mut offer_b,
					&mut offer_a,
				);
			} else if k == cx.ui.screen_player() {
				if !is_multiplayer(cx.gs) {
					cx.ui.diplomacy(
						cx.gs,
						cx.es,
						kind as i32,
						0,
						pid,
						1,
						again as u8,
						0,
						Some(&mut offer_b),
						Some(&mut offer_a),
					);
				} else {
					pend_deal(
						cx.gs,
						kind as i32,
						0,
						pid,
						1,
						again as u8,
						&offer_b,
						&offer_a,
					);
				}
			}
		}
		clear(&mut offer_b);
		clear(&mut offer_a);
	}

	/// Slot 0x78, its treaties with q. At war, where neither waits toward the
	/// other (unknown_bb0), peace with a chance that grows with their
	/// alliances against each other, their cities short of twice the
	/// optimal, their wars fewer than two, their power ranks in the bottom
	/// half, their relations 13 within half of each other, the war weariness
	/// of their governments (or a war young enough), a shared landmass,
	/// cities of each other's on their capitals' landmasses and their
	/// civilizations' aggression: the side that values peace less pays the
	/// gap from its treasury, and slot 0xa0 follows. At peace, unless its
	/// mood toward q is 4: a right of passage (a quarter of the time), a
	/// mutual protection pact where neither has two (with a right of passage
	/// too where it can), and for each third player it is at war with and q
	/// is not but knows, an embargo or an alliance against it where both are
	/// in the mood, each where it values it more than q but not beyond q's
	/// value and twice its treasury, which pays q the gap.
	pub fn propose_treaties(cx: &mut Cx<'_>, player: i32, q: i32) {
		let p = player;
		let mut deal = new_list();
		let pid = id_of(cx.gs, p);
		let draw = |gs: &mut GameState, limit: u32| gs.game.random.draw(limit) & 0xFFFF == 0;
		let apply = |cx: &mut Cx<'_>, deal: &TripleList| {
			Player::apply_trade(cx, p, q, deal, deal);
			Player::apply_trade(cx, q, pid, deal, deal);
		};
		// The gold that pays for a deal: `gold` from one treasury to the
		// other, each split anew.
		let pay = |gs: &mut GameState, from: i32, to: i32, gold: i32| {
			let f = player_mut(gs, from as u32);
			let total = (f.gold_key as u32)
				.wrapping_add(f.gold_rest as u32)
				.wrapping_sub(gold as u32) as i32;
			split_treasury(&mut f.gold_key, &mut f.gold_rest, total);
			let t = player_mut(gs, to as u32);
			let total = (t.gold_rest as u32)
				.wrapping_add(t.gold_key as u32)
				.wrapping_add(gold as u32) as i32;
			split_treasury(&mut t.gold_key, &mut t.gold_rest, total);
		};
		let treasury = |gs: &GameState, who: i32| crate::state::player(gs, who as u32).treasury();
		// Where it values a deal more than q, but not beyond q's value and
		// twice its treasury, it pays q the gap, up to its treasury.
		let worth = |gs: &GameState, ours: i32, theirs: i32| {
			ours >= theirs
				&& ours
					<= (theirs as u32).wrapping_add(2u32.wrapping_mul(treasury(gs, p) as u32))
						as i32
		};
		let pay_gap = |gs: &mut GameState, ours: i32, theirs: i32| {
			let mut gap = (ours as u32).wrapping_sub(theirs as u32) as i32;
			if gap >= treasury(gs, p) {
				gap = treasury(gs, p);
			}
			pay(gs, p, q, gap);
		};
		if crate::state::player(cx.gs, p as u32).at_war[q as usize] != 0 {
			if crate::state::player(cx.gs, p as u32).unknown_bb0[q as usize] != 0 {
				return clear(&mut deal);
			}
			if crate::state::player(cx.gs, q as u32).unknown_bb0[pid as usize] != 0 {
				return clear(&mut deal);
			}
			let gs = &mut *cx.gs;
			let mut chance = 4u32
				.wrapping_mul(Player::allies_against_count(gs, p, q) as u32)
				.wrapping_add(4u32.wrapping_mul(Player::allies_against_count(gs, q, pid) as u32))
				as i32;
			let mut add = |n: i32| chance = (chance as u32).wrapping_add(n as u32) as i32;
			let optimal = Player::optimal_city_count(gs, p);
			if crate::state::player(gs, p as u32).city_count
				< 2u32.wrapping_mul(optimal as u32) as i32
			{
				add(1);
			}
			let optimal = Player::optimal_city_count(gs, q);
			if crate::state::player(gs, q as u32).city_count
				< 2u32.wrapping_mul(optimal as u32) as i32
			{
				add(1);
			}
			if Player::war_count(gs, p, true) < 2 {
				add(1);
			}
			if Player::war_count(gs, q, true) < 2 {
				add(1);
			}
			let low_rank = |gs: &GameState, rank: i32| {
				let players = gs.game.player_bits.count_ones() as i32;
				(rank_top as u32).wrapping_sub(rank as u32) as i32
					<= (players as u32).wrapping_sub(1) as i32 / 2
			};
			if low_rank(gs, crate::state::player(gs, p as u32).unknown_24) {
				add(1);
			}
			if low_rank(gs, crate::state::player(gs, q as u32).unknown_24) {
				add(1);
			}
			let mine = crate::state::player(gs, p as u32).relations[q as usize]
				[Player::aggression as usize];
			let theirs = crate::state::player(gs, q as u32).relations[pid as usize]
				[Player::aggression as usize];
			if mine >= theirs / 2 && theirs >= mine / 2 {
				add(1);
			}
			let weary = |gs: &GameState, a: i32, b: i32| {
				let who = crate::state::player(gs, a as u32);
				scenario::government(gs, who.government).war_weariness == 0
					|| who.unknown_cb0[b as usize] < weary_war
			};
			if weary(gs, p, q) {
				add(2);
			}
			if weary(gs, q, pid) {
				add(2);
			}
			if Player::shares_landmass(gs, p, q) {
				add(2);
			}
			// A city of `owner`'s on the landmass of a capital, as the other's
			// table of cities by landmass names it.
			let city_on_capital_landmass = |gs: &GameState, capital: i32, by: i32, owner: i32| {
				let Some(city) = gs.city_list.object(capital) else {
					return false;
				};
				let (x, y) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
				let landmass = gs.tiles[gs.scenario.map.tile_at(gs, x, y)].get_landmass();
				let there = landmass_entry(
					&crate::state::player(gs, by as u32).unknown_1608,
					i32::from(landmass),
					-1,
				);
				gs.city_list
					.object(there)
					.is_some_and(|there| i32::from(gs.cities[there].owner) == owner)
			};
			if city_on_capital_landmass(gs, crate::state::player(gs, p as u32).capital, p, q) {
				add(2);
			}
			if city_on_capital_landmass(gs, crate::state::player(gs, q as u32).capital, q, pid) {
				add(2);
			}
			let aggression = |gs: &GameState, race: i32| {
				scenario::civilization(gs, race).effective_aggression(gs)
			};
			add(aggression(gs, crate::state::player(gs, p as u32).race));
			add(aggression(gs, crate::state::player(gs, q as u32).race));
			if gs.game.flags & peace_easier != 0 {
				add(-1);
			}
			let less = (chance as u32).wrapping_sub(1) as i32;
			let limit = if less < 1 { 1 } else { less };
			if !draw(gs, limit as u32) {
				return clear(&mut deal);
			}
			let ours = Player::peace_value(gs, p, q);
			let theirs_value = Player::peace_value(gs, q, pid);
			clear(&mut deal);
			prepend(&mut deal, item_treaty, treaty_peace, 0);
			apply(cx, &deal);
			if ours > theirs_value {
				let mut gap = (ours as u32).wrapping_sub(theirs_value as u32) as i32;
				if gap >= treasury(cx.gs, p) {
					gap = treasury(cx.gs, p);
				}
				pay(cx.gs, p, q, gap);
			} else {
				let mut gap = (theirs_value as u32).wrapping_sub(ours as u32) as i32;
				if gap >= treasury(cx.gs, q) {
					gap = treasury(cx.gs, q);
				}
				pay(cx.gs, q, p, gap);
			}
			Player::make_alliance_peace(cx, p, q);
			return clear(&mut deal);
		}
		if Player::mood_toward(cx.gs, p, q, 0) == mood_hostile {
			return clear(&mut deal);
		}
		if Player::can_sign_passage(cx.gs, p, q, 0) && draw(cx.gs, 4) {
			clear(&mut deal);
			prepend(&mut deal, item_treaty, treaty_passage, 0);
			apply(cx, &deal);
		}
		if Player::can_sign_pact(cx.gs, p, q, false)
			&& Player::pact_count(cx.gs, p) < 2
			&& Player::pact_count(cx.gs, q) < 2
			&& draw(cx.gs, 0x10)
		{
			let ours = Player::pact_value(cx.gs, p, q);
			let theirs = Player::pact_value(cx.gs, q, pid);
			if worth(cx.gs, ours, theirs) {
				clear(&mut deal);
				append(&mut deal, item_treaty, treaty_pact, 0);
				if Player::can_sign_passage(cx.gs, p, q, 0) {
					prepend(&mut deal, item_treaty, treaty_passage, 0);
				}
				apply(cx, &deal);
				pay_gap(cx.gs, ours, theirs);
			}
		}
		for r in 1..Player::count as i32 {
			if r == pid
				|| r == q || !in_game(cx.gs, r)
				|| crate::state::player(cx.gs, p as u32).at_war[r as usize] == 0
			{
				continue;
			}
			if crate::state::player(cx.gs, q as u32).at_war[r as usize] != 0 {
				continue;
			}
			if !knows(cx.gs, q, r) {
				continue;
			}
			let embargo = draw(cx.gs, 2);
			let now = draw(cx.gs, 2);
			if !now {
				continue;
			}
			if !embargo && crate::state::player(cx.gs, q as u32).unknown_bb0[r as usize] != 0 {
				continue;
			}
			let can = if embargo {
				Player::can_sign_embargo(cx.gs, p, q, r, false)
			} else {
				Player::can_sign_alliance(cx.gs, p, q, r, false)
			};
			if !can {
				continue;
			}
			if Player::mood_toward(cx.gs, p, r, 0) == 0 {
				continue;
			}
			if Player::mood_toward(cx.gs, q, r, 0) == 0 {
				continue;
			}
			let value = |gs: &mut GameState, who: i32, other: i32| {
				if embargo {
					Player::embargo_value(gs, who, other, r)
				} else {
					Player::alliance_value(gs, who, other, r)
				}
			};
			let ours = value(cx.gs, p, q);
			let theirs = value(cx.gs, q, pid);
			if !worth(cx.gs, ours, theirs) {
				continue;
			}
			clear(&mut deal);
			append(
				&mut deal,
				if embargo { item_embargo } else { item_alliance },
				r,
				0,
			);
			if !embargo && Player::can_sign_passage(cx.gs, p, q, 0) {
				prepend(&mut deal, item_treaty, treaty_passage, 0);
			}
			apply(cx, &deal);
			pay_gap(cx.gs, ours, theirs);
		}
		clear(&mut deal);
	}

	/// Slot 0xa0: in a scenario of alliances (the game setup's), peace
	/// between each two players at war in the game of different alliances
	/// among its own and q's, but for the players of no alliance other than
	/// it and q: both asked the value of peace (which changes nothing they
	/// keep) and their waits toward each other (unknown_bb0) cleared, then
	/// both apply a deal of peace.
	pub fn make_alliance_peace(cx: &mut Cx<'_>, player: i32, q: i32) {
		let p = player;
		let mut deal = new_list();
		if !cx.gs.scenario.game_setup.has_alliances() {
			return clear(&mut deal);
		}
		let alliance = |gs: &GameState, race: i32| gs.scenario.game_setup.civ_alliance(race);
		let race_of = |gs: &GameState, r: i32| crate::state::player(gs, r as u32).race;
		let pid = id_of(cx.gs, p);
		let ours = alliance(cx.gs, race_of(cx.gs, p));
		let theirs = alliance(cx.gs, race_of(cx.gs, q));
		for r in 1..Player::count as i32 {
			if !in_game(cx.gs, r) {
				continue;
			}
			let first = alliance(cx.gs, race_of(cx.gs, r));
			if first != ours && first != theirs {
				continue;
			}
			if first == 0 && r != q && r != pid {
				continue;
			}
			for s in r + 1..Player::count as i32 {
				let other_id = crate::state::player(cx.gs, s as u32).id;
				if cx.gs.game.player_bits & bit(other_id) == 0 {
					continue;
				}
				let second = alliance(cx.gs, race_of(cx.gs, s));
				if crate::state::player(cx.gs, r as u32).at_war[s as usize] == 0 {
					continue;
				}
				if second == first || (second != ours && second != theirs) {
					continue;
				}
				if second == 0 && s != q && s != pid {
					continue;
				}
				Player::peace_value(cx.gs, r, s);
				Player::peace_value(cx.gs, s, r);
				clear(&mut deal);
				append(&mut deal, item_treaty, treaty_peace, 0);
				player_mut(cx.gs, r as u32).unknown_bb0[s as usize] = 0;
				player_mut(cx.gs, s as u32).unknown_bb0[r as usize] = 0;
				Player::apply_trade(cx, r, s, &deal, &deal);
				Player::apply_trade(cx, s, r, &deal, &deal);
			}
		}
		clear(&mut deal);
	}

	/// Slot 0x74, the meeting that the start of its turn holds with q when
	/// its contact has bit 2. With a person: with `propose`, a proposal
	/// (propose), else the warning where q's units came into its territory;
	/// without, the diplomacy screen's greeting for the screen's person and,
	/// outside a network game, a wait before the next meeting. With an AI:
	/// bit 2 of the contact cleared both ways (on all machines in a network
	/// game with a person), then negotiate_with each way.
	pub fn hold_meeting(cx: &mut Cx<'_>, player: i32, q: i32, propose: bool) {
		let p = player;
		let pid = id_of(cx.gs, p);
		if human(cx.gs, q) {
			if propose {
				if !Player::propose(cx, p, q, 1)
					&& crate::state::player(cx.gs, p as u32).contact[q as usize] & contact_new != 0
				{
					Player::warn_intruder(cx, p, q);
				}
				return;
			}
			if q == cx.ui.screen_player() {
				cx.ui
					.diplomacy(cx.gs, cx.es, 0, 0, pid, 1, 0, 0, None, None);
			}
			if !is_multiplayer(cx.gs) {
				player_mut(cx.gs, p as u32).unknown_b30[q as usize] = meeting_wait;
			}
			return;
		}
		if is_multiplayer(cx.gs) && (player_is_human(cx.gs, pid) || human(cx.gs, q)) {
			cx.ui
				.send_diplomacy(cx.gs, cx.es, pid, q, contact_meeting as i32, 1);
			cx.ui
				.send_diplomacy(cx.gs, cx.es, q, pid, contact_meeting as i32, 1);
		} else {
			player_mut(cx.gs, p as u32).contact[q as usize] &= !contact_meeting;
			player_mut(cx.gs, q as u32).contact[pid as usize] &= !contact_meeting;
		}
		Player::negotiate_with(cx, p, q);
		Player::negotiate_with(cx, q, pid);
	}

	/// The loan it offers `other` (0x0043c9b0): a quarter of its treasury
	/// now, for gold a turn. None while a third player keeps other from
	/// trading with it (third_of_relation_1), while its treasury is under 16
	/// a city (and 1000 over the count of its small wonders of flag 8, as the
	/// screen's choice asks of the person), or for a quarter under 25; else,
	/// where other's gold makes up its markup of the sum, the deal: the lump
	/// in `second`, the payments in `first`.
	pub fn propose_loan(
		gs: &mut GameState,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		other: i32,
		haggle: bool,
		by_attitude: bool,
	) -> bool {
		let p = player;
		let pid = id_of(gs, p);
		if Player::third_of_relation_1(gs, other, pid) != -1 {
			return false;
		}
		let mut reserve = (crate::state::player(gs, p as u32).city_count as u32)
			.wrapping_mul(loan_reserve_per_city) as i32;
		let wonders = Player::count_wonders_with_small_flag(gs, p, 8, None);
		if wonders > 0 {
			reserve = (reserve as u32).wrapping_add((1000 / wonders) as u32) as i32;
		}
		let treasury = crate::state::player(gs, p as u32).treasury();
		if treasury < reserve {
			return false;
		}
		let lump = treasury / 4;
		if lump < loan_least {
			return false;
		}
		let asked = markup(gs, p, other, lump, haggle, by_attitude);
		let mut need = asked;
		let mut have = 0;
		let mut gold = 0;
		add_gold(gs, p, other, &mut gold, &mut have, &mut need, true);
		if have < asked {
			return false;
		}
		clear(first);
		clear(second);
		append(second, item_gold, gold_lump, lump);
		let turns = turns_of(gold);
		if turns > 0 {
			append(first, item_gold, gold_a_turn, turns);
		}
		true
	}

	/// The right of passage it offers `other` (0x0043dab0), each side's for
	/// the other's: none while a third player keeps other from it
	/// (third_of_relation_3), where they may not sign one, or where its value
	/// to it is under its markup of the value to other.
	pub fn propose_passage(
		gs: &mut GameState,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		other: i32,
		haggle: bool,
		by_attitude: bool,
	) -> bool {
		let p = player;
		let pid = id_of(gs, p);
		if Player::third_of_relation_3(gs, other, pid) != -1 {
			return false;
		}
		if !Player::can_sign_passage(gs, p, other, 0) {
			return false;
		}
		let have = Player::passage_value(gs, p, other);
		let theirs = Player::passage_value(gs, other, pid);
		if have < markup(gs, p, other, theirs, haggle, by_attitude) {
			return false;
		}
		clear(first);
		clear(second);
		append(second, item_treaty, treaty_passage, 0);
		append(first, item_treaty, treaty_passage, 0);
		true
	}

	/// Its terms for peace with q (0x0043d610), whom it is at war with and
	/// need not wait for (unknown_bb0): peace both ways, and of q's a city,
	/// or else every tech it can research and all the gold. The city is the
	/// one its table by landmass names for a tile's landmass, if q's and not
	/// q's capital, else q's nearest to its own capital but q's capital;
	/// without either capital, none.
	pub fn peace_terms(
		gs: &mut GameState,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		q: i32,
	) -> bool {
		let p = player;
		if crate::state::player(gs, p as u32).at_war[q as usize] == 0 {
			return false;
		}
		if crate::state::player(gs, p as u32).unknown_bb0[q as usize] > 0 {
			return false;
		}
		let mine = gs
			.city_list
			.object(crate::state::player(gs, p as u32).capital);
		let theirs = gs
			.city_list
			.object(crate::state::player(gs, q as u32).capital);
		let mut city: Option<CityRef> = None;
		if let (Some(mine), Some(theirs)) = (mine, theirs) {
			// The original takes the tile's row from q's capital and its
			// column from its own: the landmass is that tile's, not either
			// capital's.
			let (mx, my) = (i32::from(gs.cities[mine].x), i32::from(gs.cities[mine].y));
			let ty = i32::from(gs.cities[theirs].y);
			let landmass = gs.tiles[gs.scenario.map.tile_at(gs, mx, ty)].get_landmass();
			let held = landmass_entry(
				&crate::state::player(gs, p as u32).unknown_1608,
				i32::from(landmass),
				-1,
			);
			city = gs.city_list.object(held);
			if city.is_none_or(|c| i32::from(gs.cities[c].owner) != q || c == theirs) {
				city = nearest_city(gs, mx, my, q, -1, -1, -1, Some(theirs));
			}
		}
		clear(first);
		clear(second);
		append(second, item_treaty, treaty_peace, 0);
		append(first, item_treaty, treaty_peace, 0);
		if let Some(city) = city {
			let id = gs.cities[city].id;
			append(first, item_city, id, 0);
			return true;
		}
		for t in 0..gs.scenario.tech_count {
			if Player::has_tech(gs, q, t) && researchable(gs, p, t) {
				append(first, item_tech, t, 0);
			}
		}
		let them = crate::state::player(gs, q as u32);
		let gold = (them.gold_rest as u32).wrapping_add(them.gold_key as u32) as i32;
		if gold > 0 {
			append(first, item_gold, gold_lump, gold);
		}
		true
	}

	/// What makes up a deal between it and `other` (0x0043bcd0), added to
	/// `first`: of other's, up to two resources it can import, contact with a
	/// player other knows and it does not, up to two techs it can research
	/// and other would trade, a map (the whole, else the territory's), a lump
	/// of gold and gold a turn, each the most valued to it. `demanding`, it is
	/// the AI and the deal (`first` for `second`) is its to answer: the items
	/// must reach its shortfall and a tenth. Otherwise other is the AI and
	/// answers the deal turned round: the items stay within the shortfall
	/// that other's markup allows, less a tenth. None where the answer is
	/// never (0x28) or the deal has no shortfall. Resources and gold a turn
	/// are left out where a third player keeps the two from lasting deals
	/// (third_of_relation_1), and for the AI as other, everything else; gold
	/// where `second` is all gold or has that kind of it.
	pub fn make_up_deal(
		cx: &mut Cx<'_>,
		player: i32,
		first: &mut TripleList,
		second: &mut TripleList,
		other: i32,
		random_adjust: u32,
		by_attitude: u32,
		demanding: bool,
	) -> bool {
		let p = player;
		let pid = id_of(cx.gs, p);
		let (mut shortfall, mut lasting, mut third) = (0, 0, 0);
		let answer = if demanding {
			Player::consider_trade(
				cx,
				p,
				first,
				second,
				other,
				random_adjust,
				by_attitude,
				false,
				true,
				&mut shortfall,
				&mut lasting,
				&mut third,
			)
		} else {
			Player::consider_trade(
				cx,
				other,
				second,
				first,
				pid,
				random_adjust,
				by_attitude,
				false,
				true,
				&mut shortfall,
				&mut lasting,
				&mut third,
			)
		};
		if answer == answer_never || shortfall == 0 {
			return false;
		}
		let gs = &mut *cx.gs;
		let (mut once, mut over_turns) = (true, true);
		if demanding {
			over_turns = lasting == shortfall || Player::third_of_relation_1(gs, other, pid) == -1;
		} else {
			once = lasting == 0 || Player::third_of_relation_1(gs, p, other) == -1;
		}
		let (mut all_gold, mut has_lump, mut has_a_turn) = (true, false, false);
		for item in items(second) {
			if item[0] != item_gold {
				all_gold = false;
			} else if item[1] == gold_lump {
				has_lump = true;
			} else if item[1] == gold_a_turn {
				has_a_turn = true;
			}
		}
		let mut limit;
		if demanding {
			let owed = 0u32.wrapping_sub(shortfall as u32) as i32;
			limit = (owed as u32).wrapping_add((owed / 10) as u32) as i32;
		} else {
			// The most whose markup by other stays within the shortfall.
			let mut value = shortfall;
			while Player::ai_adjust_value(
				gs,
				other,
				pid,
				value,
				random_adjust & 0xFF != 0,
				by_attitude & 0xFF != 0,
			) > shortfall
			{
				value = (value as u32).wrapping_sub(1) as i32;
			}
			limit = (value as u32).wrapping_add((value / -10) as u32) as i32;
		}
		let most = limit;
		// A candidate among the two most valued of its kind, `taken` being
		// the value of what was picked before: none once the two reach the
		// limit, nor, unless demanding, one that would pass it beside the
		// better of the two; else it takes the lesser's place.
		let consider =
			|value: i32, item: i32, a: &mut (i32, i32), b: &mut (i32, i32), taken: i32| {
				let (value_a, value_b) = (a.0, b.0);
				if (value_a as u32)
					.wrapping_add(value_b as u32)
					.wrapping_add(taken as u32) as i32
					>= most
				{
					return;
				}
				let better = if value_a > value_b { value_a } else { value_b };
				if !demanding
					&& (better as u32)
						.wrapping_add(value as u32)
						.wrapping_add(taken as u32) as i32
						> most
				{
					return;
				}
				if value > value_a && !(value > value_b && value_a >= value_b) {
					*a = (value, item);
				} else if value > value_b {
					*b = (value, item);
				}
			};
		let (mut good_a, mut good_b) = ((0, -1), (0, -1));
		if over_turns {
			for i in 0..gs.scenario.resource_count {
				if !scenario::resource(gs, i).is_tradable() {
					continue;
				}
				if !can_export_good(gs, p, other, i) {
					continue;
				}
				let value = if strategic(gs, i) {
					Player::strategic_value(gs, p, i, true, false)
				} else {
					Player::luxury_value(gs, p, i, true, false)
				};
				consider(value, i, &mut good_a, &mut good_b, 0);
			}
		}
		let mut sum = (good_a.0 as u32).wrapping_add(good_b.0 as u32) as i32;
		let mut contact = -1;
		if once && Player::can_trade_communications(gs, p, other) && sum < most {
			let mut best = 0;
			for k in 1..Player::count as i32 {
				if !in_game(gs, k) || k == pid || k == other || !knows(gs, other, k) {
					continue;
				}
				if has_contact(gs, p, k) {
					continue;
				}
				let value = Player::communications_value(gs, p, k);
				if value <= best {
					continue;
				}
				if !demanding && (value as u32).wrapping_add(sum as u32) as i32 > most {
					continue;
				}
				best = value;
				contact = k;
			}
			if contact != -1 {
				sum = (sum as u32).wrapping_add(best as u32) as i32;
			}
		}
		let (mut tech_a, mut tech_b) = ((0, -1), (0, -1));
		if once {
			for t in 0..gs.scenario.tech_count {
				if !Player::has_tech(gs, other, t) || !researchable(gs, p, t) {
					continue;
				}
				let value = Player::tech_value(gs, p, t, false, false);
				if Player::would_trade_tech(gs, p, t, other) == 0 {
					continue;
				}
				consider(value, t, &mut tech_a, &mut tech_b, sum);
			}
		}
		sum = (sum as u32)
			.wrapping_add(tech_a.0 as u32)
			.wrapping_add(tech_b.0 as u32) as i32;
		let mut map = -1;
		if once && Player::can_trade_maps(gs, p, other) && sum < most {
			for sub_kind in [0, 1] {
				let value = Player::map_value(gs, p, other, sub_kind as u8 != 0);
				if value <= 0
					|| (!demanding && (value as u32).wrapping_add(sum as u32) as i32 > most)
				{
					continue;
				}
				sum = (sum as u32).wrapping_add(value as u32) as i32;
				map = sub_kind;
				break;
			}
		}
		let mut lump = 0;
		if once && !all_gold && !has_lump {
			Player::ai_add_gold(
				gs, p, other, &mut lump, &mut sum, &mut limit, demanding, false,
			);
		}
		let mut a_turn = 0;
		if over_turns && !all_gold && !has_a_turn {
			Player::ai_add_gold(
				gs,
				p,
				other,
				&mut a_turn,
				&mut sum,
				&mut limit,
				demanding,
				true,
			);
		}
		if if demanding { sum < most } else { sum > most } {
			return false;
		}
		for good in [good_a.1, good_b.1] {
			if good != -1 {
				append(
					first,
					if strategic(gs, good) {
						item_strategic
					} else {
						item_luxury
					},
					good,
					0,
				);
			}
		}
		if contact != -1 {
			append(first, item_communications, contact, 0);
		}
		for tech in [tech_a.1, tech_b.1] {
			if tech != -1 {
				append(first, item_tech, tech, 0);
			}
		}
		if map != -1 {
			append(first, item_map, map, 0);
		}
		let turns = a_turn / deal_turns
			+ if a_turn % deal_turns > 0 && demanding {
				1
			} else {
				0
			};
		if turns > 0 {
			append(first, item_gold, gold_a_turn, turns);
		}
		if lump > 0 {
			append(first, item_gold, gold_lump, lump);
		}
		true
	}

	/// Whether q's units crowd it (0x00440cc0): on the land tiles of its
	/// territory that q's units hold, at least a unit to three of its cities.
	pub fn crowded_by(gs: &mut GameState, player: i32, q: i32) -> bool {
		let p = player;
		let pid = id_of(gs, p);
		let mut units: i32 = 0;
		for i in 0..i32::from(gs.scenario.map.tile_count) {
			let map = &gs.scenario.map;
			let half = map.width >> 1;
			if half == 0 {
				divide_error("Player::crowded_by");
			}
			let y = i / half;
			let x = (i % half) * 2 + (y & 1);
			let index = ((map.width >> 1) as u32)
				.wrapping_mul(y as u32)
				.wrapping_add((x as u32 & 0xFFFF) >> 1)
				& 0xFFFF;
			let tile = map.tile(gs, index as i32);
			if gs.tiles[tile].is_water() != 0 {
				continue;
			}
			if u32::from(gs.tiles[tile].get_territory()) & 0xFF != pid as u32 {
				continue;
			}
			if combat_occupier_at(gs, x & 0xFFFF, y & 0xFFFF, pid, true) != q {
				continue;
			}
			units = (units as u32).wrapping_add(count_units_at(
				gs,
				x & 0xFFFF,
				y & 0xFFFF,
				4,
				pid,
				0,
				-1,
			) as u32) as i32;
		}
		units >= ((crate::state::player(gs, p as u32).city_count as u32).wrapping_add(2) as i32) / 3
	}

	/// A value it asks for (the AI's markup): outside a network game, with
	/// `haggle`, a random share of up to twice the difficulty in percent
	/// more; with `by_attitude`, more by its hostility toward other and its
	/// civilization's aggression, over half the map's height and width. The
	/// original computes the share from a word of the game's random draw.
	pub fn ai_adjust_value(
		gs: &mut GameState,
		player: i32,
		other: i32,
		value: i32,
		haggle: bool,
		by_attitude: bool,
	) -> i32 {
		let p = player;
		let mut v = value;
		if haggle && !is_multiplayer(gs) {
			let limit = (gs.game.difficulty as u32).wrapping_mul(2);
			let share = gs.game.random.draw(limit) & 0xFFFF;
			v = ((share + 100) as u32).wrapping_mul(value as u32) as i32 / 100;
		}
		if !by_attitude {
			return v;
		}
		let hostility = Player::attitude_toward(gs, p, other, 0);
		let race = crate::state::player(gs, p as u32).race;
		let effective = scenario::civilization(gs, race).effective_aggression(gs);
		let aggression = ((effective + 2) as u32).wrapping_mul(gs.game.difficulty as u32) as i32;
		let map = &gs.scenario.map;
		let half = (map.height as u32).wrapping_add(map.width as u32) as i32 / 2;
		let mut scaled = (aggression as u32).wrapping_mul(hostility as u32) as i32;
		if hostility > 0 {
			scaled = (scaled as u32).wrapping_mul(2) as i32;
		}
		if half == 0 || (scaled == i32::MIN && half == -1) {
			divide_error("Player::ai_adjust_value");
		}
		let markup = ((scaled / half) as u32)
			.wrapping_add(aggression as u32)
			.wrapping_add(100) as i32;
		(markup as u32).wrapping_mul(v as u32) as i32 / 100
	}

	/// The gold other can add to `have` toward `need`, into `gold`: from its
	/// treasury, or as payments a turn (`a_turn`) from its income (twenty
	/// turns of it for a person's, else of what it makes beyond a gold a city
	/// and one more). Where `round`, the sum's tens rounded up (a turn's
	/// payments by a tenth less, as they count); else above 20 rounded down,
	/// after asking whether the game is a network game.
	pub fn ai_add_gold(
		gs: &mut GameState,
		player: i32,
		other: i32,
		gold: &mut i32,
		have: &mut i32,
		need: &mut i32,
		round: bool,
		a_turn: bool,
	) {
		let q = other;
		let available = if !a_turn {
			crate::state::player(gs, q as u32).treasury()
		} else if human(gs, q) {
			(Player::compute_income(gs, q) as u32).wrapping_mul(20) as i32
		} else {
			let cities = crate::state::player(gs, q as u32).city_count;
			let spare = (Player::compute_income(gs, q) as u32)
				.wrapping_sub(cities as u32)
				.wrapping_sub(1) as i32;
			if spare < 0 {
				0
			} else {
				let city_count = crate::state::player(gs, q as u32).city_count;
				(Player::compute_income(gs, q) as u32)
					.wrapping_sub(city_count as u32)
					.wrapping_sub(1)
					.wrapping_mul(20) as i32
			}
		};
		if available <= 0 {
			return;
		}
		let wanted = *need;
		if *have >= wanted {
			return;
		}
		let short_by = (wanted as u32).wrapping_sub(*have as u32) as i32;
		let mut asked = short_by;
		if round && a_turn {
			let mut nine = (asked as u32).wrapping_mul(9) as i32;
			while nine / 10 < short_by {
				asked += 1;
				nine = (nine as u32).wrapping_add(9) as i32;
			}
		}
		*gold = if available > asked { asked } else { available };
		if round {
			let g = *gold;
			if g > 0x19 {
				let mut up = 10 - g % 10;
				if up < 10 {
					if (g as u32).wrapping_add(up as u32) as i32 > available {
						up = (available as u32).wrapping_sub(g as u32) as i32;
					}
					*gold = (g as u32).wrapping_add(up as u32) as i32;
				}
			}
			if a_turn {
				*have = (*have as u32)
					.wrapping_add(((*gold as u32).wrapping_mul(9) as i32 / 10) as u32)
					as i32;
				return;
			}
		} else {
			is_multiplayer(gs);
			let g = *gold;
			if g > 0x14 && g % 10 > 0 {
				*gold = (g as u32).wrapping_sub((g % 10) as u32) as i32;
			}
		}
		*have = (*have as u32).wrapping_add(*gold as u32) as i32;
	}

	/// Its offer of peace to q, at war with it, into the deal's lists (`ask`,
	/// what it asks of q, and `give`): peace both ways, and where it asks
	/// less than q would give (or with `insist`, as much at least), q's
	/// captives in its capital where they share a landmass, a tech and gold,
	/// at once and a turn, that make up the difference. Whether it offers
	/// one.
	pub fn ai_offer_peace(
		gs: &mut GameState,
		player: i32,
		ask: &mut TripleList,
		give: &mut TripleList,
		q: i32,
		insist: bool,
	) -> bool {
		let p = player;
		let mut walk_storage: i32 = 0;
		if crate::state::player(gs, p as u32).at_war[q as usize] == 0 {
			return false;
		}
		let pid = id_of(gs, p);
		let mut ours = Player::peace_value(gs, p, q);
		let mut theirs = Player::peace_value(gs, q, pid);
		let capital = gs
			.city_list
			.object(crate::state::player(gs, q as u32).capital);
		let mut captives = false;
		let walk_captives = |gs: &mut GameState,
		                     walk_storage: &mut i32,
		                     each: &mut dyn FnMut(&mut GameState, i32)| {
			let Some(capital) = capital else {
				return;
			};
			let (x, y) = (
				i32::from(gs.cities[capital].x),
				i32::from(gs.cities[capital].y),
			);
			if !gs.scenario.map.in_bounds(x, y) {
				return;
			}
			let mut walk = Stack { next: walk_storage };
			let tile = gs.scenario.map.tile_at(gs, x, y);
			let mut slot = walk.first(gs, tile);
			while slot != -1 {
				if let Some(u) = find_unit(gs, slot)
					&& gs.units[u].r#type == gs.scenario.rules.captured_unit
				{
					let id = gs.units[u].id;
					each(gs, id);
				}
				slot = walk.after(gs);
			}
		};
		if capital.is_some() && Player::shares_landmass(gs, p, q) {
			let mut sum: i32 = 0;
			walk_captives(gs, &mut walk_storage, &mut |gs, id| {
				sum = (sum as u32).wrapping_add(Player::unit_value(gs, p, id) as u32) as i32;
				sum = (sum as u32).wrapping_add(Player::unit_value(gs, q, id) as u32) as i32;
			});
			if sum > 0 && (insist || (sum as u32).wrapping_add(ours as u32) as i32 <= theirs) {
				captives = true;
				ours = (ours as u32).wrapping_add(sum as u32) as i32;
			}
		}
		let mut tech = -1;
		let mut lump = 0;
		let mut a_turn = 0;
		Player::tech_to_make_up(gs, p, q, &mut tech, &mut ours, &mut theirs, insist);
		Player::ai_add_gold(gs, p, q, &mut lump, &mut ours, &mut theirs, insist, false);
		Player::ai_add_gold(gs, p, q, &mut a_turn, &mut ours, &mut theirs, insist, true);
		let (asked, offered) = (ours, theirs);
		if if insist {
			asked < offered
		} else {
			asked > offered
		} {
			return false;
		}
		clear(ask);
		clear(give);
		append(give, item_peace, 0, 0);
		append(ask, item_peace, 0, 0);
		if captives && capital.is_some() {
			walk_captives(gs, &mut walk_storage, &mut |_, id| {
				append(ask, item_unit, id, 0)
			});
		}
		if tech != -1 {
			append(ask, item_tech, tech, 0);
		}
		if lump > 0 {
			append(ask, item_gold, gold_lump, lump);
		}
		let per_turn = a_turn;
		let turns = per_turn / deal_turns
			+ if per_turn % deal_turns > 0 && insist {
				1
			} else {
				0
			};
		if turns > 0 {
			append(ask, item_gold, gold_a_turn, turns);
		}
		true
	}
}

#[cfg(test)]
mod tests;
