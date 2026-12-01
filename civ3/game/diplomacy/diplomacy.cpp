// Diplomacy queries: treaty eligibility, contacts/wars/alliances counts, and trade checks.

#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/game.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::Player;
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

bool knows(civ3::GameState& rules_state, Player* p, uint32_t flags) { return p->knows_tech_with_flags(rules_state, flags); }
// Either knows a tech of `flags`.
bool either_knows(civ3::GameState& rules_state, Player* p, int32_t q, uint32_t flags) {
	return knows(rules_state, p, flags) || knows(rules_state, civ3::player(rules_state, q), flags);
}
// A pact's bits of a treaty.
bool pact(uint32_t treaty) { return (treaty & treaty_4) || (treaty & treaty_pact); }

} // namespace

// An embassy with q while not at war with it, or a spy planted with it.
bool civ3::Player::embassy_or_spy(int32_t q) {
	Player* p = this;
	return (p->embassy[q] && !p->at_war[q]) || p->spy[q];
}

// Whether it may sign a mutual protection pact with q: either knows a tech
// of the pact's flag, it has an embassy with q, neither has a pact with the
// other, and (unless `ignore_alliances`) neither has an alliance against
// the other.
bool civ3::Player::can_sign_pact(civ3::GameState& rules_state, int32_t q, bool ignore_alliances) {
	Player* p = this;
	if (!either_knows(rules_state, p, q, tech_pact) || !p->embassy[q] || pact(p->treaties[q])) return false;
	if (ignore_alliances) return true;
	return p->alliances[q] == 0 && civ3::player(rules_state, q)->alliances[p->id] == 0;
}

// Whether it may sign a right of passage with q: either knows a tech of
// its flag, an embassy, none yet. The second argument is not read.
bool civ3::Player::can_sign_passage(civ3::GameState& rules_state, int32_t q, int32_t) {
	Player* p = this;
	return either_knows(rules_state, p, q, tech_passage) && p->embassy[q] && !(p->treaties[q] & treaty_passage);
}

// Whether it may sign an alliance with q against e: either knows a tech of
// its flag, an embassy with q, no such alliance yet; and unless
// `ignore_wars` one of them at war with e, neither allied with the other
// against e, and neither with a pact with e.
bool civ3::Player::can_sign_alliance(civ3::GameState& rules_state, int32_t q, int32_t e, bool ignore_wars) {
	Player* p = this;
	if (!either_knows(rules_state, p, q, tech_alliance) || !p->embassy[q] || (p->alliances[e] & civ3::bit(q))) return false;
	if (ignore_wars) return true;
	if (!p->at_war[e] && !civ3::player(rules_state, q)->at_war[e]) return false;
	if ((p->alliances[q] & civ3::bit(e)) || (civ3::player(rules_state, q)->alliances[p->id] & civ3::bit(e)))
		return false;
	return !pact(p->treaties[e]) && !pact(civ3::player(rules_state, q)->treaties[e]);
}

// Whether it may sign an embargo with q against e: either knows a tech of
// its flag, an embassy with q, no such embargo yet, and unless
// `ignore_trade` neither trades a resource with e.
bool civ3::Player::can_sign_embargo(civ3::GameState& rules_state, int32_t q, int32_t e, bool ignore_trade) {
	Player* p = this;
	if (!either_knows(rules_state, p, q, tech_embargo) || !p->embassy[q] || (p->embargoes[e] & civ3::bit(q))) return false;
	if (ignore_trade) return true;
	return !p->trades_resource_with(rules_state, e) && !civ3::player(rules_state, q)->trades_resource_with(rules_state, e);
}

// Whether either knows a tech that allows trading maps, or communications.
bool civ3::Player::can_trade_maps(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	return either_knows(rules_state, p, q, tech_maps);
}

bool civ3::Player::can_trade_communications(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	return either_knows(rules_state, p, q, tech_communications);
}

// Whether both have cities on one of the map's landmasses (as many as
// map::continent_count gives).
bool civ3::Player::shares_landmass(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	const uint16_t n = rules_state.scenario.map.stored_continent_count;
	const int32_t count = n ? int32_t{n}
	                        : static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.map.landmasses.last) -
	                                               static_cast<uint32_t>(rules_state.scenario.map.landmasses.free_count) + 1);
	auto&& theirs = civ3::player(rules_state, q)->cities_on_landmass;
	for (int32_t i = 0; i < count; ++i)
		if (p->cities_on_landmass[i] > 0 && theirs[i] > 0) return true;
	return false;
}

