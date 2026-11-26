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

CIV3_HAND_WRITTEN(engine_noop_argument);

namespace civ3::ui {

namespace {

ListBox box_of(Form form) { return ListBox::from_form(form); }

Window parent_of(rc::Cpu&, ListBox box) { return box.window().window().parent()->as<Window>(); }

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
static_assert(offsetof(WindowLayout, event_hooks) + choice_hook * sizeof(uint32_t) == 0x98);

} // namespace

ListBox list_box_delete(rc::Cpu& c, Form form, uint32_t flags) {
	const ListBox box = box_of(form);
	direct<list_box_destruct>(c, form);
	direct<list_part_destruct>(c, box.standalone_part());
	direct<engine::form_destruct>(c, form);
	if (flags & 1) direct<crt::operator_delete>(c, box.ptr());
	return box;
}

gaddr<ScrollBar> control_parent_slot_20(rc::Cpu& c, Form form) {
	const Window window = box_of(form).window().window();
	const Window parent = window.parent()->as<Window>();
	if (!(window.flags() & ListBox::flag_40) || !parent) return nullptr;
	return parent.make_scroll_bar(c).ptr();
}

uint32_t control_parent_slot_24(rc::Cpu& c, Form form, uint32_t value) {
	const Window window = box_of(form).window().window();
	const Window parent = window.parent()->as<Window>();
	if (!(window.flags() & ListBox::flag_40) || !parent) return value;
	return parent.translate_control_value(c, value);
}

void list_box_forget_hover(rc::Cpu& c, Form form, uint32_t, uint32_t) {
	const ListBox box = box_of(form);
	forget_hover(box);
	box.window().window().refresh(c);
}

// The parent's release of the left button (a window's slot 0x74), whose
// result the window's dispatch reads nothing of (0x00605abc).
void list_box_parent_slot_74(rc::Cpu& c, Form form, uint32_t x, uint32_t y) {
	if (const Window parent = parent_of(c, box_of(form))) parent.left_button_up(c, x, y);
}

uint32_t list_box_notice_78(rc::Cpu& c, Form form, uint32_t x, uint32_t y) {
	list_box_notice(c) = 1;
	const uint32_t result = box_of(form).window().window().left_button_down(c, x, y);
	list_box_notice(c) = 0;
	return result;
}

uint32_t list_box_notice_98(rc::Cpu& c, Form form, uint32_t x, uint32_t y) {
	list_box_notice(c) = 1;
	const uint32_t result = box_of(form).window().window().left_double_click(c, x, y);
	list_box_notice(c) = 0;
	return result;
}

uint32_t list_box_form_slot_e8(rc::Cpu& c, Form form, uint32_t how, uint32_t value) {
	return box_of(form).window().window().scroll(c, how, value);
}

void list_box_scroll(rc::Cpu& c, Form form, int32_t how, int32_t value) {
	const ListBox box = box_of(form);
	window_handling(c) = parent_of(c, box);
	const int32_t top = box.top();
	const ListBoxBase base = box.base();
	const int32_t selected = base.selected();
	if (how == -2) box.top() = base.column_rows() * value;
	else if (how == -1) box.top() = value;
	if (scroll_bar_keyed(c)) direct<list_box_select_row>(c, box, box.top(), 1);
	if (box.top() != top) {
		forget_hover(box);
		box.window().window().refresh(c);
		return;
	}
	if (selected != base.selected()) {
		box.draw_row(c, selected);
		box.draw_row(c, base.selected());
	}
	direct<engine::window_blit>(c, box.window());
}

void list_box_chosen(rc::Cpu& c, Form form, uint32_t, uint32_t) {
	const ListBox box = box_of(form);
	window_handling(c) = parent_of(c, box);
	forget_hover(box);
	if (const Code<void(int32_t)> callback = box.on_chosen().get())
		callback(c, direct<list_box_selected_id>(c, box.base()));
	const Window parent = parent_of(c, box);
	if (!parent) return;
	parent.list_row_chosen(c, direct<list_box_selected_id>(c, box.base()));
	const uint32_t notice = list_box_notice(c);
	const Window again = parent_of(c, box);
	again.list_row_notice(c, direct<list_box_selected_id>(c, box.base()), notice);
	const ChoiceHook hook = parent_of(c, box).event_hooks()[choice_hook]->as<ChoiceHook>();
	if (hook) hook.notify(c);
}

void list_box_wheel(rc::Cpu& c, Form form, int32_t delta, uint32_t, uint32_t) {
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
	direct<engine::window_scroll_v_to>(c, box.window().window(), box.top());
	forget_hover(box);
	box.window().window().refresh(c);
}

} // namespace civ3::ui

CIV3_ADAPTER(list_box_delete, civ3::ui::list_box_delete);
CIV3_ADAPTER(control_parent_slot_20, civ3::ui::control_parent_slot_20);
CIV3_ADAPTER(control_parent_slot_24, civ3::ui::control_parent_slot_24);
CIV3_ADAPTER(list_box_forget_hover, civ3::ui::list_box_forget_hover);
CIV3_ADAPTER(list_box_parent_slot_74, civ3::ui::list_box_parent_slot_74);
CIV3_ADAPTER(list_box_notice_78, civ3::ui::list_box_notice_78);
CIV3_ADAPTER(list_box_notice_98, civ3::ui::list_box_notice_98);
CIV3_ADAPTER(list_box_form_slot_e8, civ3::ui::list_box_form_slot_e8);
CIV3_ADAPTER(list_box_scroll, civ3::ui::list_box_scroll);
CIV3_ADAPTER(list_box_chosen, civ3::ui::list_box_chosen);
CIV3_ADAPTER(list_box_wheel, civ3::ui::list_box_wheel);

