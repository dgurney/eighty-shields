#pragma once

#include "civ3/game/game.h"
#include "civ3/by_value.h"

namespace civ3 { struct GameState; }

namespace civ3::game {

uint32_t date_format(GameState&, char* out, civ3::Date* d);
uint32_t date_append_text(GameState&);

int32_t date_month_days(int32_t month);

char* date_haab(int32_t day, int32_t month, int32_t year);

char* date_tzolkin(int32_t day, int32_t month, int32_t year);

uint32_t date_format_current(GameState&, char* out);

} // namespace civ3::game
