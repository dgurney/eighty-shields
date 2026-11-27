#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/word.h"
#include "civ3/ui/text_field.h"

namespace civ3::ui {

// What the original leaves in eax: the limit when it is unchanged, the new
// buffer for a field without a text, and else what free leaves.
civ3::Word text_field_set_limit(TextField f, uint32_t limit);

uint32_t text_field_blink(TextField field);
civ3::TextField text_field_construct(civ3::TextField f);
uint32_t text_field_destroy(civ3::TextField f);
uint32_t edit_field_focus_next(civ3::TextField f);
uint32_t text_field_destruct(civ3::TextField self);
uint32_t text_field_redraw_2(TextField self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t text_field_create(civ3::TextField f, uint32_t x, uint32_t y, int32_t width, uint32_t height, civ3::Window parent, uint32_t tab_out);

void edit_field_set_focus(TextField field, uint32_t has_focus);
bool edit_field_focused(TextField field);
TextField edit_field_delete(TextField field, uint32_t flags);
TextField edit_field_surface_delete(Surface surface, uint32_t flags);

} // namespace civ3::ui

