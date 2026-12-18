//! Diplomacy queries: treaty eligibility, contacts/wars/alliances counts,
//! and trade checks.

use civ3_base::x86::bit;

use crate::diplomacy::attitude::flavors;
use crate::player::Leader;
use crate::state::game::player_in_game;
use crate::state::{GameState, scenario};

// The TECH flags that enable a treaty or a trade: a mutual protection pact,
// a right of passage, a military alliance, a trade embargo, the maps and
// the communications.
const TECH_PACT: u32 = 0x100;
const TECH_PASSAGE: u32 = 0x200;
const TECH_ALLIANCE: u32 = 0x400;
const TECH_EMBARGO: u32 = 0x800;
const TECH_MAPS: u32 = 0x8000;
const TECH_COMMUNICATIONS: u32 = 0x10000;
// The TECH flag of a tech that no player trades (tech_permissible).
const TECH_UNTRADABLE: u32 = 0x80000;
// The affinity a person's side takes for any tech: the mean of no flavours.
const PERSON_AFFINITY: i32 = 0x32;
// The contact's bit that the count of wars counts with its argument.
const CONTACT_WAR_PLOTTED: u32 = 0x20;
// A resource trade's bytes: 3 by player, 0x60 by GOOD record.
const TRADE_BY_PLAYER: u32 = 3;
const TRADE_BY_GOOD: u32 = 0x60;

fn at(i: i32) -> usize {
	i as usize
}

fn knows(gs: &GameState, player: i32, flags: u32) -> bool {
	Leader::has_tech_flag(gs, player, flags)
}

/// Either knows a tech of `flags`.
fn either_knows(gs: &GameState, player: i32, other: i32, flags: u32) -> bool {
	knows(gs, player, flags) || knows(gs, other, flags)
}

/// A pact's bits of a treaty.
fn pact(treaty: u32) -> bool {
	treaty & Leader::TREATY_LOCKED_ALLIANCE != 0 || treaty & Leader::TREATY_PACT != 0
}

/// A byte of its resource trades. A player in the game has its trades
/// wherever the scenario has resources (Leader::allocate_arrays), which is
/// when the loops below read them.
fn trade(gs: &GameState, player: i32, at_byte: u32) -> u8 {
	gs.players[at(player)]
		.resource_trades
		.as_deref()
		.expect("a player's trades of the resources")[at_byte as i32 as usize]
}

/// Whether it trades a resource with `other`, as trades_resource_with reads it.
pub(crate) fn trades_resource(gs: &GameState, player: i32, other: i32) -> bool {
	if gs.game.active_players & bit(gs.players[at(other)].id) == 0 {
		return false;
	}
	(0..gs.scenario.resource_count).any(|i| trade(gs, player, trade_byte(other, i)) != 0)
}

/// The byte of its trades of `good` with `player`.
fn trade_byte(player: i32, good: i32) -> u32 {
	(player as u32)
		.wrapping_mul(TRADE_BY_PLAYER)
		.wrapping_add((good as u32).wrapping_mul(TRADE_BY_GOOD))
}

/// The map's landmasses on which both have cities. A player's array by
/// landmass that does not reach one (a player not in the game, whose start
/// gives it none, or an edited save's) has no city there, where the
/// original reads past it or through its null.
pub(crate) fn cities_on(gs: &GameState, player: i32, landmass: i32) -> i32 {
	gs.players[at(player)]
		.cities_on_landmass
		.as_deref()
		.and_then(|cities| cities.get(landmass as u32 as usize))
		.copied()
		.unwrap_or(0)
}

/// The counts' walk of the players 1 to 31 in the game.
fn in_game(gs: &GameState, player: i32) -> bool {
	player_in_game(gs, gs.players[at(player)].id)
}

impl Leader {
	/// Whether it would trade `tech` with `other` (0x00437f80, slot 0xa4): none
	/// marked untradable, and only where each side that an AI plays likes the
	/// tech's flavours, by its civilization's, at least tech_trade_flavor_min.
	pub fn tech_permissible(gs: &GameState, player: i32, tech: i32, other: i32) -> bool {
		let record = scenario::tech(gs, tech);
		if record.flags & TECH_UNTRADABLE == TECH_UNTRADABLE {
			return false;
		}
		let tech_flavours = record.flavours;
		// A side's affinity for the tech's flavours by its civilization's; a
		// person's takes any.
		let affinity = |gs: &GameState, id: i32, race: i32| {
			if gs.game.human_players & bit(id) != 0 {
				return PERSON_AFFINITY;
			}
			let civ = scenario::civilization(gs, race);
			flavors(gs).affinity(tech_flavours, civ.flavours)
		};
		let them = &gs.players[at(other)];
		let theirs = affinity(gs, them.id, them.race);
		let leader = &gs.players[at(player)];
		let ours = affinity(gs, leader.id, leader.race);
		let least = gs.tech_trade_flavor_min;
		ours >= least && theirs >= least
	}

