#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/text_field_group.h"

namespace civ3::engine {

void text_field_set_focus(Form, uint32_t has_focus);
void text_field_focus_next(Form);
TextFieldGroup text_field_delete(Form, uint32_t flags);
TextFieldGroup text_field_surface_delete(Surface, uint32_t flags);
TextFieldGroup text_field_button_delete(ListBoxBase, uint32_t flags);
void text_field_paint_thunk(Form);
void text_field_button_paint_thunk(ListBoxBase);
void text_field_set_focus_thunk(Form, uint32_t has_focus);
void text_field_focus_next_thunk(Form);
uint32_t text_field_make_thunk(ListBoxBase, Window parent, int32_t x, int32_t y, uint32_t flags);

} // namespace civ3::engine

