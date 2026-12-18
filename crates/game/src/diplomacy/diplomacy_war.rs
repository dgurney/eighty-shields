//! Contact, war declarations, deal cancellation, and peace treaties.

use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;

use crate::audio_policy::update_build_music;
use crate::biq::unit_type::UnitPrototype;
use crate::interface::NoticeAction;
use crate::map::Civ3World;
use crate::map::map::neighbor_offset;
use crate::net::multiplayer::is_multiplayer;
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_unit, map, scenario};
use crate::unit::{Unit, UnitRef};

const STR_MAKEPEACE: &[u8] = b"MAKEPEACE";
const STR_MILITARYALLIANCEOURWAR: &[u8] = b"MILITARYALLIANCEOURWAR";
const STR_MILITARYALLIANCEWARONUS: &[u8] = b"MILITARYALLIANCEWARONUS";
const STR_MUTUALPROTECTIONOURWAR: &[u8] = b"MUTUALPROTECTIONOURWAR";
const STR_MUTUALPROTECTIONWARONUS: &[u8] = b"MUTUALPROTECTIONWARONUS";
const STR_SUMMARY_DECLARE_WAR: &[u8] = b"SUMMARY_DECLARE_WAR";
const STR_SUMMARY_THEY_DECLARE_WAR_ON_US: &[u8] = b"SUMMARY_THEY_DECLARE_WAR_ON_US";

const NONE: i32 = -1;
// War preserves contact and military maps.
const CONTACT_WAR_CLEARS: u32 = 0x3e;
// The network's kinds of a diplomatic change (mp_send_set_history): contact,
// the AI's contact bit and war.
const MP_CONTACT: i32 = 1;
const MP_FIRST_MEETING: i32 = Leader::FIRST_MEETING_PENDING as i32;
const MP_WAR: i32 = 0x3e;
// The threat of a player's units in another's territory (intruder_threat) from
// which, without a right of passage, a war counts their incursion.
const THREAT_LARGE: i32 = 0x200;
// The wait an AI sets after meeting a person (contact_cooldown).
const CONTACT_WAIT: i32 = 0x20;
// The war's reasons that a third player's alliance or pact brings: the
// ally's id plus 0x22, or plus 2.
const REASON_ALLIANCE: i32 = 0x22;
const REASON_PACT: i32 = 2;
// Starting an unprovoked war against a friend costs the aggressor more
// weariness. The victim gets war happiness.
const WEARINESS_GRACIOUS: i32 = 60;
const WEARINESS_POLITE: i32 = 30;
const WEARINESS_VICTIM: i32 = 30;
// The player making peace gets the delay from its vtable slot 0x9c.
const MIN_TURNS_BEFORE_WAR: i32 = 8;
// A deal's item kinds the peace breaks: a treaty (of sub-kind 1, a mutual
// protection pact) and an alliance.
const ITEM_TREATY: i32 = 0;
const ITEM_ALLIANCE: i32 = 1;
const ITEM_PACT: i32 = 1;

fn at(i: i32) -> usize {
	i as usize
}

fn in_game_id(gs: &GameState, id: i32) -> bool {
	gs.game.active_players & bit(id) != 0
}

fn relation(gs: &mut GameState, slot: u32, player: i32, who: i32) -> &mut i32 {
	&mut gs.players[at(player)].relations[at(who)][slot as usize]
}

/// The territory of a unit's tile.
fn territory_of(gs: &GameState, unit_ref: UnitRef) -> i32 {
	let unit = &gs.units[unit_ref];
	let t = map::tile_at(gs, unit.x, unit.y);
	i32::from(gs.tiles[t].territory())
}

/// A unit's owner as `viewer` sees it: none (0) for one of hidden
/// nationality of another (the war's own test leaves out the barbarians'
/// check).
fn seen_owner(gs: &GameState, unit: UnitRef, viewer: i32, check_barbarians: bool) -> i32 {
	let owner = gs.units[unit].owner;
	if Unit::has_ability(gs, unit, UnitPrototype::HIDDEN_NATIONALITY as i32)
		&& viewer != -1
		&& (!check_barbarians || viewer != 0)
		&& viewer != owner
	{
		return 0;
	}
	owner
}

