#pragma once

#include "civ3/ui/list_box.h"
#include "civ3/ui/text_field.h"
#include "civ3/by_value.h"

// The fields and labels of a group of edit controls. The list part holds
// the text drawn before the fields in the form.
namespace civ3 {

struct TextFieldGroupState : ChoiceControl {
	TextField* fields[10];
	const char* labels[10];
	uint32_t limits[10];
	int32_t widest_name;
	int32_t widest_label;
	uint32_t unknown_84;
	CIV3_FIELDS(fields, labels, limits, widest_name, widest_label, unknown_84)

	static constexpr uint32_t count = 10;

	TextFieldGroupState(Form*, ListBoxBase*);
	~TextFieldGroupState();
	void reset_fields();
	uint32_t add(const char* name, const char* label, uint32_t limit);
	uint32_t set_limits(uint32_t limit);
	uint32_t set_label(const char* text, uint32_t index);
	uint32_t layout();
	const char* field_text(uint32_t index);
};

struct TextFieldGroup : Form, ListBoxBase, TextFieldGroupState {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	Vtable part_class() const override;
	void delete_instance(uint32_t) override;
	void advance_focus() override;
	void paint() override;
	void set_focus(uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t attach_to(Window*, int32_t, int32_t, uint32_t) override;

	using TextFieldGroupState::civ3_fields;
	using TextFieldGroupState::civ3_fields_class;
	using TextFieldGroupState::for_each_field;
	using TextFieldGroupState::for_each_layout_field;

	TextFieldGroup() : TextFieldGroupState(this, this) {}
};

} // namespace civ3

namespace civ3::ui {

uint32_t text_field_group_make(TextFieldGroupState* self, Window* parent, int32_t x, int32_t y, uint32_t flags);
void text_field_group_paint(TextFieldGroupState* self);

} // namespace civ3::ui

// The text field's methods, as the engine's thunks reach them.
namespace civ3::engine {

void text_field_set_focus(TextFieldGroupState* self, uint32_t has_focus);
void text_field_focus_next(TextFieldGroupState* self);
TextFieldGroup* text_field_delete(Form*, uint32_t flags);
TextFieldGroup* text_field_surface_delete(Surface*, uint32_t flags);
TextFieldGroup* text_field_button_delete(ListBoxBase*, uint32_t flags);
void text_field_paint_thunk(Form*);
void text_field_button_paint_thunk(ListBoxBase*);
void text_field_set_focus_thunk(Form*, uint32_t has_focus);
void text_field_focus_next_thunk(Form*);
uint32_t text_field_make_thunk(ListBoxBase*, Window* parent, int32_t x, int32_t y, uint32_t flags);

} // namespace civ3::engine
