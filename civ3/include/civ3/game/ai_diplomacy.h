#pragma once
// The AI's negotiations (civ3/game/ai_diplomacy.cpp): the player vtable's
// slots 0x70 to 0x80 and 0xa0, and the proposals, demands and warnings they
// and the start of its turn make. All are thiscall on the player.

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::players {

CIV3_GLOBAL_INIT(tech_trade_flavor_min, tech_trade_flavor_min, int32_t, 25);

// Slot 0x70: its deals whose turn has come end, and are offered again.
void expire_deals(rc::Cpu& c, Player p);
// Slot 0x74: the meeting with q its contact's bit 2 asks for.
void hold_meeting(rc::Cpu& c, Player p, int32_t q, bool propose);
// Slot 0x78: its treaties with q.
void propose_treaties(rc::Cpu& c, Player p, int32_t q);
// Slot 0x7c: its trades with q.
void negotiate_with(rc::Cpu& c, Player p, int32_t q);
// Slot 0x80: negotiate_with each AI it has contact with.
void negotiate_all(rc::Cpu& c, Player p);
// Slot 0xa0: in a scenario of alliances, peace between alliances.
void make_alliance_peace(rc::Cpu& c, Player p, int32_t q);

// The proposals to a person q and their makers, which fill two lists of a
// deal and say whether they made one.
bool propose(rc::Cpu& c, Player p, int32_t q, uint32_t forced);
bool propose_luxury(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t q, bool haggle,
                    bool by_attitude);
bool propose_tech(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t q, bool haggle, bool by_attitude);
bool propose_map_0(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t q, bool haggle,
                   bool by_attitude);
bool propose_map_1(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t q, bool haggle,
                   bool by_attitude);
bool propose_communications(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t q, bool haggle,
                            bool by_attitude, gaddr<int32_t> third);
// The demand of tribute from q, into `demands`.
bool demand_tribute(rc::Cpu& c, Player p, TripleList demands, TripleList cleared, int32_t q);
// The warning and the threat to a person q about its units in its territory.
void warn_intruder(rc::Cpu& c, Player p, int32_t q);
void threaten_intruder(rc::Cpu& c, Player p, int32_t q);

// What the diplomacy screen asks of it for the person `other`, as deals in
// two lists like the proposals: a loan, a right of passage, and its terms
// for peace.
bool propose_loan(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle,
                  bool by_attitude);
bool propose_passage(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t other, bool haggle,
                     bool by_attitude);
bool peace_terms(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t q);
// What of other's makes up a deal, added to `first`: at least the AI's
// shortfall where it is `demanding`, else at most what other, the AI,
// would add.
bool make_up_deal(rc::Cpu& c, Player p, TripleList first, TripleList second, int32_t other, uint32_t random_adjust,
                  uint32_t by_attitude, bool demanding);
// Whether q's units in its territory are many for its cities.
bool crowded_by(rc::Cpu& c, Player p, int32_t q);

} // namespace civ3::players

CIV3_NATIVE(thiscall, civ3::players::expire_deals, player_expire_deals);
CIV3_NATIVE(thiscall, civ3::players::hold_meeting, player_hold_meeting);
CIV3_NATIVE(thiscall, civ3::players::propose_treaties, player_propose_treaties);
CIV3_NATIVE(thiscall, civ3::players::negotiate_with, player_negotiate_with);
CIV3_NATIVE(thiscall, civ3::players::negotiate_all, player_negotiate_all);
CIV3_NATIVE(thiscall, civ3::players::make_alliance_peace, player_make_alliance_peace);
CIV3_NATIVE(thiscall, civ3::players::propose, player_ai_propose_trade);
CIV3_NATIVE(thiscall, civ3::players::propose_luxury, player_ai_propose_luxury);
CIV3_NATIVE(thiscall, civ3::players::propose_tech, player_ai_propose_tech);
CIV3_NATIVE(thiscall, civ3::players::propose_map_0, player_ai_propose_map_0);
CIV3_NATIVE(thiscall, civ3::players::propose_map_1, player_ai_propose_map_1);
CIV3_NATIVE(thiscall, civ3::players::propose_communications, player_ai_propose_communications);
CIV3_NATIVE(thiscall, civ3::players::demand_tribute, player_ai_demand_tribute);
CIV3_NATIVE(thiscall, civ3::players::warn_intruder, player_ai_warn_intruder);
CIV3_NATIVE(thiscall, civ3::players::threaten_intruder, player_ai_threaten_intruder);
CIV3_NATIVE(thiscall, civ3::players::propose_loan, player_ai_propose_loan);
CIV3_NATIVE(thiscall, civ3::players::propose_passage, player_ai_propose_passage);
CIV3_NATIVE(thiscall, civ3::players::peace_terms, player_ai_peace_terms);
CIV3_NATIVE(thiscall, civ3::players::make_up_deal, player_ai_make_up_deal);
CIV3_NATIVE(thiscall, civ3::players::crowded_by, player_ai_crowded_by);
