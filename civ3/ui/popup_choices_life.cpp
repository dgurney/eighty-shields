// The popup choices' members and their shared virtual bases. The
// deleting entries reach the whole object from the form, its surface,
// or the list part after applying the original construction displacement.
#include "civ3/ui/native/popup_choices_life.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/form.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/native/text_field_group.h"

namespace civ3::ui {

void destruct_popup_choices_members(PopupChoicesStorage self, bool inlined_radio_list) {
	self.install_vtables();
	text_field_group_destruct(self.text_form_entry());
	choice_grid_destruct(self.grid_form_entry());
	check_box_destruct(self.check_form_entry());
	if (inlined_radio_list) destruct_radio_list(self.radio_form_entry());
	else radio_list_destruct(self.radio_form_entry());
	list_box_destruct(self.list_form_entry());
}

void popup_choices_destruct_members(Form form) {
	destruct_popup_choices_members(PopupChoicesStorage::from_form(form), true);
}

void popup_choices_destruct(PopupChoicesStorage self) {
	popup_choices_destruct_members(self.form());
	list_part_destruct(self.part());
	engine::form_destruct(self.form());
}

namespace {

PopupChoicesStorage delete_choices(PopupChoicesStorage self, uint32_t flags) {
	popup_choices_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

} // namespace

PopupChoicesStorage popup_choices_delete(Form form, uint32_t flags) {
	return delete_choices(PopupChoicesStorage::from_form(form.adjusted_this()), flags);
}

PopupChoicesStorage popup_choices_surface_delete(Surface surface, uint32_t flags) {
	const Form form = PopupChoicesStorage::form_for_surface(surface).adjusted_this();
	return delete_choices(PopupChoicesStorage::from_form(form), flags);
}

PopupChoicesStorage popup_choices_part_delete(ListBoxBase part, uint32_t flags) {
	return delete_choices(PopupChoicesStorage::from_part(part.adjusted_this()), flags);
}

} // namespace civ3::ui

