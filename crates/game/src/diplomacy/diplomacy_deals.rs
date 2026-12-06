//! Diplomatic deals, TripleList management, resource trades, and hotseat
//! offers.
//!
//! A deal's list is a header (its count of items, the turn it ends) and its
//! items. The lists the game writes always have a header's count of items
//! after it; where an edited save's run short, the walks below take a
//! missing item as matching nothing and stop ending items at the list's
//! end, where the original reads through null.

use civ3_base::string;
use civ3_base::x86::{bit, checked_div, checked_rem};
use civ3_engine::graphics::snippets::text_param_string;

use crate::diplomacy::diplomacy::item_lasts;
use crate::interface::{NoticeAction, Popup, PopupKind};
use crate::list_classes::{NodeStore, triple_list_vtable, triple_node_vtable};
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_economy::split_treasury;
use crate::player::{Player, TripleList, TripleNode, TripleNodeRef, triple_list};
use crate::state::game::player_in_game;
use crate::state::{Cx, GameState, find_city, find_unit, scenario};
use crate::unit::Unit;

string!(str_lostgood = b"LOSTGOOD");
string!(str_militaryalliance = b"MILITARYALLIANCE");
string!(str_militaryallianceagainstus = b"MILITARYALLIANCEAGAINSTUS");
string!(str_mutualprotectionpact = b"MUTUALPROTECTIONPACT");
string!(str_tradeembargo = b"TRADEEMBARGO");
string!(str_tradeembargoends = b"TRADEEMBARGOENDS");

const none: u32 = 0xFFFF_FFFF;
// The kinds of a deal's items.
const item_treaty: i32 = 0;
const item_alliance: i32 = 1;
const item_embargo: i32 = 2;
const item_map: i32 = 3;
const item_communications: i32 = 4;
const item_resource: i32 = 5;
const item_luxury: i32 = 6;
const item_gold: i32 = 7;
const item_tech: i32 = 8;
const item_city: i32 = 9;
const item_unit: i32 = 10;
// A treaty's sub-kinds, and gold's.
const peace: i32 = 0;
const pact: i32 = 1;
const passage: i32 = 2;
const gold_a_turn: i32 = 0;
const gold_lump: i32 = 1;
// The treaties' bits: a mutual protection pact, a right of passage, and the
// bit tested with the pact that no code sets.
const treaty_pact: u32 = 1;
const treaty_passage: u32 = 2;
const treaty_4: u32 = 4;
// Contact bits cleared by a right of passage (intruder flags).
const contact_intruders: u32 = 0x1c;
const deal_turns: i32 = 20;
const header_kind: i32 = -1;
const mp_passage: i32 = 0x1c;
const alliance_war: i32 = 0x22;
// Resource trade table layout: 3 bytes per player, 32 players per GOOD
// record.
const trade_by_player: u32 = 3;
const max_players: u32 = 32;

fn at(i: i32) -> usize {
	i as usize
}

fn screen_sees(cx: &Cx<'_>, q: i32) -> bool {
	let s = &cx.gs.players[at(cx.ui.screen_player())];
	(s.embassy[at(q)] != 0 && s.at_war[at(q)] == 0) || s.spy[at(q)] != 0
}

/// A player's resource trades. A player in the game has them wherever the
/// scenario has resources (Player::allocate_arrays), which is when a
/// resource's trades are read.
fn trades_of(gs: &GameState, q: i32) -> &[u8] {
	gs.players[at(q)]
		.unknown_1614
		.as_deref()
		.expect("a player's trades of the resources")
}

fn trades_of_mut(gs: &mut GameState, q: i32) -> &mut [u8] {
	gs.players[at(q)]
		.unknown_1614
		.as_deref_mut()
		.expect("a player's trades of the resources")
}

fn spare_of(gs: &GameState, q: i32) -> &[u8] {
	gs.players[at(q)]
		.spare_resources
		.as_deref()
		.expect("a player's spare resources")
}

fn spare_of_mut(gs: &mut GameState, q: i32) -> &mut [u8] {
	gs.players[at(q)]
		.spare_resources
		.as_deref_mut()
		.expect("a player's spare resources")
}

fn trade_at(good: i32, q: i32) -> u32 {
	(good as u32)
		.wrapping_mul(max_players)
		.wrapping_add(q as u32)
		.wrapping_mul(trade_by_player)
}

fn byte(trades: &[u8], at_byte: u32) -> u8 {
	trades[at_byte as i32 as usize]
}

fn take_back_acceptance(cx: &mut Cx<'_>, other: i32) {
	let screen = cx.ui.screen_player();
	cx.gs.players[at(screen)].hotseat_accepted[at(other)] = 0;
	cx.gs.players[at(other)].hotseat_accepted[at(screen)] = 0;
}

