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

TextFieldGroup* destroy(TextFieldGroup* group, uint32_t flags) {
	group->~TextFieldGroup();
	if (flags & 1) crt::operator_delete(group);
	return group;
}

} // namespace

// 0x006201a0 gives focus to the first field, or clears it from every field.
void text_field_set_focus(TextFieldGroupState* group, uint32_t has_focus) {
	if (has_focus) {
		if (TextField* first = group->fields[0]) static_cast<Window*>(first)->set_focus(has_focus);
		return;
	}
	for (uint32_t i = 0; i < TextFieldGroupState::count; ++i) {
		if (TextField* field = group->fields[i]) static_cast<Window*>(field)->set_focus(0);
	}
}

// 0x006201f0 advances the selected control of the form's list
// when it has one, otherwise the ordinary window focus.
void text_field_focus_next(TextFieldGroupState* group) {
	Window* window = group->form();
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
	return destroy(static_cast<TextFieldGroup*>(entry), flags);
}

TextFieldGroup* text_field_surface_delete(Surface* entry, uint32_t flags) {
	return destroy(static_cast<TextFieldGroup*>(Form::from_surface(entry)), flags);
}

TextFieldGroup* text_field_button_delete(ListBoxBase* entry, uint32_t flags) {
	return destroy(static_cast<TextFieldGroup*>(entry), flags);
}

void text_field_paint_thunk(Form* entry) {
	ui::text_field_group_paint(static_cast<TextFieldGroup*>(entry));
}

void text_field_button_paint_thunk(ListBoxBase* entry) {
	ui::text_field_group_paint(static_cast<TextFieldGroup*>(entry));
}

void text_field_set_focus_thunk(Form* entry, uint32_t has_focus) {
	text_field_set_focus(static_cast<TextFieldGroup*>(entry), has_focus);
}

void text_field_focus_next_thunk(Form* entry) {
	text_field_focus_next(static_cast<TextFieldGroup*>(entry));
}

uint32_t text_field_make_thunk(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	return ui::text_field_group_make(static_cast<TextFieldGroup*>(entry), parent, x, y, flags);
}

} // namespace civ3::engine