// Whether it trades a resource with q, a player in the game: a byte of its
// trades not 0 for one of the GOOD records.
bool civ3::Player::trades_resource_with(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	if (!(rules_state.game.player_bits & civ3::bit(civ3::player(rules_state, q)->id))) return false;
	const int32_t goods = rules_state.scenario.resource_count;
	for (int32_t i = 0; i < goods; ++i)
		if (p->unknown_1614[static_cast<int32_t>(static_cast<uint32_t>(q) * trade_by_player + static_cast<uint32_t>(i) * trade_by_good)]) return true;
	return false;
}

// Whether it exchanges a resource with q, a player in the game: both the
// first and the second byte of its trades not 0 for one of the GOOD records.
bool civ3::Player::exchanges_resource_with(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	if (!(rules_state.game.player_bits & civ3::bit(civ3::player(rules_state, q)->id))) return false;
	const int32_t goods = rules_state.scenario.resource_count;
	for (int32_t i = 0; i < goods; ++i) {
		const uint32_t at = static_cast<uint32_t>(q) * trade_by_player + static_cast<uint32_t>(i) * trade_by_good;
		if (p->unknown_1614[static_cast<int32_t>(at)] && p->unknown_1614[static_cast<int32_t>(at + 1)]) return true;
	}
	return false;
}

// The players 1 to 31 in the game but itself that it has contact with.
int32_t civ3::Player::contact_count(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (q != p->id && civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && (p->contact[q] & Player::has_contact)) ++n;
	return n;
}

// The players 1 to 31 in the game but itself that it is at war with, and
// with `with_plotted` those it plots war against too (contact bit 0x20).
int32_t civ3::Player::war_count(civ3::GameState& rules_state, bool with_plotted) {
	Player* p = this;
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p->id || !civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id)) continue;
		if (p->at_war[q] || (with_plotted && (p->contact[q] & contact_war_plotted))) ++n;
	}
	return n;
}

// The players 1 to 31 in the game with whom it has a pact's bits.
int32_t civ3::Player::pact_count(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && pact(p->treaties[q])) ++n;
	return n;
}

// The players 1 to 31 in the game that it is allied with ally against.
int32_t civ3::Player::alliances_with_count(civ3::GameState& rules_state, int32_t ally) {
	Player* p = this;
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && (p->alliances[q] & civ3::bit(ally))) ++n;
	return n;
}

// The players 1 to 31 in the game that it is allied with against e.
int32_t civ3::Player::allies_against_count(civ3::GameState& rules_state, int32_t e) {
	Player* p = this;
	int32_t n = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id) && (p->alliances[e] & civ3::bit(q))) ++n;
	return n;
}

uint8_t civ3::Player::would_trade_tech(civ3::GameState& rules_state, int32_t tech, int32_t other) {
	Player* p = this;
	civ3::Scenario* s = &rules_state.scenario;
	const auto record = [&]() -> auto& { return s->techs[tech]; };
	if ((record().flags & tech_untradable) == tech_untradable) return false;
	// A side's affinity for the tech's flavours by its civilization's; a
	// person's takes any.
	const auto affinity = [&](int32_t id, int32_t race) {
		if (rules_state.game.human_players & civ3::bit(id)) return person_affinity;
		biq::Civilization* civ = &s->civilizations[race];
		return s->flavors->affinity(record().flavours, civ->flavours);
	};
	const int32_t theirs = affinity(civ3::player(rules_state, other)->id,
	                                civ3::player(rules_state, other)->race);
	const int32_t ours = affinity(p->id, p->race);
	const int32_t least = rules_state.tech_trade_flavor_min;
	return ours >= least && theirs >= least;
}

uint32_t civ3::Player::has_treaty(int32_t q, uint32_t kinds) {
	Player* p = this;
	const uint32_t treaties = p->treaties[q];
	if ((kinds == treaty_pact || kinds == treaty_4) && (treaties & treaty_4)) return 1;
	return treaties & kinds;
}

namespace civ3::diplomacy {

// Whether a deal's item lasts over turns: the kinds 0, 1, 2, 5 and 6, and
// gold (7) of sub-kind 0, a sum a turn. The third argument is not read.
bool item_lasts(int32_t kind, int32_t sub_kind, int32_t) {
	switch (kind) {
	case 0: case 1: case 2: case 5: case 6: return true;
	case 7: return sub_kind == 0;
	default: return false;
	}
}

} // namespace civ3::diplomacy

