//! Diplomatic deals, OfferList management, resource trades, and hotseat
//! offers.
//!
//! A deal's list is a header (its count of items, the turn it ends) and its
//! items. The lists the game writes always have a header's count of items
//! after it; where an edited save's run short, the walks below take a
//! missing item as matching nothing and stop ending items at the list's
//! end, where the original reads through null.

use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;

use crate::diplomacy::diplomacy::is_annual_offer;
use crate::interface::{NoticeAction, Popup, PopupKind};
use crate::list_classes::{NodeStore, OFFER_LIST_VTABLE, OFFER_NODE_VTABLE};
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_economy::split_treasury;
use crate::player::{Leader, OfferList, OfferNode, OfferNodeRef, offer_list};
use crate::state::game::player_in_game;
use crate::state::{Cx, GameState, find_city, find_unit, scenario};
use crate::unit::Unit;

const STR_LOSTGOOD: &[u8] = b"LOSTGOOD";
const STR_MILITARYALLIANCE: &[u8] = b"MILITARYALLIANCE";
const STR_MILITARYALLIANCEAGAINSTUS: &[u8] = b"MILITARYALLIANCEAGAINSTUS";
const STR_MUTUALPROTECTIONPACT: &[u8] = b"MUTUALPROTECTIONPACT";
const STR_TRADEEMBARGO: &[u8] = b"TRADEEMBARGO";
const STR_TRADEEMBARGOENDS: &[u8] = b"TRADEEMBARGOENDS";

const NONE: i32 = -1;
// The kinds of a deal's items.
const ITEM_TREATY: i32 = 0;
const ITEM_ALLIANCE: i32 = 1;
const ITEM_EMBARGO: i32 = 2;
const ITEM_MAP: i32 = 3;
const ITEM_COMMUNICATIONS: i32 = 4;
const ITEM_RESOURCE: i32 = 5;
const ITEM_LUXURY: i32 = 6;
const ITEM_GOLD: i32 = 7;
const ITEM_TECH: i32 = 8;
const ITEM_CITY: i32 = 9;
const ITEM_UNIT: i32 = 10;
// A treaty's sub-kinds, and gold's.
const PEACE: i32 = 0;
const PACT: i32 = 1;
const PASSAGE: i32 = 2;
const GOLD_A_TURN: i32 = 0;
const GOLD_LUMP: i32 = 1;
// Contact bits cleared by a right of passage (intruder flags).
const CONTACT_INTRUDERS: u32 = 0x1c;
const DEAL_TURNS: i32 = 20;
const HEADER_KIND: i32 = -1;
const MP_PASSAGE: i32 = 0x1c;
const ALLIANCE_WAR: i32 = 0x22;
// Resource trade table layout: 3 bytes per player, 32 players per GOOD
// record.
const TRADE_BY_PLAYER: u32 = 3;
const MAX_PLAYERS: u32 = 32;

fn at(i: i32) -> usize {
	i as usize
}

fn screen_sees(cx: &Cx<'_>, player: i32) -> bool {
	let s = &cx.gs.players[at(cx.ui.screen_player())];
	(s.embassy[at(player)] != 0 && s.at_war[at(player)] == 0) || s.spy[at(player)] != 0
}

/// A player's resource trades. A player in the game has them wherever the
/// scenario has resources (Leader::allocate_arrays), which is when a
/// resource's trades are read.
fn trades_of(gs: &GameState, player: i32) -> &[u8] {
	gs.players[at(player)]
		.resource_trades
		.as_deref()
		.expect("a player's trades of the resources")
}

fn trades_of_mut(gs: &mut GameState, player: i32) -> &mut [u8] {
	gs.players[at(player)]
		.resource_trades
		.as_deref_mut()
		.expect("a player's trades of the resources")
}

fn spare_of(gs: &GameState, player: i32) -> &[u8] {
	gs.players[at(player)]
		.spare_resources
		.as_deref()
		.expect("a player's spare resources")
}

