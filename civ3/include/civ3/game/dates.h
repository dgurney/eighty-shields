#pragma once

#include "civ3/game/game.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t date_format(gaddr<char> out, civ3::Date* d);
uint32_t date_append_text();

int32_t date_month_days(int32_t month);

gaddr<char> date_haab(int32_t day, int32_t month, int32_t year);

gaddr<char> date_tzolkin(int32_t day, int32_t month, int32_t year);

uint32_t date_format_current(gaddr<char> out);

uint32_t date_record_size(Date* d);

uint32_t date_write(Date* d, gaddr<void> bytes);

uint32_t date_read(Date* d, gaddr<void> bytes);

uint32_t date_copy_record(Date* d, gaddr<const void> record);

} // namespace civ3::game