/// Whether a screen's player sees what happens between it and `other`: an
/// embassy with it while not at war, or a spy (players::has_diplomatic_connection_with,
/// inlined).
fn screen_knows(gs: &GameState, screen: i32, player: i32) -> bool {
	let s = &gs.players[at(screen)];
	(s.embassy[at(player)] != 0 && s.at_war[at(player)] == 0) || s.spy[at(player)] != 0
}

fn text_param(cx: &mut Cx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

fn formal_name(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
	Leader::civ_formal_name(cx, player)
}

fn noun(cx: &mut Cx<'_>, player: i32) -> Vec<u8> {
	Leader::civ_noun(cx, player)
}

fn summary(cx: &mut Cx<'_>, text: &[u8]) {
	cx.ui.notice(cx.gs, cx.es, text, NoticeAction::None);
}

fn recompute_trade(cx: &mut Cx<'_>, player: i32, other: i32) {
	PathManager::compute_city_net(cx, player, true, false, NONE);
	PathManager::compute_city_net(cx, other, true, false, NONE);
	PathManager::recompute_all_trade(cx, false);
}

/// A unit that its owner's war may bring a pact's war over, as the peace
/// tests it: of attack or defence, or of bombard, or of the military
/// ability.
fn military(gs: &GameState, unit: UnitRef) -> bool {
	if Unit::attack_strength(gs, unit) > 0 || Unit::defence_strength(gs, unit) > 0 {
		return true;
	}
	let bombard = scenario::unit_type(gs, gs.units[unit].r#type).bombard_strength;
	if bombard > 0 && !Unit::has_ability(gs, unit, UnitPrototype::CRUISE_MISSILE as i32) {
		return true;
	}
	if Unit::has_ability(gs, unit, UnitPrototype::NUCLEAR as i32) {
		return true;
	}
	scenario::unit_type(gs, gs.units[unit].r#type).bombard_strength > 0
		&& Unit::has_ability(gs, unit, UnitPrototype::CRUISE_MISSILE as i32)
}

/// A military unit of `enemy`'s in k's territory that k sees, whose deal of
/// a pact `holder` has with k is broken, counted in `owner`'s relation
/// toward `toward`.
fn break_pact(cx: &mut Cx<'_>, k: i32, enemy: i32, holder: i32, owner: i32, toward: i32) {
	let gs = &*cx.gs;
	let intruder = (0..=gs.unit_list.last)
		.filter_map(|id| find_unit(gs, id))
		.any(|u| {
			seen_owner(gs, u, k, true) == enemy
				&& Unit::is_visible_to(gs, u, k, 1)
				&& military(gs, u)
				&& territory_of(gs, u) == k
		});
	if !intruder {
		return;
	}
	if Leader::deal_giving_to_still_locked(cx.gs, holder, k, ITEM_TREATY, ITEM_PACT) {
		*relation(cx.gs, Leader::MILITARY_PACTS_BROKEN, owner, toward) += 1;
	}
	Leader::end_deal_giving_to(cx, holder, k, ITEM_TREATY, ITEM_PACT, true);
}

fn pact(treaty: u32) -> bool {
	treaty & Leader::TREATY_LOCKED_ALLIANCE != 0 || treaty & Leader::TREATY_PACT != 0
}

impl Leader {
	/// Contact, war and peace with `other`: whether their units meet, the contact
	/// that makes (unless `local`, through the network in a network game), war
	/// for a reason (its own, or a pact's or an alliance's with a third
	/// player), the end of their deals (`count`: in `other`'s relation of deals
	/// broken) and peace.
	///
	/// Establish contact with `other` if `player` sees one of `other`'s units or has a unit
	/// adjacent to `other`'s territory.
	pub fn check_met(cx: &mut Cx<'_>, player: i32, other: i32) {
		let pid = cx.gs.players[at(player)].id;
		if !player_is_human(cx.gs, pid) && player_is_human(cx.gs, cx.gs.players[at(other)].id) {
			Leader::check_met(cx, other, pid);
			return;
		}
		let gs = &*cx.gs;
		// One of `other`'s units that it sees on a tile it sees, or one of its own
		// on or next to `other`'s territory.
		let meets = |unit: UnitRef| {
			if seen_owner(gs, unit, pid, true) == other {
				if !Unit::is_visible_to(gs, unit, pid, 0) {
					return false;
				}
				let (x, y) = (gs.units[unit].x, gs.units[unit].y);
				let tile = &gs.tiles[map::tile_at(gs, x, y)];
				let seen =
					tile.visible[0] | tile.visible[1] | tile.visible[2] | tile.visible_by_recon;
				return seen & bit(pid) != 0;
			}
			if seen_owner(gs, unit, other, true) != pid {
				return false;
			}
			(0..9).any(|k| {
				let (dx, dy) = neighbor_offset(k);
				let map = &gs.scenario.map;
				let x = map.wrap_x(gs.units[unit].x + dx);
				let mut y = gs.units[unit].y + dy;
				let height = map.height;
				if map.wrap_flags & Civ3World::WRAPS_Y != 0 {
					if y < 0 {
						y += height;
					} else if y >= height {
						y -= height;
					}
				}
				if x < 0 || x >= map.width || y < 0 || y >= height {
					return false;
				}
				let t = map.tile_at(gs, x, y);
				i32::from(gs.tiles[t].territory()) == other
			})
		};
		let met = (0..=gs.unit_list.last)
			.filter_map(|id| find_unit(gs, id))
			.any(meets);
		if met {
			Leader::meet_civ(cx, player, other, false);
		}
	}

	/// Contact with `other`, both ways, and the AI's wish to meet on each AI's
	/// side; in a network game with a person in it, unless `local`, through
	/// the network. Between a person and an AI, the AI waits before meeting
	/// it.
	pub fn meet_civ(cx: &mut Cx<'_>, player: i32, other: i32, local: bool) {
		let pid = cx.gs.players[at(player)].id;
		if pid == cx.ui.screen_player() {
			update_build_music(cx);
		}
		if other <= 0
			|| other == pid
			|| cx.gs.players[at(player)].contact[at(other)] & Leader::HAS_CONTACT != 0
		{
			return;
		}
		let networked = |gs: &GameState| {
			is_multiplayer(gs)
				&& !local
				&& (player_is_human(gs, pid) || player_is_human(gs, gs.players[at(other)].id))
		};
		if networked(cx.gs) {
			cx.ui
				.send_set_history(cx.gs, cx.es, pid, other, MP_CONTACT, 0);
			cx.ui
				.send_set_history(cx.gs, cx.es, other, pid, MP_CONTACT, 0);
		} else {
			cx.gs.players[at(player)].contact[at(other)] |= Leader::HAS_CONTACT;
			cx.gs.players[at(other)].contact[at(pid)] |= Leader::HAS_CONTACT;
		}
		if !player_is_human(cx.gs, pid) {
			if networked(cx.gs) {
				cx.ui
					.send_set_history(cx.gs, cx.es, pid, other, MP_FIRST_MEETING, 0);
			} else {
				cx.gs.players[at(player)].contact[at(other)] |= Leader::FIRST_MEETING_PENDING;
			}
		}
		if !player_is_human(cx.gs, cx.gs.players[at(other)].id) {
			if networked(cx.gs) {
				cx.ui
					.send_set_history(cx.gs, cx.es, other, pid, MP_FIRST_MEETING, 0);
			} else {
				cx.gs.players[at(other)].contact[at(pid)] |= Leader::FIRST_MEETING_PENDING;
			}
		}
		let ours = player_is_human(cx.gs, pid);
		let theirs = player_is_human(cx.gs, cx.gs.players[at(other)].id);
		if !ours && theirs {
			cx.gs.players[at(player)].contact_cooldown[at(other)] = CONTACT_WAIT;
		} else if ours && !theirs {
			cx.gs.players[at(other)].contact_cooldown[at(pid)] = CONTACT_WAIT;
		}
	}

	/// Declare war on `other` (reason: 0/1 own, 2..0x21 MPP with reason-2, >=0x22
	/// alliance with reason-0x22).
	pub fn declare_war(cx: &mut Cx<'_>, player: i32, other: i32, reason: i32) {
		let pid = cx.gs.players[at(player)].id;
		if other <= 0 || other == pid || cx.gs.players[at(player)].at_war[at(other)] != 0 {
			return;
		}
		Leader::meet_civ(cx, player, other, false);
		if cx.gs.players[at(player)].treaties[at(other)] & Leader::TREATY_PASSAGE != 0
			|| cx.gs.players[at(other)].intruder_threat[at(pid)] >= THREAT_LARGE
		{
			let gs = &*cx.gs;
			let intruder = (0..=gs.unit_list.last)
				.filter_map(|id| find_unit(gs, id))
				.any(|u| {
					seen_owner(gs, u, other, false) == pid
						&& Unit::is_visible_to(gs, u, other, 0)
						&& territory_of(gs, u) == other
				});
			if intruder {
				*relation(cx.gs, Leader::PASSAGE_VIOLATIONS, other, pid) += 1;
			}
		}
		*relation(cx.gs, Leader::WARS_DECLARED_ON_US, other, pid) += 1;
		cx.gs.players[at(other)].at_war[at(pid)] = 1;
		cx.gs.players[at(player)].at_war[at(other)] = 1;
		if is_multiplayer(cx.gs)
			&& (player_is_human(cx.gs, pid) || player_is_human(cx.gs, cx.gs.players[at(other)].id))
		{
			cx.ui.send_set_history(cx.gs, cx.es, other, pid, MP_WAR, 1);
			cx.ui.send_set_history(cx.gs, cx.es, pid, other, MP_WAR, 1);
		} else {
			cx.gs.players[at(other)].contact[at(pid)] &= !CONTACT_WAR_CLEARS;
			cx.gs.players[at(player)].contact[at(other)] &= !CONTACT_WAR_CLEARS;
		}
		cx.gs.players[at(other)].intruder_threat[at(pid)] = 0;
		cx.gs.players[at(player)].intruder_threat[at(other)] = 0;
		if reason == 0
			&& cx.gs.players[at(player)].relations[at(other)][Leader::SPIES_CAUGHT as usize] == 0
		{
			let mood = Leader::ai_anger_at_level(cx.gs, player, other, false);
			let weariness = &mut cx.gs.players[at(player)].war_weariness_by_player[at(other)];
			match mood {
				0 => *weariness += WEARINESS_GRACIOUS,
				1 => *weariness += WEARINESS_POLITE,
				_ => {}
			}
			cx.gs.players[at(other)].war_weariness_by_player[at(pid)] -= WEARINESS_VICTIM;
		}
		if !player_is_human(cx.gs, cx.gs.players[at(other)].id) {
			// The other leader's minimum turns before peace, inlined: 8 times the mean of the
			// first relation fields both ways.
			let their_id = cx.gs.players[at(other)].id;
			let theirs = *relation(cx.gs, Leader::WARS_DECLARED_ON_US, pid, their_id);
			let ours = *relation(cx.gs, Leader::WARS_DECLARED_ON_US, other, pid);
			let mean = (theirs + ours + 1) / 2;
			cx.gs.players[at(other)].war_peace_cooldown[at(pid)] = mean * 8;
		}
		if !player_is_human(cx.gs, pid) {
			let score = Leader::ai_min_turns_before_peace(cx.gs, player, other);
			cx.gs.players[at(player)].war_peace_cooldown[at(other)] = score;
		}
		Leader::end_all_deals(cx, player, other, true);
		recompute_trade(cx, other, pid);

		let screen = cx.ui.screen_player();
		if pid != screen && screen != other {
			if screen_knows(cx.gs, screen, pid) || screen_knows(cx.gs, screen, other) {
				let name = formal_name(cx, player);
				text_param(cx, 0, &name);
				let name = noun(cx, other);
				text_param(cx, 1, &name);
				summary(cx, STR_SUMMARY_DECLARE_WAR);
			}
		} else if reason == 0 || reason == 1 {
			if other == screen {
				let name = noun(cx, player);
				text_param(cx, 0, &name);
				summary(cx, STR_SUMMARY_THEY_DECLARE_WAR_ON_US);
			}
		} else if (REASON_PACT..REASON_ALLIANCE).contains(&reason) {
			let ally = reason - REASON_PACT;
			if pid == screen {
				let name = formal_name(cx, other);
				text_param(cx, 0, &name);
				let name = formal_name(cx, ally);
				text_param(cx, 1, &name);
				summary(cx, STR_MUTUALPROTECTIONOURWAR);
			} else if other == screen {
				let name = noun(cx, ally);
				text_param(cx, 0, &name);
				let name = noun(cx, player);
				text_param(cx, 1, &name);
				summary(cx, STR_MUTUALPROTECTIONWARONUS);
			}
		} else if reason >= REASON_ALLIANCE {
			let ally = reason - REASON_ALLIANCE;
			if pid == screen {
				let name = formal_name(cx, ally);
				text_param(cx, 0, &name);
				let name = formal_name(cx, other);
				text_param(cx, 1, &name);
				summary(cx, STR_MILITARYALLIANCEOURWAR);
			} else if other == screen {
				let name = noun(cx, ally);
				text_param(cx, 0, &name);
				let name = noun(cx, player);
				text_param(cx, 1, &name);
				summary(cx, STR_MILITARYALLIANCEWARONUS);
			}
		}

		for k in 1..Leader::COUNT as i32 {
			if k == pid || k == other || !in_game_id(cx.gs, cx.gs.players[at(k)].id) {
				continue;
			}
			if cx.gs.players[at(player)].alliances[at(other)] & bit(k) != 0 {
				Leader::declare_war(cx, k, other, pid + REASON_ALLIANCE);
			} else if cx.gs.players[at(other)].alliances[at(pid)] & bit(k) != 0 {
				Leader::declare_war(cx, k, pid, other + REASON_ALLIANCE);
			}
		}
		Leader::ai_update_strategy(cx.gs, other, true);
		Leader::ai_update_strategy(cx.gs, player, true);
		if !player_is_human(cx.gs, cx.gs.players[at(other)].id) {
			Leader::ai_prepare_for_war(cx, other);
		}
		if !player_is_human(cx.gs, pid) {
			Leader::ai_prepare_for_war(cx, player);
		}
	}

	/// Ends the deals between it and `other`: each of `other`'s deals with it and its
	/// deals with `other`, from their headers on, item by item (stop_deal),
	/// while both lists have a deal. With `count`, a deal of its that still
	/// runs counts in `other`'s deals_broken.
	pub fn end_all_deals(cx: &mut Cx<'_>, player: i32, other: i32, count: bool) {
		let pid = cx.gs.players[at(player)].id;
		let mut their_next = cx.gs.players[at(other)].active_deals[at(pid)].head;
		let mut our_next = cx.gs.players[at(player)].active_deals[at(other)].head;
		while let (Some(their_header), Some(our_header)) = (their_next, our_next) {
			let their_count =
				cx.gs.players[at(other)].active_deals[at(pid)].nodes[their_header].item[1];
			let [_, our_count, ends] =
				cx.gs.players[at(player)].active_deals[at(other)].nodes[our_header].item;
			if count && our_count > 0 && ends > cx.gs.game.turn {
				*relation(cx.gs, Leader::DEALS_BROKEN, other, pid) += 1;
			}
			their_next = cx.gs.players[at(other)].active_deals[at(pid)].delete(their_header);
			our_next = cx.gs.players[at(player)].active_deals[at(other)].delete(our_header);
			// A count past the nodes after its header, which only an edited
			// save gives, ends the nodes there are, as the original's skips
			// of none do.
			for _ in 0..their_count {
				let Some(node) = their_next else {
					break;
				};
				let [kind, sub, amount] =
					cx.gs.players[at(other)].active_deals[at(pid)].nodes[node].item;
				Leader::stop_deal(cx, player, other, kind, sub, amount);
				their_next = cx.gs.players[at(other)].active_deals[at(pid)].delete(node);
			}
			for _ in 0..our_count {
				let Some(node) = our_next else {
					break;
				};
				let [kind, sub, amount] =
					cx.gs.players[at(player)].active_deals[at(other)].nodes[node].item;
				Leader::stop_deal(cx, other, pid, kind, sub, amount);
				our_next = cx.gs.players[at(player)].active_deals[at(other)].delete(node);
			}
		}
	}

	/// Make peace with `other`, clearing war state, breaking conflicting
	/// alliances/MPPs, and expiring AI deals.
	pub fn make_peace(cx: &mut Cx<'_>, player: i32, other: i32) {
		let pid = cx.gs.players[at(player)].id;
		if other <= 0 || other == pid || cx.gs.players[at(player)].at_war[at(other)] == 0 {
			return;
		}
		{
			let theirs = relation(cx.gs, Leader::AGGRESSION, other, pid);
			*theirs /= 2;
			let leader = &mut cx.gs.players[at(player)];
			leader.relations[at(other)][Leader::AGGRESSION as usize] /= 2;
			*relation(cx.gs, Leader::AGGRESSION_NOW, other, pid) = 0;
			cx.gs.players[at(player)].relations[at(other)][Leader::AGGRESSION_NOW as usize] = 0;
		}
		cx.gs.players[at(other)].at_war[at(pid)] = 0;
		cx.gs.players[at(player)].at_war[at(other)] = 0;
		if cx.gs.players[at(other)].mobilized == 1 {
			cx.gs.players[at(other)].mobilized = 0;
			Leader::all_city_yield(cx.gs, other);
		}
		if cx.gs.players[at(player)].mobilized == 1 {
			cx.gs.players[at(player)].mobilized = 0;
			Leader::all_city_yield(cx.gs, player);
		}
		let humans = cx.gs.game.human_players;
		if humans & bit(cx.gs.players[at(other)].id) == 0 {
			cx.gs.players[at(other)].war_peace_cooldown[at(pid)] = MIN_TURNS_BEFORE_WAR;
		}
		if humans & bit(pid) == 0 {
			cx.gs.players[at(player)].war_peace_cooldown[at(other)] = MIN_TURNS_BEFORE_WAR;
		}
		recompute_trade(cx, other, pid);
		let screen = cx.ui.screen_player();
		if pid != screen
			&& other != screen
			&& (screen_knows(cx.gs, screen, pid) || screen_knows(cx.gs, screen, other))
		{
			let name = formal_name(cx, player);
			text_param(cx, 0, &name);
			let name = formal_name(cx, other);
			text_param(cx, 1, &name);
			summary(cx, STR_MAKEPEACE);
		}

		for k in 1..Leader::COUNT as i32 {
			if k == pid || k == other || !in_game_id(cx.gs, cx.gs.players[at(k)].id) {
				continue;
			}
			if cx.gs.players[at(player)].alliances[at(other)] & bit(k) != 0 {
				if Leader::deal_giving_to_still_locked(cx.gs, player, k, ITEM_ALLIANCE, other) {
					*relation(cx.gs, Leader::MILITARY_PACTS_BROKEN, k, pid) += 1;
				}
				Leader::end_deal_giving_to(cx, player, k, ITEM_ALLIANCE, other, true);
			} else if cx.gs.players[at(other)].alliances[at(pid)] & bit(k) != 0 {
				if Leader::deal_giving_to_still_locked(cx.gs, other, k, ITEM_ALLIANCE, pid) {
					cx.gs.players[at(k)].relations[at(other)]
						[Leader::MILITARY_PACTS_BROKEN as usize] += 1;
				}
				Leader::end_deal_giving_to(cx, other, k, ITEM_ALLIANCE, pid, true);
			}
			if pact(cx.gs.players[at(player)].treaties[at(k)])
				&& cx.gs.players[at(k)].at_war[at(other)] != 0
			{
				break_pact(cx, k, other, player, k, pid);
			}
			if pact(cx.gs.players[at(other)].treaties[at(k)])
				&& cx.gs.players[at(k)].at_war[at(pid)] != 0
			{
				break_pact(cx, k, pid, other, k, other);
			}
		}
		Leader::ai_update_strategy(cx.gs, other, true);
		Leader::ai_update_strategy(cx.gs, player, true);
		if !player_is_human(cx.gs, cx.gs.players[at(other)].id) {
			Leader::ai_deal_upkeep(cx, other);
		}
		if !player_is_human(cx.gs, pid) {
			Leader::ai_deal_upkeep(cx, player);
		}
	}
}
