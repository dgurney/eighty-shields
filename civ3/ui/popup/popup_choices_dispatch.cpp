// The choice controls' form and list-part slots forward to the control
// selected by the script. The vtable thunks first apply the respective
// virtual base's construction displacement.
#include "civ3/ui/popup.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/text_field_group.h"

namespace civ3::ui {
namespace {

using Choices = PopupChoices;

template <auto method, class... Args>
uint32_t slot_result(Args... args) {
	if constexpr (std::is_void_v<decltype(method(args...))>) {
		method(args...);
		return 0u;
	} else {
		return method(args...);
	}
}

Form* grid_form(Choices* self) {
	return self->virtual_form();
}

} // namespace

ScrollBar* popup_choices_parent_slot_20(Form* entry) {
	Choices* self = Choices::from_form(entry);
	if (self->kind != Choices::list_kind) return 0;
	return static_cast<civ3::Control*>(self->virtual_form())->parent_slot_20();
}

uint32_t popup_choices_parent_slot_24(Form* entry, uint32_t value) {
	Choices* self = Choices::from_form(entry);
	if (self->kind != Choices::list_kind) return value;
	return static_cast<civ3::Control*>(self->virtual_form())->parent_slot_24(value);
}

Word popup_choices_paint(Form* entry) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::check_kind: return check_box_paint(self->virtual_form());
	case Choices::list_kind: return list_box_paint(self->virtual_form());
	case Choices::text_kind: return slot_result<text_field_group_paint>(self->virtual_form());
	case Choices::grid_kind: return choice_grid_paint(grid_form(self));
	case Choices::radio_kind: return radio_list_paint(self->virtual_form());
	default: return self->kind - 1;
	}
}

uint32_t popup_choices_wheel(Form* entry, int32_t delta, int32_t x, int32_t y) {
	Choices* self = Choices::from_form(entry);
	if (self->kind != Choices::list_kind) return self->kind - 2;
	return slot_result<list_box_wheel>(self->virtual_form(), delta, x, y);
}

uint32_t popup_choices_scroll(Form* entry, int32_t how, int32_t value) {
	Choices* self = Choices::from_form(entry);
	if (self->kind != Choices::list_kind) return self->kind - 2;
	return slot_result<list_box_scroll>(self->virtual_form(), how, value);
}

Word popup_choices_mouse_move(Form* entry, int32_t x, int32_t y) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::check_kind: return check_box_mouse_move(self->virtual_form(), x, y);
	case Choices::list_kind: return list_box_mouse_move(self->virtual_form(), x, y);
	case Choices::grid_kind: return engine_noop_2(grid_form(self), x, y);
	case Choices::radio_kind: return radio_list_mouse_move(self->virtual_form(), x, y);
	default: return self->kind - 1;
	}
}

uint32_t popup_choices_forget_hover(Form* entry, int32_t x, int32_t y) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::check_kind: return check_box_forget_hover(self->virtual_form(), x, y);
	case Choices::list_kind: return slot_result<list_box_forget_hover>(self->virtual_form(), x, y);
	case Choices::grid_kind: return engine_noop_2(grid_form(self), x, y);
	case Choices::radio_kind: return radio_list_forget_hover(self->virtual_form(), x, y);
	default: return self->kind - 1;
	}
}

uint32_t popup_choices_parent_slot_74(Form* entry, int32_t x, int32_t y) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::list_kind: return slot_result<list_box_parent_slot_74>(self->virtual_form(), x, y);
	case Choices::grid_kind: return choice_grid_select_at(grid_form(self), x, y);
	default: return self->kind - 1;
	}
}

uint32_t popup_choices_mouse_down(Form* entry, int32_t x, int32_t y) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::check_kind: return check_box_press(self->virtual_form(), x, y);
	case Choices::list_kind: return list_box_mouse_down(self->virtual_form(), x, y);
	case Choices::grid_kind: return choice_grid_press_78(grid_form(self), x, y);
	case Choices::radio_kind: return radio_list_mouse_down(self->virtual_form(), x, y);
	default: return self->kind - 1;
	}
}

uint32_t popup_choices_key_down(Form* entry, uint32_t key) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::check_kind: return check_box_key_down(self->virtual_form(), key);
	case Choices::list_kind: return list_box_key_down(self->virtual_form(), key);
	case Choices::grid_kind: return choice_grid_key(grid_form(self), key);
	case Choices::radio_kind: return radio_list_key_down(self->virtual_form(), key);
	default: return 0;
	}
}

uint32_t popup_choices_chosen(Form* entry, int32_t x, int32_t y) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::check_kind: return check_box_chosen(self->virtual_form(), x, y);
	case Choices::list_kind: return slot_result<list_box_chosen>(self->virtual_form(), x, y);
	case Choices::grid_kind: return choice_grid_press_98(grid_form(self), x, y);
	case Choices::radio_kind: return radio_list_chosen(self->virtual_form(), x, y);
	default: return self->kind - 1;
	}
}

