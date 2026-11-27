// The list box's methods of its form's part
// (civ3/include/civ3/ui/list_box.h), which its vtables'
// thunks reach with `this` the form: the box's own fields are below it (the
// box at -0x64), its vbptr at -0x60. The thunks, `sub ecx, [ecx-4]` with
// the vtordisp before the virtual base, and those of the surface and the
// list's parts, which move `this` back to the form, are here too.

#include "civ3/ui/native/list_box_form.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/window_scroll.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::ui {

namespace {

ListBox box_of(Form form) { return ListBox::from_form(form); }

Window parent_of(ListBox box) { return box.window().window().parent()->as<Window>(); }

void forget_hover(ListBox box) { box.base().hovered_row() = -1; }

// list_box_chosen (0x006187e0) notifies the parent's hook at 0x98,
// entry 33 of its event_hooks array beginning at 0x14.
struct ChoiceHookLayout {
	[[maybe_unused]] static constexpr bool partial = true;
	vptr vtable;
};
struct ChoiceHook : View<ChoiceHook, ChoiceHookLayout> {
	using View::View;
	CIV3_VIRTUAL(notify, 0x1c, void())
};
constexpr uint32_t choice_hook = 33;
// The original event hook at 0x98 is entry 33.

} // namespace

ListBox list_box_delete(Form form, uint32_t flags) {
	const ListBox box = box_of(form);
	list_box_destruct(form);
	list_part_destruct(box.standalone_part());
	engine::form_destruct(form);
	if (flags & 1) crt::operator_delete(box.ptr());
	return box;
}

gaddr<ScrollBar> control_parent_slot_20(Form form) {
	const Window window = box_of(form).window().window();
	const Window parent = window.parent()->as<Window>();
	if (!(window.flags() & ListBox::flag_40) || !parent) return nullptr;
	return parent.make_scroll_bar().ptr();
}

uint32_t control_parent_slot_24(Form form, uint32_t value) {
	const Window window = box_of(form).window().window();
	const Window parent = window.parent()->as<Window>();
	if (!(window.flags() & ListBox::flag_40) || !parent) return value;
	return parent.translate_control_value(value);
}

void list_box_forget_hover(Form form, uint32_t, uint32_t) {
	const ListBox box = box_of(form);
	forget_hover(box);
	box.window().window().refresh();
}

// The parent's release of the left button (a window's slot 0x74), whose
// result the window's dispatch reads nothing of (0x00605abc).
void list_box_parent_slot_74(Form form, uint32_t x, uint32_t y) {
	if (const Window parent = parent_of(box_of(form))) parent.left_button_up(x, y);
}

uint32_t list_box_notice_78(Form form, uint32_t x, uint32_t y) {
	list_box_notice() = 1;
	const uint32_t result = box_of(form).window().window().left_button_down(x, y);
	list_box_notice() = 0;
	return result;
}

uint32_t list_box_notice_98(Form form, uint32_t x, uint32_t y) {
	list_box_notice() = 1;
	const uint32_t result = box_of(form).window().window().left_double_click(x, y);
	list_box_notice() = 0;
	return result;
}

uint32_t list_box_form_slot_e8(Form form, uint32_t how, uint32_t value) {
	return box_of(form).window().window().scroll(how, value);
}

void list_box_scroll(Form form, int32_t how, int32_t value) {
	const ListBox box = box_of(form);
	window_handling() = parent_of(box);
	const int32_t top = box.top();
	const ListBoxBase base = box.base();
	const int32_t selected = base.selected();
	if (how == -2) box.top() = base.column_rows() * value;
	else if (how == -1) box.top() = value;
	if (scroll_bar_keyed()) list_box_select_row(box, box.top(), 1);
	if (box.top() != top) {
		forget_hover(box);
		box.window().window().refresh();
		return;
	}
	if (selected != base.selected()) {
		box.draw_row(selected);
		box.draw_row(base.selected());
	}
	engine::window_blit(box.window());
}

