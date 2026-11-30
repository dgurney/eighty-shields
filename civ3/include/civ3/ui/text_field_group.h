#pragma once

#include "civ3/ui/list_box.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/native.h"

// The fields and labels of a group of edit controls. Its virtual bases
// provide the group's window and the list of text drawn before the fields.
namespace civ3 {

struct TextFieldGroup {
	vptr vbtable;
	TextField* fields[10];
	gaddr<const char> labels[10];
	uint32_t limits[10];
	int32_t widest_name;
	int32_t widest_label;
	uint32_t unknown_84;
	CIV3_FIELDS(vbtable, fields, labels, limits, widest_name, widest_label, unknown_84)

	static const uint32_t count, form_at, part_at;
	static TextFieldGroup* from_form(Form* form) { return civ3::containing<TextFieldGroup*>(form, form_at); }
	static TextFieldGroup* from_part(ListBoxBase* part) { return civ3::containing<TextFieldGroup*>(part, part_at); }
	// Fixed storage used by the complete object's deleting thunks.
	Form* fixed_form() const { return civ3::member_at<Form*>(*this, form_at); }
	ListBoxBase* fixed_part() const { return civ3::member_at<ListBoxBase*>(*this, part_at); }

	Form* form() const { return civ3::virtual_base<Form*>(&vbtable, 1); }
	ListBoxBase* part() const { return civ3::virtual_base<ListBoxBase*>(&vbtable, 2); }
};
inline constexpr uint32_t TextFieldGroup::count = 10;
inline constexpr uint32_t TextFieldGroup::form_at = offsetof(CompleteListControl<TextFieldGroup>, form);
inline constexpr uint32_t TextFieldGroup::part_at = offsetof(CompleteListControl<TextFieldGroup>, part);

} // namespace civ3

namespace civ3::ui {

TextFieldGroup* text_field_group_construct(TextFieldGroup* self, uint32_t most_derived);
void text_field_group_reset(TextFieldGroup* self);
void text_field_group_destruct(Form* form);
uint32_t text_field_group_add(TextFieldGroup* self, gaddr<const char> name, gaddr<const char> label, uint32_t limit);
uint32_t text_field_group_set_limits(TextFieldGroup* self, uint32_t limit);
uint32_t text_field_group_set_label(TextFieldGroup* self, gaddr<const char> text, uint32_t index);
uint32_t text_field_group_layout(TextFieldGroup* self);
uint32_t text_field_group_make(ListBoxBase* base, Window* parent, int32_t x, int32_t y, uint32_t flags);
void text_field_group_paint(Form* entry);

gaddr<const char> text_field_group_text(TextFieldGroup* self, uint32_t index);

} // namespace civ3::ui

// The text field's methods, as the engine's thunks reach them.
namespace civ3::engine {

void text_field_set_focus(Form*, uint32_t has_focus);
void text_field_focus_next(Form*);
TextFieldGroup* text_field_delete(Form*, uint32_t flags);
TextFieldGroup* text_field_surface_delete(Surface*, uint32_t flags);
TextFieldGroup* text_field_button_delete(ListBoxBase*, uint32_t flags);
void text_field_paint_thunk(Form*);
void text_field_button_paint_thunk(ListBoxBase*);
void text_field_set_focus_thunk(Form*, uint32_t has_focus);
void text_field_focus_next_thunk(Form*);
uint32_t text_field_make_thunk(ListBoxBase*, Window* parent, int32_t x, int32_t y, uint32_t flags);

} // namespace civ3::engine
