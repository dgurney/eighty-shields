// The diplomacy's queries of a player toward another
// (civ3/include/civ3/game/player.h): what it knows of the other, the treaties
// it may sign, the counts of its contacts, wars, pacts and alliances, whether
// they share a landmass or a resource trade, and whether a deal's item lasts.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. The map's landmass count is read at
// its fields' own addresses too.

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/game.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(flavors_affinity);

namespace {

using civ3::Field;
using civ3::Player;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
// The TECH flags that enable a treaty or a trade: a mutual protection pact,
// a right of passage, a military alliance, a trade embargo, the maps and
// the communications.
constexpr uint32_t tech_pact = 0x100, tech_passage = 0x200, tech_alliance = 0x400, tech_embargo = 0x800,
                   tech_maps = 0x8000, tech_communications = 0x10000;
// The TECH flag of a tech that no player trades (would_trade_tech).
constexpr uint32_t tech_untradable = 0x80000;
// The affinity a person's side takes for any tech: the mean of no flavours.
constexpr int32_t person_affinity = 0x32;
// The treaties' bits: a mutual protection pact, a right of passage, and
// the bit tested with the pact that no code sets.
constexpr uint32_t treaty_pact = 1, treaty_passage = 2, treaty_4 = 4;
// The contact's bit that the count of wars counts with its argument.
constexpr uint32_t contact_war_plotted = 0x20;
// A resource trade's bytes: 3 by player, 0x60 by GOOD record.
constexpr uint32_t trade_by_player = 3, trade_by_good = 0x60;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, civ3::globals::players + u32(q) * player_size}; }
// Another player's field of `who`, at the players_ global of its field.
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, int32_t who) {
	return {c.mem, global + u32(q) * player_size + u32(who) * uint32_t{sizeof(T)}};
}
bool in_game(const Cpu& c, int32_t q) {
	return (civ3::the_game(c).player_bits() & bit(Field<int32_t>(c.mem, civ3::globals::players_id + u32(q) * player_size))) != 0;
}
bool knows(Cpu& c, Player p, uint32_t flags) { return civ3::direct<civ3::players::knows_tech_with_flags>(c, p, flags); }
// Either knows a tech of `flags`.
bool either_knows(Cpu& c, Player p, int32_t q, uint32_t flags) {
	return knows(c, p, flags) || knows(c, player_at(c, q), flags);
}
// A pact's bits of a treaty.
bool pact(uint32_t treaty) { return (treaty & treaty_4) || (treaty & treaty_pact); }

} // namespace