	/// The diplomacy's queries toward `other`: an embassy while at peace or a spy;
	/// whether a mutual protection pact, a right of passage, an alliance or an
	/// embargo against `target` may be signed, and whether maps or communications may
	/// be traded; a landmass with cities of both, and a resource traded; the
	/// players in the game it has contact with, is at war with, has a pact
	/// with, is allied with `ally` against, and is allied with against `target`.
	pub fn has_diplomatic_connection_with(&self, player: i32) -> bool {
		(self.embassy[at(player)] != 0 && self.at_war[at(player)] == 0) || self.spy[at(player)] != 0
	}

	/// Whether it may sign a mutual protection pact with `other`: either knows a
	/// tech of the pact's flag, it has an embassy with `other`, neither has a pact
	/// with the other, and (unless `ignore_alliances`) neither has an
	/// alliance against the other.
	pub fn can_sign_mutual_protection_pact(
		gs: &GameState,
		player: i32,
		other: i32,
		ignore_alliances: bool,
	) -> bool {
		let leader = &gs.players[at(player)];
		if !either_knows(gs, player, other, TECH_PACT)
			|| leader.embassy[at(other)] == 0
			|| pact(leader.treaties[at(other)])
		{
			return false;
		}
		if ignore_alliances {
			return true;
		}
		leader.alliances[at(other)] == 0 && gs.players[at(other)].alliances[at(leader.id)] == 0
	}

	/// Whether it may sign a right of passage with `other`: either knows a tech of
	/// its flag, an embassy, none yet. The third argument is not read.
	pub fn can_sign_right_of_passage_treaty(gs: &GameState, player: i32, other: i32) -> bool {
		let leader = &gs.players[at(player)];
		either_knows(gs, player, other, TECH_PASSAGE)
			&& leader.embassy[at(other)] != 0
			&& leader.treaties[at(other)] & Leader::TREATY_PASSAGE == 0
	}

	/// Whether it may sign an alliance with `other` against `target`: either knows a tech
	/// of its flag, an embassy with `other`, no such alliance yet; and unless
	/// `ignore_wars` one of them at war with `target`, neither allied with the other
	/// against `target`, and neither with a pact with `target`.
	pub fn can_sign_military_alliance(
		gs: &GameState,
		player: i32,
		other: i32,
		target: i32,
		ignore_wars: bool,
	) -> bool {
		let leader = &gs.players[at(player)];
		if !either_knows(gs, player, other, TECH_ALLIANCE)
			|| leader.embassy[at(other)] == 0
			|| leader.alliances[at(target)] & bit(other) != 0
		{
			return false;
		}
		if ignore_wars {
			return true;
		}
		let them = &gs.players[at(other)];
		if leader.at_war[at(target)] == 0 && them.at_war[at(target)] == 0 {
			return false;
		}
		if leader.alliances[at(other)] & bit(target) != 0
			|| them.alliances[at(leader.id)] & bit(target) != 0
		{
			return false;
		}
		!pact(leader.treaties[at(target)]) && !pact(them.treaties[at(target)])
	}

	/// Whether it may sign an embargo with `other` against `target`: either knows a tech
	/// of its flag, an embassy with `other`, no such embargo yet, and unless
	/// `ignore_trade` neither trades a resource with `target`.
	pub fn can_sign_trade_embargo(
		gs: &GameState,
		player: i32,
		other: i32,
		target: i32,
		ignore_trade: bool,
	) -> bool {
		let leader = &gs.players[at(player)];
		if !either_knows(gs, player, other, TECH_EMBARGO)
			|| leader.embassy[at(other)] == 0
			|| leader.embargoes[at(target)] & bit(other) != 0
		{
			return false;
		}
		if ignore_trade {
			return true;
		}
		!trades_resource(gs, player, target) && !trades_resource(gs, other, target)
	}

