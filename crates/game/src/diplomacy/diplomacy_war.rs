//! Contact, war declarations, deal cancellation, and peace treaties.

use civ3_base::string;
use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;

use crate::audio_policy::map_music_next_track;
use crate::biq::unit_type::UnitType;
use crate::interface::NoticeAction;
use crate::map::Map;
use crate::map::map::neighbor_offset;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_unit, map, scenario};
use crate::trade_net::TradeNet;
use crate::unit::{Unit, UnitRef};

string!(str_makepeace = b"MAKEPEACE");
string!(str_militaryallianceourwar = b"MILITARYALLIANCEOURWAR");
string!(str_militaryalliancewaronus = b"MILITARYALLIANCEWARONUS");
string!(str_mutualprotectionourwar = b"MUTUALPROTECTIONOURWAR");
string!(str_mutualprotectionwaronus = b"MUTUALPROTECTIONWARONUS");
string!(str_summary_declare_war = b"SUMMARY_DECLARE_WAR");
string!(str_summary_they_declare_war_on_us = b"SUMMARY_THEY_DECLARE_WAR_ON_US");

const none: u32 = 0xFFFF_FFFF;
// The contact's bits: the AI's wish to meet [guess: a person], and those a
// war clears (all but contact and the military map).
const contact_ai: u32 = 2;
const contact_war_clears: u32 = 0x3e;
// The treaties' bits: a mutual protection pact, a right of passage, and
// the bit tested with the pact that no code sets.
const treaty_pact: u32 = 1;
const treaty_passage: u32 = 2;
const treaty_4: u32 = 4;
// The network's kinds of a diplomatic change (mp_send_diplomacy): contact,
// the AI's contact bit and war.
const mp_contact: i32 = 1;
const mp_contact_ai: i32 = 2;
const mp_war: i32 = 0x3e;
// The threat of a player's units in another's territory (unknown_db0) from
// which, without a right of passage, a war counts their incursion.
const threat_large: i32 = 0x200;
// The wait an AI sets after meeting a person (unknown_b30).
const contact_wait: i32 = 0x20;
// The war's reasons that a third player's alliance or pact brings: the
// ally's id plus 0x22, or plus 2.
const reason_alliance: i32 = 0x22;
const reason_pact: i32 = 2;
// The war weariness an unprovoked war adds to the aggressor by its mood
// toward the victim (0, 1), and takes off the victim.
const weariness_mood_0: i32 = 60;
const weariness_mood_1: i32 = 30;
const weariness_victim: i32 = 30;
// The grudge the AI starts a peace with (unknown_bb0).
const peace_grudge: i32 = 8;
// The relation fields these change that Player::Relation leaves unnamed,
// but 0 and 3, which they reach only in another player's (players_relations'
// columns 0 and 3, every war declared on it and those while its units were
// in the other's territory): the alliances' and pacts' deals a peace broke,
// and one whose 0 makes a war weigh on the war weariness [guess:
// provocations].
const relation_peace_broken: u32 = 2;
const relation_provoked: u32 = 4;
// A deal's item kinds the peace breaks: a treaty (of sub-kind 1, a mutual
// protection pact) and an alliance.
const item_treaty: i32 = 0;
const item_alliance: i32 = 1;
const item_pact: i32 = 1;

fn at(i: i32) -> usize {
	i as usize
}

fn in_game_id(gs: &GameState, id: i32) -> bool {
	gs.game.player_bits & bit(id) != 0
}

fn relation(gs: &mut GameState, slot: u32, q: i32, who: i32) -> &mut i32 {
	&mut gs.players[at(q)].relations[at(who)][slot as usize]
}

/// The territory of a unit's tile.
fn territory_of(gs: &GameState, u: UnitRef) -> i32 {
	let unit = &gs.units[u];
	let t = map::tile_at(gs, unit.x, unit.y);
	i32::from(gs.tiles[t].get_territory())
}

