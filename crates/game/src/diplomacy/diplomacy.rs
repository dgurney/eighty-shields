//! Diplomacy queries: treaty eligibility, contacts/wars/alliances counts,
//! and trade checks.

use civ3_base::x86::bit;

use crate::diplomacy::attitude::flavors;
use crate::player::Player;
use crate::player::player_queries::array_at;
use crate::state::game::player_in_game;
use crate::state::{GameState, scenario};

// The TECH flags that enable a treaty or a trade: a mutual protection pact,
// a right of passage, a military alliance, a trade embargo, the maps and
// the communications.
const tech_pact: u32 = 0x100;
const tech_passage: u32 = 0x200;
const tech_alliance: u32 = 0x400;
const tech_embargo: u32 = 0x800;
const tech_maps: u32 = 0x8000;
const tech_communications: u32 = 0x10000;
// The TECH flag of a tech that no player trades (would_trade_tech).
const tech_untradable: u32 = 0x80000;
// The affinity a person's side takes for any tech: the mean of no flavours.
const person_affinity: i32 = 0x32;
// The treaties' bits: a mutual protection pact, a right of passage, and
// the bit tested with the pact that no code sets.
const treaty_pact: u32 = 1;
const treaty_passage: u32 = 2;
const treaty_4: u32 = 4;
// The contact's bit that the count of wars counts with its argument.
const contact_war_plotted: u32 = 0x20;
// A resource trade's bytes: 3 by player, 0x60 by GOOD record.
const trade_by_player: u32 = 3;
const trade_by_good: u32 = 0x60;

fn at(i: i32) -> usize {
	i as usize
}

fn knows(gs: &GameState, p: i32, flags: u32) -> bool {
	Player::knows_tech_with_flags(gs, p, flags)
}

/// Either knows a tech of `flags`.
fn either_knows(gs: &GameState, p: i32, q: i32, flags: u32) -> bool {
	knows(gs, p, flags) || knows(gs, q, flags)
}

/// A pact's bits of a treaty.
fn pact(treaty: u32) -> bool {
	treaty & treaty_4 != 0 || treaty & treaty_pact != 0
}

/// A byte of its resource trades. A player in the game has its trades
/// wherever the scenario has resources (Player::allocate_arrays), which is
/// when the loops below read them, but for a player a corrupt save puts in
/// the game without starting it, whose bytes read 0.
fn trade(gs: &GameState, p: i32, at_byte: u32) -> u8 {
	array_at(&gs.players[at(p)].unknown_1614, at_byte as i32).unwrap_or(0)
}

/// Whether it trades a resource with q, as trades_resource_with reads it.
pub(crate) fn trades_resource(gs: &GameState, p: i32, q: i32) -> bool {
	if gs.game.player_bits & bit(gs.players[at(q)].id) == 0 {
		return false;
	}
	let goods = gs.scenario.resource_count;
	for i in 0..goods {
		if trade(
			gs,
			p,
			(q as u32)
				.wrapping_mul(trade_by_player)
				.wrapping_add((i as u32).wrapping_mul(trade_by_good)),
		) != 0
		{
			return true;
		}
	}
	false
}

/// The map's landmasses on which both have cities. A player's array by
/// landmass that does not reach one (a player not in the game, whose start
/// gives it none, or an edited save's) has no city there, where the
/// original reads past it or through its null.
pub(crate) fn cities_on(gs: &GameState, p: i32, landmass: i32) -> i32 {
	gs.players[at(p)]
		.cities_on_landmass
		.as_deref()
		.and_then(|cities| cities.get(landmass as u32 as usize))
		.copied()
		.unwrap_or(0)
}

/// The counts' walk of the players 1 to 31 in the game.
fn in_game(gs: &GameState, q: i32) -> bool {
	player_in_game(gs, gs.players[at(q)].id)
}

impl Player {
	/// Whether it would trade `tech` with q (0x00437f80, slot 0xa4): none
	/// marked untradable, and only where each side that an AI plays likes the
	/// tech's flavours, by its civilization's, at least tech_trade_flavor_min.
	pub fn would_trade_tech(gs: &mut GameState, player: i32, tech: i32, other: i32) -> u8 {
		let record = scenario::tech(gs, tech);
		if record.flags & tech_untradable == tech_untradable {
			return 0;
		}
		let tech_flavours = record.flavours;
		// A side's affinity for the tech's flavours by its civilization's; a
		// person's takes any.
		let affinity = |gs: &GameState, id: i32, race: i32| {
			if gs.game.human_players & bit(id) != 0 {
				return person_affinity;
			}
			let civ = scenario::civilization(gs, race);
			flavors(gs).affinity(tech_flavours, civ.flavours)
		};
		let them = &gs.players[at(other)];
		let theirs = affinity(gs, them.id, them.race);
		let p = &gs.players[at(player)];
		let ours = affinity(gs, p.id, p.race);
		let least = gs.tech_trade_flavor_min;
		u8::from(ours >= least && theirs >= least)
	}