	/// Whether either knows a tech that allows trading maps, or
	/// communications.
	pub fn can_trade_maps(gs: &GameState, player: i32, other: i32) -> bool {
		either_knows(gs, player, other, TECH_MAPS)
	}

	pub fn can_trade_communications(gs: &GameState, player: i32, other: i32) -> bool {
		either_knows(gs, player, other, TECH_COMMUNICATIONS)
	}

	/// Whether both have cities on one of the map's landmasses (as many as
	/// map::continent_count gives).
	pub fn shares_landmass(gs: &GameState, player: i32, other: i32) -> bool {
		(0..gs.scenario.map.continent_count())
			.any(|i| cities_on(gs, player, i) > 0 && cities_on(gs, other, i) > 0)
	}

	/// A locked alliance satisfies a request for either a mutual protection
	/// pact or a locked alliance alone, returning 1 in both cases (0x0051c9a0).
	pub fn has_treaty(&self, player: i32, kinds: u32) -> u32 {
		let treaties = self.treaties[at(player)];
		if (kinds == Leader::TREATY_PACT || kinds == Leader::TREATY_LOCKED_ALLIANCE)
			&& treaties & Leader::TREATY_LOCKED_ALLIANCE != 0
		{
			return 1;
		}
		treaties & kinds
	}

	/// Whether it trades a resource with `other`, a player in the game: a byte of
	/// its trades not 0 for one of the GOOD records.
	pub fn trades_resource_with(gs: &GameState, player: i32, other: i32) -> bool {
		trades_resource(gs, player, other)
	}

	/// The second byte of an active resource trade identifies the recipient.
	pub fn is_importing_from(gs: &GameState, player: i32, other: i32) -> bool {
		if gs.game.active_players & bit(gs.players[at(other)].id) == 0 {
			return false;
		}
		(0..gs.scenario.resource_count).any(|i| {
			let at_byte = trade_byte(other, i);
			trade(gs, player, at_byte) != 0 && trade(gs, player, at_byte.wrapping_add(1)) != 0
		})
	}

	/// The players 1 to 31 in the game but itself that it has contact with.
	pub fn num_known_civs(gs: &GameState, player: i32) -> i32 {
		let leader = &gs.players[at(player)];
		count_players(|q| {
			q != leader.id && in_game(gs, q) && leader.contact[at(q)] & Leader::HAS_CONTACT != 0
		})
	}

	/// The players 1 to 31 in the game but itself that it is at war with,
	/// and with `with_plotted` those it plots war against too (contact bit
	/// 0x20).
	pub fn num_civs_at_war_with(gs: &GameState, player: i32, with_plotted: bool) -> i32 {
		let leader = &gs.players[at(player)];
		count_players(|q| {
			q != leader.id
				&& in_game(gs, q)
				&& (leader.at_war[at(q)] != 0
					|| (with_plotted && leader.contact[at(q)] & CONTACT_WAR_PLOTTED != 0))
		})
	}

	/// The players 1 to 31 in the game with whom it has a pact's bits.
	pub fn num_mutual_protection_pacts(gs: &GameState, player: i32) -> i32 {
		let leader = &gs.players[at(player)];
		count_players(|q| in_game(gs, q) && pact(leader.treaties[at(q)]))
	}

	/// The players 1 to 31 in the game that it is allied with ally against.
	pub fn num_alliances_with(gs: &GameState, player: i32, ally: i32) -> i32 {
		let leader = &gs.players[at(player)];
		count_players(|q| in_game(gs, q) && leader.alliances[at(q)] & bit(ally) != 0)
	}

	/// The players 1 to 31 in the game that it is allied with against `target`.
	pub fn num_alliances_against(gs: &GameState, player: i32, target: i32) -> i32 {
		let leader = &gs.players[at(player)];
		count_players(|q| in_game(gs, q) && leader.alliances[at(target)] & bit(q) != 0)
	}
}

/// The players 1 to 31 for whom `counts` holds.
fn count_players(counts: impl Fn(i32) -> bool) -> i32 {
	(1..Leader::COUNT as i32).filter(|&q| counts(q)).count() as i32
}

/// Whether a deal's item lasts over turns: the kinds 0, 1, 2, 5 and 6, and
/// gold (7) of sub-kind 0, a sum a turn (stdcall). The third argument is
/// not read.
pub fn is_annual_offer(kind: i32, sub_kind: i32) -> bool {
	match kind {
		0 | 1 | 2 | 5 | 6 => true,
		7 => sub_kind == 0,
		_ => false,
	}
}