/// Its bytes of a resource's trade with q: [0] a trade with q (with itself,
/// its own use), [1] that it is the one that receives it.
fn receives(p: &Player, good: i32, q: i32) -> bool {
	let trades = p
		.unknown_1614
		.as_deref()
		.expect("a player's trades of the resources");
	let at_byte = trade_at(good, q);
	byte(trades, at_byte) != 0 && byte(trades, at_byte.wrapping_add(1)) != 0
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

fn formal_name(cx: &mut Cx<'_>, p: i32) -> Vec<u8> {
	Player::civ_formal_name(cx, p)
}

/// The popup's text of `key`, in a network game with its flag, and its
/// show.
fn show_popup(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]) {
	let flag = if is_multiplayer(cx.gs) {
		Popup::not_now
	} else {
		0
	};
	popup.text(cx, key, -1, None, flag);
	popup.show(cx);
}

/// The node after n in its list, none after none.
fn next_of(list: &TripleList, n: Option<TripleNodeRef>) -> Option<TripleNodeRef> {
	n.and_then(|n| list.nodes[n].next)
}

fn deals(gs: &GameState, owner: i32, other: i32) -> &TripleList {
	&gs.players[at(owner)].lists[at(other)]
}

fn deals_mut(gs: &mut GameState, owner: i32, other: i32) -> &mut TripleList {
	&mut gs.players[at(owner)].lists[at(other)]
}

/// A node's items, where it is still in its list.
fn items_of(list: &TripleList, n: TripleNodeRef) -> Option<[i32; 3]> {
	list.nodes.get(n).map(|node| node.item)
}

impl TripleNode {
	/// A node of the item, linked to none.
	pub fn new_item(a: i32, b: i32, item: i32) -> Self {
		TripleNode {
			vtable: triple_node_vtable,
			item: [a, b, item],
			next: None,
			prev: None,
		}
	}
}

impl TripleList {
	/// Empty (0x0051c800).
	pub fn new() -> Self {
		TripleList {
			vtable: triple_list_vtable,
			count: 0,
			head: None,
			tail: None,
			nodes: NodeStore::default(),
		}
	}

	/// Its destructor (0x00441c60): it emptied.
	pub fn destruct(&mut self) {
		self.clear();
	}

	/// Its nodes deleted through their vtables, and it emptied.
	pub fn clear(&mut self) {
		let mut n = self.head;
		while let Some(node) = n {
			let next = self.nodes[node].next;
			TripleNode::delete_with(&mut self.nodes, node, 1);
			n = next;
		}
		self.head = None;
		self.tail = None;
		self.count = 0;
	}

	/// A node of the item at its end.
	pub fn append(&mut self, a: i32, b: i32, item: i32) {
		let n = self.nodes.insert(TripleNode::new_item(a, b, item));
		if let Some(tail) = self.tail {
			self.nodes[tail].next = Some(n);
			self.nodes[n].prev = self.tail;
			self.tail = Some(n);
		} else {
			self.head = Some(n);
			self.tail = Some(n);
		}
		self.count += 1;
	}

	/// A node of the item at its start.
	pub fn prepend(&mut self, a: i32, b: i32, item: i32) {
		let n = self.nodes.insert(TripleNode::new_item(a, b, item));
		if let Some(head) = self.head {
			self.nodes[head].prev = Some(n);
			self.nodes[n].next = self.head;
			self.head = Some(n);
		} else {
			self.tail = Some(n);
			self.head = Some(n);
		}
		self.count += 1;
	}

	pub fn get_count(&self) -> i32 {
		self.count
	}

	/// A node taken out and deleted: the node after it.
	pub fn remove(&mut self, n: TripleNodeRef) -> Option<TripleNodeRef> {
		let (prev, next) = (self.nodes[n].prev, self.nodes[n].next);
		match (prev, next) {
			(Some(prev), Some(next)) => {
				self.nodes[prev].next = Some(next);
				self.nodes[next].prev = Some(prev);
			}
			(Some(prev), None) => {
				self.nodes[prev].next = None;
				self.tail = Some(prev);
			}
			(None, Some(next)) => {
				self.nodes[next].prev = None;
				self.head = Some(next);
			}
			(None, None) => {
				self.head = None;
				self.tail = None;
			}
		}
		TripleNode::delete_with(&mut self.nodes, n, 1);
		self.count -= 1;
		next
	}
}