namespace civ3::ui {

// The form and list-part thunks undo the construction displacement of their virtual base.
ListBox list_box_delete_thunk(rc::Cpu& c, Form form, uint32_t flags) {
	return direct<list_box_delete>(c, form.adjusted_this(), flags);
}

ListBox list_box_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	const Form form = Form::from_surface(surface);
	return direct<list_box_delete>(c, form.adjusted_this(), flags);
}

ListBox list_box_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags) {
	const Form form = ListBox::from_part(part.adjusted_this()).standalone_form();
	return direct<list_box_delete>(c, form, flags);
}

gaddr<ScrollBar> list_box_slot_18(rc::Cpu& c, Form form) {
	return direct<control_parent_slot_20>(c, form.adjusted_this());
}

uint32_t list_box_slot_1c(rc::Cpu& c, Form form, uint32_t value) {
	return direct<control_parent_slot_24>(c, form.adjusted_this(), value);
}

uint32_t list_box_slot_58(rc::Cpu& c, Form form) {
	return direct<list_box_paint>(c, form.adjusted_this());
}

void list_box_slot_64(rc::Cpu& c, Form form, int32_t delta, int32_t x, int32_t y) {
	direct<list_box_wheel>(c, form.adjusted_this(), delta, x, y);
}

uint32_t list_box_slot_6c(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<list_box_mouse_move>(c, form.adjusted_this(), x, y);
}

void list_box_slot_70(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	direct<list_box_forget_hover>(c, form.adjusted_this(), x, y);
}

void list_box_slot_74(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	direct<list_box_parent_slot_74>(c, form.adjusted_this(), x, y);
}

uint32_t list_box_slot_78(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<list_box_mouse_down>(c, form.adjusted_this(), x, y);
}

uint32_t list_box_slot_84(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<list_box_notice_78>(c, form.adjusted_this(), x, y);
}

uint32_t list_box_slot_90(rc::Cpu& c, Form form, uint32_t key) {
	return direct<list_box_key_down>(c, form.adjusted_this(), key);
}

void list_box_slot_98(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	direct<list_box_chosen>(c, form.adjusted_this(), x, y);
}

uint32_t list_box_slot_9c(rc::Cpu& c, Form form, int32_t x, int32_t y) {
	return direct<list_box_notice_98>(c, form.adjusted_this(), x, y);
}

uint32_t list_box_slot_e4(rc::Cpu& c, Form form, int32_t how, int32_t value) {
	return direct<list_box_form_slot_e8>(c, form.adjusted_this(), how, value);
}

void list_box_slot_e8(rc::Cpu& c, Form form, int32_t how, int32_t value) {
	direct<list_box_scroll>(c, form.adjusted_this(), how, value);
}

uint32_t list_box_slot_f0(rc::Cpu& c, Form, uint32_t state) {
	return direct<engine::engine_noop_argument>(c, state);
}

int32_t list_box_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return direct<list_box_attach>(c, part.adjusted_this(), parent, x, y, flags);
}

uint32_t list_box_part_paint(rc::Cpu& c, ListBoxBase part) {
	const Form form = ListBox::from_part(part.adjusted_this()).standalone_form();
	return direct<list_box_paint>(c, form);
}

} // namespace civ3::ui

CIV3_ADAPTER(list_box_delete_thunk, civ3::ui::list_box_delete_thunk);
CIV3_ADAPTER(list_box_surface_delete, civ3::ui::list_box_surface_delete);
CIV3_ADAPTER(list_box_part_delete, civ3::ui::list_box_part_delete);
CIV3_ADAPTER(list_box_slot_18, civ3::ui::list_box_slot_18);
CIV3_ADAPTER(list_box_slot_1c, civ3::ui::list_box_slot_1c);
CIV3_ADAPTER(list_box_slot_58, civ3::ui::list_box_slot_58);
CIV3_ADAPTER(list_box_slot_64, civ3::ui::list_box_slot_64);
CIV3_ADAPTER(list_box_slot_6c, civ3::ui::list_box_slot_6c);
CIV3_ADAPTER(list_box_slot_70, civ3::ui::list_box_slot_70);
CIV3_ADAPTER(list_box_slot_74, civ3::ui::list_box_slot_74);
CIV3_ADAPTER(list_box_slot_78, civ3::ui::list_box_slot_78);
CIV3_ADAPTER(list_box_slot_84, civ3::ui::list_box_slot_84);
CIV3_ADAPTER(list_box_slot_90, civ3::ui::list_box_slot_90);
CIV3_ADAPTER(list_box_slot_98, civ3::ui::list_box_slot_98);
CIV3_ADAPTER(list_box_slot_9c, civ3::ui::list_box_slot_9c);
CIV3_ADAPTER(list_box_slot_e4, civ3::ui::list_box_slot_e4);
CIV3_ADAPTER(list_box_slot_e8, civ3::ui::list_box_slot_e8);
CIV3_ADAPTER(list_box_slot_f0, civ3::ui::list_box_slot_f0);
CIV3_ADAPTER(list_box_part_attach, civ3::ui::list_box_part_attach);
CIV3_ADAPTER(list_box_part_paint, civ3::ui::list_box_part_paint);