uint32_t popup_choices_press_7c(Form* entry, int32_t x, int32_t y) {
	Choices* self = Choices::from_form(entry);
	if (self->kind != Choices::grid_kind) return self->kind;
	return choice_grid_press_7c(grid_form(self), x, y);
}

namespace {

template <auto method>
uint32_t grid_press(Form* entry, int32_t x, int32_t y) {
	Choices* self = Choices::from_form(entry);
	if (self->kind != Choices::grid_kind) return 0u;
	return method(grid_form(self), x, y);
}

} // namespace

uint32_t popup_choices_press_80(Form* entry, int32_t x, int32_t y) {
	return grid_press<choice_grid_press_80>(entry, x, y);
}

uint32_t popup_choices_press_84(Form* entry, int32_t x, int32_t y) {
	return grid_press<choice_grid_press_84>(entry, x, y);
}

uint32_t popup_choices_press_88(Form* entry, int32_t x, int32_t y) {
	return grid_press<choice_grid_press_88>(entry, x, y);
}

uint32_t popup_choices_press_9c(Form* entry, int32_t x, int32_t y) {
	return grid_press<choice_grid_press_9c>(entry, x, y);
}

uint32_t popup_choices_refresh(Form* entry, uint32_t state) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::check_kind: return check_box_refresh(self->virtual_form(), state);
	case Choices::list_kind: return engine::engine_noop_argument(state);
	case Choices::text_kind: return slot_result<engine::text_field_set_focus>(self->virtual_form(), state);
	case Choices::grid_kind: return choice_grid_refresh(grid_form(self), state);
	case Choices::radio_kind: return radio_list_refresh(self->virtual_form(), state);
	default: return self->kind - 1;
	}
}

uint32_t popup_choices_focus_next(Form* entry) {
	Choices* self = Choices::from_form(entry);
	switch (self->kind) {
	case Choices::check_kind:
	case Choices::list_kind:
	case Choices::grid_kind:
	case Choices::radio_kind: return slot_result<engine::window_focus_next>(self->virtual_form());
	case Choices::text_kind: return slot_result<engine::text_field_focus_next>(self->virtual_form());
	default: return self->kind - 1;
	}
}

uint32_t popup_choices_attach(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	return Choices::from_part(entry)->attach(parent, x, y, flags, 7);
}

ScrollBar* popup_choices_slot_18(Form* entry) {
	return popup_choices_parent_slot_20(entry);
}

uint32_t popup_choices_slot_1c(Form* entry, uint32_t value) {
	return popup_choices_parent_slot_24(entry, value);
}

Word popup_choices_slot_58(Form* entry) {
	return popup_choices_paint(entry);
}

uint32_t popup_choices_slot_64(Form* entry, int32_t delta, int32_t x, int32_t y) {
	return popup_choices_wheel(entry, delta, x, y);
}

Word popup_choices_slot_6c(Form* entry, int32_t x, int32_t y) {
	return popup_choices_mouse_move(entry, x, y);
}

uint32_t popup_choices_slot_70(Form* entry, int32_t x, int32_t y) {
	return popup_choices_forget_hover(entry, x, y);
}

uint32_t popup_choices_slot_74(Form* entry, int32_t x, int32_t y) {
	return popup_choices_parent_slot_74(entry, x, y);
}

uint32_t popup_choices_slot_78(Form* entry, int32_t x, int32_t y) {
	return popup_choices_mouse_down(entry, x, y);
}

uint32_t popup_choices_slot_7c(Form* entry, int32_t x, int32_t y) {
	return popup_choices_press_7c(entry, x, y);
}

uint32_t popup_choices_slot_80(Form* entry, int32_t x, int32_t y) {
	return popup_choices_press_80(entry, x, y);
}

uint32_t popup_choices_slot_84(Form* entry, int32_t x, int32_t y) {
	return popup_choices_press_84(entry, x, y);
}

uint32_t popup_choices_slot_88(Form* entry, int32_t x, int32_t y) {
	return popup_choices_press_88(entry, x, y);
}

uint32_t popup_choices_slot_90(Form* entry, uint32_t key) {
	return popup_choices_key_down(entry, key);
}

uint32_t popup_choices_slot_98(Form* entry, int32_t x, int32_t y) {
	return popup_choices_chosen(entry, x, y);
}

uint32_t popup_choices_slot_9c(Form* entry, int32_t x, int32_t y) {
	return popup_choices_press_9c(entry, x, y);
}

uint32_t popup_choices_slot_e4(Form* entry, int32_t how, int32_t value) {
	return popup_choices_scroll(entry, how, value);
}

uint32_t popup_choices_slot_f0(Form* entry, uint32_t state) {
	return popup_choices_refresh(entry, state);
}

uint32_t popup_choices_slot_12c(Form* entry) {
	return popup_choices_focus_next(entry);
}

Word popup_choices_part_paint(ListBoxBase* part) {
	Choices* self = Choices::from_part(part);
	return popup_choices_paint(self->virtual_form());
}

uint32_t popup_choices_part_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	return popup_choices_attach(part, parent, x, y, flags);
}

} // namespace civ3::ui