/// Whether it may export the resource to `other`, as can_export reads it.
fn may_export(
	gs: &GameState,
	player: i32,
	other: i32,
	good: i32,
	spare_only: bool,
	route_war: i32,
	routed: bool,
) -> bool {
	if good == -1 {
		return false;
	}
	let t = scenario::resource(gs, good).required_tech;
	if t != -1 {
		if t == gs.scenario.tech_count {
			return false;
		}
		let techs = gs
			.game
			.per_tech_1
			.as_deref()
			.expect("the game's techs, allocated with it");
		if techs[t as u32 as usize] as u32 & bit(gs.players[at(other)].id) == 0 {
			return false;
		}
	}
	if player_in_game(gs, gs.players[at(other)].id) {
		for q in 1..Player::count as i32 {
			if !player_in_game(gs, gs.players[at(q)].id) {
				continue;
			}
			let trades = trades_of(gs, other);
			let at_byte = trade_at(good, q);
			if byte(trades, at_byte) != 0 && byte(trades, at_byte.wrapping_add(1)) != 0 {
				return false;
			}
		}
	}
	if routed && !route_to(gs, player, other, route_war as u8 != 0) {
		return false;
	}
	let own = trades_of(gs, player);
	if byte(own, trade_at(good, other)) != 0 {
		return false;
	}
	if spare_of(gs, player)[good as u32 as usize] != 0 {
		return true;
	}
	if spare_only {
		return false;
	}
	byte(own, trade_at(good, gs.players[at(player)].id)) != 0
}

/// Whether a trade route joins its capital to other's, as trade_route_to
/// reads it.
fn route_to(gs: &GameState, player: i32, other: i32, route_war: bool) -> bool {
	let p = &gs.players[at(player)];
	let them = &gs.players[at(other)];
	if !player_in_game(gs, them.id) || !player_in_game(gs, p.id) {
		return false;
	}
	if other == 0 || p.id == 0 {
		return false;
	}
	let mine = p.capital;
	let theirs = them.capital;
	if mine == -1 || theirs == -1 {
		return false;
	}
	if p.contact[at(other)] & Player::has_contact == 0 {
		return false;
	}
	if route_war && p.at_war[at(other)] != 0 {
		return false;
	}
	if p.embargoes[at(other)] != 0 || them.embargoes[at(p.id)] != 0 {
		return false;
	}
	let a = find_city(gs, mine);
	let b = find_city(gs, theirs);
	gs.trade_net.connected(gs, a, b, -1)
}

impl Player {
	/// The deals: whether a deal with `other` that still runs holds an item of
	/// the kind and sub-kind; the tiles it explored revealed to `to`, or of
	/// those only its territory's; whether it may export the resource to
	/// `other` (none but a spare copy with `spare_only`; with `routed` along a
	/// trade route, `route_war` passed on), its export recorded and its end; an
	/// item of a deal from `other` applied, and one with other ended; a deal
	/// recorded with its lasting items, of which `b` is what it gives to other
	/// and is applied; and the deal with other that holds an item of the kind
	/// and sub-kind broken (`count_broken`: counted in other's relations where
	/// it still ran).
	///
	/// Whether a deal with `other` that still runs (its end after the game's
	/// turn) holds an item of the kind and sub-kind.
	pub fn deal_holds(gs: &mut GameState, player: i32, other: i32, kind: i32, sub: i32) -> bool {
		let turn = gs.game.turn;
		let list = deals(gs, player, other);
		let mut n = list.head;
		while let Some(header) = n {
			let [_, items, ends] = list.nodes[header].item;
			if ends > turn {
				n = next_of(list, n);
				for _ in 0..items {
					let Some(node) = n else {
						break;
					};
					let item = list.nodes[node].item;
					if item[0] == kind && item[1] == sub {
						return true;
					}
					n = next_of(list, n);
				}
			} else {
				n = next_of(list, n);
				for _ in 0..items {
					if n.is_none() {
						break;
					}
					n = next_of(list, n);
				}
			}
		}
		false
	}

	/// Reveals to the player `to` the tiles it has explored, or of those only
	/// its territory's.
	pub fn reveal_map(cx: &mut Cx<'_>, player: i32, to: i32, territory: bool) {
		let id = cx.gs.players[at(player)].id;
		let mut i = 0;
		while i < i32::from(cx.gs.scenario.map.tile_count) {
			let m = &cx.gs.scenario.map;
			let half = m.width >> 1;
			let t = i & 0xFFFF;
			let y = checked_div(t, half, "Player::reveal_map");
			let x = (y & 1) + checked_rem(t, half, "Player::reveal_map") * 2;
			let index = (((m.width >> 1) as u32)
				.wrapping_mul(y as u32)
				.wrapping_add((x as u32 & 0xFFFF) >> 1)
				& 0xFFFF) as i32;
			let tile = &cx.gs.tiles[m.tile(cx.gs, index)];
			i += 1;
			if territory && i32::from(tile.get_territory()) != id {
				continue;
			}
			if tile.explored & bit(id) == 0 {
				continue;
			}
			Player::reveal_tile(
				cx,
				to,
				(x as u32 & 0xFFFF) as i32,
				(y as u32 & 0xFFFF) as i32,
			);
		}
		cx.ui.redraw_sight();
	}