fn spare_of_mut(gs: &mut GameState, player: i32) -> &mut [u8] {
	gs.players[at(player)]
		.spare_resources
		.as_deref_mut()
		.expect("a player's spare resources")
}

fn trade_at(good: i32, player: i32) -> u32 {
	(good as u32)
		.wrapping_mul(MAX_PLAYERS)
		.wrapping_add(player as u32)
		.wrapping_mul(TRADE_BY_PLAYER)
}

fn byte(trades: &[u8], at_byte: u32) -> u8 {
	trades[at_byte as i32 as usize]
}

fn take_back_acceptance(cx: &mut Cx<'_>, other: i32) {
	let screen = cx.ui.screen_player();
	cx.gs.players[at(screen)].hotseat_accepted[at(other)] = 0;
	cx.gs.players[at(other)].hotseat_accepted[at(screen)] = 0;
}

/// Its bytes of a resource's trade with `other`: [0] a trade with `other` (with itself,
/// its own use), [1] that it is the one that receives it.
fn receives(leader: &Leader, good: i32, other: i32) -> bool {
	let trades = leader
		.resource_trades
		.as_deref()
		.expect("a player's trades of the resources");
	let at_byte = trade_at(good, other);
	byte(trades, at_byte) != 0 && byte(trades, at_byte.wrapping_add(1)) != 0
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

fn formal_name(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
	Leader::civ_formal_name(cx, player)
}

/// The popup's text of `key`, in a network game with its flag, and its
/// show.
fn show_popup(cx: &mut Cx<'_>, popup: &mut Popup, key: &[u8]) {
	let flag = if is_multiplayer(cx.gs) {
		Popup::NONBLOCKING
	} else {
		0
	};
	popup.text(cx, key, -1, None, flag);
	popup.show(cx);
}

/// The node after n in its list, none after none.
fn next_of(list: &OfferList, node: Option<OfferNodeRef>) -> Option<OfferNodeRef> {
	node.and_then(|n| list.nodes[n].next)
}

/// The nodes of a list from `node` on.
fn nodes_from(
	list: &OfferList,
	node: Option<OfferNodeRef>,
) -> impl Iterator<Item = OfferNodeRef> + '_ {
	std::iter::successors(node, |&n| list.nodes[n].next)
}

/// The node `k` after n, or none where the list ends before it; n itself
/// for a `k` below 1.
fn skip(list: &OfferList, node: Option<OfferNodeRef>, k: i32) -> Option<OfferNodeRef> {
	nodes_from(list, node).nth(k.max(0) as usize)
}

fn deals(gs: &GameState, owner: i32, other: i32) -> &OfferList {
	&gs.players[at(owner)].active_deals[at(other)]
}

fn deals_mut(gs: &mut GameState, owner: i32, other: i32) -> &mut OfferList {
	&mut gs.players[at(owner)].active_deals[at(other)]
}

/// A node's items, where it is still in its list.
fn items_of(list: &OfferList, n: OfferNodeRef) -> Option<crate::player::OfferRecord> {
	list.nodes.get(n).map(|node| node.item)
}

impl OfferNode {
	/// A node of the item, linked to none.
	pub fn new_item(kind: i32, sub: i32, amount: i32) -> Self {
		OfferNode {
			vtable: OFFER_NODE_VTABLE,
			item: [kind, sub, amount],
			next: None,
			prev: None,
		}
	}
}

impl OfferList {
	/// Empty (0x0051c800).
	pub fn new() -> Self {
		OfferList {
			vtable: OFFER_LIST_VTABLE,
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
			OfferNode::delete_with(&mut self.nodes, node, true);
			n = next;
		}
		self.head = None;
		self.tail = None;
		self.count = 0;
	}