	/// The diplomacy's queries toward q: an embassy while at peace or a spy;
	/// whether a mutual protection pact, a right of passage, an alliance or an
	/// embargo against e may be signed, and whether maps or communications may
	/// be traded; a landmass with cities of both, and a resource traded; the
	/// players in the game it has contact with, is at war with, has a pact
	/// with, is allied with `ally` against, and is allied with against e.
	pub fn embassy_or_spy(&mut self, q: i32) -> bool {
		let p = self;
		(p.embassy[at(q)] != 0 && p.at_war[at(q)] == 0) || p.spy[at(q)] != 0
	}

	/// Whether it may sign a mutual protection pact with q: either knows a
	/// tech of the pact's flag, it has an embassy with q, neither has a pact
	/// with the other, and (unless `ignore_alliances`) neither has an
	/// alliance against the other.
	pub fn can_sign_pact(gs: &GameState, player: i32, q: i32, ignore_alliances: bool) -> bool {
		let p = &gs.players[at(player)];
		if !either_knows(gs, player, q, tech_pact)
			|| p.embassy[at(q)] == 0
			|| pact(p.treaties[at(q)])
		{
			return false;
		}
		if ignore_alliances {
			return true;
		}
		p.alliances[at(q)] == 0 && gs.players[at(q)].alliances[at(p.id)] == 0
	}

	/// Whether it may sign a right of passage with q: either knows a tech of
	/// its flag, an embassy, none yet. The third argument is not read.
	pub fn can_sign_passage(gs: &GameState, player: i32, q: i32, unread: i32) -> bool {
		let p = &gs.players[at(player)];
		either_knows(gs, player, q, tech_passage)
			&& p.embassy[at(q)] != 0
			&& p.treaties[at(q)] & treaty_passage == 0
	}

	/// Whether it may sign an alliance with q against e: either knows a tech
	/// of its flag, an embassy with q, no such alliance yet; and unless
	/// `ignore_wars` one of them at war with e, neither allied with the other
	/// against e, and neither with a pact with e.
	pub fn can_sign_alliance(
		gs: &GameState,
		player: i32,
		q: i32,
		e: i32,
		ignore_wars: bool,
	) -> bool {
		let p = &gs.players[at(player)];
		if !either_knows(gs, player, q, tech_alliance)
			|| p.embassy[at(q)] == 0
			|| p.alliances[at(e)] & bit(q) != 0
		{
			return false;
		}
		if ignore_wars {
			return true;
		}
		let them = &gs.players[at(q)];
		if p.at_war[at(e)] == 0 && them.at_war[at(e)] == 0 {
			return false;
		}
		if p.alliances[at(q)] & bit(e) != 0 || them.alliances[at(p.id)] & bit(e) != 0 {
			return false;
		}
		!pact(p.treaties[at(e)]) && !pact(them.treaties[at(e)])
	}

	/// Whether it may sign an embargo with q against e: either knows a tech
	/// of its flag, an embassy with q, no such embargo yet, and unless
	/// `ignore_trade` neither trades a resource with e.
	pub fn can_sign_embargo(
		gs: &GameState,
		player: i32,
		q: i32,
		e: i32,
		ignore_trade: bool,
	) -> bool {
		let p = &gs.players[at(player)];
		if !either_knows(gs, player, q, tech_embargo)
			|| p.embassy[at(q)] == 0
			|| p.embargoes[at(e)] & bit(q) != 0
		{
			return false;
		}
		if ignore_trade {
			return true;
		}
		!trades_resource(gs, player, e) && !trades_resource(gs, q, e)
	}

	/// Whether either knows a tech that allows trading maps, or
	/// communications.
	pub fn can_trade_maps(gs: &GameState, player: i32, q: i32) -> bool {
		either_knows(gs, player, q, tech_maps)
	}

	pub fn can_trade_communications(gs: &GameState, player: i32, q: i32) -> bool {
		either_knows(gs, player, q, tech_communications)
	}

