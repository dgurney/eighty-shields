// AI attitude, mood, race affinity, demand responses, and war-target selection.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::players {

// Weighted attitude toward `other` (higher is more hostile; `alone` skips halving against stronger players).
int32_t attitude_toward(Player* p, int32_t other, bool alone);
// Mood level 0..4 (gracious to furious), bucketed from attitude against map size.
int32_t mood_toward(Player* p, int32_t other, int32_t alone);
int32_t compare_races(Player* p, int32_t other);
int32_t relation_score(Player* p, int32_t other);
int32_t eight(Player* p);
bool would_meet_with(Player* p, int32_t other);
bool would_yield_to_demand(Player* p, int32_t other, int32_t amount);
bool roll_to_declare_war(Player* p, int32_t other);
bool cannot_plot_war_against(Player* p, int32_t other);
int32_t war_target_value(Player* p, int32_t other);
void choose_war(Player* p);

} // namespace civ3::players

namespace civ3::diplomacy {

// Scale `value` by race affinity (0..100, 50 = neutral) according to scenario FlavorRelationType/Portion.
int32_t by_affinity(int32_t affinity, int32_t value, bool toward);

} // namespace civ3::diplomacy