	/// A node of the item at its end.
	pub fn insert_at_end(&mut self, kind: i32, sub: i32, amount: i32) {
		let n = self.nodes.insert(OfferNode::new_item(kind, sub, amount));
		if let Some(tail) = self.tail {
			self.nodes[tail].next = Some(n);
			self.nodes[n].prev = self.tail;
		} else {
			self.head = Some(n);
		}
		self.tail = Some(n);
		self.count += 1;
	}

	/// A node of the item at its start.
	pub fn insert_at_beginning(&mut self, kind: i32, sub: i32, amount: i32) {
		let n = self.nodes.insert(OfferNode::new_item(kind, sub, amount));
		if let Some(head) = self.head {
			self.nodes[head].prev = Some(n);
			self.nodes[n].next = self.head;
		} else {
			self.tail = Some(n);
		}
		self.head = Some(n);
		self.count += 1;
	}

	pub fn count(&self) -> i32 {
		self.count
	}

	/// Its nodes' items, from its head on.
	pub fn items(&self) -> impl Iterator<Item = crate::player::OfferRecord> + '_ {
		nodes_from(self, self.head).map(|n| self.nodes[n].item)
	}

	/// A node taken out and deleted: the node after it.
	pub fn delete(&mut self, node: OfferNodeRef) -> Option<OfferNodeRef> {
		let (prev, next) = (self.nodes[node].prev, self.nodes[node].next);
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
		OfferNode::delete_with(&mut self.nodes, node, true);
		self.count -= 1;
		next
	}
}

