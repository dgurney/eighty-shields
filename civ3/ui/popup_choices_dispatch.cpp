// The choice controls' form and list-part slots forward to the control
// selected by the script. The vtable thunks first apply the respective
// virtual base's construction displacement.
#include "civ3/ui/native/popup_choices_dispatch.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/engine/native/text_field_thunks.h"
#include "civ3/engine/native/window_focus.h"
#include "civ3/ui/native/check_box_form.h"
#include "civ3/ui/native/choice_grid_input.h"
#include "civ3/ui/native/popup_choices_parts.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/ui/native/text_field_group.h"

namespace civ3::ui {
namespace {

using Choices = PopupChoicesStorage;

template <auto method, class... Args>
uint32_t slot_result(rc::Cpu& c, Args... args) {
	if constexpr (std::is_void_v<decltype(direct<method>(c, args...))>) {
		direct<method>(c, args...);
		return previous_result(c);
	} else {
		return direct<method>(c, args...);
	}
}

gaddr<void> grid_form(Choices self) {
	return self.grid_form_entry().addr;
}

} // namespace

gaddr<ScrollBar> popup_choices_parent_slot_20(rc::Cpu& c, Form entry) {
	const Choices self = Choices::from_form(entry);
	if (self.kind() != Choices::list_kind) return 0;
	return direct<control_parent_slot_20>(c, self.list_form_entry());
}

uint32_t popup_choices_parent_slot_24(rc::Cpu& c, Form entry, uint32_t value) {
	const Choices self = Choices::from_form(entry);
	if (self.kind() != Choices::list_kind) return value;
	return direct<control_parent_slot_24>(c, self.list_form_entry(), value);
}

uint32_t popup_choices_paint(rc::Cpu& c, Form entry) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_paint>(c, self.check_form_entry());
	case Choices::list_kind: return direct<list_box_paint>(c, self.list_form_entry());
	case Choices::text_kind: return slot_result<text_field_group_paint>(c, self.text_form_entry());
	case Choices::grid_kind: return direct<choice_grid_paint>(c, grid_form(self));
	case Choices::radio_kind: return direct<radio_list_paint>(c, self.radio_form_entry());
	default: return self.kind() - 1;
	}
}

uint32_t popup_choices_wheel(rc::Cpu& c, Form entry, int32_t delta, int32_t x, int32_t y) {
	const Choices self = Choices::from_form(entry);
	if (self.kind() != Choices::list_kind) return self.kind() - 2;
	return slot_result<list_box_wheel>(c, self.list_form_entry(), delta, x, y);
}

uint32_t popup_choices_scroll(rc::Cpu& c, Form entry, int32_t how, int32_t value) {
	const Choices self = Choices::from_form(entry);
	if (self.kind() != Choices::list_kind) return self.kind() - 2;
	return slot_result<list_box_scroll>(c, self.list_form_entry(), how, value);
}

uint32_t popup_choices_mouse_move(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_mouse_move>(c, self.check_form_entry(), x, y);
	case Choices::list_kind: return direct<list_box_mouse_move>(c, self.list_form_entry(), x, y);
	case Choices::grid_kind: return direct<engine_noop_2>(c, grid_form(self).addr, x, y);
	case Choices::radio_kind: return direct<radio_list_mouse_move>(c, self.radio_form_entry(), x, y);
	default: return self.kind() - 1;
	}
}

uint32_t popup_choices_forget_hover(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_forget_hover>(c, self.check_form_entry(), x, y);
	case Choices::list_kind: return slot_result<list_box_forget_hover>(c, self.list_form_entry(), x, y);
	case Choices::grid_kind: return direct<engine_noop_2>(c, grid_form(self).addr, x, y);
	case Choices::radio_kind: return direct<radio_list_forget_hover>(c, self.radio_form_entry(), x, y);
	default: return self.kind() - 1;
	}
}

uint32_t popup_choices_parent_slot_74(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::list_kind: return slot_result<list_box_parent_slot_74>(c, self.list_form_entry(), x, y);
	case Choices::grid_kind: return direct<choice_grid_select_at>(c, grid_form(self), x, y);
	default: return self.kind() - 1;
	}
}

uint32_t popup_choices_mouse_down(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_press>(c, self.check_form_entry(), x, y);
	case Choices::list_kind: return direct<list_box_mouse_down>(c, self.list_form_entry(), x, y);
	case Choices::grid_kind: return direct<choice_grid_press_78>(c, grid_form(self), x, y);
	case Choices::radio_kind: return direct<radio_list_mouse_down>(c, self.radio_form_entry(), x, y);
	default: return self.kind() - 1;
	}
}

