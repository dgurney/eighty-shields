// The text field group's virtual-base thunks. Its constructor (0x0061f4a0)
// leaves a displacement before the form's and list part's vtables for the
// thunks to subtract before reaching the corresponding method.
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/text_field_thunks.h"
#include "civ3/engine/native/window_focus.h"
#include "civ3/ui/control_node.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/native/text_field_group.h"

namespace civ3::engine {
namespace {

Form form_of(ListBoxBase entry) {
	return TextFieldGroup::from_part(entry.adjusted_this()).fixed_form();
}

TextFieldGroup destroy(rc::Cpu& c, Form form, uint32_t flags) {
	const TextFieldGroup group = TextFieldGroup::from_form(form);
	direct<ui::text_field_group_destruct>(c, form);
	direct<ui::list_part_destruct>(c, group.fixed_part());
	direct<form_destruct>(c, form);
	if (flags & 1) direct<crt::operator_delete>(c, group.addr);
	return group;
}

} // namespace

// 0x006201a0 gives focus to the first field, or clears it from every field.
void text_field_set_focus(rc::Cpu& c, Form form, uint32_t has_focus) {
	const TextFieldGroup group = TextFieldGroup::from_form(form);
	if (has_focus) {
		if (const TextField first = *group.fields()[0]) Window(c, first.addr).set_focus(c, has_focus);
		return;
	}
	for (uint32_t i = 0; i < TextFieldGroup::count; ++i) {
		if (const TextField field = *group.fields()[i]) Window(c, field.addr).set_focus(c, 0);
	}
}

// 0x006201f0 advances the selected control of the virtual form's list
// when it has one, otherwise the ordinary window focus.
void text_field_focus_next(rc::Cpu& c, Form form) {
	const Window window = TextFieldGroup::from_form(form).form().window();
	const ControlList controls = window.controls();
	if (controls.count() && controls.first()) {
		const Window selected(c, ControlNode(c, controls.cursor()).control());
		if (selected) {
			selected.advance_focus(c);
			return;
		}
	}
	direct<window_focus_next>(c, window);
}

TextFieldGroup text_field_delete(rc::Cpu& c, Form entry, uint32_t flags) {
	return destroy(c, entry.adjusted_this(), flags);
}

TextFieldGroup text_field_surface_delete(rc::Cpu& c, Surface entry, uint32_t flags) {
	return destroy(c, Form::from_surface(entry).adjusted_this(), flags);
}

TextFieldGroup text_field_button_delete(rc::Cpu& c, ListBoxBase entry, uint32_t flags) {
	return destroy(c, form_of(entry), flags);
}

void text_field_paint_thunk(rc::Cpu& c, Form entry) {
	direct<ui::text_field_group_paint>(c, entry.adjusted_this());
}

void text_field_button_paint_thunk(rc::Cpu& c, ListBoxBase entry) {
	direct<ui::text_field_group_paint>(c, form_of(entry));
}

void text_field_set_focus_thunk(rc::Cpu& c, Form entry, uint32_t has_focus) {
	direct<text_field_set_focus>(c, entry.adjusted_this(), has_focus);
}

void text_field_focus_next_thunk(rc::Cpu& c, Form entry) {
	direct<text_field_focus_next>(c, entry.adjusted_this());
}

uint32_t text_field_make_thunk(rc::Cpu& c, ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return direct<ui::text_field_group_make>(c, entry.adjusted_this(), parent, x, y, flags);
}

} // namespace civ3::engine

CIV3_ADAPTER(text_field_set_focus, civ3::engine::text_field_set_focus);
CIV3_ADAPTER(text_field_focus_next, civ3::engine::text_field_focus_next);
CIV3_ADAPTER(text_field_delete, civ3::engine::text_field_delete);
CIV3_ADAPTER(text_field_surface_delete, civ3::engine::text_field_surface_delete);
CIV3_ADAPTER(text_field_button_delete, civ3::engine::text_field_button_delete);
CIV3_ADAPTER(text_field_paint_thunk, civ3::engine::text_field_paint_thunk);
CIV3_ADAPTER(text_field_button_paint_thunk, civ3::engine::text_field_button_paint_thunk);
CIV3_ADAPTER(text_field_set_focus_thunk, civ3::engine::text_field_set_focus_thunk);
CIV3_ADAPTER(text_field_focus_next_thunk, civ3::engine::text_field_focus_next_thunk);
CIV3_ADAPTER(text_field_make_thunk, civ3::engine::text_field_make_thunk);
