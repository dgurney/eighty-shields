// The radio list (constructor 0x0061c7e0), a control of rows of which the
// player picks one, the popups' choices of kind 16, and the check box's
// window making. Laid out as the check box: a vbptr at 0
// (radio_list_vbtable: the form at 0x28, the list's part at 0x5a0), its
// pictures and colours.

#include "civ3/ui/radio_list.h"
#include "civ3/engine/state.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/globals.h"
#include "civ3/source_literals.h"
#include "civ3/ui/list_part.h"
#include "civ3/raw.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL_INIT(radio_list_defaults, radio_list_defaults, RadioListDefaults,
                 {{global_ptr<&civ3::engine::text_sprites>(), global_ptr<&civ3::engine::text_sprites>() + 1,
                   global_ptr<&civ3::engine::text_sprites>() + 2},
                  source_literals::str_mouseoverleft.ptr()});

void reset_fields(RadioListState* self) {
	RadioListDefaults* defaults = &radio_list_defaults();
	self->on_row = nullptr;
	self->on_choice = nullptr;
	self->images[1] = defaults->images[1];
	self->images[2] = defaults->images[2];
	self->images[0] = defaults->images[0];
}

// Both attach paths OR 0x100000 into their own fourth argument's slot
// (0x0061c965 and 0x0061e011), then pass the resulting flags to Form::create.
uint32_t make_window(ListBoxBase* part, Form* form, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	part->x = x;
	part->y = y;
	if (!(parent->flags & 0x1000)) flags |= 0x100000;
	return form->Form::create(x, y, part->window_width, part->window_height, static_cast<const char*>(nullptr), flags, parent, nullptr, nullptr);
}

} // namespace

} // namespace civ3::ui

// 0x0061c7e0, after its virtual bases where it is the most derived class.
civ3::RadioListState::RadioListState(Form* form, ListBoxBase* part)
	: ChoiceControl(form, part) {
	ui::reset_fields(this);
	sound = ui::radio_list_defaults().sound;
	hover_color = base()->text_colors[0];
	chosen_color = base()->text_colors[0];
}

uint32_t civ3::RadioListState::reset_list() {
	RadioListState* self = this;
	ui::reset_fields(self);
	ui::list_part_reset(self->base());
	return self->window()->Form::reset_form();
}

namespace civ3::ui {

// The list part's attach (slot 4; 0x0061c910): measure the rows, then
// create the window. Return 3 without a parent or pass through either error.
uint32_t radio_list_attach(RadioListState* self, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	if (const uint32_t error = self->measure()) return error;
	return make_window(self->base(), self->window(), parent, x, y, flags);
}

uint32_t check_box_attach(CheckBoxState* self, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	if (!parent) return 3;
	self->measure();
	if (const uint32_t error = make_window(self->base(), self->window(), parent, x, y, flags)) return error;
	ListBoxBase* base = self->base();
	Surface* surface = self->window();
	const auto set_style = [&]<auto SetStyle>(uint32_t index) {
		(surface->*SetStyle)(base->text_colors[static_cast<int32_t>(index)], base->shadow_colors[static_cast<int32_t>(index)], base->shadow_dx[static_cast<int32_t>(index)], base->shadow_dy[static_cast<int32_t>(index)]);
	};
	set_style.template operator()<&civ3::Surface::set_style0>(0);
	set_style.template operator()<&civ3::Surface::set_style_braces>(1);
	set_style.template operator()<&civ3::Surface::set_style_brackets>(2);
	surface->Surface::set_font(static_cast<DrawingFont*>(base->fonts[0]), static_cast<DrawingFont*>(base->fonts[1]), static_cast<DrawingFont*>(base->fonts[2]), nullptr);
	return 0;
}

// These entries take the form, which is 0x28 bytes into the radio list.
uint32_t radio_list_chosen(RadioListState* self, int32_t, int32_t) {
	engine::window_handling() = static_cast<Window*>(self->window()->parent);
	const auto callback = self->on_choice;
	if (!callback) return 0;
	const int32_t id = list_box_selected_id(self->base());
	return callback(id);
}

uint32_t radio_list_refresh(RadioListState* self, uint32_t) {
	return self->window()->refresh();
}

uint32_t radio_list_forget_hover(RadioListState* self, int32_t, int32_t) {
	ListBoxBase* part = self->base();
	part->hovered_row = -1;
	part->unknown_f8 = -1;
	return self->window()->refresh();
}

} // namespace civ3::ui

// 0x004259d0, before its virtual bases' destructors where it is the most
// derived class.
civ3::RadioListState::~RadioListState() { reset_list(); }

namespace {

// The deleting destructor (0x00427120) first resets the shared bases and
// then destroys the list part and form at their own subobject offsets.
civ3::RadioList* delete_radio_list(civ3::RadioList* self, uint32_t flags) {
	self->~RadioList();
	if (flags & 1) civ3::crt::operator_delete(self);
	return self;
}

} // namespace

namespace civ3::ui {

// The original thunks adjust the form and list-part entries to the complete control.
RadioList* radio_list_delete(Form* form, uint32_t flags) {
	return delete_radio_list(static_cast<RadioList*>(form), flags);
}

RadioList* radio_list_surface_delete(Surface* surface, uint32_t flags) {
	Form* form = Form::from_surface(surface);
	return delete_radio_list(static_cast<RadioList*>(form), flags);
}

RadioList* radio_list_part_delete(ListBoxBase* part, uint32_t flags) {
	return delete_radio_list(static_cast<RadioList*>(part), flags);
}

uint32_t radio_list_slot_58(Form* form) {
	return radio_list_paint(static_cast<RadioList*>(form));
}

uint32_t radio_list_slot_6c(Form* form, int32_t x, int32_t y) {
	return radio_list_mouse_move(static_cast<RadioList*>(form), x, y);
}

uint32_t radio_list_slot_70(Form* form, int32_t x, int32_t y) {
	return radio_list_forget_hover(static_cast<RadioList*>(form), x, y);
}

uint32_t radio_list_slot_78(Form* form, int32_t x, int32_t y) {
	return radio_list_mouse_down(static_cast<RadioList*>(form), x, y);
}

uint32_t radio_list_slot_90(Form* form, uint32_t key) {
	return radio_list_key_down(static_cast<RadioList*>(form), key);
}

uint32_t radio_list_slot_98(Form* form, int32_t x, int32_t y) {
	return radio_list_chosen(static_cast<RadioList*>(form), x, y);
}

uint32_t radio_list_slot_f0(Form* form, uint32_t state) {
	return radio_list_refresh(static_cast<RadioList*>(form), state);
}

uint32_t radio_list_part_attach(ListBoxBase* part, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	return radio_list_attach(static_cast<RadioList*>(part), parent, x, y, flags);
}

uint32_t radio_list_part_paint(ListBoxBase* part) {
	return radio_list_paint(static_cast<RadioList*>(part));
}

} // namespace civ3::ui

