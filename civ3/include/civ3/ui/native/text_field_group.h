#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/text_field_group.h"

namespace civ3::ui {

TextFieldGroup text_field_group_construct(rc::Cpu& c, TextFieldGroup self, uint32_t most_derived);
void text_field_group_reset(rc::Cpu& c, TextFieldGroup self);
void text_field_group_destruct(rc::Cpu& c, Form form);
uint32_t text_field_group_add(rc::Cpu& c, TextFieldGroup self, gaddr<const char> name, gaddr<const char> label, uint32_t limit);
uint32_t text_field_group_set_limits(rc::Cpu& c, TextFieldGroup self, uint32_t limit);
uint32_t text_field_group_set_label(rc::Cpu& c, TextFieldGroup self, gaddr<const char> text, uint32_t index);
uint32_t text_field_group_layout(rc::Cpu& c, TextFieldGroup self);
uint32_t text_field_group_make(rc::Cpu& c, ListBoxBase base, Window parent, int32_t x, int32_t y, uint32_t flags);
void text_field_group_paint(rc::Cpu& c, Form entry);

gaddr<const char> text_field_group_text(rc::Cpu& c, TextFieldGroup self, uint32_t index);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::text_field_group_construct, text_field_base_construct);
CIV3_NATIVE(thiscall, civ3::ui::text_field_group_reset, text_field_reset);
CIV3_NATIVE(thiscall, civ3::ui::text_field_group_destruct, text_field_form_destruct);
CIV3_NATIVE(thiscall, civ3::ui::text_field_group_add, text_field_init);
CIV3_NATIVE(thiscall, civ3::ui::text_field_group_layout, text_field_layout);
CIV3_NATIVE(thiscall, civ3::ui::text_field_group_make, text_field_make);
CIV3_NATIVE(thiscall, civ3::ui::text_field_group_paint, text_field_paint);

CIV3_NATIVE(thiscall, civ3::ui::text_field_group_text, text_field_group_text);

CIV3_NATIVE(thiscall, civ3::ui::text_field_group_set_limits, text_field_group_set_limits);
CIV3_NATIVE(thiscall, civ3::ui::text_field_group_set_label, text_field_group_set_label);