namespace civ3::players {

// An embassy with q while not at war with it, or a spy planted with it.
bool embassy_or_spy(Cpu&, Player p, int32_t q) {
	return (p.embassy()[u32(q)] && !p.at_war()[u32(q)]) || p.spy()[u32(q)];
}

// Whether it may sign a mutual protection pact with q: either knows a tech
// of the pact's flag, it has an embassy with q, neither has a pact with the
// other, and (unless `ignore_alliances`) neither has an alliance against
// the other.
bool can_sign_pact(Cpu& c, Player p, int32_t q, bool ignore_alliances) {
	if (!either_knows(c, p, q, tech_pact) || !p.embassy()[u32(q)] || pact(p.treaties()[u32(q)])) return false;
	if (ignore_alliances) return true;
	return p.alliances()[u32(q)] == 0 && others<uint32_t>(c, globals::players_alliances, q, p.id()) == 0;
}

// Whether it may sign a right of passage with q: either knows a tech of
// its flag, an embassy, none yet. The second argument is not read.
bool can_sign_passage(Cpu& c, Player p, int32_t q, int32_t) {
	return either_knows(c, p, q, tech_passage) && p.embassy()[u32(q)] && !(p.treaties()[u32(q)] & treaty_passage);
}

// Whether it may sign an alliance with q against e: either knows a tech of
// its flag, an embassy with q, no such alliance yet; and unless
// `ignore_wars` one of them at war with e, neither allied with the other
// against e, and neither with a pact with e.
bool can_sign_alliance(Cpu& c, Player p, int32_t q, int32_t e, bool ignore_wars) {
	if (!either_knows(c, p, q, tech_alliance) || !p.embassy()[u32(q)] || (p.alliances()[u32(e)] & bit(q))) return false;
	if (ignore_wars) return true;
	if (!p.at_war()[u32(e)] && !others<uint8_t>(c, globals::players_at_war, q, e)) return false;
	if ((p.alliances()[u32(q)] & bit(e)) || (others<uint32_t>(c, globals::players_alliances, q, p.id()) & bit(e)))
		return false;
	return !pact(p.treaties()[u32(e)]) && !pact(player_at(c, q).treaties()[u32(e)]);
}

// Whether it may sign an embargo with q against e: either knows a tech of
// its flag, an embassy with q, no such embargo yet, and unless
// `ignore_trade` neither trades a resource with e.
bool can_sign_embargo(Cpu& c, Player p, int32_t q, int32_t e, bool ignore_trade) {
	if (!either_knows(c, p, q, tech_embargo) || !p.embassy()[u32(q)] || (p.embargoes()[u32(e)] & bit(q))) return false;
	if (ignore_trade) return true;
	return !direct<trades_resource_with>(c, p, e) && !direct<trades_resource_with>(c, player_at(c, q), e);
}

// Whether either knows a tech that allows trading maps, or communications.
bool can_trade_maps(Cpu& c, Player p, int32_t q) { return either_knows(c, p, q, tech_maps); }
bool can_trade_communications(Cpu& c, Player p, int32_t q) { return either_knows(c, p, q, tech_communications); }

// Whether both have cities on one of the map's landmasses (as many as
// map::continent_count gives).
bool shares_landmass(Cpu& c, Player p, int32_t q) {
	const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
	const int32_t count = n ? int32_t{n}
	                        : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
	                                               u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
	const uint32_t theirs = Field<uint32_t>(c.mem, globals::players_cities_on_landmass + u32(q) * player_size);
	for (int32_t i = 0; i < count; ++i)
		if (p.cities_on_landmass()[u32(i)] > 0 && Field<int32_t>(c.mem, theirs + 4 * u32(i)) > 0) return true;
	return false;
}

// Whether it trades a resource with q, a player in the game: a byte of its
// trades not 0 for one of the GOOD records.
bool trades_resource_with(Cpu& c, Player p, int32_t q) {
	if (!(the_game(c).player_bits() & bit(Field<int32_t>(c.mem, globals::players_id + u32(q) * player_size)))) return false;
	const int32_t goods = Field<int32_t>(c.mem, globals::scenario_good_count);
	for (int32_t i = 0; i < goods; ++i)
		if (p.unknown_1614()[u32(q) * trade_by_player + u32(i) * trade_by_good]) return true;
	return false;
}

// Whether it exchanges a resource with q, a player in the game: both the
// first and the second byte of its trades not 0 for one of the GOOD records.
bool exchanges_resource_with(Cpu& c, Player p, int32_t q) {
	if (!(the_game(c).player_bits() & bit(Field<int32_t>(c.mem, globals::players_id + u32(q) * player_size)))) return false;
	const int32_t goods = Field<int32_t>(c.mem, globals::scenario_good_count);
	for (int32_t i = 0; i < goods; ++i) {
		const uint32_t at = u32(q) * trade_by_player + u32(i) * trade_by_good;
		if (p.unknown_1614()[at] && p.unknown_1614()[at + 1]) return true;
	}
	return false;
}

// The players 1 to 31 in the game but itself that it has contact with.
int32_t contact_count(Cpu& c, Player p) {
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p.id() && in_game(c, q) && (p.contact()[u32(q)] & Player::has_contact)) ++n;
	return n;
}

// The players 1 to 31 in the game but itself that it is at war with, and
// with `with_plotted` those it plots war against too (contact bit 0x20).
int32_t war_count(Cpu& c, Player p, bool with_plotted) {
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id() || !in_game(c, q)) continue;
		if (p.at_war()[u32(q)] || (with_plotted && (p.contact()[u32(q)] & contact_war_plotted))) ++n;
	}
	return n;
}

// The players 1 to 31 in the game with whom it has a pact's bits.
int32_t pact_count(Cpu& c, Player p) {
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (in_game(c, q) && pact(p.treaties()[u32(q)])) ++n;
	return n;
}

