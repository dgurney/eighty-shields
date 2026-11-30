// Espionage missions (ESPN records) run by a player's diplomat or spy object.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3 {

struct EspionageChoice {
	int32_t city;                      // 0x00, city id
	int32_t level;                     // 0x04, 0..2: 100%, 150%, or 200% cost
	CIV3_FIELDS(city, level)
};
static_assert(offsetof(EspionageChoice, level) == 0x04);
static_assert(sizeof(EspionageChoice) == 0x08);

namespace espionage {

namespace mission {
enum Mission : int32_t {
	establish_embassy = 0,
	investigate_city = 1,
	steal_tech = 2,
	steal_world_map = 3,
	plant_spy = 4,
	steal_plans = 5,
	propaganda = 6,
	sabotage_production = 7,
	expose_spy = 8,
};
} // namespace mission

} // namespace espionage

} // namespace civ3
