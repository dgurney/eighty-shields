#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/text_field_group.h"

namespace civ3::ui {

TextFieldGroup text_field_group_construct(TextFieldGroup self, uint32_t most_derived);
void text_field_group_reset(TextFieldGroup self);
void text_field_group_destruct(Form form);
uint32_t text_field_group_add(TextFieldGroup self, gaddr<const char> name, gaddr<const char> label, uint32_t limit);
uint32_t text_field_group_set_limits(TextFieldGroup self, uint32_t limit);
uint32_t text_field_group_set_label(TextFieldGroup self, gaddr<const char> text, uint32_t index);
uint32_t text_field_group_layout(TextFieldGroup self);
uint32_t text_field_group_make(ListBoxBase base, Window parent, int32_t x, int32_t y, uint32_t flags);
void text_field_group_paint(Form entry);

gaddr<const char> text_field_group_text(TextFieldGroup self, uint32_t index);

} // namespace civ3::ui

