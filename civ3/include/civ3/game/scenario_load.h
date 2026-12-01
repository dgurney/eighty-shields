// The scenario's load and what goes with it (civ3/game/scenario_load.cpp).
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/by_value.h"

namespace civ3 { struct GameState; }

namespace civ3::scenario {

struct RulesHeader {
	uint8_t kind;
	uint8_t default_kind;
	uint8_t loaded;
	FixedString<0x104> file;
	CIV3_FIELDS(kind, default_kind, loaded, file)

	const char* file_name(bool own);
};
static_assert(offsetof(RulesHeader, file) == 3);

void set_all_sections(uint32_t* mask);

// The scripts' path (0x0054d380).
void set_script_path(GameState&);
// The dates' calendar from the preferences (0x005dee10).
void read_calendar(GameState&);

} // namespace civ3::scenario

