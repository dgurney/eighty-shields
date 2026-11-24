// The popup's five choice controls share their form and list part. The
// script chooses a control to attach, measure, and count. Allocation and
// arena changes still reset all five in the original order.
#include "civ3/ui/native/popup_choices_parts.h"
#include "civ3/engine/native/form.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/ui/native/text_field_group.h"

namespace civ3::ui {

using Choices = PopupChoicesStorage;

Choices popup_choices_construct(rc::Cpu& c, Choices self, uint32_t most_derived) {
	if (most_derived) {
		self.list_vbtable() = CIV3_VTABLE(popup_choices_vbtable);
		self.radio_vbtable() = CIV3_VTABLE(popup_choices_radio_vbtable);
		self.check_box_vbtable() = CIV3_VTABLE(popup_choices_check_vbtable);
		self.grid().vbtable() = CIV3_VTABLE(popup_choices_grid_vbtable);
		self.text_fields().vbtable() = CIV3_VTABLE(popup_choices_field_vbtable);
		direct<engine::form_construct>(c, self.form());
		direct<list_part_construct>(c, self.part());
	}
	direct<list_box_construct>(c, self.list_box(), 0);
	direct<radio_list_construct>(c, self.radio_list(), 0);
	direct<check_box_construct>(c, self.check_box(), 0);
	direct<choice_grid_construct>(c, self.grid(), 0);
	direct<text_field_group_construct>(c, self.text_fields(), 0);
	self.install_vtables();
	return self;
}

uint32_t attach_popup_choices(rc::Cpu& c, Choices self, Window parent, int32_t x, int32_t y, uint32_t flags,
                              uint32_t no_choice) {
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_attach>(c, self.check_part_entry(), parent, x, y, flags);
	case Choices::list_kind: return direct<list_box_attach>(c, self.list_part_entry(), parent.addr, x, y, flags);
	case Choices::text_kind: return direct<text_field_group_make>(c, self.text_part_entry(), parent, x, y, flags);
	case Choices::grid_kind: return direct<choice_grid_attach>(c, self.grid_part_entry(), parent, x, y, flags);
	case Choices::radio_kind: return direct<radio_list_attach>(c, self.radio_part_entry(), parent, x, y, flags);
	default: return no_choice;
	}
}

uint32_t popup_choices_set_kind(rc::Cpu& c, Choices self, uint32_t kind, Window parent, int32_t x, int32_t y,
                                uint32_t flags) {
	self.kind() = kind & Choices::kind_mask;
	return attach_popup_choices(c, self, parent, x, y, flags, 3);
}

uint32_t popup_choices_measure(rc::Cpu& c, Choices self) {
	switch (self.kind().get()) {
	case Choices::check_kind: return direct<check_box_measure>(c, self.check_box());
	case Choices::list_kind: return direct<list_box_draw>(c, self.list_box());
	case Choices::text_kind: return direct<text_field_group_layout>(c, self.text_fields());
	case Choices::grid_kind: return direct<choice_grid_layout>(c, self.grid());
	case Choices::radio_kind: return direct<radio_list_measure>(c, self.radio_list());
	default: {
		const ListBoxBase part = self.virtual_part();
		part.window_width() = 0;
		part.window_height() = 0;
		return 0;
	}
	}
}

uint32_t popup_choices_count(rc::Cpu&, Choices self) {
	switch (self.kind().get()) {
	case Choices::check_kind:
	case Choices::list_kind:
	case Choices::text_kind:
	case Choices::radio_kind: return static_cast<uint32_t>(self.virtual_part().rows().count().get());
	case Choices::grid_kind: return static_cast<uint32_t>(self.grid().pictures().count().get());
	default: return 0;
	}
}

namespace {

template <auto set_part, auto set_grid, class T>
uint32_t prepare(rc::Cpu& c, Choices self, T value) {
	direct<radio_list_reset>(c, self.radio_list());
	if (const uint32_t error = direct<set_part>(c, self.radio_list().base(), value)) return error;
	direct<list_box_clear>(c, self.list_box());
	if (const uint32_t error = direct<set_part>(c, self.virtual_part(), value)) return error;
	direct<check_box_reset>(c, self.check_box());
	if (const uint32_t error = direct<set_part>(c, self.check_box().base(), value)) return error;
	if (const uint32_t error = direct<set_grid>(c, self.grid(), value)) return error;
	direct<text_field_group_reset>(c, self.text_fields());
	return direct<set_part>(c, self.text_fields().part(), value);
}

} // namespace

uint32_t popup_choices_set_allocation(rc::Cpu& c, Choices self, int32_t bytes) {
	return prepare<list_part_set_allocation, choice_grid_prepare>(c, self, bytes);
}

uint32_t popup_choices_set_arena(rc::Cpu& c, Choices self, gaddr<Arena> arena) {
	return prepare<list_part_set_arena, choice_grid_set_arena>(c, self, arena);
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_choices_construct, civ3::ui::popup_choices_construct);
CIV3_ADAPTER(popup_choices_set_kind, civ3::ui::popup_choices_set_kind);
CIV3_ADAPTER(popup_choices_measure, civ3::ui::popup_choices_measure);
CIV3_ADAPTER(popup_choices_count, civ3::ui::popup_choices_count);
CIV3_ADAPTER(popup_choices_set_allocation, civ3::ui::popup_choices_set_allocation);
CIV3_ADAPTER(popup_choices_set_arena, civ3::ui::popup_choices_set_arena);
