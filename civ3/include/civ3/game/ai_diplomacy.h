#pragma once
// AI diplomatic negotiations, proposals, demands, and trespass warnings.

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::players {

CIV3_GLOBAL_INIT(tech_trade_flavor_min, tech_trade_flavor_min, int32_t, 25);

// Player vtable slots 0x70..0x80 and 0xa0.
void expire_deals(Player p);
void hold_meeting(Player p, int32_t q, bool propose);
void propose_treaties(Player p, int32_t q);
void negotiate_with(Player p, int32_t q);
void negotiate_all(Player p);
void make_alliance_peace(Player p, int32_t q);

// Trade proposals and tribute demands (fill two deal lists; return whether a deal was formed).
bool propose(Player p, int32_t q, uint32_t forced);
bool propose_luxury(Player p, TripleList first, TripleList second, int32_t q, bool haggle, bool by_attitude);
bool propose_tech(Player p, TripleList first, TripleList second, int32_t q, bool haggle, bool by_attitude);
bool propose_map_0(Player p, TripleList first, TripleList second, int32_t q, bool haggle, bool by_attitude);
bool propose_map_1(Player p, TripleList first, TripleList second, int32_t q, bool haggle, bool by_attitude);
bool propose_communications(Player p, TripleList first, TripleList second, int32_t q, bool haggle, bool by_attitude, gaddr<int32_t> third);
bool demand_tribute(Player p, TripleList demands, TripleList cleared, int32_t q);
void warn_intruder(Player p, int32_t q);
void threaten_intruder(Player p, int32_t q);

// Diplomacy screen queries: loan, right of passage, peace terms, and balancing a deal.
bool propose_loan(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude);
bool propose_passage(Player p, TripleList first, TripleList second, int32_t other, bool haggle, bool by_attitude);
bool peace_terms(Player p, TripleList first, TripleList second, int32_t q);
bool make_up_deal(Player p, TripleList first, TripleList second, int32_t other, uint32_t random_adjust, uint32_t by_attitude, bool demanding);
bool crowded_by(Player p, int32_t q);

} // namespace civ3::players