uint32_t popup_choices_key_down(rc::Cpu& c, Form entry, uint32_t key) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_key_down>(c, self.check_form_entry(), key);
	case Choices::list_kind: return direct<list_box_key_down>(c, self.list_form_entry(), key);
	case Choices::grid_kind: return direct<choice_grid_key>(c, grid_form(self), key);
	case Choices::radio_kind: return direct<radio_list_key_down>(c, self.radio_form_entry(), key);
	default: return 0;
	}
}

uint32_t popup_choices_chosen(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_chosen>(c, self.check_form_entry(), x, y);
	case Choices::list_kind: return slot_result<list_box_chosen>(c, self.list_form_entry(), x, y);
	case Choices::grid_kind: return direct<choice_grid_press_98>(c, grid_form(self), x, y);
	case Choices::radio_kind: return direct<radio_list_chosen>(c, self.radio_form_entry(), x, y);
	default: return self.kind() - 1;
	}
}

uint32_t popup_choices_press_7c(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	const Choices self = Choices::from_form(entry);
	if (self.kind() != Choices::grid_kind) return self.kind();
	return direct<choice_grid_press_7c>(c, grid_form(self), x, y);
}

namespace {

template <auto method>
uint32_t grid_press(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	const Choices self = Choices::from_form(entry);
	if (self.kind() != Choices::grid_kind) return previous_result(c);
	return direct<method>(c, grid_form(self), x, y);
}

} // namespace

uint32_t popup_choices_press_80(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return grid_press<choice_grid_press_80>(c, entry, x, y);
}

uint32_t popup_choices_press_84(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return grid_press<choice_grid_press_84>(c, entry, x, y);
}

uint32_t popup_choices_press_88(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return grid_press<choice_grid_press_88>(c, entry, x, y);
}

uint32_t popup_choices_press_9c(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return grid_press<choice_grid_press_9c>(c, entry, x, y);
}

uint32_t popup_choices_refresh(rc::Cpu& c, Form entry, uint32_t state) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_refresh>(c, self.check_form_entry(), state);
	case Choices::list_kind: return direct<engine::engine_noop_argument>(c, state);
	case Choices::text_kind: return slot_result<engine::text_field_set_focus>(c, self.text_form_entry(), state);
	case Choices::grid_kind: return direct<choice_grid_refresh>(c, grid_form(self), state);
	case Choices::radio_kind: return direct<radio_list_refresh>(c, self.radio_form_entry(), state);
	default: return self.kind() - 1;
	}
}

uint32_t popup_choices_focus_next(rc::Cpu& c, Form entry) {
	const Choices self = Choices::from_form(entry);
	switch (self.kind().get()) {
	case Choices::check_kind:
	case Choices::list_kind:
	case Choices::grid_kind:
	case Choices::radio_kind: return slot_result<engine::window_focus_next>(c, self.virtual_form().window());
	case Choices::text_kind: return slot_result<engine::text_field_focus_next>(c, self.text_form_entry());
	default: return self.kind() - 1;
	}
}

uint32_t popup_choices_attach(rc::Cpu& c, ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return attach_popup_choices(c, Choices::from_part(entry), parent, x, y, flags, 7);
}

gaddr<ScrollBar> popup_choices_slot_18(rc::Cpu& c, Form entry) {
	return direct<popup_choices_parent_slot_20>(c, entry.adjusted_this());
}

uint32_t popup_choices_slot_1c(rc::Cpu& c, Form entry, uint32_t value) {
	return direct<popup_choices_parent_slot_24>(c, entry.adjusted_this(), value);
}

uint32_t popup_choices_slot_58(rc::Cpu& c, Form entry) {
	return direct<popup_choices_paint>(c, entry.adjusted_this());
}

uint32_t popup_choices_slot_64(rc::Cpu& c, Form entry, int32_t delta, int32_t x, int32_t y) {
	return direct<popup_choices_wheel>(c, entry.adjusted_this(), delta, x, y);
}