	/// Whether both have cities on one of the map's landmasses (as many as
	/// map::continent_count gives).
	pub fn shares_landmass(gs: &mut GameState, player: i32, q: i32) -> bool {
		let count = gs.scenario.map.continent_count();
		for i in 0..count {
			if cities_on(gs, player, i) > 0 && cities_on(gs, q, i) > 0 {
				return true;
			}
		}
		false
	}

	/// Its treaty bits with q among `kinds` (0x0051c9a0); asked for the pact
	/// (1) or for bit 4 alone, bit 4 answers 1 by itself.
	pub fn has_treaty(&self, q: i32, kinds: u32) -> u32 {
		let treaties = self.treaties[at(q)];
		if (kinds == treaty_pact || kinds == treaty_4) && treaties & treaty_4 != 0 {
			return 1;
		}
		treaties & kinds
	}

	/// Whether it trades a resource with q, a player in the game: a byte of
	/// its trades not 0 for one of the GOOD records.
	pub fn trades_resource_with(gs: &mut GameState, player: i32, q: i32) -> bool {
		trades_resource(gs, player, q)
	}

	/// Whether it exchanges a resource with q: as trades_resource_with, the
	/// second of its bytes for q set too.
	pub fn exchanges_resource_with(gs: &mut GameState, player: i32, q: i32) -> bool {
		if gs.game.player_bits & bit(gs.players[at(q)].id) == 0 {
			return false;
		}
		let goods = gs.scenario.resource_count;
		for i in 0..goods {
			let at_byte = (q as u32)
				.wrapping_mul(trade_by_player)
				.wrapping_add((i as u32).wrapping_mul(trade_by_good));
			if trade(gs, player, at_byte) != 0 && trade(gs, player, at_byte.wrapping_add(1)) != 0 {
				return true;
			}
		}
		false
	}

	/// The players 1 to 31 in the game but itself that it has contact with.
	pub fn contact_count(gs: &mut GameState, player: i32) -> i32 {
		let p = &gs.players[at(player)];
		let mut n = 0;
		for q in 1..Player::count as i32 {
			if q != p.id && in_game(gs, q) && p.contact[at(q)] & Player::has_contact != 0 {
				n += 1;
			}
		}
		n
	}

	/// The players 1 to 31 in the game but itself that it is at war with,
	/// and with `with_plotted` those it plots war against too (contact bit
	/// 0x20).
	pub fn war_count(gs: &mut GameState, player: i32, with_plotted: bool) -> i32 {
		let p = &gs.players[at(player)];
		let mut n = 0;
		for q in 1..Player::count as i32 {
			if q == p.id || !in_game(gs, q) {
				continue;
			}
			if p.at_war[at(q)] != 0 || (with_plotted && p.contact[at(q)] & contact_war_plotted != 0)
			{
				n += 1;
			}
		}
		n
	}

	/// The players 1 to 31 in the game with whom it has a pact's bits.
	pub fn pact_count(gs: &mut GameState, player: i32) -> i32 {
		let p = &gs.players[at(player)];
		let mut n = 0;
		for q in 1..Player::count as i32 {
			if in_game(gs, q) && pact(p.treaties[at(q)]) {
				n += 1;
			}
		}
		n
	}

	/// The players 1 to 31 in the game that it is allied with ally against.
	pub fn alliances_with_count(gs: &mut GameState, player: i32, ally: i32) -> i32 {
		let p = &gs.players[at(player)];
		let mut n = 0;
		for q in 1..Player::count as i32 {
			if in_game(gs, q) && p.alliances[at(q)] & bit(ally) != 0 {
				n += 1;
			}
		}
		n
	}

	/// The players 1 to 31 in the game that it is allied with against e.
	pub fn allies_against_count(gs: &mut GameState, player: i32, e: i32) -> i32 {
		let p = &gs.players[at(player)];
		let mut n = 0;
		for q in 1..Player::count as i32 {
			if in_game(gs, q) && p.alliances[at(e)] & bit(q) != 0 {
				n += 1;
			}
		}
		n
	}
}

/// Whether a deal's item lasts over turns: the kinds 0, 1, 2, 5 and 6, and
/// gold (7) of sub-kind 0, a sum a turn (stdcall). The third argument is
/// not read.
pub fn item_lasts(kind: i32, sub_kind: i32, unread: i32) -> bool {
	match kind {
		0 | 1 | 2 | 5 | 6 => true,
		7 => sub_kind == 0,
		_ => false,
	}
}
