#pragma once

#include "civ3/game/game.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t date_format(rc::Cpu& c, gaddr<char> out, civ3::Date d);
uint32_t date_append_text(rc::Cpu& c);

int32_t date_month_days(rc::Cpu& c, int32_t month);

gaddr<char> date_haab(rc::Cpu& c, int32_t day, int32_t month, int32_t year);

gaddr<char> date_tzolkin(rc::Cpu& c, int32_t day, int32_t month, int32_t year);

uint32_t date_format_current(rc::Cpu& c, gaddr<char> out);

uint32_t date_record_size(rc::Cpu& c, Date d);

uint32_t date_write(rc::Cpu& c, Date d, gaddr<void> bytes);

uint32_t date_read(rc::Cpu& c, Date d, gaddr<void> bytes);

uint32_t date_copy_record(rc::Cpu& c, Date d, gaddr<const void> record);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::date_format, date_format);
CIV3_NATIVE(cdecl, civ3::game::date_append_text, date_append_text);
CIV3_NATIVE(cdecl, civ3::game::date_month_days, date_month_days);
CIV3_NATIVE(cdecl, civ3::game::date_haab, date_haab);
CIV3_NATIVE(cdecl, civ3::game::date_tzolkin, date_tzolkin);
CIV3_NATIVE(cdecl, civ3::game::date_format_current, date_format_current);
CIV3_NATIVE(thiscall, civ3::game::date_record_size, date_record_size);
CIV3_NATIVE(thiscall, civ3::game::date_write, date_write);
CIV3_NATIVE(thiscall, civ3::game::date_read, date_read);
CIV3_NATIVE(thiscall, civ3::game::date_copy_record, date_copy_record);