uint32_t popup_choices_slot_6c(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_mouse_move>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_70(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_forget_hover>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_74(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_parent_slot_74>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_78(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_mouse_down>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_7c(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_press_7c>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_80(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_press_80>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_84(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_press_84>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_88(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_press_88>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_90(rc::Cpu& c, Form entry, uint32_t key) {
	return direct<popup_choices_key_down>(c, entry.adjusted_this(), key);
}

uint32_t popup_choices_slot_98(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_chosen>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_9c(rc::Cpu& c, Form entry, int32_t x, int32_t y) {
	return direct<popup_choices_press_9c>(c, entry.adjusted_this(), x, y);
}

uint32_t popup_choices_slot_e4(rc::Cpu& c, Form entry, int32_t how, int32_t value) {
	return direct<popup_choices_scroll>(c, entry.adjusted_this(), how, value);
}

uint32_t popup_choices_slot_f0(rc::Cpu& c, Form entry, uint32_t state) {
	return direct<popup_choices_refresh>(c, entry.adjusted_this(), state);
}

uint32_t popup_choices_slot_12c(rc::Cpu& c, Form entry) {
	return direct<popup_choices_focus_next>(c, entry.adjusted_this());
}


uint32_t popup_choices_part_paint(rc::Cpu& c, ListBoxBase part) {
	const Choices self = Choices::from_part(part.adjusted_this());
	return direct<popup_choices_paint>(c, self.form());
}

uint32_t popup_choices_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return direct<popup_choices_attach>(c, part.adjusted_this(), parent, x, y, flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_choices_parent_slot_20, civ3::ui::popup_choices_parent_slot_20);
CIV3_ADAPTER(popup_choices_parent_slot_24, civ3::ui::popup_choices_parent_slot_24);
CIV3_ADAPTER(popup_choices_paint, civ3::ui::popup_choices_paint);
CIV3_ADAPTER(popup_choices_wheel, civ3::ui::popup_choices_wheel);
CIV3_ADAPTER(popup_choices_scroll, civ3::ui::popup_choices_scroll);
CIV3_ADAPTER(popup_choices_mouse_move, civ3::ui::popup_choices_mouse_move);
CIV3_ADAPTER(popup_choices_forget_hover, civ3::ui::popup_choices_forget_hover);
CIV3_ADAPTER(popup_choices_parent_slot_74, civ3::ui::popup_choices_parent_slot_74);
CIV3_ADAPTER(popup_choices_mouse_down, civ3::ui::popup_choices_mouse_down);
CIV3_ADAPTER(popup_choices_key_down, civ3::ui::popup_choices_key_down);
CIV3_ADAPTER(popup_choices_chosen, civ3::ui::popup_choices_chosen);
CIV3_ADAPTER(popup_choices_press_7c, civ3::ui::popup_choices_press_7c);
CIV3_ADAPTER(popup_choices_press_80, civ3::ui::popup_choices_press_80);
CIV3_ADAPTER(popup_choices_press_84, civ3::ui::popup_choices_press_84);
CIV3_ADAPTER(popup_choices_press_88, civ3::ui::popup_choices_press_88);
CIV3_ADAPTER(popup_choices_press_9c, civ3::ui::popup_choices_press_9c);
CIV3_ADAPTER(popup_choices_refresh, civ3::ui::popup_choices_refresh);
CIV3_ADAPTER(popup_choices_focus_next, civ3::ui::popup_choices_focus_next);
CIV3_ADAPTER(popup_choices_attach, civ3::ui::popup_choices_attach);
CIV3_ADAPTER(popup_choices_slot_18, civ3::ui::popup_choices_slot_18);
CIV3_ADAPTER(popup_choices_slot_1c, civ3::ui::popup_choices_slot_1c);
CIV3_ADAPTER(popup_choices_slot_58, civ3::ui::popup_choices_slot_58);
CIV3_ADAPTER(popup_choices_slot_64, civ3::ui::popup_choices_slot_64);
CIV3_ADAPTER(popup_choices_slot_6c, civ3::ui::popup_choices_slot_6c);
CIV3_ADAPTER(popup_choices_slot_70, civ3::ui::popup_choices_slot_70);
CIV3_ADAPTER(popup_choices_slot_74, civ3::ui::popup_choices_slot_74);
CIV3_ADAPTER(popup_choices_slot_78, civ3::ui::popup_choices_slot_78);
CIV3_ADAPTER(popup_choices_slot_7c, civ3::ui::popup_choices_slot_7c);
CIV3_ADAPTER(popup_choices_slot_80, civ3::ui::popup_choices_slot_80);
CIV3_ADAPTER(popup_choices_slot_84, civ3::ui::popup_choices_slot_84);
CIV3_ADAPTER(popup_choices_slot_88, civ3::ui::popup_choices_slot_88);
CIV3_ADAPTER(popup_choices_slot_90, civ3::ui::popup_choices_slot_90);
CIV3_ADAPTER(popup_choices_slot_98, civ3::ui::popup_choices_slot_98);
CIV3_ADAPTER(popup_choices_slot_9c, civ3::ui::popup_choices_slot_9c);
CIV3_ADAPTER(popup_choices_slot_e4, civ3::ui::popup_choices_slot_e4);
CIV3_ADAPTER(popup_choices_slot_f0, civ3::ui::popup_choices_slot_f0);
CIV3_ADAPTER(popup_choices_slot_12c, civ3::ui::popup_choices_slot_12c);
CIV3_ADAPTER(popup_choices_part_paint, civ3::ui::popup_choices_part_paint);
CIV3_ADAPTER(popup_choices_part_attach, civ3::ui::popup_choices_part_attach);
