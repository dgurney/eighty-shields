// The check box (civ3/include/civ3/ui/check_box.h): its constructor,
// destructor and reset, its rows and their marks.

#include "civ3/engine/native/form.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/check_box.h"

#include "civ3/engine/native/form.h"

namespace {
CIV3_GLOBAL(check_box_images, check_box_images, uint32_t[3]);
}

namespace civ3::ui {

namespace {

// The vtables of its three parts and the vtordisps before its two
// virtual bases, as the constructor and the destructor leave them.
void set_vtables(CheckBox self) {
	const Form form = self.window();
	const ListBoxBase base = self.base();
	form.window().vfptr() = CIV3_VTABLE(check_box_vtable);
	form.surface().vtable() = CIV3_VTABLE(check_box_surface_vtable).addr;
	base.vtable() = CIV3_VTABLE(check_box_part_vtable).addr;
	form.vtordisp() = static_cast<int32_t>(form.addr - self.fixed_form().addr);
	base.vtordisp() = static_cast<int32_t>(base.addr - self.fixed_part().addr);
}

void reset_fields(rc::Cpu& c, CheckBox self) {
	self.cursor_row() = 0;
	self.on_change() = nullptr;
	self.on_choose() = nullptr;
	for (uint32_t k = 0; k < 3; ++k) self.images()[k] = check_box_images(c)[k];
}

uint32_t bit(uint32_t row) { return 1u << (row & 31); }

// The rows' cursor on the row of `id`, as the list's inlined find leaves
// it; its index.
uint32_t seek(CheckBox self, int32_t id) {
	const NameList rows = self.base().rows();
	if (rows.first()) {
		rows.index() = 0;
		rows.cursor() = rows.first();
		for (int32_t k = 0; k < rows.count(); ++k) {
			if (NameNode(self.mem, rows.cursor()).id() == id) break;
			rows.index() += 1;
			rows.cursor() = NameNode(self.mem, rows.cursor()).next();
		}
	}
	return static_cast<uint32_t>(rows.index());
}

} // namespace

CheckBox check_box_construct(rc::Cpu& c, CheckBox self, uint32_t most_derived) {
	if (most_derived) {
		self.vbtable() = CIV3_VTABLE(check_box_vbtable);
		direct<engine::form_construct>(c, self.fixed_form());
		civ3::direct<civ3::ui::list_part_construct>(c, self.fixed_part());
	}
	set_vtables(self);
	reset_fields(c, self);
	self.base().unknown_f8() = 0;
	return self;
}

void check_box_destruct(rc::Cpu& c, Form form) {
	const CheckBox self = CheckBox::from_form(form);
	set_vtables(self);
	direct<check_box_reset>(c, self);
}

void check_box_reset(rc::Cpu& c, CheckBox self) {
	reset_fields(c, self);
	civ3::direct<civ3::ui::list_part_reset>(c, civ3::ListBoxBase(c, self.base().addr));
	direct<engine::form_reset>(c, self.window());
}

int32_t check_box_set_text(rc::Cpu& c, CheckBox self, gaddr<const char> text, int32_t id, uint32_t checked) {
	if (!text.addr) return 3;
	const ListBoxBase base = self.base();
	direct<check_box_mark>(c, self, static_cast<uint32_t>(base.rows().count()), checked);
	const NameList rows = base.rows();
	rows.name().set(text.addr);
	rows.unknown_20() = 0;
	rows.tag() = 0;
	return direct<name_list_add>(c, rows, id) ? 4 : 0;
}

void check_box_toggle_id(rc::Cpu& c, CheckBox self, int32_t id) {
	direct<check_box_mark_id>(c, self, id, direct<check_box_marked_id>(c, self, id) ? 0u : 1u);
}

void check_box_mark_id(rc::Cpu& c, CheckBox self, int32_t id, uint32_t on) {
	direct<check_box_mark>(c, self, seek(self, id), on);
}

uint32_t check_box_marked_id(rc::Cpu& c, CheckBox self, int32_t id) {
	return direct<check_box_marked>(c, self, seek(self, id));
}

void check_box_toggle(rc::Cpu& c, CheckBox self, uint32_t row) {
	direct<check_box_mark>(c, self, row, direct<check_box_marked>(c, self, row) ? 0u : 1u);
}

void check_box_mark(rc::Cpu&, CheckBox self, uint32_t row, uint32_t on) {
	const ListBoxBase base = self.base();
	const uint32_t mask = static_cast<uint32_t>(base.selected().get());
	base.selected() = static_cast<int32_t>(on ? mask | bit(row) : mask & ~bit(row));
}

uint32_t check_box_marked(rc::Cpu&, CheckBox self, uint32_t row) {
	return static_cast<uint32_t>(self.base().selected().get()) & bit(row);
}

void check_box_set_checked(rc::Cpu& c, CheckBox self, uint32_t mask) {
	self.base().selected() = static_cast<int32_t>(mask);
	::civ3::Window(c, self.window().addr).refresh(c);
}

} // namespace civ3::ui

// The complete check box's destructor (0x0052e3e0), the preferences'
// boxes', whose array's iterator takes it: its form part's at 0x20 (the
// check box's own destructor), its list part's at 0x598, then that form's
// (a tail jump).
void civ3::ui::check_box_complete_destruct(rc::Cpu& c, CheckBox self) {
	direct<check_box_destruct>(c, self.complete_form());
	direct<list_part_destruct>(c, self.complete_list());
	direct<engine::form_destruct>(c, self.complete_form());
}
CIV3_ADAPTER(check_box_complete_destruct, civ3::ui::check_box_complete_destruct);

CIV3_ADAPTER(check_box_construct, civ3::ui::check_box_construct);
CIV3_ADAPTER(check_box_form_part_destruct, civ3::ui::check_box_destruct);
CIV3_ADAPTER(check_box_reset, civ3::ui::check_box_reset);
CIV3_ADAPTER(check_box_set_text, civ3::ui::check_box_set_text);
CIV3_ADAPTER(check_box_toggle_id, civ3::ui::check_box_toggle_id);
CIV3_ADAPTER(check_box_mark_id, civ3::ui::check_box_mark_id);
CIV3_ADAPTER(check_box_marked_id, civ3::ui::check_box_marked_id);
CIV3_ADAPTER(check_box_toggle, civ3::ui::check_box_toggle);
CIV3_ADAPTER(check_box_mark, civ3::ui::check_box_mark);
CIV3_ADAPTER(check_box_marked, civ3::ui::check_box_marked);
CIV3_ADAPTER(check_box_set_checked, civ3::ui::check_box_set_checked);
