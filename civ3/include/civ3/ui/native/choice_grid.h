#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/choice_grid.h"

namespace civ3::ui {

void choice_grid_reset(rc::Cpu& c, ChoiceGrid self);
uint32_t choice_grid_layout(rc::Cpu& c, ChoiceGrid self);
void choice_grid_draw_item(rc::Cpu& c, ChoiceGrid self, int32_t at);

uint32_t choice_grid_prepare(rc::Cpu& c, ChoiceGrid self, int32_t bytes);
uint32_t choice_grid_set_arena(rc::Cpu& c, ChoiceGrid self, gaddr<Arena> arena);
uint32_t popup_picture_set(rc::Cpu& c, ChoiceGrid self, gaddr<Sprite> picture, gaddr<const char> caption, int32_t id);
int32_t choice_grid_find(rc::Cpu& c, ChoiceGrid self, int32_t id);
int32_t choice_grid_id_at(rc::Cpu& c, ChoiceGrid self, int32_t at);

ChoiceGrid choice_grid_construct(rc::Cpu& c, ChoiceGrid self, uint32_t most_derived);
void choice_grid_destruct(rc::Cpu& c, Form form);
void choice_grid_names_clear(rc::Cpu& c, gaddr<void> base);
NameList choice_grid_names_delete(rc::Cpu& c, gaddr<void> base, uint32_t flags);

uint32_t choice_grid_attach(rc::Cpu& c, ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t style);
uint32_t choice_grid_attach_thunk(rc::Cpu& c, ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t style);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::choice_grid_reset, choice_grid_reset);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_layout, choice_grid_layout);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_draw_item, choice_grid_draw_item);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_prepare, choice_grid_prepare);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_set_arena, choice_grid_set_arena);
CIV3_NATIVE(thiscall, civ3::ui::popup_picture_set, popup_picture_set);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_find, choice_grid_find);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_id_at, choice_grid_id_at);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_construct, choice_grid_construct);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_destruct, choice_grid_destruct);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_names_clear, choice_grid_names_clear);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_names_delete, choice_grid_names_delete);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_attach, choice_grid_attach);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_attach_thunk, choice_grid_attach_thunk);
