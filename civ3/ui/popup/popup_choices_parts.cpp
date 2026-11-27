#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/text_field_group.h"

namespace civ3::ui {

using Choices = PopupChoicesStorage;

namespace {

template <auto set_part, auto set_grid, class T>
uint32_t prepare(Choices self, T value) {
	radio_list_reset(self.radio_list());
	if (const uint32_t error = set_part(self.radio_list().base(), value)) return error;
	list_box_clear(self.list_box());
	if (const uint32_t error = set_part(self.virtual_part(), value)) return error;
	check_box_reset(self.check_box());
	if (const uint32_t error = set_part(self.check_box().base(), value)) return error;
	if (const uint32_t error = set_grid(self.grid(), value)) return error;
	text_field_group_reset(self.text_fields());
	return set_part(self.text_fields().part(), value);
}

Choices delete_choices(Choices self, uint32_t flags) {
	popup_choices_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

} // namespace

Choices popup_choices_construct(Choices self, uint32_t most_derived) {
	if (most_derived) {
		self.list_vbtable() = CIV3_VTABLE(popup_choices_vbtable);
		self.radio_vbtable() = CIV3_VTABLE(popup_choices_radio_vbtable);
		self.check_box_vbtable() = CIV3_VTABLE(popup_choices_check_vbtable);
		self.grid().vbtable() = CIV3_VTABLE(popup_choices_grid_vbtable);
		self.text_fields().vbtable() = CIV3_VTABLE(popup_choices_field_vbtable);
		engine::form_construct(self.form());
		list_part_construct(self.part());
	}
	list_box_construct(self.list_box(), 0);
	radio_list_construct(self.radio_list(), 0);
	check_box_construct(self.check_box(), 0);
	choice_grid_construct(self.grid(), 0);
	text_field_group_construct(self.text_fields(), 0);
	self.install_vtables();
	return self;
}

void popup_choices_destruct_members(Form form) {
	const Choices self = Choices::from_form(form);
	self.install_vtables();
	text_field_group_destruct(self.text_form_entry());
	choice_grid_destruct(self.grid_form_entry());
	check_box_destruct(self.check_form_entry());
	radio_list_destruct(self.radio_form_entry());
	list_box_destruct(self.list_form_entry());
}

void popup_choices_destruct(Choices self) {
	popup_choices_destruct_members(self.form());
	list_part_destruct(self.part());
	engine::form_destruct(self.form());
}

Choices popup_choices_delete(Form form, uint32_t flags) {
	return delete_choices(Choices::from_form(form.adjusted_this()), flags);
}

Choices popup_choices_surface_delete(Surface surface, uint32_t flags) {
	const Form form = Choices::form_for_surface(surface).adjusted_this();
	return delete_choices(Choices::from_form(form), flags);
}

Choices popup_choices_part_delete(ListBoxBase part, uint32_t flags) {
	return delete_choices(Choices::from_part(part.adjusted_this()), flags);
}

uint32_t attach_popup_choices(Choices self, Window parent, int32_t x, int32_t y, uint32_t flags, uint32_t no_choice) {
	switch (self.kind().get()) {
	case Choices::check_kind: return check_box_attach(self.check_part_entry(), parent, x, y, flags);
	case Choices::list_kind: return list_box_attach(self.list_part_entry(), parent, x, y, flags);
	case Choices::text_kind: return text_field_group_make(self.text_part_entry(), parent, x, y, flags);
	case Choices::grid_kind: return choice_grid_attach(self.grid_part_entry(), parent, x, y, flags);
	case Choices::radio_kind: return radio_list_attach(self.radio_part_entry(), parent, x, y, flags);
	default: return no_choice;
	}
}

uint32_t popup_choices_set_kind(Choices self, uint32_t kind, Window parent, int32_t x, int32_t y, uint32_t flags) {
	self.kind() = kind & Choices::kind_mask;
	return attach_popup_choices(self, parent, x, y, flags, 3);
}

uint32_t popup_choices_measure(Choices self) {
	switch (self.kind().get()) {
	case Choices::check_kind: return check_box_measure(self.check_box());
	case Choices::list_kind: return list_box_draw(self.list_box());
	case Choices::text_kind: return text_field_group_layout(self.text_fields());
	case Choices::grid_kind: return choice_grid_layout(self.grid());
	case Choices::radio_kind: return radio_list_measure(self.radio_list());
	default: {
		const ListBoxBase part = self.virtual_part();
		part.window_width() = 0;
		part.window_height() = 0;
		return 0;
	}
	}
}

uint32_t popup_choices_count(Choices self) {
	switch (self.kind().get()) {
	case Choices::check_kind:
	case Choices::list_kind:
	case Choices::text_kind:
	case Choices::radio_kind: return static_cast<uint32_t>(self.virtual_part().rows().count().get());
	case Choices::grid_kind: return static_cast<uint32_t>(self.grid().pictures().count().get());
	default: return 0;
	}
}

uint32_t popup_choices_set_allocation(Choices self, int32_t bytes) {
	return prepare<list_part_set_allocation, choice_grid_prepare>(self, bytes);
}

uint32_t popup_choices_set_arena(Choices self, gaddr<Arena> arena) {
	return prepare<list_part_set_arena, choice_grid_set_arena>(self, arena);
}

} // namespace civ3::ui