void list_box_chosen(Form form, uint32_t, uint32_t) {
	const ListBox box = box_of(form);
	window_handling() = parent_of(box);
	forget_hover(box);
	if (const Code<void(int32_t)> callback = box.on_chosen().get())
		callback(list_box_selected_id(box.base()));
	const Window parent = parent_of(box);
	if (!parent) return;
	parent.list_row_chosen(list_box_selected_id(box.base()));
	const uint32_t notice = list_box_notice();
	const Window again = parent_of(box);
	again.list_row_notice(list_box_selected_id(box.base()), notice);
	const ChoiceHook hook = parent_of(box).event_hooks()[choice_hook]->as<ChoiceHook>();
	if (hook) hook.notify();
}

void list_box_wheel(Form form, int32_t delta, uint32_t, uint32_t) {
	const ListBox box = box_of(form);
	if (!(box.window().window().flags() & ListBox::scrolls_down)) return;
	const int32_t top = box.top();
	if (delta > 0) {
		if (top <= 0) return;
		box.top() = top - 1;
	} else {
		if (top >= box.base().rows().count() - 1) return;
		box.top() = top + 1;
	}
	engine::window_scroll_v_to(box.window().window(), box.top());
	forget_hover(box);
	box.window().window().refresh();
}

} // namespace civ3::ui

namespace civ3::ui {

// The form and list-part thunks undo the construction displacement of their virtual base.
ListBox list_box_delete_thunk(Form form, uint32_t flags) {
	return list_box_delete(form.adjusted_this(), flags);
}

ListBox list_box_surface_delete(Surface surface, uint32_t flags) {
	const Form form = Form::from_surface(surface);
	return list_box_delete(form.adjusted_this(), flags);
}

ListBox list_box_part_delete(ListBoxBase part, uint32_t flags) {
	const Form form = ListBox::from_part(part.adjusted_this()).standalone_form();
	return list_box_delete(form, flags);
}

gaddr<ScrollBar> list_box_slot_18(Form form) {
	return control_parent_slot_20(form.adjusted_this());
}

uint32_t list_box_slot_1c(Form form, uint32_t value) {
	return control_parent_slot_24(form.adjusted_this(), value);
}

uint32_t list_box_slot_58(Form form) {
	return list_box_paint(form.adjusted_this());
}

void list_box_slot_64(Form form, int32_t delta, int32_t x, int32_t y) {
	list_box_wheel(form.adjusted_this(), delta, x, y);
}

uint32_t list_box_slot_6c(Form form, int32_t x, int32_t y) {
	return list_box_mouse_move(form.adjusted_this(), x, y);
}

void list_box_slot_70(Form form, int32_t x, int32_t y) {
	list_box_forget_hover(form.adjusted_this(), x, y);
}

void list_box_slot_74(Form form, int32_t x, int32_t y) {
	list_box_parent_slot_74(form.adjusted_this(), x, y);
}

uint32_t list_box_slot_78(Form form, int32_t x, int32_t y) {
	return list_box_mouse_down(form.adjusted_this(), x, y);
}

uint32_t list_box_slot_84(Form form, int32_t x, int32_t y) {
	return list_box_notice_78(form.adjusted_this(), x, y);
}

uint32_t list_box_slot_90(Form form, uint32_t key) {
	return list_box_key_down(form.adjusted_this(), key);
}

void list_box_slot_98(Form form, int32_t x, int32_t y) {
	list_box_chosen(form.adjusted_this(), x, y);
}

uint32_t list_box_slot_9c(Form form, int32_t x, int32_t y) {
	return list_box_notice_98(form.adjusted_this(), x, y);
}

uint32_t list_box_slot_e4(Form form, int32_t how, int32_t value) {
	return list_box_form_slot_e8(form.adjusted_this(), how, value);
}

void list_box_slot_e8(Form form, int32_t how, int32_t value) {
	list_box_scroll(form.adjusted_this(), how, value);
}

uint32_t list_box_slot_f0(Form, uint32_t state) {
	return engine::engine_noop_argument(state);
}

int32_t list_box_part_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return list_box_attach(part.adjusted_this(), parent, x, y, flags);
}

uint32_t list_box_part_paint(ListBoxBase part) {
	const Form form = ListBox::from_part(part.adjusted_this()).standalone_form();
	return list_box_paint(form);
}

} // namespace civ3::ui

