// The advisors' states cleared as a game starts or is loaded (game_start,
// save::reset_screens): what each keeps of the game shown last, its
// choices none (-1) and its counts and scrolls 0.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::ui {

// The domestic advisor (0x0051f250): its list's first row shown and its
// count of rows, and the cities' ids by row.
void domestic_advisor_reset_for_game(rc::Cpu& c, uint32_t self);
// The trade advisor (0x005b0010).
void trade_advisor_reset_for_game(rc::Cpu& c, uint32_t self);
// The military advisor (0x00576670): the unit and the city it showed, the
// civilization shown (none), its lists' scrolls and limits and its taken
// units' pages.
void military_advisor_reset_for_game(rc::Cpu& c, uint32_t self);
// The foreign advisor's words (0x00535a30), and where no game is being
// loaded its two rows of flags (six and three) set to the first two.
void foreign_advisor_reset_for_game(rc::Cpu& c, uint32_t self);
// The culture advisor (0x004fbdb0).
void culture_advisor_reset_for_game(rc::Cpu& c, uint32_t self);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_reset_for_game, domestic_advisor_reset_for_game);
CIV3_NATIVE(thiscall, civ3::ui::trade_advisor_reset_for_game, trade_advisor_reset_for_game);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_reset_for_game, military_advisor_reset_for_game);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_reset_for_game, foreign_advisor_reset_for_game);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_reset_for_game, culture_advisor_reset_for_game);
