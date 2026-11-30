// The text field group's virtual-base thunks. Its constructor (0x0061f4a0)
// leaves a displacement before the form's and list part's vtables for the
// thunks to subtract before reaching the corresponding method.
#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/ui/control_node.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/text_field_group.h"

namespace civ3::engine {
namespace {

Form* form_of(ListBoxBase* entry) {
	return TextFieldGroup::from_part(entry)->fixed_form();
}

TextFieldGroup* destroy(Form* form, uint32_t flags) {
	TextFieldGroup* group = TextFieldGroup::from_form(form);
	ui::text_field_group_destruct(form);
	ui::list_part_destruct(group->fixed_part());
	form->Form::destruct();
	if (flags & 1) crt::operator_delete(group);
	return group;
}

} // namespace

// 0x006201a0 gives focus to the first field, or clears it from every field.
void text_field_set_focus(Form* form, uint32_t has_focus) {
	TextFieldGroup* group = TextFieldGroup::from_form(form);
	if (has_focus) {
		if (TextField* first = group->fields[0]) static_cast<Window*>(first)->set_focus(has_focus);
		return;
	}
	for (uint32_t i = 0; i < TextFieldGroup::count; ++i) {
		if (TextField* field = group->fields[i]) static_cast<Window*>(field)->set_focus(0);
	}
}

// 0x006201f0 advances the selected control of the virtual form's list
// when it has one, otherwise the ordinary window focus.
void text_field_focus_next(Form* form) {
	Window* window = TextFieldGroup::from_form(form)->form();
	ControlList* controls = &window->controls;
	if (controls->count && controls->first) {
		Window* selected(static_cast<ControlNode*>(controls->cursor)->control);
		if (selected) {
			selected->advance_focus();
			return;
		}
	}
	window->Window::advance_focus();
}

TextFieldGroup* text_field_delete(Form* entry, uint32_t flags) {
	return destroy(entry, flags);
}

TextFieldGroup* text_field_surface_delete(Surface* entry, uint32_t flags) {
	return destroy(Form::from_surface(entry), flags);
}

TextFieldGroup* text_field_button_delete(ListBoxBase* entry, uint32_t flags) {
	return destroy(form_of(entry), flags);
}

void text_field_paint_thunk(Form* entry) {
	ui::text_field_group_paint(entry);
}

void text_field_button_paint_thunk(ListBoxBase* entry) {
	ui::text_field_group_paint(form_of(entry));
}

void text_field_set_focus_thunk(Form* entry, uint32_t has_focus) {
	text_field_set_focus(entry, has_focus);
}

void text_field_focus_next_thunk(Form* entry) {
	text_field_focus_next(entry);
}

uint32_t text_field_make_thunk(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	return ui::text_field_group_make(entry, parent, x, y, flags);
}

} // namespace civ3::engine