// The players 1 to 31 in the game that it is allied with ally against.
int32_t alliances_with_count(Cpu& c, Player p, int32_t ally) {
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (in_game(c, q) && (p.alliances()[u32(q)] & bit(ally))) ++n;
	return n;
}

// The players 1 to 31 in the game that it is allied with against e.
int32_t allies_against_count(Cpu& c, Player p, int32_t e) {
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (in_game(c, q) && (p.alliances()[u32(e)] & bit(q))) ++n;
	return n;
}

bool would_trade_tech(Cpu& c, Player p, int32_t tech, int32_t other) {
	const civ3::Scenario s = civ3::the_scenario(c);
	const auto record = [&] { return civ3::biq::Tech(c, s.techs().get() + u32(tech) * civ3::elem_size<civ3::biq::Tech>); };
	if ((record().flags() & tech_untradable) == tech_untradable) return false;
	// A side's affinity for the tech's flavours by its civilization's; a
	// person's takes any.
	const auto affinity = [&](int32_t id, int32_t race) {
		if (civ3::the_game(c).human_players() & bit(id)) return person_affinity;
		const uint32_t civ = s.civilizations().get() + u32(race) * civ3::elem_size<civ3::biq::Civilization>;
		return static_cast<int32_t>(civ3::call_method(c, civ3_flavors_affinity, s.flavors().get(),
		                                              {record().flavours(), civ3::biq::Civilization(c, civ).flavours()}));
	};
	const int32_t theirs = affinity(others<int32_t>(c, civ3::globals::players_id, other, 0).get(),
	                                others<int32_t>(c, civ3::globals::players_race, other, 0).get());
	const int32_t ours = affinity(p.id(), p.race());
	const int32_t least = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::tech_trade_flavor_min));
	return ours >= least && theirs >= least;
}

uint32_t has_treaty(Cpu&, Player p, int32_t q, uint32_t kinds) {
	const uint32_t treaties = p.treaties()[static_cast<uint32_t>(q)];
	if ((kinds == treaty_pact || kinds == treaty_4) && (treaties & treaty_4)) return 1;
	return treaties & kinds;
}

} // namespace civ3::players

namespace civ3::diplomacy {

// Whether a deal's item lasts over turns: the kinds 0, 1, 2, 5 and 6, and
// gold (7) of sub-kind 0, a sum a turn. The third argument is not read.
bool item_lasts(Cpu&, int32_t kind, int32_t sub_kind, int32_t) {
	switch (kind) {
	case 0: case 1: case 2: case 5: case 6: return true;
	case 7: return sub_kind == 0;
	default: return false;
	}
}

} // namespace civ3::diplomacy

CIV3_ADAPTER(player_has_treaty, civ3::players::has_treaty);
CIV3_ADAPTER(player_would_trade_tech, civ3::players::would_trade_tech);
CIV3_ADAPTER(player_embassy_or_spy, civ3::players::embassy_or_spy);
CIV3_ADAPTER(player_can_sign_pact, civ3::players::can_sign_pact);
CIV3_ADAPTER(player_can_sign_passage, civ3::players::can_sign_passage);
CIV3_ADAPTER(player_can_sign_alliance, civ3::players::can_sign_alliance);
CIV3_ADAPTER(player_can_sign_embargo, civ3::players::can_sign_embargo);
CIV3_ADAPTER(player_can_trade_maps, civ3::players::can_trade_maps);
CIV3_ADAPTER(player_can_trade_communications, civ3::players::can_trade_communications);
CIV3_ADAPTER(player_shares_landmass, civ3::players::shares_landmass);
CIV3_ADAPTER(player_trades_resource_with, civ3::players::trades_resource_with);
CIV3_ADAPTER(player_exchanges_resource_with, civ3::players::exchanges_resource_with);
CIV3_ADAPTER(player_contact_count, civ3::players::contact_count);
CIV3_ADAPTER(player_war_count, civ3::players::war_count);
CIV3_ADAPTER(player_pact_count, civ3::players::pact_count);
CIV3_ADAPTER(player_alliances_with_count, civ3::players::alliances_with_count);
CIV3_ADAPTER(player_allies_against_count, civ3::players::allies_against_count);
CIV3_ADAPTER(diplomacy_item_lasts, civ3::diplomacy::item_lasts);
