#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/choice_grid.h"

namespace civ3::ui {

void choice_grid_reset(ChoiceGrid self);
uint32_t choice_grid_layout(ChoiceGrid self);
void choice_grid_draw_item(ChoiceGrid self, int32_t at);

uint32_t choice_grid_prepare(ChoiceGrid self, int32_t bytes);
uint32_t choice_grid_set_arena(ChoiceGrid self, gaddr<Arena> arena);
uint32_t popup_picture_set(ChoiceGrid self, gaddr<Sprite> picture, gaddr<const char> caption, int32_t id);
int32_t choice_grid_find(ChoiceGrid self, int32_t id);
int32_t choice_grid_id_at(ChoiceGrid self, int32_t at);

ChoiceGrid choice_grid_construct(ChoiceGrid self, uint32_t most_derived);
void choice_grid_destruct(Form form);
void choice_grid_names_clear(gaddr<void> base);
NameList choice_grid_names_delete(gaddr<void> base, uint32_t flags);

uint32_t choice_grid_attach(ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t style);
uint32_t choice_grid_attach_thunk(ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t style);

} // namespace civ3::ui

