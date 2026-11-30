#include "civ3/crt/runtime.h"
#include "civ3/engine/window.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/text_field_group.h"

namespace civ3::ui {

using Choices = PopupChoices;

namespace {

template <auto set_part, auto set_grid, class T>
uint32_t prepare(Choices* self, T value) {
	self->radio_list()->reset_list();
	if (const uint32_t error = set_part(self->radio_list()->base(), value)) return error;
	self->list_box()->clear();
	if (const uint32_t error = set_part(self->virtual_part(), value)) return error;
	self->check_box()->reset_control();
	if (const uint32_t error = set_part(self->check_box()->base(), value)) return error;
	if (const uint32_t error = set_grid(self->grid(), value)) return error;
	self->text_fields()->reset_fields();
	return set_part(self->text_fields()->part(), value);
}

Choices* delete_choices(Choices* self, uint32_t flags) {
	self->destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

} // namespace

Choices* popup_choices_construct(Choices* self, uint32_t most_derived) {
	// Its class first, through which its virtual bases are found.
	if (most_derived) {
		new (self) Choices;
		engine::form_construct(self->virtual_form());
		list_part_construct(self->virtual_part());
	}
	list_box_construct(self->list_box(), 0);
	radio_list_construct(self->radio_list(), 0);
	check_box_construct(self->check_box(), 0);
	choice_grid_construct(self->grid(), 0);
	text_field_group_construct(self->text_fields(), 0);
	// The class, made last over the controls that share its bases.
	if (most_derived) new (self) Choices;
	return self;
}

void popup_choices_destruct_members(Form* form) {
	Choices* self = Choices::from_form(form);
	text_field_group_destruct(self->virtual_form());
	choice_grid_destruct(self->virtual_form());
	check_box_destruct(self->virtual_form());
	radio_list_destruct(self->virtual_form());
	list_box_destruct(self->virtual_form());
}

} // namespace civ3::ui

void civ3::PopupChoices::destruct() {
	PopupChoices* self = this;
	ui::popup_choices_destruct_members(self->virtual_form());
	ui::list_part_destruct(self->virtual_part());
	engine::form_destruct(self->virtual_form());
}

namespace civ3::ui {

Choices* popup_choices_delete(Form* form, uint32_t flags) {
	return delete_choices(Choices::from_form(form), flags);
}

Choices* popup_choices_surface_delete(Surface* surface, uint32_t flags) {
	Form* form = Choices::form_for_surface(surface);
	return delete_choices(Choices::from_form(form), flags);
}

Choices* popup_choices_part_delete(ListBoxBase* part, uint32_t flags) {
	return delete_choices(Choices::from_part(part), flags);
}

} // namespace civ3::ui

uint32_t civ3::PopupChoices::attach(Window* parent, int32_t x, int32_t y, uint32_t flags, uint32_t no_choice) {
	PopupChoices* self = this;
	switch (self->kind) {
	case ui::Choices::check_kind: return ui::check_box_attach(self->virtual_part(), parent, x, y, flags);
	case ui::Choices::list_kind: return ui::list_box_attach(self->virtual_part(), parent, x, y, flags);
	case ui::Choices::text_kind: return ui::text_field_group_make(self->virtual_part(), parent, x, y, flags);
	case ui::Choices::grid_kind: return ui::choice_grid_attach(self->virtual_part(), parent, x, y, flags);
	case ui::Choices::radio_kind: return ui::radio_list_attach(self->virtual_part(), parent, x, y, flags);
	default: return no_choice;
	}
}

uint32_t civ3::PopupChoices::set_kind(uint32_t kind, Window* parent, int32_t x, int32_t y, uint32_t flags) {
	PopupChoices* self = this;
	self->kind = kind & ui::Choices::kind_mask;
	return self->attach(parent, x, y, flags, 3);
}

uint32_t civ3::PopupChoices::measure_choices() {
	PopupChoices* self = this;
	switch (self->kind) {
	case ui::Choices::check_kind: return self->check_box()->measure();
	case ui::Choices::list_kind: return self->list_box()->draw_list();
	case ui::Choices::text_kind: return self->text_fields()->layout();
	case ui::Choices::grid_kind: return self->grid()->layout();
	case ui::Choices::radio_kind: return self->radio_list()->measure();
	default: {
		ListBoxBase* part = self->virtual_part();
		part->window_width = 0;
		part->window_height = 0;
		return 0;
	}
	}
}

uint32_t civ3::PopupChoices::choice_count() {
	PopupChoices* self = this;
	switch (self->kind) {
	case ui::Choices::check_kind:
	case ui::Choices::list_kind:
	case ui::Choices::text_kind:
	case ui::Choices::radio_kind: return static_cast<uint32_t>(self->virtual_part()->rows.count);
	case ui::Choices::grid_kind: return static_cast<uint32_t>(self->grid()->pictures.count);
	default: return 0;
	}
}

uint32_t civ3::PopupChoices::set_allocation(int32_t bytes) {
	PopupChoices* self = this;
	return ui::prepare<ui::list_part_set_allocation, ui::choice_grid_prepare>(self, bytes);
}

uint32_t civ3::PopupChoices::set_arena(Arena* arena) {
	PopupChoices* self = this;
	return ui::prepare<ui::list_part_set_arena, ui::choice_grid_set_arena>(self, arena);
}

