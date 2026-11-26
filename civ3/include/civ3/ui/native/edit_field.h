#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/word.h"
#include "civ3/ui/text_field.h"

namespace civ3::ui {

// What the original leaves in eax: the limit when it is unchanged, the new
// buffer for a field without a text, and else what free leaves.
civ3::Word text_field_set_limit(rc::Cpu& c, TextField f, uint32_t limit);

uint32_t text_field_blink(rc::Cpu& c, TextField field);
civ3::TextField text_field_construct(rc::Cpu& c, civ3::TextField f);
uint32_t text_field_destroy(rc::Cpu& c, civ3::TextField f);
uint32_t edit_field_focus_next(rc::Cpu& c, civ3::TextField f);
uint32_t text_field_destruct(rc::Cpu& c, civ3::TextField self);
uint32_t text_field_redraw_2(rc::Cpu& c, TextField self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t text_field_create(rc::Cpu& c, civ3::TextField f, uint32_t x, uint32_t y, int32_t width, uint32_t height, civ3::Window parent, uint32_t tab_out);

void edit_field_set_focus(rc::Cpu& c, TextField field, uint32_t has_focus);
bool edit_field_focused(rc::Cpu& c, TextField field);
TextField edit_field_delete(rc::Cpu& c, TextField field, uint32_t flags);
TextField edit_field_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::text_field_blink, text_field_blink);
CIV3_NATIVE(thiscall, civ3::ui::text_field_construct, text_field_construct);
CIV3_NATIVE(thiscall, civ3::ui::text_field_destroy, text_field_destroy);
CIV3_NATIVE(thiscall, civ3::ui::text_field_set_limit, text_field_set_limit);
CIV3_NATIVE(thiscall, civ3::ui::edit_field_focus_next, edit_field_focus_next);
CIV3_NATIVE(thiscall, civ3::ui::text_field_destruct, text_field_destruct);
CIV3_NATIVE(thiscall, civ3::ui::text_field_redraw_2, text_field_redraw_2);
CIV3_NATIVE(thiscall, civ3::ui::text_field_create, text_field_create);
CIV3_NATIVE(thiscall, civ3::ui::edit_field_set_focus, edit_field_set_focus);
CIV3_NATIVE(thiscall, civ3::ui::edit_field_focused, edit_field_focused);
CIV3_NATIVE(thiscall, civ3::ui::edit_field_delete, edit_field_delete);
CIV3_NATIVE(thiscall, civ3::ui::edit_field_surface_delete, edit_field_surface_delete);