/// Whether it may export the resource to `other`, as can_export_resource_to reads it.
fn may_export(
	gs: &GameState,
	player: i32,
	other: i32,
	good: i32,
	spare_only: bool,
	route_war: bool,
	routed: bool,
) -> bool {
	if good == -1 {
		return false;
	}
	let resource = scenario::resource(gs, good).required_tech;
	if resource != -1 {
		if resource == gs.scenario.tech_count {
			return false;
		}
		let techs = gs
			.game
			.players_with_tech
			.as_deref()
			.expect("the game's techs, allocated with it");
		if techs[resource as u32 as usize] as u32 & bit(gs.players[at(other)].id) == 0 {
			return false;
		}
	}
	if player_in_game(gs, gs.players[at(other)].id) {
		for other_player in 1..Leader::COUNT as i32 {
			if !player_in_game(gs, gs.players[at(other_player)].id) {
				continue;
			}
			let trades = trades_of(gs, other);
			let at_byte = trade_at(good, other_player);
			if byte(trades, at_byte) != 0 && byte(trades, at_byte.wrapping_add(1)) != 0 {
				return false;
			}
		}
	}
	if routed && !route_to(gs, player, other, route_war) {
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

/// Whether a trade route joins its capital to other's, as can_trade_with
/// reads it.
fn route_to(gs: &GameState, player: i32, other: i32, route_war: bool) -> bool {
	let leader = &gs.players[at(player)];
	let them = &gs.players[at(other)];
	if !player_in_game(gs, them.id) || !player_in_game(gs, leader.id) {
		return false;
	}
	if other == 0 || leader.id == 0 {
		return false;
	}
	let mine = leader.capital;
	let theirs = them.capital;
	if mine == -1 || theirs == -1 {
		return false;
	}
	if leader.contact[at(other)] & Leader::HAS_CONTACT == 0 {
		return false;
	}
	if route_war && leader.at_war[at(other)] != 0 {
		return false;
	}
	if leader.embargoes[at(other)] != 0 || them.embargoes[at(leader.id)] != 0 {
		return false;
	}
	let a = find_city(gs, mine);
	let b = find_city(gs, theirs);
	gs.path_manager.are_cities_connected(gs, a, b, -1)
}

impl Leader {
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
	pub fn deal_giving_to_still_locked(
		gs: &GameState,
		player: i32,
		other: i32,
		kind: i32,
		sub: i32,
	) -> bool {
		let turn = gs.game.turn;
		let list = deals(gs, player, other);
		let mut n = list.head;
		while let Some(header) = n {
			let [_, items, ends] = list.nodes[header].item;
			n = next_of(list, n);
			let holds = |node: OfferNodeRef| {
				let item = list.nodes[node].item;
				item[0] == kind && item[1] == sub
			};
			if ends > turn && nodes_from(list, n).take(items.max(0) as usize).any(holds) {
				return true;
			}
			n = skip(list, n, items);
		}
		false
	}

	/// Reveals to the player `to` the tiles it has explored, or of those only
	/// its territory's.
	pub fn share_map_with(cx: &mut Cx<'_>, player: i32, to: i32, territory: bool) {
		let id = cx.gs.players[at(player)].id;
		let on_screen = cx.gs.players[at(to)].id == cx.ui.screen_player();
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let map = &cx.gs.scenario.map;
			let tile_ref = map.tile_unchecked(i);
			let tile = &cx.gs.tiles[tile_ref];
			if territory && i32::from(tile.territory()) != id {
				continue;
			}
			if tile.explored & bit(id) == 0 {
				continue;
			}
			if on_screen {
				let coords = map.tile_coords(i, "Leader::share_map_with");
				Leader::reveal_tile(cx, to, coords.x, coords.y);
			} else {
				Leader::reveal_off_screen(cx.gs, to, tile_ref);
			}
		}
		cx.ui.redraw_sight();
	}

	/// Whether it may export the resource to `other`: none for -1; other must
	/// know its tech, and get it from no one yet; with `routed`, a trade route
	/// between their capitals (`route_war` passed on); it doesn't trade it
	/// with other yet; then yes with a spare copy, else (unless `spare_only`)
	/// with one of its own in use.
	pub fn can_export_resource_to(
		gs: &GameState,
		player: i32,
		other: i32,
		good: i32,
		spare_only: bool,
		route_war: bool,
		routed: bool,
	) -> bool {
		may_export(gs, player, other, good, spare_only, route_war, routed)
	}

	/// The resource exported to `to`, where it may be: a spare copy, else its
	/// own use of it given up.
	pub fn send_resource_to(gs: &mut GameState, player: i32, to: i32, good: i32) -> bool {
		let id = gs.players[at(player)].id;
		if good == -1 {
			return false;
		}
		if !Leader::can_export_resource_to(gs, player, to, good, false, true, true) {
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
	pub fn stop_sending_resource_to(cx: &mut Cx<'_>, player: i32, other: i32, good: i32) -> bool {
		let id = cx.gs.players[at(player)].id;
		if good == -1 {
			return false;
		}
		if byte(trades_of(cx.gs, player), trade_at(good, other)) == 0 {
			return false;
		}
		let mut popup = Popup::new(cx, PopupKind::Shared);
		if other == cx.ui.screen_player() && !cx.ui.in_diplomacy() {
			let name = scenario::resource(cx.gs, good).name;
			text_param(cx, 0, name.view());
			show_popup(cx, &mut popup, STR_LOSTGOOD);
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
	pub fn start_deal(cx: &mut Cx<'_>, player: i32, other: i32, kind: i32, sub: i32, amount: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		apply_item(cx, &mut popup, player, other, kind, sub, amount);
		popup.release(cx);
	}

	/// An item of a deal with `other` ended: peace ends in war where both are
	/// in the game; a treaty's, alliance's or embargo's bit cleared
	/// ("TRADEEMBARGOENDS" to the screen's player against whom it was, where
	/// other's still is and it is not at war with both); the resource's
	/// export ended; gold a turn no longer paid.
	pub fn stop_deal(cx: &mut Cx<'_>, player: i32, other: i32, kind: i32, sub: i32, amount: i32) {
		let mut popup = Popup::new(cx, PopupKind::Shared);
		end_item(cx, &mut popup, player, other, kind, sub, amount);
		popup.release(cx);
	}

	/// Apply each item in `given` to `other`. If either side offers a lasting
	/// item, record a header with the expiry turn and the number of lasting
	/// items in `given`. Treaties pass the same list for both sides.
	pub fn accept_offer(
		cx: &mut Cx<'_>,
		player: i32,
		other: i32,
		received: &OfferList,
		given: &OfferList,
	) {
		let id = cx.gs.players[at(player)].id;
		let record_header = |gs: &mut GameState| {
			let turn = gs.game.turn;
			let deals = deals_mut(gs, player, other);
			deals.insert_at_end(HEADER_KIND, 0, turn + DEAL_TURNS);
			deals.tail
		};
		let lasts = |list: &OfferList, node: OfferNodeRef| {
			let [kind, sub, _] = list.nodes[node].item;
			is_annual_offer(kind, sub)
		};
		let mut header = if nodes_from(received, received.head).any(|node| lasts(received, node)) {
			record_header(cx.gs)
		} else {
			None
		};
		let mut recorded = 0;
		for node in nodes_from(given, given.head) {
			let [kind, sub, amount] = given.nodes[node].item;
			if lasts(given, node) {
				if header.is_none() {
					header = record_header(cx.gs);
				}
				deals_mut(cx.gs, player, other).insert_at_end(kind, sub, amount);
				recorded += 1;
			}
			Leader::start_deal(cx, other, id, kind, sub, amount);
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
	pub fn end_deal_giving_to(
		cx: &mut Cx<'_>,
		player: i32,
		other: i32,
		kind: i32,
		sub: i32,
		count_broken: bool,
	) {
		let id = cx.gs.players[at(player)].id;
		let mut their_header = deals(cx.gs, other, id).head;
		let mut our_header = deals(cx.gs, player, other).head;
		let Some(mut t_node) = their_header else {
			return;
		};
		while let Some(m_node) = our_header {
			let mine = deals(cx.gs, player, other);
			let theirs = deals(cx.gs, other, id);
			let mine_items = mine.nodes[m_node].item[1];
			let their_items = theirs.nodes[t_node].item[1];
			let (mut found, mut has_peace) = (false, false);
			for node in nodes_from(mine, next_of(mine, our_header)).take(mine_items.max(0) as usize)
			{
				let item = mine.nodes[node].item;
				found |= item[0] == kind && item[1] == sub;
				has_peace |= item[0] == ITEM_TREATY && item[1] == PEACE;
			}
			if !found {
				// Past the header and its items: none for a count whose
				// successor is not above 0.
				their_header = skip(theirs, their_header, their_items.wrapping_add(1));
				our_header = skip(mine, our_header, mine_items.wrapping_add(1));
			} else if has_peace {
				Leader::declare_war(cx, player, other, 0);
				return;
			} else {
				if count_broken && mine_items > 0 && mine.nodes[m_node].item[2] > cx.gs.game.turn {
					cx.gs.players[at(other)].relations[at(id)][Leader::DEALS_BROKEN as usize] += 1;
				}
				their_header = deals_mut(cx.gs, other, id).delete(t_node);
				our_header = deals_mut(cx.gs, player, other).delete(m_node);
				// The other's peace, which only an edited save's deal holds
				// without this one's, starts a war whose end_all_deals ends
				// the deals between the two: the walk ends with them, where
				// the original reads and frees the nodes it freed.
				for _ in 0..their_items {
					let Some(node) = their_header else {
						break;
					};
					let Some([a, b, c]) = items_of(deals(cx.gs, other, id), node) else {
						return;
					};
					Leader::stop_deal(cx, player, other, a, b, c);
					let theirs = deals_mut(cx.gs, other, id);
					if theirs.nodes.get(node).is_none() {
						return;
					}
					their_header = theirs.delete(node);
				}
				for _ in 0..mine_items {
					let Some(node) = our_header else {
						break;
					};
					let Some([a, b, c]) = items_of(deals(cx.gs, player, other), node) else {
						return;
					};
					Leader::stop_deal(cx, other, id, a, b, c);
					let mine = deals_mut(cx.gs, player, other);
					if mine.nodes.get(node).is_none() {
						return;
					}
					our_header = mine.delete(node);
				}
			}
			match their_header {
				Some(node) => t_node = node,
				None => return,
			}
		}
	}

	/// The leader's own slot records resources supplied locally.
	pub fn has_local_resource(&self, good: i32) -> bool {
		receives(self, good, self.id)
	}

	/// Includes local supplies as well as imports from active players.
	pub fn has_resource(gs: &GameState, player: i32, good: i32) -> bool {
		let leader = &gs.players[at(player)];
		if good == -1 || !player_in_game(gs, leader.id) {
			return false;
		}
		(1..Leader::COUNT as i32)
			.any(|q| player_in_game(gs, gs.players[at(q)].id) && receives(leader, good, q))
	}

	/// Each foreign supplier contributes one copy, regardless of its surplus.
	pub fn count_resource_imports(gs: &GameState, player: i32, good: i32) -> i32 {
		let leader = &gs.players[at(player)];
		if good == -1 || !player_in_game(gs, leader.id) {
			return 0;
		}
		(1..Leader::COUNT as i32)
			.filter(|&q| {
				q != leader.id
					&& player_in_game(gs, gs.players[at(q)].id)
					&& receives(leader, good, q)
			})
			.count() as i32
	}

	/// The first byte records a trade. A clear second byte marks an export.
	pub fn count_resource_exports(gs: &GameState, player: i32, good: i32) -> i32 {
		let leader = &gs.players[at(player)];
		if good == -1 || !player_in_game(gs, leader.id) {
			return 0;
		}
		(1..Leader::COUNT as i32)
			.filter(|&q| {
				if !player_in_game(gs, gs.players[at(q)].id) {
					return false;
				}
				let trades = trades_of(gs, player);
				let at_byte = trade_at(good, q);
				byte(trades, at_byte) != 0 && byte(trades, at_byte.wrapping_add(1)) == 0
			})
			.count() as i32
	}

	/// Whether a trade route joins its capital to other's: both in the game
	/// and civilizations, each with a capital, in contact, not at war where
	/// `route_war` says so, with no embargo either way, and the trade network
	/// connecting the two capitals for either city's owner.
	pub fn can_trade_with(gs: &GameState, player: i32, other: i32, route_war: bool) -> bool {
		route_to(gs, player, other, route_war)
	}

	/// Whether other may export the resource to it.
	pub fn can_import_resource_from(
		gs: &GameState,
		player: i32,
		other: i32,
		good: i32,
		spare_only: bool,
		route_war: bool,
		routed: bool,
	) -> bool {
		let id = gs.players[at(player)].id;
		Leader::can_export_resource_to(gs, other, id, good, spare_only, route_war, routed)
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
	pub fn hotseat_offers_to(&mut self, other: i32) -> &mut OfferList {
		&mut self.hotseat_their_offers[at(other)]
	}

	/// An offer to `other` put first (0x0056b2b0) or last (0x0056b320) of
	/// them, or the first like it taken off (0x0056b390); each takes back the
	/// acceptance of the screen's player and of `other`.
	pub fn add_offer_to_beginning(
		cx: &mut Cx<'_>,
		player: i32,
		kind: i32,
		id: i32,
		amount: i32,
		other: i32,
	) {
		cx.gs.players[at(player)].hotseat_their_offers[at(other)]
			.insert_at_beginning(kind, id, amount);
		take_back_acceptance(cx, other);
	}

	pub fn add_offer_to_end(
		cx: &mut Cx<'_>,
		player: i32,
		kind: i32,
		id: i32,
		amount: i32,
		other: i32,
	) {
		cx.gs.players[at(player)].hotseat_their_offers[at(other)].insert_at_end(kind, id, amount);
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
		let offers = &mut cx.gs.players[at(player)].hotseat_their_offers[at(other)];
		let offer =
			nodes_from(offers, offers.head).find(|&n| offers.nodes[n].item == [kind, id, amount]);
		if let Some(node) = offer {
			offer_list::unlink(offers, node);
			OfferNode::delete_with(&mut offers.nodes, node, true);
			offers.count -= 1;
		}
		take_back_acceptance(cx, other);
	}

	/// The deals in force with `other` (Leader::active_deals), each a head node (its
	/// count of items, the turn it ends) and its items: the first node
	/// (0x0051c9e0), the one after `node` or none after none (0x0051ca00,
	/// which reads neither the player nor `other` but the node, here kept by
	/// the list), and `node` taken off the list and deleted, what followed it
	/// or none (0x0051ca20).
	pub fn first_deal_node(&self, other: i32) -> Option<OfferNodeRef> {
		self.active_deals[at(other)].head
	}

	pub fn next_deal_node(&self, other: i32, node: Option<OfferNodeRef>) -> Option<OfferNodeRef> {
		next_of(&self.active_deals[at(other)], node)
	}

	pub fn remove_deal_node(&mut self, other: i32, node: OfferNodeRef) -> Option<OfferNodeRef> {
		let deals = &mut self.active_deals[at(other)];
		let next = deals.nodes[node].next;
		offer_list::unlink(deals, node);
		OfferNode::delete_with(&mut deals.nodes, node, true);
		deals.count -= 1;
		next
	}
}

/// The body of start_deal, with its game popup.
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
		ITEM_TREATY => match sub {
			PEACE => Leader::make_peace(cx, player, other),
			PACT => {
				cx.gs.players[at(player)].treaties[at(other)] |= Leader::TREATY_PACT;
				let screen = cx.ui.screen_player();
				if id == screen || other == screen {
					return;
				}
				let theirs = cx.gs.players[at(other)].treaties[at(id)];
				if theirs & Leader::TREATY_LOCKED_ALLIANCE != 0 || theirs & Leader::TREATY_PACT != 0
				{
					return;
				}
				if !screen_sees(cx, id) && !screen_sees(cx, other) {
					return;
				}
				let name = formal_name(cx, player);
				text_param(cx, 0, &name);
				let name = formal_name(cx, other);
				text_param(cx, 1, &name);
				cx.ui
					.notice(cx.gs, cx.es, STR_MUTUALPROTECTIONPACT, NoticeAction::None);
			}
			PASSAGE => {
				cx.gs.players[at(player)].treaties[at(other)] |= Leader::TREATY_PASSAGE;
				let humans = cx.gs.game.human_players;
				if is_multiplayer(cx.gs)
					&& (humans & bit(id) != 0 || humans & bit(cx.gs.players[at(other)].id) != 0)
				{
					cx.ui
						.send_set_history(cx.gs, cx.es, id, other, MP_PASSAGE, 1);
				} else {
					cx.gs.players[at(player)].contact[at(other)] &= !CONTACT_INTRUDERS;
				}
				cx.gs.players[at(player)].intruder_threat[at(other)] = 0;
			}
			_ => {}
		},
		ITEM_ALLIANCE => {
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
				let key = if sub != s {
					let name = formal_name(cx, sub);
					text_param(cx, 2, &name);
					STR_MILITARYALLIANCE
				} else {
					STR_MILITARYALLIANCEAGAINSTUS
				};
				cx.ui.notice(cx.gs, cx.es, key, NoticeAction::None);
			}
			if cx.gs.players[at(player)].at_war[at(sub)] != 0 {
				Leader::declare_war(cx, other, sub, id + ALLIANCE_WAR);
			} else if cx.gs.players[at(other)].at_war[at(sub)] != 0 {
				Leader::declare_war(cx, player, sub, other + ALLIANCE_WAR);
			}
		}
		ITEM_EMBARGO => {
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
			show_popup(cx, popup, STR_TRADEEMBARGO);
		}
		ITEM_MAP if sub == 0 || sub == 1 => {
			Leader::share_map_with(cx, other, id, sub == 1);
		}
		ITEM_COMMUNICATIONS => {
			Leader::meet_civ(cx, player, sub, false);
		}
		ITEM_RESOURCE | ITEM_LUXURY => {
			Leader::send_resource_to(cx.gs, other, id, sub);
		}
		ITEM_GOLD => match sub {
			GOLD_A_TURN => cx.gs.players[at(other)].gold_per_turn_paid[at(id)] += amount,
			GOLD_LUMP => {
				let them = &mut cx.gs.players[at(other)];
				let total = them.gold_rest + them.gold_key - amount;
				(them.gold_key, them.gold_rest) = split_treasury(total);
				let leader = &mut cx.gs.players[at(player)];
				let total = leader.gold_rest + amount + leader.gold_key;
				(leader.gold_key, leader.gold_rest) = split_treasury(total);
			}
			_ => {}
		},
		ITEM_TECH => {
			if cx.gs.players[at(player)].research == sub {
				cx.gs.players[at(player)].tech_acquired_pending = 1;
				let noun = Leader::civ_noun(cx, other);
				let leader = &mut cx.gs.players[at(player)];
				leader.copy_tech_source(false, &noun);
				leader.tech_acquired_second_source.data_mut()[0] = 0;
				leader.acquired_tech = sub;
			}
			Leader::tech_achieved(cx, player, sub, false, 1, true);
		}
		ITEM_CITY => {
			let Some(town) = find_city(cx.gs, sub) else {
				return;
			};
			let owner = i32::from(cx.gs.cities[town].owner);
			if owner == id || owner == other {
				Leader::acquire_city(cx, player, town, None, false, false);
			}
		}
		ITEM_UNIT => {
			let unit_ref = find_unit(cx.gs, sub);
			let capital = find_city(cx.gs, cx.gs.players[at(player)].capital);
			let (Some(unit_ref), Some(capital)) = (unit_ref, capital) else {
				return;
			};
			let (r#type, race, unit_id) = {
				let unit = &cx.gs.units[unit_ref];
				(unit.r#type, unit.race, unit.id)
			};
			let (x, y) = (cx.gs.cities[capital].x, cx.gs.cities[capital].y);
			Leader::spawn_unit(
				cx,
				player,
				r#type,
				i32::from(x),
				i32::from(y),
				NONE,
				NONE,
				0,
				0,
				race,
			);
			if is_multiplayer(cx.gs) {
				cx.ui.send_kill_unit(cx.gs, cx.es, unit_id, 0, 0, 0, 0, 0);
			} else {
				Unit::kill(cx, unit_ref, 0, false, false, false, false, false, false);
			}
		}
		_ => {}
	}
}

/// The body of stop_deal, with its game popup.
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
		ITEM_TREATY => match sub {
			PEACE => {
				if player_in_game(cx.gs, id) && player_in_game(cx.gs, cx.gs.players[at(other)].id) {
					Leader::declare_war(cx, player, other, 0);
				}
			}
			PACT => cx.gs.players[at(player)].treaties[at(other)] &= !Leader::TREATY_PACT,
			PASSAGE => cx.gs.players[at(player)].treaties[at(other)] &= !Leader::TREATY_PASSAGE,
			_ => {}
		},
		ITEM_ALLIANCE => {
			cx.gs.players[at(player)].alliances[at(sub)] &= !bit(other);
		}
		ITEM_EMBARGO => {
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
			show_popup(cx, popup, STR_TRADEEMBARGOENDS);
		}
		ITEM_RESOURCE | ITEM_LUXURY => {
			Leader::stop_sending_resource_to(cx, other, id, sub);
		}
		ITEM_GOLD if sub == GOLD_A_TURN => {
			cx.gs.players[at(other)].gold_per_turn_paid[at(id)] -= amount;
		}
		_ => {}
	}
}
