// The radio list (constructor 0x0061c7e0), a control of rows of which the
// player picks one, the popups' choices of kind 16, and the check box's
// window making. Laid out as the check box: a vbptr at 0
// (radio_list_vbtable: the form at 0x28, the list's part at 0x5a0), its
// pictures and colours.

#include "civ3/ui/native/radio_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/text_sprites_load.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/ui/list_part.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL_INIT(radio_list_defaults, radio_list_defaults, RadioListDefaults,
                 {{global_ptr<&engine::text_sprites>(), global_ptr<&engine::text_sprites>().plus(1),
                   global_ptr<&engine::text_sprites>().plus(2)},
                  source_literals::str_mouseoverleft.ptr()});

// The shared virtual bases retain their own positions when this list is
// a base of the popup choices.
void set_vtables(RadioList self) {
	const Form form = self.window();
	const ListBoxBase part = self.base();
	form.window().vfptr() = CIV3_VTABLE(radio_list_form_vtable);
	form.surface().vfptr() = CIV3_VTABLE(radio_list_surface_vtable);
	part.vfptr() = CIV3_VTABLE(radio_list_part_vtable);
	form.vtordisp() = static_cast<int32_t>(civ3::bytes_of(form) - civ3::bytes_of(self.fixed_form()));
	part.vtordisp() = static_cast<int32_t>(civ3::bytes_of(part) - civ3::bytes_of(self.fixed_part()));
}

void reset_fields(RadioList self) {
	const RadioListDefaults defaults = radio_list_defaults();
	self.on_row() = nullptr;
	self.on_choice() = nullptr;
	self.images()[1] = defaults.images()[1].get();
	self.images()[2] = defaults.images()[2].get();
	self.images()[0] = defaults.images()[0].get();
}

// Both attach paths OR 0x100000 into their own fourth argument's slot
// (0x0061c965 and 0x0061e011), then pass the resulting flags to window_create.
uint32_t make_window(ListBoxBase part, Form form, Window parent, int32_t x, int32_t y, uint32_t flags) {
	part.x() = x;
	part.y() = y;
	if (!(parent.flags() & 0x1000)) flags |= 0x100000;
	return engine::window_create(form, x, y, part.window_width(), part.window_height(), gaddr<const char>(nullptr), flags, parent, Window::none(), engine::WindowFrameMetrics::none());
}

} // namespace

RadioList radio_list_construct(RadioList self, uint32_t most_derived) {
	if (most_derived) {
		self.vbtable() = CIV3_VTABLE(radio_list_vbtable);
		engine::form_construct(self.fixed_form());
		list_part_construct(self.fixed_part());
	}
	set_vtables(self);
	reset_fields(self);
	self.sound() = radio_list_defaults().sound();
	self.hover_color() = self.base().text_colors()[0].get();
	self.chosen_color() = self.base().text_colors()[0].get();
	return self;
}

uint32_t radio_list_reset(RadioList self) {
	reset_fields(self);
	list_part_reset(self.base());
	return engine::form_reset(self.window());
}

// The list part's attach (slot 4; 0x0061c910): measure the rows, then
// create the window. Return 3 without a parent or pass through either error.
uint32_t radio_list_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	const RadioList self = RadioList::from_part(part);
	if (const uint32_t error = radio_list_measure(self)) return error;
	return make_window(self.base(), self.window(), parent, x, y, flags);
}

uint32_t check_box_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	const CheckBox self = CheckBox::from_part(part);
	check_box_measure(self);
	if (const uint32_t error = make_window(self.base(), self.window(), parent, x, y, flags)) return error;
	const ListBoxBase base = self.base();
	const Surface surface = self.window().surface();
	const auto set_style = [&]<auto SetStyle>(uint32_t index) {
		SetStyle(surface, base.text_colors()[index].get(), base.shadow_colors()[index].get(), base.shadow_dx()[index].get(), base.shadow_dy()[index].get());
	};
	set_style.template operator()<engine::surface_set_style0>(0);
	set_style.template operator()<engine::surface_set_style_braces>(1);
	set_style.template operator()<engine::surface_set_style_brackets>(2);
	engine::surface_set_font(surface, DrawingFont(base.fonts()[0]), DrawingFont(base.fonts()[1]), DrawingFont(base.fonts()[2]), DrawingFont::none());
	return 0;
}