/// A unit's owner as `viewer` sees it: none (0) for one of hidden
/// nationality of another (the war's own test leaves out the barbarians'
/// check).
fn seen_owner(gs: &GameState, u: UnitRef, viewer: i32, check_barbarians: bool) -> i32 {
	let owner = gs.units[u].owner;
	if Unit::has_ability(gs, u, UnitType::hidden_nationality as i32)
		&& viewer != -1
		&& (!check_barbarians || viewer != 0)
		&& viewer != owner
	{
		return 0;
	}
	owner
}

/// Whether a screen's player sees what happens between it and q: an
/// embassy with it while not at war, or a spy (players::embassy_or_spy,
/// inlined).
fn screen_knows(gs: &GameState, screen: i32, q: i32) -> bool {
	let s = &gs.players[at(screen)];
	(s.embassy[at(q)] != 0 && s.at_war[at(q)] == 0) || s.spy[at(q)] != 0
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

fn formal_name(cx: &mut Cx<'_>, p: i32) -> Vec<u8> {
	Player::civ_formal_name(cx, p)
}

fn noun(cx: &mut Cx<'_>, p: i32) -> Vec<u8> {
	Player::civ_noun(cx, p)
}

fn summary(cx: &mut Cx<'_>, text: &[u8]) {
	cx.ui.notice(cx.gs, cx.es, text, NoticeAction::none);
}

fn recompute_trade(cx: &mut Cx<'_>, a: i32, b: i32) {
	TradeNet::recompute_player_connections(cx, a, true, false, none as i32);
	TradeNet::recompute_player_connections(cx, b, true, false, none as i32);
	TradeNet::recompute_resources(cx, false);
}

/// A unit that its owner's war may bring a pact's war over, as the peace
/// tests it: of attack or defence, or of bombard, or of the military
/// ability.
fn military(gs: &mut GameState, u: UnitRef) -> bool {
	if Unit::attack_strength(gs, u) > 0 || Unit::defence_strength(gs, u) > 0 {
		return true;
	}
	let bombard = scenario::unit_type(gs, gs.units[u].r#type).bombard_strength;
	if bombard > 0 && !Unit::has_ability(gs, u, UnitType::cruise_missile as i32) {
		return true;
	}
	if Unit::has_ability(gs, u, UnitType::nuclear as i32) {
		return true;
	}
	scenario::unit_type(gs, gs.units[u].r#type).bombard_strength > 0
		&& Unit::has_ability(gs, u, UnitType::cruise_missile as i32)
}

/// A military unit of `enemy`'s in k's territory that k sees, whose deal of
/// a pact `holder` has with k is broken, counted in `owner`'s relation
/// toward `toward`.
fn break_pact(cx: &mut Cx<'_>, k: i32, enemy: i32, holder: i32, owner: i32, toward: i32) {
	let mut i = 0;
	while i <= cx.gs.unit_list.last {
		let id = i;
		i += 1;
		let Some(u) = find_unit(cx.gs, id) else {
			continue;
		};
		if seen_owner(cx.gs, u, k, true) != enemy {
			continue;
		}
		if !Unit::is_visible_to(cx.gs, u, k, 1)
			|| !military(cx.gs, u)
			|| territory_of(cx.gs, u) != k
		{
			continue;
		}
		if Player::deal_holds(cx.gs, holder, k, item_treaty, item_pact) {
			*relation(cx.gs, relation_peace_broken, owner, toward) += 1;
		}
		Player::cancel_pact(cx, holder, k, item_treaty, item_pact, true);
		return;
	}
}

fn pact(treaty: u32) -> bool {
	treaty & treaty_4 != 0 || treaty & treaty_pact != 0
}

impl Player {
	/// Contact, war and peace with q: whether their units meet, the contact
	/// that makes (unless `local`, through the network in a network game), war
	/// for a reason (its own, or a pact's or an alliance's with a third
	/// player), the end of their deals (`count`: in q's relation of deals
	/// broken) and peace.
	///
	/// Establish contact with q if p sees one of q's units or has a unit
	/// adjacent to q's territory.
	pub fn check_contact(cx: &mut Cx<'_>, player: i32, q: i32) {
		let pid = cx.gs.players[at(player)].id;
		if !player_is_human(cx.gs, pid) && player_is_human(cx.gs, cx.gs.players[at(q)].id) {
			Player::check_contact(cx, q, pid);
			return;
		}
		let gs = &mut *cx.gs;
		let mut dx = 0;
		let mut dy = 0;
		let mut met = false;
		let mut i = 0;
		while i <= gs.unit_list.last {
			let id = i;
			i += 1;
			let Some(u) = find_unit(gs, id) else {
				continue;
			};
			if seen_owner(gs, u, pid, true) == q {
				if !Unit::is_visible_to(gs, u, pid, 0) {
					continue;
				}
				let (x, y) = (gs.units[u].x, gs.units[u].y);
				let tile = &gs.tiles[map::tile_at(gs, x, y)];
				let seen =
					tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon;
				if seen & bit(pid) != 0 {
					met = true;
				}
				continue;
			}
			if seen_owner(gs, u, q, true) != pid {
				continue;
			}
			for k in 0..9 {
				neighbor_offset(k, &mut dx, &mut dy);
				let map = &gs.scenario.map;
				let x = map.wrap_x(gs.units[u].x + dx);
				let mut y = gs.units[u].y + dy;
				let height = map.height;
				if map.wrap_flags & Map::wraps_y != 0 {
					if y < 0 {
						y += height;
					} else if y >= height {
						y -= height;
					}
				}
				if x < 0 || x >= map.width || y < 0 || y >= height {
					continue;
				}
				let t = map.tile_at(gs, x, y);
				if i32::from(gs.tiles[t].get_territory()) == q {
					met = true;
				}
			}
		}
		if met {
			Player::make_contact(cx, player, q, false);
		}
	}

	/// Contact with q, both ways, and the AI's wish to meet on each AI's
	/// side; in a network game with a person in it, unless `local`, through
	/// the network. Between a person and an AI, the AI waits before meeting
	/// it.
	pub fn make_contact(cx: &mut Cx<'_>, player: i32, q: i32, local: bool) {
		let pid = cx.gs.players[at(player)].id;
		if pid == cx.ui.screen_player() {
			map_music_next_track(cx);
		}
		if q <= 0 || q == pid || cx.gs.players[at(player)].contact[at(q)] & Player::has_contact != 0
		{
			return;
		}
		let networked = |gs: &GameState| {
			is_multiplayer(gs)
				&& !local
				&& (player_is_human(gs, pid) || player_is_human(gs, gs.players[at(q)].id))
		};
		if networked(cx.gs) {
			cx.ui.send_diplomacy(cx.gs, cx.es, pid, q, mp_contact, 0);
			cx.ui.send_diplomacy(cx.gs, cx.es, q, pid, mp_contact, 0);
		} else {
			cx.gs.players[at(player)].contact[at(q)] |= Player::has_contact;
			cx.gs.players[at(q)].contact[at(pid)] |= Player::has_contact;
		}
		if !player_is_human(cx.gs, pid) {
			if networked(cx.gs) {
				cx.ui.send_diplomacy(cx.gs, cx.es, pid, q, mp_contact_ai, 0);
			} else {
				cx.gs.players[at(player)].contact[at(q)] |= contact_ai;
			}
		}
		if !player_is_human(cx.gs, cx.gs.players[at(q)].id) {
			if networked(cx.gs) {
				cx.ui.send_diplomacy(cx.gs, cx.es, q, pid, mp_contact_ai, 0);
			} else {
				cx.gs.players[at(q)].contact[at(pid)] |= contact_ai;
			}
		}
		let ours = player_is_human(cx.gs, pid);
		let theirs = player_is_human(cx.gs, cx.gs.players[at(q)].id);
		if !ours && theirs {
			cx.gs.players[at(player)].unknown_b30[at(q)] = contact_wait;
		} else if ours && !theirs {
			cx.gs.players[at(q)].unknown_b30[at(pid)] = contact_wait;
		}
	}

	/// Declare war on q (reason: 0/1 own, 2..0x21 MPP with reason-2, >=0x22
	/// alliance with reason-0x22).
	pub fn declare_war(cx: &mut Cx<'_>, player: i32, q: i32, reason: i32) {
		let pid = cx.gs.players[at(player)].id;
		if q <= 0 || q == pid || cx.gs.players[at(player)].at_war[at(q)] != 0 {
			return;
		}
		Player::make_contact(cx, player, q, false);
		if cx.gs.players[at(player)].treaties[at(q)] & treaty_passage != 0
			|| cx.gs.players[at(q)].unknown_db0[at(pid)] >= threat_large
		{
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let id = i;
				i += 1;
				let Some(u) = find_unit(cx.gs, id) else {
					continue;
				};
				if seen_owner(cx.gs, u, q, false) != pid {
					continue;
				}
				if !Unit::is_visible_to(cx.gs, u, q, 0) || territory_of(cx.gs, u) != q {
					continue;
				}
				*relation(cx.gs, 3, q, pid) += 1;
				break;
			}
		}
		*relation(cx.gs, 0, q, pid) += 1;
		cx.gs.players[at(q)].at_war[at(pid)] = 1;
		cx.gs.players[at(player)].at_war[at(q)] = 1;
		if is_multiplayer(cx.gs)
			&& (player_is_human(cx.gs, pid) || player_is_human(cx.gs, cx.gs.players[at(q)].id))
		{
			cx.ui.send_diplomacy(cx.gs, cx.es, q, pid, mp_war, 1);
			cx.ui.send_diplomacy(cx.gs, cx.es, pid, q, mp_war, 1);
		} else {
			cx.gs.players[at(q)].contact[at(pid)] &= !contact_war_clears;
			cx.gs.players[at(player)].contact[at(q)] &= !contact_war_clears;
		}
		cx.gs.players[at(q)].unknown_db0[at(pid)] = 0;
		cx.gs.players[at(player)].unknown_db0[at(q)] = 0;
		if reason == 0
			&& cx.gs.players[at(player)].relations[at(q)][relation_provoked as usize] == 0
		{
			let mood = Player::mood_toward(cx.gs, player, q, 0);
			let weariness = &mut cx.gs.players[at(player)].unknown_cb0[at(q)];
			if mood == 0 {
				*weariness += weariness_mood_0;
			} else if mood == 1 {
				*weariness += weariness_mood_1;
			}
			cx.gs.players[at(q)].unknown_cb0[at(pid)] -= weariness_victim;
		}
		if !player_is_human(cx.gs, cx.gs.players[at(q)].id) {
			// The other's relation_score, inlined: 8 times the mean of the
			// first relation fields both ways.
			let their_id = cx.gs.players[at(q)].id;
			let theirs = *relation(cx.gs, 0, pid, their_id);
			let ours = *relation(cx.gs, 0, q, pid);
			let mean = (theirs + ours + 1) / 2;
			cx.gs.players[at(q)].unknown_bb0[at(pid)] = mean * 8;
		}
		if !player_is_human(cx.gs, pid) {
			let score = Player::relation_score(cx.gs, player, q);
			cx.gs.players[at(player)].unknown_bb0[at(q)] = score;
		}
		Player::cancel_deals(cx, player, q, true);
		recompute_trade(cx, q, pid);

		let screen = cx.ui.screen_player();
		if pid != screen && screen != q {
			if screen_knows(cx.gs, screen, pid) || screen_knows(cx.gs, screen, q) {
				let name = formal_name(cx, player);
				text_param(cx, 0, &name);
				let name = noun(cx, q);
				text_param(cx, 1, &name);
				summary(cx, str_summary_declare_war.get());
			}
		} else if reason == 0 || reason == 1 {
			if q == screen {
				let name = noun(cx, player);
				text_param(cx, 0, &name);
				summary(cx, str_summary_they_declare_war_on_us.get());
			}
		} else if (reason_pact..reason_alliance).contains(&reason) {
			let ally = reason - reason_pact;
			if pid == screen {
				let name = formal_name(cx, q);
				text_param(cx, 0, &name);
				let name = formal_name(cx, ally);
				text_param(cx, 1, &name);
				summary(cx, str_mutualprotectionourwar.get());
			} else if q == screen {
				let name = noun(cx, ally);
				text_param(cx, 0, &name);
				let name = noun(cx, player);
				text_param(cx, 1, &name);
				summary(cx, str_mutualprotectionwaronus.get());
			}
		} else if reason >= reason_alliance {
			let ally = reason - reason_alliance;
			if pid == screen {
				let name = formal_name(cx, ally);
				text_param(cx, 0, &name);
				let name = formal_name(cx, q);
				text_param(cx, 1, &name);
				summary(cx, str_militaryallianceourwar.get());
			} else if q == screen {
				let name = noun(cx, ally);
				text_param(cx, 0, &name);
				let name = noun(cx, player);
				text_param(cx, 1, &name);
				summary(cx, str_militaryalliancewaronus.get());
			}
		}

		for k in 1..Player::count as i32 {
			if k == pid || k == q || !in_game_id(cx.gs, cx.gs.players[at(k)].id) {
				continue;
			}
			if cx.gs.players[at(player)].alliances[at(q)] & bit(k) != 0 {
				Player::declare_war(cx, k, q, pid + reason_alliance);
			} else if cx.gs.players[at(q)].alliances[at(pid)] & bit(k) != 0 {
				Player::declare_war(cx, k, pid, q + reason_alliance);
			}
		}
		Player::recompute_landmasses(cx.gs, q, true);
		Player::recompute_landmasses(cx.gs, player, true);
		if !player_is_human(cx.gs, cx.gs.players[at(q)].id) {
			Player::cities_rush_unit(cx, q);
		}
		if !player_is_human(cx.gs, pid) {
			Player::cities_rush_unit(cx, player);
		}
	}

	/// Ends the deals between it and q: each of q's deals with it and its
	/// deals with q, from their headers on, item by item (end_deal_item),
	/// while both lists have a deal. With `count`, a deal of its that still
	/// runs counts in q's deals_broken.
	pub fn cancel_deals(cx: &mut Cx<'_>, player: i32, q: i32, count: bool) {
		let pid = cx.gs.players[at(player)].id;
		let mut a = cx.gs.players[at(q)].lists[at(pid)].head;
		let mut b = cx.gs.players[at(player)].lists[at(q)].head;
		while let (Some(an), Some(bn)) = (a, b) {
			let mut n_a = cx.gs.players[at(q)].lists[at(pid)].nodes[an].item[1];
			let [_, n_b, ends] = cx.gs.players[at(player)].lists[at(q)].nodes[bn].item;
			if count && n_b > 0 && ends > cx.gs.game.turn {
				*relation(cx.gs, 1, q, pid) += 1;
			}
			a = cx.gs.players[at(q)].lists[at(pid)].remove(an);
			b = cx.gs.players[at(player)].lists[at(q)].remove(bn);
			// A count past the nodes after its header, which only an edited
			// save gives, ends the nodes there are, as the original's skips
			// of none do.
			while n_a > 0 {
				let Some(node) = a else {
					break;
				};
				let [kind, sub, amount] = cx.gs.players[at(q)].lists[at(pid)].nodes[node].item;
				Player::end_deal_item(cx, player, q, kind, sub, amount);
				a = cx.gs.players[at(q)].lists[at(pid)].remove(node);
				n_a -= 1;
			}
			let mut n = n_b;
			while n > 0 {
				let Some(node) = b else {
					break;
				};
				let [kind, sub, amount] = cx.gs.players[at(player)].lists[at(q)].nodes[node].item;
				Player::end_deal_item(cx, q, pid, kind, sub, amount);
				b = cx.gs.players[at(player)].lists[at(q)].remove(node);
				n -= 1;
			}
		}
	}

	/// Make peace with q, clearing war state, breaking conflicting
	/// alliances/MPPs, and expiring AI deals.
	pub fn make_peace(cx: &mut Cx<'_>, player: i32, q: i32) {
		let pid = cx.gs.players[at(player)].id;
		if q <= 0 || q == pid || cx.gs.players[at(player)].at_war[at(q)] == 0 {
			return;
		}
		{
			let theirs = relation(cx.gs, 13, q, pid);
			*theirs /= 2;
			let p = &mut cx.gs.players[at(player)];
			p.relations[at(q)][Player::aggression as usize] /= 2;
			*relation(cx.gs, 14, q, pid) = 0;
			cx.gs.players[at(player)].relations[at(q)][Player::aggression_now as usize] = 0;
		}
		cx.gs.players[at(q)].at_war[at(pid)] = 0;
		cx.gs.players[at(player)].at_war[at(q)] = 0;
		if cx.gs.players[at(q)].mobilized == 1 {
			cx.gs.players[at(q)].mobilized = 0;
			Player::recompute_gains(cx.gs, q);
		}
		if cx.gs.players[at(player)].mobilized == 1 {
			cx.gs.players[at(player)].mobilized = 0;
			Player::recompute_gains(cx.gs, player);
		}
		let humans = cx.gs.game.human_players;
		if humans & bit(cx.gs.players[at(q)].id) == 0 {
			cx.gs.players[at(q)].unknown_bb0[at(pid)] = peace_grudge;
		}
		if humans & bit(pid) == 0 {
			let p = &mut cx.gs.players[at(player)];
			p.unknown_bb0[at(q)] = p.eight();
		}
		recompute_trade(cx, q, pid);
		let screen = cx.ui.screen_player();
		if pid != screen
			&& q != screen
			&& (screen_knows(cx.gs, screen, pid) || screen_knows(cx.gs, screen, q))
		{
			let name = formal_name(cx, player);
			text_param(cx, 0, &name);
			let name = formal_name(cx, q);
			text_param(cx, 1, &name);
			summary(cx, str_makepeace.get());
		}

		for k in 1..Player::count as i32 {
			if k == pid || k == q || !in_game_id(cx.gs, cx.gs.players[at(k)].id) {
				continue;
			}
			if cx.gs.players[at(player)].alliances[at(q)] & bit(k) != 0 {
				if Player::deal_holds(cx.gs, player, k, item_alliance, q) {
					*relation(cx.gs, 2, k, pid) += 1;
				}
				Player::cancel_pact(cx, player, k, item_alliance, q, true);
			} else if cx.gs.players[at(q)].alliances[at(pid)] & bit(k) != 0 {
				if Player::deal_holds(cx.gs, q, k, item_alliance, pid) {
					cx.gs.players[at(k)].relations[at(q)][relation_peace_broken as usize] += 1;
				}
				Player::cancel_pact(cx, q, k, item_alliance, pid, true);
			}
			if pact(cx.gs.players[at(player)].treaties[at(k)])
				&& cx.gs.players[at(k)].at_war[at(q)] != 0
			{
				break_pact(cx, k, q, player, k, pid);
			}
			if pact(cx.gs.players[at(q)].treaties[at(k)])
				&& cx.gs.players[at(k)].at_war[at(pid)] != 0
			{
				break_pact(cx, k, pid, q, k, q);
			}
		}
		Player::recompute_landmasses(cx.gs, q, true);
		Player::recompute_landmasses(cx.gs, player, true);
		if !player_is_human(cx.gs, cx.gs.players[at(q)].id) {
			Player::expire_deals(cx, q);
		}
		if !player_is_human(cx.gs, pid) {
			Player::expire_deals(cx, player);
		}
	}
}
