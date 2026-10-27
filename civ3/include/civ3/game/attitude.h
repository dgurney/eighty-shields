// The AI's regard for the other players and its war plans
// (civ3/game/attitude.cpp, docs/re/diplomacy.md, "The AI's attitude"): its
// attitude and mood toward a player, the affinity of their races, the score
// of their first relations, its answers to a meeting and to a demand, its
// roll to declare war over a provocation, and its choice of a player to plot
// war against.
#pragma once

#include "civ3/game/player.h"
#include "civ3/native.h"

namespace civ3::players {

// Slot attitude_toward: a weighted sum of its relations toward other, its
// race's aggression, the units of other's race it has, the alliances and
// embargoes against it, war, government, culture, embassy, trade, treaties
// and the other players' wars and relations, by the affinity of their races,
// clamped by the map's size. The higher, the more hostile. With `alone`,
// a stronger player's hostility is not halved.
int32_t attitude_toward(rc::Cpu& c, Player p, int32_t other, bool alone);
// Slot mood_toward: 0 to 4, the attitude against a tenth of half the map's
// height and width: 0 well below, 1 below 0, 2 at 0, 3 above, 4 well above.
int32_t mood_toward(rc::Cpu& c, Player p, int32_t other, int32_t alone);
// Slot compare_races: the affinity of its race's flavours with other's.
int32_t compare_races(rc::Cpu& c, Player p, int32_t other);
// Slot relation_score: 8 times the mean of their first relations both ways.
int32_t relation_score(rc::Cpu& c, Player p, int32_t other);
// Slot eight: 8.
int32_t eight(rc::Cpu& c, Player p);
// Whether the AI would meet other: at war, only with no wait in
// unknown_bb0, or with a wait below 5 that its lead in aggression suffered
// per city reaches.
bool would_meet_with(rc::Cpu& c, Player p, int32_t other);
// Slot would_yield_to_demand: unless its mood toward other is the worst, the
// demand's amount added to its grudge (unknown_c30) where the sum stays
// above 0.
bool would_yield_to_demand(rc::Cpu& c, Player p, int32_t other, int32_t amount);
// Slot roll_to_declare_war: whether a provocation by other brings war, by
// its aggression, government, mood, lead in aggression suffered and a draw
// against the other's power rank.
bool roll_to_declare_war(rc::Cpu& c, Player p, int32_t other);
// Whether it may not plot war against other: yes with a wait or treaty bit
// 4, no against a person who is the strongest, else yes unless a draw of 1
// in its wars shared, pact and alliances with the other.
bool cannot_plot_war_against(rc::Cpu& c, Player p, int32_t other);
// Its value of other as a target of war.
int32_t war_target_value(rc::Cpu& c, Player p, int32_t other);
// Of the players in the game it has contact with and is at peace with, the
// best war target it may plot against: contact bit 0x20 and slot_44(1).
void choose_war(rc::Cpu& c, Player p);

} // namespace civ3::players

namespace civ3::diplomacy {

// A value scaled by the affinity of two races (0 to 100, 50 for none) the
// way the scenario's FlavorRelationType says: the affinity, its square or
// its cube, or a step at 30 and 60, toward the value's sign where `toward`
// says, mixed with the value itself by FlavorRelationPortion; truncated.
int32_t by_affinity(rc::Cpu& c, int32_t affinity, int32_t value, bool toward);

} // namespace civ3::diplomacy

CIV3_NATIVE(thiscall, civ3::players::attitude_toward, player_attitude_toward);
CIV3_NATIVE(thiscall, civ3::players::mood_toward, player_mood_toward);
CIV3_NATIVE(thiscall, civ3::players::compare_races, player_compare_races);
CIV3_NATIVE(thiscall, civ3::players::relation_score, player_relation_score);
CIV3_NATIVE(thiscall, civ3::players::eight, player_eight);
CIV3_NATIVE(thiscall, civ3::players::would_meet_with, player_ai_would_meet_with);
CIV3_NATIVE(thiscall, civ3::players::would_yield_to_demand, player_would_yield_to_demand);
CIV3_NATIVE(thiscall, civ3::players::roll_to_declare_war, player_roll_to_declare_war);
CIV3_NATIVE(thiscall, civ3::players::cannot_plot_war_against, player_cannot_plot_war_against);
CIV3_NATIVE(thiscall, civ3::players::war_target_value, player_war_target_value);
CIV3_NATIVE(thiscall, civ3::players::choose_war, player_ai_choose_war);
CIV3_NATIVE(cdecl, civ3::diplomacy::by_affinity, diplomacy_by_affinity);
