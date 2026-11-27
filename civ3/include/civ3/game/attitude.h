// The AI's regard for the other players and its war plans
// (civ3/game/attitude.cpp): its attitude and mood toward a player, the
// affinity of their races, the score of their first relations, its answers
// to a meeting and to a demand, its roll to declare war over a provocation,
// and its choice of a player to plot war against.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::players {

// Slot attitude_toward: a weighted sum of its relations toward other, its
// race's aggression, the units of other's race it has, the alliances and
// embargoes against it, war, government, culture, embassy, trade, treaties
// and the other players' wars and relations, by the affinity of their races,
// clamped by the map's size. The higher, the more hostile. With `alone`,
// a stronger player's hostility is not halved.
int32_t attitude_toward(Player p, int32_t other, bool alone);
// Slot mood_toward: 0 to 4, the attitude against a tenth of half the map's
// height and width: 0 well below, 1 below 0, 2 at 0, 3 above, 4 well above.
int32_t mood_toward(Player p, int32_t other, int32_t alone);
// Slot compare_races: the affinity of its race's flavours with other's.
int32_t compare_races(Player p, int32_t other);
// Slot relation_score: 8 times the mean of their first relations both ways.
int32_t relation_score(Player p, int32_t other);
// Slot eight: 8.
int32_t eight(Player p);
// Whether the AI would meet other: at war, only with no wait in
// unknown_bb0, or with a wait below 5 that its lead in aggression suffered
// per city reaches.
bool would_meet_with(Player p, int32_t other);
// Slot would_yield_to_demand: unless its mood toward other is the worst, the
// demand's amount added to its grudge (unknown_c30) where the sum stays
// above 0.
bool would_yield_to_demand(Player p, int32_t other, int32_t amount);
// Slot roll_to_declare_war: whether a provocation by other brings war, by
// its aggression, government, mood, lead in aggression suffered and a draw
// against the other's power rank.
bool roll_to_declare_war(Player p, int32_t other);
// Whether it may not plot war against other: yes with a wait or treaty bit
// 4, no against a person who is the strongest, else yes unless a draw of 1
// in its wars shared, pact and alliances with the other.
bool cannot_plot_war_against(Player p, int32_t other);
// Its value of other as a target of war.
int32_t war_target_value(Player p, int32_t other);
// Of the players in the game it has contact with and is at peace with, the
// best war target it may plot against: contact bit 0x20 and recompute_landmasses(1).
void choose_war(Player p);

} // namespace civ3::players

namespace civ3::diplomacy {

// A value scaled by the affinity of two races (0 to 100, 50 for none) the
// way the scenario's FlavorRelationType says: the affinity, its square or
// its cube, or a step at 30 and 60, toward the value's sign where `toward`
// says, mixed with the value itself by FlavorRelationPortion; truncated.
int32_t by_affinity(int32_t affinity, int32_t value, bool toward);

} // namespace civ3::diplomacy

