// The military advisor's screen (F3): an advisor's form with its unit lists
// by city and by type, its maintenance, its leaders' panel and its menus.
#pragma once

#include "civ3/game/unit.h"
#include "civ3/native.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/controls.h"
#include "civ3/view.h"

namespace civ3::ui {

// The text of a script's snippet made an advisor's word (0x0042b580), but
// for advisor 6, which has none.
void advisor_say_snippet(rc::Cpu& c, AdvisorWords self, int32_t advisor, uint32_t snippet);

// Where the screen's panels lie: the six rows of the cities' and of the
// types' four columns, and their two scroll bars' places.
void military_advisor_lay_out_rows(rc::Cpu& c, uint32_t self);

// Whether `unit` is the player's but of another civilization: taken, so
// that it shows among the captured [guess].
bool military_unit_captured(rc::Cpu& c, uint32_t self, int32_t player, Unit unit);

// `text` drawn in `rect` with `font`, unless it is null.
void military_draw_text_in(rc::Cpu& c, uint32_t surface, uint32_t font, uint32_t text, uint32_t rect);

// A table of rows emptied.
void unit_rows_clear(rc::Cpu& c, uint32_t rows);

// Which advisor it is: 2, the military one.
int32_t military_advisor_kind(rc::Cpu& c, uint32_t self);

// Whether the screen wants closing when asked [guess].
bool military_advisor_closing(rc::Cpu& c, uint32_t self);

// The destructor that frees it, from the form and from its surface.
uint32_t military_advisor_delete(rc::Cpu& c, uint32_t self, int32_t flags);
uint32_t military_advisor_surface_delete(rc::Cpu& c, uint32_t surface, int32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::advisor_say_snippet, advisor_say_snippet);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_lay_out_rows, military_advisor_lay_out_rows);
CIV3_NATIVE(thiscall, civ3::ui::military_unit_captured, military_unit_captured);
CIV3_NATIVE(thiscall, civ3::ui::military_draw_text_in, military_draw_text_in);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_clear, unit_rows_clear);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_kind, military_advisor_kind);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_closing, military_advisor_closing);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_delete, military_advisor_delete);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_surface_delete, military_advisor_surface_delete);