	/// Whether it may export the resource to `other`: none for -1; other must
	/// know its tech, and get it from no one yet; with `routed`, a trade route
	/// between their capitals (`route_war` passed on); it doesn't trade it
	/// with other yet; then yes with a spare copy, else (unless `spare_only`)
	/// with one of its own in use.
	pub fn can_export(
		gs: &GameState,
		player: i32,
		other: i32,
		good: i32,
		spare_only: bool,
		route_war: i32,
		routed: bool,
	) -> bool {
		may_export(gs, player, other, good, spare_only, route_war, routed)
	}

	/// The resource exported to `to`, where it may be: a spare copy, else its
	/// own use of it given up.
	pub fn record_export(gs: &mut GameState, player: i32, to: i32, good: i32) -> bool {
		let id = gs.players[at(player)].id;
		if good == -1 {
			return false;
		}
		if !Player::can_export(gs, player, to, good, false, 1, true) {
			return false;
		}
		let spare = &mut spare_of_mut(gs, player)[good as u32 as usize];
		if *spare != 0 {
			*spare -= 1;
		} else {
			trades_of_mut(gs, id)[trade_at(good, id) as i32 as usize] = 0;
		}
		trades_of_mut(gs, id)[trade_at(good, to) as i32 as usize] = 1;
		trades_of_mut(gs, to)[trade_at(good, id) as i32 as usize] = 1;
		trades_of_mut(gs, id)[trade_at(good, to).wrapping_add(1) as i32 as usize] = 0;
		trades_of_mut(gs, to)[trade_at(good, id).wrapping_add(1) as i32 as usize] = 1;
		true
	}

	/// Its export of the resource to `other` ended ("LOSTGOOD" to other on
	/// the screen): its copy back in its own use, or a spare one if it uses
	/// one.
	pub fn erase_export(cx: &mut Cx<'_>, player: i32, other: i32, good: i32) -> bool {
		let id = cx.gs.players[at(player)].id;
		if good == -1 {
			return false;
		}
		if byte(trades_of(cx.gs, player), trade_at(good, other)) == 0 {
			return false;
		}
		let mut popup = Popup::new(cx, PopupKind::shared);
		if other == cx.ui.screen_player() && !cx.ui.in_diplomacy() {
			let name = scenario::resource(cx.gs, good).name;
			text_param(cx, 0, name.view());
			show_popup(cx, &mut popup, str_lostgood.get());
		}
		trades_of_mut(cx.gs, id)[trade_at(good, other) as i32 as usize] = 0;
		trades_of_mut(cx.gs, other)[trade_at(good, id) as i32 as usize] = 0;
		let own = trade_at(good, id);
		if byte(trades_of(cx.gs, id), own) == 0 {
			trades_of_mut(cx.gs, id)[own as i32 as usize] = 1;
			trades_of_mut(cx.gs, id)[own.wrapping_add(1) as i32 as usize] = 1;
		} else {
			let spare = &mut spare_of_mut(cx.gs, player)[good as u32 as usize];
			*spare = spare.wrapping_add(1);
		}
		popup.release(cx);
		true
	}

