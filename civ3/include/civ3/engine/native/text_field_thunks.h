#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/text_field_group.h"

namespace civ3::engine {

void text_field_set_focus(rc::Cpu&, Form, uint32_t has_focus);
void text_field_focus_next(rc::Cpu&, Form);
TextFieldGroup text_field_delete(rc::Cpu&, Form, uint32_t flags);
TextFieldGroup text_field_surface_delete(rc::Cpu&, Surface, uint32_t flags);
TextFieldGroup text_field_button_delete(rc::Cpu&, ListBoxBase, uint32_t flags);
void text_field_paint_thunk(rc::Cpu&, Form);
void text_field_button_paint_thunk(rc::Cpu&, ListBoxBase);
void text_field_set_focus_thunk(rc::Cpu&, Form, uint32_t has_focus);
void text_field_focus_next_thunk(rc::Cpu&, Form);
uint32_t text_field_make_thunk(rc::Cpu&, ListBoxBase, Window parent, int32_t x, int32_t y, uint32_t flags);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::text_field_set_focus, text_field_set_focus);
CIV3_NATIVE(thiscall, civ3::engine::text_field_focus_next, text_field_focus_next);
CIV3_NATIVE(thiscall, civ3::engine::text_field_delete, text_field_delete);
CIV3_NATIVE(thiscall, civ3::engine::text_field_surface_delete, text_field_surface_delete);
CIV3_NATIVE(thiscall, civ3::engine::text_field_button_delete, text_field_button_delete);
CIV3_NATIVE(thiscall, civ3::engine::text_field_paint_thunk, text_field_paint_thunk);
CIV3_NATIVE(thiscall, civ3::engine::text_field_button_paint_thunk, text_field_button_paint_thunk);
CIV3_NATIVE(thiscall, civ3::engine::text_field_set_focus_thunk, text_field_set_focus_thunk);
CIV3_NATIVE(thiscall, civ3::engine::text_field_focus_next_thunk, text_field_focus_next_thunk);
CIV3_NATIVE(thiscall, civ3::engine::text_field_make_thunk, text_field_make_thunk);
