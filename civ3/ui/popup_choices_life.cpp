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

void destruct_popup_choices_members(rc::Cpu& c, uint32_t depth, PopupChoicesStorage self, bool inlined_radio_list) {
	self.install_vtables();
	direct_at<text_field_group_destruct>(c, depth, self.text_form_entry());
	direct_at<choice_grid_destruct>(c, depth, self.grid_form_entry());
	direct_at<check_box_destruct>(c, depth, self.check_form_entry());
	if (inlined_radio_list) destruct_radio_list(c, depth, self.radio_form_entry());
	else direct_at<radio_list_destruct>(c, depth, self.radio_form_entry());
	direct_at<list_box_destruct>(c, depth, self.list_form_entry());
}

void popup_choices_destruct_members(rc::Cpu& c, Form form) {
	destruct_popup_choices_members(c, 0, PopupChoicesStorage::from_form(form), true);
}

void popup_choices_destruct(rc::Cpu& c, PopupChoicesStorage self) {
	direct<popup_choices_destruct_members>(c, self.form());
	direct<list_part_destruct>(c, self.part());
	direct<engine::form_destruct>(c, self.form());
}

namespace {

PopupChoicesStorage delete_choices(rc::Cpu& c, PopupChoicesStorage self, uint32_t flags) {
	popup_choices_destruct(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

} // namespace

PopupChoicesStorage popup_choices_delete(rc::Cpu& c, Form form, uint32_t flags) {
	return delete_choices(c, PopupChoicesStorage::from_form(form.adjusted_this()), flags);
}

PopupChoicesStorage popup_choices_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	const Form form = PopupChoicesStorage::form_for_surface(surface).adjusted_this();
	return delete_choices(c, PopupChoicesStorage::from_form(form), flags);
}

PopupChoicesStorage popup_choices_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags) {
	return delete_choices(c, PopupChoicesStorage::from_part(part.adjusted_this()), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_choices_destruct_members, civ3::ui::popup_choices_destruct_members);
CIV3_ADAPTER(popup_choices_destruct, civ3::ui::popup_choices_destruct);
CIV3_ADAPTER(popup_choices_delete, civ3::ui::popup_choices_delete);
CIV3_ADAPTER(popup_choices_surface_delete, civ3::ui::popup_choices_surface_delete);
CIV3_ADAPTER(popup_choices_part_delete, civ3::ui::popup_choices_part_delete);