	/// An item of a deal that it gets from `other`, applied: a treaty, an
	/// alliance or embargo with other against a third player (with the wars
	/// that the alliance brings), other's map revealed, contact with a third
	/// player, a resource exported to it, gold a turn or a lump, a tech, a
	/// city of either's, or other's unit spawned at its capital and despawned
	/// there. The screen's player hears of the pacts and alliances of those
	/// it sees, and of embargoes against it.
	pub fn apply_deal_item(
		cx: &mut Cx<'_>,
		player: i32,
		other: i32,
		kind: i32,
		sub: i32,
		amount: i32,
	) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		apply_item(cx, &mut popup, player, other, kind, sub, amount);
		popup.release(cx);
	}

	/// An item of a deal with `other` ended: peace ends in war where both are
	/// in the game; a treaty's, alliance's or embargo's bit cleared
	/// ("TRADEEMBARGOENDS" to the screen's player against whom it was, where
	/// other's still is and it is not at war with both); the resource's
	/// export ended; gold a turn no longer paid.
	pub fn end_deal_item(
		cx: &mut Cx<'_>,
		player: i32,
		other: i32,
		kind: i32,
		sub: i32,
		amount: i32,
	) {
		let mut popup = Popup::new(cx, PopupKind::shared);
		end_item(cx, &mut popup, player, other, kind, sub, amount);
		popup.release(cx);
	}

	/// A deal with `other`: its lasting items (diplomacy::item_lasts) of `b`,
	/// what it gives, recorded in its list of deals with other after a header
	/// of the deal's count of items and end, made where `a` (what it gets) or
	/// b holds one; and each item of b applied to other. The deal's lists
	/// are only read; a deal of the same items both ways (a treaty) passes
	/// one list as both.
	pub fn apply_trade(cx: &mut Cx<'_>, player: i32, other: i32, a: &TripleList, b: &TripleList) {
		let id = cx.gs.players[at(player)].id;
		let mut header: Option<TripleNodeRef> = None;
		let record_header = |gs: &mut GameState| {
			let turn = gs.game.turn;
			let deals = deals_mut(gs, player, other);
			deals.append(header_kind, 0, turn + deal_turns);
			deals.tail
		};
		let mut n = a.head;
		while let Some(node) = n {
			let item = a.nodes[node].item;
			if item_lasts(item[0], item[1], 0) {
				header = record_header(cx.gs);
				break;
			}
			n = a.nodes[node].next;
		}
		let mut recorded = 0;
		let mut n = b.head;
		while let Some(node) = n {
			let [kind, sub, amount] = b.nodes[node].item;
			if item_lasts(kind, sub, 0) {
				if header.is_none() {
					header = record_header(cx.gs);
				}
				deals_mut(cx.gs, player, other).append(kind, sub, amount);
				recorded += 1;
			}
			Player::apply_deal_item(cx, other, id, kind, sub, amount);
			n = b.nodes[node].next;
		}
		if recorded > 0 {
			// No item of the deal ends the two's deals: a peace follows the
			// war that ended them, and the AI's expiry ends no deal of a
			// later turn than this one.
			let header = header.expect("the header of a deal with lasting items");
			deals_mut(cx.gs, player, other).nodes[header].item[1] = recorded;
		}
	}

	/// Breaks the first deal with `other` that holds an item of the kind and
	/// sub-kind, of those whose headers it and other both have in turn: war
	/// where the deal holds the peace; else, with `count_broken`, a broken
	/// deal that still ran counted in other's relations[id][1], both headers
	/// removed, other's items ended for it and its own for other, and
	/// removed.
	pub fn cancel_pact(
		cx: &mut Cx<'_>,
		player: i32,
		other: i32,
		kind: i32,
		sub: i32,
		count_broken: bool,
	) {
		let id = cx.gs.players[at(player)].id;
		let mut t = deals(cx.gs, other, id).head;
		let mut m = deals(cx.gs, player, other).head;
		let Some(mut t_node) = t else {
			return;
		};
		while let Some(m_node) = m {
			let mine = deals(cx.gs, player, other);
			let theirs = deals(cx.gs, other, id);
			let mine_items = mine.nodes[m_node].item[1];
			let their_items = theirs.nodes[t_node].item[1];
			let mut found = false;
			let mut has_peace = false;
			let mut n = m;
			for _ in 0..mine_items {
				n = next_of(mine, n);
				let Some(node) = n else {
					break;
				};
				let item = mine.nodes[node].item;
				if item[0] == kind && item[1] == sub {
					found = true;
				}
				if item[0] == item_treaty && item[1] == peace {
					has_peace = true;
				}
			}
			if !found {
				// Past the header and its items: none for a count whose
				// successor is not above 0.
				let mut k = their_items.wrapping_add(1);
				while k > 0 && t.is_some() {
					t = next_of(theirs, t);
					k -= 1;
				}
				let mut k = mine_items.wrapping_add(1);
				while k > 0 && m.is_some() {
					m = next_of(mine, m);
					k -= 1;
				}
			} else if has_peace {
				Player::declare_war(cx, player, other, 0);
				return;
			} else {
				if count_broken && mine_items > 0 && mine.nodes[m_node].item[2] > cx.gs.game.turn {
					cx.gs.players[at(other)].relations[at(id)][Player::deals_broken as usize] += 1;
				}
				t = deals_mut(cx.gs, other, id).remove(t_node);
				m = deals_mut(cx.gs, player, other).remove(m_node);
				// The other's peace, which only an edited save's deal holds
				// without this one's, starts a war whose cancel_deals ends
				// the deals between the two: the walk ends with them, where
				// the original reads and frees the nodes it freed.
				for _ in 0..their_items {
					let Some(node) = t else {
						break;
					};
					let Some([a, b, c]) = items_of(deals(cx.gs, other, id), node) else {
						return;
					};
					Player::end_deal_item(cx, player, other, a, b, c);
					let theirs = deals_mut(cx.gs, other, id);
					if theirs.nodes.get(node).is_none() {
						return;
					}
					t = theirs.remove(node);
				}
				let mut k = mine_items;
				loop {
					let Some(node) = m else {
						break;
					};
					let Some([a, b, c]) = items_of(deals(cx.gs, player, other), node) else {
						return;
					};
					Player::end_deal_item(cx, other, id, a, b, c);
					let mine = deals_mut(cx.gs, player, other);
					if mine.nodes.get(node).is_none() {
						return;
					}
					m = mine.remove(node);
					k -= 1;
					if k == 0 {
						break;
					}
				}
			}
			match t {
				Some(node) => t_node = node,
				None => return,
			}
		}
	}

	/// Its resource trades (the same file): whether it gets the resource for
	/// its own use; whether it gets it from a player in the game; how many
	/// players but itself it gets it from, and how many it trades it with
	/// without getting it; whether a trade route joins its capital to
	/// other's (not at war with it where `route_war` says so); and whether
	/// other may export the resource to it (as can_export).
	pub fn uses_received_resource(&mut self, good: i32) -> bool {
		let id = self.id;
		receives(self, good, id)
	}

	/// Whether it gets the resource from a player in the game, while it is
	/// in the game itself.
	pub fn imports_resource(gs: &mut GameState, player: i32, good: i32) -> bool {
		let p = &gs.players[at(player)];
		if good == -1 || !player_in_game(gs, p.id) {
			return false;
		}
		for q in 1..Player::count as i32 {
			if player_in_game(gs, gs.players[at(q)].id) && receives(p, good, q) {
				return true;
			}
		}
		false
	}

	/// The players in the game but itself that it gets the resource from,
	/// and those it trades it with and doesn't get it from (itself among
	/// them, for its own use of it).
	pub fn count_resource_spare(gs: &GameState, player: i32, good: i32) -> i32 {
		let p = &gs.players[at(player)];
		if good == -1 || !player_in_game(gs, p.id) {
			return 0;
		}
		let mut count = 0;
		for q in 1..Player::count as i32 {
			if q != p.id && player_in_game(gs, gs.players[at(q)].id) && receives(p, good, q) {
				count += 1;
			}
		}
		count
	}

	pub fn count_resource_offers(gs: &GameState, player: i32, good: i32) -> i32 {
		let p = &gs.players[at(player)];
		if good == -1 || !player_in_game(gs, p.id) {
			return 0;
		}
		let mut count = 0;
		for q in 1..Player::count as i32 {
			if !player_in_game(gs, gs.players[at(q)].id) {
				continue;
			}
			let trades = trades_of(gs, player);
			let at_byte = trade_at(good, q);
			if byte(trades, at_byte) != 0 && byte(trades, at_byte.wrapping_add(1)) == 0 {
				count += 1;
			}
		}
		count
	}

	/// Whether a trade route joins its capital to other's: both in the game
	/// and civilizations, each with a capital, in contact, not at war where
	/// `route_war` says so, with no embargo either way, and the trade network
	/// connecting the two capitals for either city's owner.
	pub fn trade_route_to(gs: &mut GameState, player: i32, other: i32, route_war: bool) -> bool {
		route_to(gs, player, other, route_war)
	}

	/// Whether other may export the resource to it.
	pub fn can_import_from(
		gs: &GameState,
		player: i32,
		other: i32,
		good: i32,
		spare_only: bool,
		route_war: i32,
		routed: bool,
	) -> bool {
		let id = gs.players[at(player)].id;
		Player::can_export(gs, other, id, good, spare_only, route_war, routed)
	}

	/// A hotseat game's deal between two people: what each offers the other,
	/// kept from one's turn to the other's, and whether each has accepted it.
	/// Its acceptance of `other`'s turned over (0x0051c940), and asked
	/// (0x0051c960).
	pub fn toggle_hotseat_accepted(&mut self, other: i32) {
		let accepted = &mut self.hotseat_accepted[at(other)];
		*accepted = u8::from(*accepted == 0);
	}

	pub fn is_hotseat_accepted(&self, other: i32) -> u8 {
		self.hotseat_accepted[at(other)]
	}

	/// Its offers to `other` (0x0051c970).
	pub fn hotseat_offers_to(&mut self, other: i32) -> &mut TripleList {
		&mut self.hotseat_offers[at(other)]
	}

	/// An offer to `other` put first (0x0056b2b0) or last (0x0056b320) of
	/// them, or the first like it taken off (0x0056b390); each takes back the
	/// acceptance of the screen's player and of `other`.
	pub fn hotseat_offer_first(
		cx: &mut Cx<'_>,
		player: i32,
		kind: i32,
		id: i32,
		amount: i32,
		other: i32,
	) {
		cx.gs.players[at(player)].hotseat_offers[at(other)].prepend(kind, id, amount);
		take_back_acceptance(cx, other);
	}

	pub fn hotseat_offer(
		cx: &mut Cx<'_>,
		player: i32,
		kind: i32,
		id: i32,
		amount: i32,
		other: i32,
	) {
		cx.gs.players[at(player)].hotseat_offers[at(other)].append(kind, id, amount);
		take_back_acceptance(cx, other);
	}

	pub fn hotseat_withdraw(
		cx: &mut Cx<'_>,
		player: i32,
		kind: i32,
		id: i32,
		amount: i32,
		other: i32,
	) {
		let offers = &mut cx.gs.players[at(player)].hotseat_offers[at(other)];
		let mut n = offers.head;
		while let Some(node) = n {
			let item = offers.nodes[node].item;
			if item[2] != amount || item[0] != kind || item[1] != id {
				n = offers.nodes[node].next;
				continue;
			}
			triple_list::unlink(offers, node);
			TripleNode::delete_with(&mut offers.nodes, node, 1);
			offers.count -= 1;
			break;
		}
		take_back_acceptance(cx, other);
	}

	/// The deals in force with `other` (Player::lists), each a head node (its
	/// count of items, the turn it ends) and its items: the first node
	/// (0x0051c9e0), the one after `node` or none after none (0x0051ca00,
	/// which reads neither the player nor `other` but the node, here kept by
	/// the list), and `node` taken off the list and deleted, what followed it
	/// or none (0x0051ca20).
	pub fn first_deal_node(&mut self, other: i32) -> Option<TripleNodeRef> {
		self.lists[at(other)].head
	}

	pub fn next_deal_node(
		&mut self,
		other: i32,
		node: Option<TripleNodeRef>,
	) -> Option<TripleNodeRef> {
		next_of(&self.lists[at(other)], node)
	}

	pub fn remove_deal_node(&mut self, other: i32, node: TripleNodeRef) -> Option<TripleNodeRef> {
		let deals = &mut self.lists[at(other)];
		let next = deals.nodes[node].next;
		triple_list::unlink(deals, node);
		TripleNode::delete_with(&mut deals.nodes, node, 1);
		deals.count -= 1;
		next
	}
}

