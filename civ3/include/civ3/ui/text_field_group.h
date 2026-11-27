// The fields and labels of a group of edit controls. Its virtual bases
// provide the group's window and the list of text drawn before the fields.
#pragma once

#include "civ3/ui/list_box.h"
#include "civ3/ui/text_field.h"

namespace civ3 {

struct TextFieldGroupLayout {
	vptr vbtable;
	gaddr<TextField> fields[10];
	gaddr<const char> labels[10];
	uint32_t limits[10];
	int32_t widest_name;
	int32_t widest_label;
	uint32_t unknown_84;
};
// Original TextFieldGroupLayout.fields = 0x04.
// Original TextFieldGroupLayout.labels = 0x2c.
// Original TextFieldGroupLayout.limits = 0x54.
// Original TextFieldGroupLayout.widest_name = 0x7c.
// Original TextFieldGroupLayout.unknown_84 = 0x84.
// Original TextFieldGroupLayout size = 0x88.
struct TextFieldGroup : View<TextFieldGroup, TextFieldGroupLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, fields, labels, limits, widest_name, widest_label, unknown_84)

	static constexpr uint32_t count = 10, form_at = offsetof(CompleteListControl<TextFieldGroupLayout>, form),
	                          part_at = offsetof(CompleteListControl<TextFieldGroupLayout>, part);
	static TextFieldGroup from_form(Form form) { return civ3::containing<TextFieldGroup>(form, form_at); }
	static TextFieldGroup from_part(ListBoxBase part) { return civ3::containing<TextFieldGroup>(part, part_at); }
	// Fixed storage used by the complete object's deleting thunks.
	Form fixed_form() const { return member_at<Form>(form_at); }
	ListBoxBase fixed_part() const { return member_at<ListBoxBase>(part_at); }

	Form form() const { return vbtable().virtual_base<Form>(1); }
	ListBoxBase part() const { return vbtable().virtual_base<ListBoxBase>(2); }
};

} // namespace civ3