// These entries take the form, which is 0x28 bytes into the radio list.
uint32_t radio_list_chosen(Form form, int32_t, int32_t) {
	const RadioList self = RadioList::from_form(form);
	window_handling() = self.window().window().parent().get().as<Window>();
	const Code<uint32_t(int32_t)> callback = self.on_choice().get().as<uint32_t(int32_t)>();
	if (!callback) return 0;
	const int32_t id = list_box_selected_id(self.base());
	return callback(id);
}

uint32_t radio_list_refresh(Form form, uint32_t) {
	return RadioList::from_form(form).window().window().refresh();
}

uint32_t radio_list_forget_hover(Form form, int32_t, int32_t) {
	const RadioList self = RadioList::from_form(form);
	const ListBoxBase part = self.base();
	part.hovered_row() = -1;
	part.unknown_f8() = -1;
	return self.window().window().refresh();
}

void radio_list_destruct(Form form) { destruct_radio_list(form); }

void destruct_radio_list(Form form) {
	const RadioList self = RadioList::from_form(form);
	set_vtables(self);
	radio_list_reset(self);
}

} // namespace civ3::ui

namespace {

// The deleting destructor (0x00427120) first resets the shared bases and
// then destroys the list part and form at their own subobject offsets.
civ3::RadioList delete_radio_list(civ3::Form form, uint32_t flags) {
	const civ3::RadioList self = civ3::RadioList::from_form(form);
	civ3::ui::radio_list_destruct(form);
	civ3::ui::list_part_destruct(self.fixed_part());
	civ3::engine::form_destruct(form);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}

} // namespace

namespace civ3::ui {

// The form and list-part thunks undo the construction displacement of their virtual base.
RadioList radio_list_delete(Form form, uint32_t flags) {
	return delete_radio_list(form.adjusted_this(), flags);
}

RadioList radio_list_surface_delete(Surface surface, uint32_t flags) {
	const Form form = Form::from_surface(surface);
	return delete_radio_list(form.adjusted_this(), flags);
}

RadioList radio_list_part_delete(ListBoxBase part, uint32_t flags) {
	const Form form = RadioList::from_part(part.adjusted_this()).fixed_form();
	return delete_radio_list(form, flags);
}

uint32_t radio_list_slot_58(Form form) {
	return radio_list_paint(form.adjusted_this());
}

uint32_t radio_list_slot_6c(Form form, int32_t x, int32_t y) {
	return radio_list_mouse_move(form.adjusted_this(), x, y);
}

uint32_t radio_list_slot_70(Form form, int32_t x, int32_t y) {
	return radio_list_forget_hover(form.adjusted_this(), x, y);
}

uint32_t radio_list_slot_78(Form form, int32_t x, int32_t y) {
	return radio_list_mouse_down(form.adjusted_this(), x, y);
}

uint32_t radio_list_slot_90(Form form, uint32_t key) {
	return radio_list_key_down(form.adjusted_this(), key);
}

uint32_t radio_list_slot_98(Form form, int32_t x, int32_t y) {
	return radio_list_chosen(form.adjusted_this(), x, y);
}

uint32_t radio_list_slot_f0(Form form, uint32_t state) {
	return radio_list_refresh(form.adjusted_this(), state);
}

uint32_t radio_list_part_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags) {
	return radio_list_attach(part.adjusted_this(), parent, x, y, flags);
}

uint32_t radio_list_part_paint(ListBoxBase part) {
	const Form form = RadioList::from_part(part.adjusted_this()).fixed_form();
	return radio_list_paint(form);
}

} // namespace civ3::ui