/// The body of apply_deal_item, with its game popup.
fn apply_item(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	player: i32,
	other: i32,
	kind: i32,
	sub: i32,
	amount: i32,
) {
	let id = cx.gs.players[at(player)].id;
	match kind {
		item_treaty => {
			if sub == peace {
				Player::make_peace(cx, player, other);
			} else if sub == pact {
				cx.gs.players[at(player)].treaties[at(other)] |= treaty_pact;
				let screen = cx.ui.screen_player();
				if id == screen || other == screen {
					return;
				}
				let theirs = cx.gs.players[at(other)].treaties[at(id)];
				if theirs & treaty_4 != 0 || theirs & treaty_pact != 0 {
					return;
				}
				if !screen_sees(cx, id) && !screen_sees(cx, other) {
					return;
				}
				let name = formal_name(cx, player);
				text_param(cx, 0, &name);
				let name = formal_name(cx, other);
				text_param(cx, 1, &name);
				cx.ui.notice(
					cx.gs,
					cx.es,
					str_mutualprotectionpact.get(),
					NoticeAction::none,
				);
			} else if sub == passage {
				cx.gs.players[at(player)].treaties[at(other)] |= treaty_passage;
				let humans = cx.gs.game.human_players;
				if is_multiplayer(cx.gs)
					&& (humans & bit(id) != 0 || humans & bit(cx.gs.players[at(other)].id) != 0)
				{
					cx.ui.send_diplomacy(cx.gs, cx.es, id, other, mp_passage, 1);
				} else {
					cx.gs.players[at(player)].contact[at(other)] &= !contact_intruders;
				}
				cx.gs.players[at(player)].unknown_db0[at(other)] = 0;
			}
		}
		item_alliance => {
			cx.gs.players[at(player)].alliances[at(sub)] |= bit(other);
			let s = cx.ui.screen_player();
			if id != s
				&& other != s
				&& cx.gs.players[at(other)].alliances[at(sub)] & bit(id) == 0
				&& (screen_sees(cx, id) || screen_sees(cx, other))
			{
				let name = formal_name(cx, player);
				text_param(cx, 0, &name);
				let name = formal_name(cx, other);
				text_param(cx, 1, &name);
				let mut key = str_militaryallianceagainstus.get();
				if sub != s {
					let name = formal_name(cx, sub);
					text_param(cx, 2, &name);
					key = str_militaryalliance.get();
				}
				cx.ui.notice(cx.gs, cx.es, key, NoticeAction::none);
			}
			if cx.gs.players[at(player)].at_war[at(sub)] != 0 {
				Player::declare_war(cx, other, sub, id + alliance_war);
			} else if cx.gs.players[at(other)].at_war[at(sub)] != 0 {
				Player::declare_war(cx, player, sub, other + alliance_war);
			}
		}
		item_embargo => {
			cx.gs.players[at(player)].embargoes[at(sub)] |= bit(other);
			if cx.ui.screen_player() != sub
				|| cx.gs.players[at(other)].embargoes[at(sub)] & bit(id) != 0
			{
				return;
			}
			if cx.gs.players[at(player)].at_war[at(sub)] != 0
				&& cx.gs.players[at(other)].at_war[at(sub)] != 0
			{
				return;
			}
			let name = formal_name(cx, player);
			text_param(cx, 0, &name);
			let name = formal_name(cx, other);
			text_param(cx, 1, &name);
			show_popup(cx, popup, str_tradeembargo.get());
		}
		item_map => {
			if sub == 0 || sub == 1 {
				Player::reveal_map(cx, other, id, sub == 1);
			}
		}
		item_communications => {
			Player::make_contact(cx, player, sub, false);
		}
		item_resource | item_luxury => {
			Player::record_export(cx.gs, other, id, sub);
		}
		item_gold => {
			if sub == gold_a_turn {
				cx.gs.players[at(other)].unknown_e30[at(id)] += amount;
			} else if sub == gold_lump {
				let them = &mut cx.gs.players[at(other)];
				let total = them.gold_rest + them.gold_key - amount;
				split_treasury(&mut them.gold_key, &mut them.gold_rest, total);
				let p = &mut cx.gs.players[at(player)];
				let total = p.gold_rest + amount + p.gold_key;
				split_treasury(&mut p.gold_key, &mut p.gold_rest, total);
			}
		}
		item_tech => {
			if cx.gs.players[at(player)].research == sub {
				cx.gs.players[at(player)].tech_acquired_pending = 1;
				let noun = Player::civ_noun(cx, other);
				let p = &mut cx.gs.players[at(player)];
				p.copy_tech_source(false, &noun);
				p.tech_acquired_second_source.data_mut()[0] = 0;
				p.acquired_tech = sub;
			}
			Player::unlock_technology(cx, player, sub, 0, 1, 1);
		}
		item_city => {
			let Some(town) = find_city(cx.gs, sub) else {
				return;
			};
			let owner = i32::from(cx.gs.cities[town].owner);
			if owner == id || owner == other {
				Player::capture_city(cx, player, town, None, false, false);
			}
		}
		item_unit => {
			let u = find_unit(cx.gs, sub);
			let capital = find_city(cx.gs, cx.gs.players[at(player)].capital);
			let (Some(u), Some(capital)) = (u, capital) else {
				return;
			};
			let (r#type, race, unit_id) = {
				let unit = &cx.gs.units[u];
				(unit.r#type, unit.race, unit.id)
			};
			let (x, y) = (cx.gs.cities[capital].x, cx.gs.cities[capital].y);
			Player::spawn_unit(
				cx,
				player,
				r#type,
				i32::from(x),
				i32::from(y),
				none as i32,
				none as i32,
				0,
				0,
				race,
			);
			if is_multiplayer(cx.gs) {
				cx.ui.despawn(cx.gs, cx.es, unit_id, 0, 0, 0, 0, 0);
			} else {
				Unit::despawn(cx, u, 0, false, false, false, false, false, false);
			}
		}
		_ => {}
	}
}

/// The body of end_deal_item, with its game popup.
fn end_item(
	cx: &mut Cx<'_>,
	popup: &mut Popup,
	player: i32,
	other: i32,
	kind: i32,
	sub: i32,
	amount: i32,
) {
	let id = cx.gs.players[at(player)].id;
	match kind {
		item_treaty => {
			if sub == peace {
				if player_in_game(cx.gs, id) && player_in_game(cx.gs, cx.gs.players[at(other)].id) {
					Player::declare_war(cx, player, other, 0);
				}
			} else if sub == pact {
				cx.gs.players[at(player)].treaties[at(other)] &= !treaty_pact;
			} else if sub == passage {
				cx.gs.players[at(player)].treaties[at(other)] &= !treaty_passage;
			}
		}
		item_alliance => {
			cx.gs.players[at(player)].alliances[at(sub)] &= !bit(other);
		}
		item_embargo => {
			cx.gs.players[at(player)].embargoes[at(sub)] &= !bit(other);
			if cx.ui.screen_player() != sub
				|| cx.gs.players[at(other)].embargoes[at(sub)] & bit(id) == 0
			{
				return;
			}
			if cx.gs.players[at(player)].at_war[at(sub)] != 0
				&& cx.gs.players[at(other)].at_war[at(sub)] != 0
			{
				return;
			}
			let name = formal_name(cx, player);
			text_param(cx, 0, &name);
			let name = formal_name(cx, other);
			text_param(cx, 1, &name);
			show_popup(cx, popup, str_tradeembargoends.get());
		}
		item_resource | item_luxury => {
			Player::erase_export(cx, other, id, sub);
		}
		item_gold => {
			if sub == gold_a_turn {
				cx.gs.players[at(other)].unknown_e30[at(id)] -= amount;
			}
		}
		_ => {}
	}
}
