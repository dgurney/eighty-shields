// The list box's constructor and the body of its destructor: an MSVC class
// with two virtual bases, a form at +0x64 and a list part at +0x5dc, which
// a complete box makes itself and a box inside another class (the popup's
// choices) leaves to it.
#include "civ3/engine/native/form.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/list_box.h"

namespace {

// The vtables of the box's class on it and its virtual bases, through its
// vbtable (+4), and the bases' vtordisps.
void set_vtables(civ3::ListBox box) {
	box.vtable() = CIV3_VTABLE(list_box_vtable).addr;
	const civ3::Form form = box.window();
	const civ3::ListBoxBase part = box.base();
	form.window().vtable() = CIV3_VTABLE(list_box_form_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(list_box_surface_vtable).addr;
	part.vtable() = CIV3_VTABLE(list_box_part_vtable).addr;
	civ3::set_vtordisp(form, form.addr - box.addr - civ3::ListBox::form_at);
	civ3::set_vtordisp(part, part.addr - box.addr - civ3::ListBox::base_at);
}

} // namespace

// The constructor (complete: also the virtual bases): the box's fields
// from its look and settings, its list part's +0xb8 set.
civ3::ListBox civ3::ui::list_box_construct(rc::Cpu& c, ListBox self, uint32_t most_derived) {
	if (most_derived) {
		self.vbtable() = CIV3_VTABLE(list_box_vbtable).addr;
		civ3::direct<civ3::engine::form_construct>(c, self.standalone_form());
		civ3::direct<list_part_construct>(c, self.standalone_part());
	}
	set_vtables(self);
	const ListBoxLook look = the_list_box_look(c);
	const ListBoxSettings settings = the_list_box_settings(c);
	self.mouse_x() = -1;
	self.mouse_y() = -1;
	self.frame() = 0;
	self.unknown_0c() = 0;
	self.selecting() = 0;
	self.unknown_18() = look.selected_text().get();
	self.row_color() = look.selected_fill().get();
	self.unknown_20() = settings.selected_tint_percent().get();
	self.unknown_44() = static_cast<int32_t>(settings.hover_sound().get());
	self.top() = 0;
	self.shown() = 0;
	self.lines() = 0;
	self.unknown_38() = look.frame_light().get();
	self.unknown_3c() = settings.frame_dark().get();
	self.row_draw() = 0;
	self.unknown_40() = look.frame_width().get();
	self.draw_entire_row() = 0;
	self.draw_row_background() = 0;
	self.on_select() = 0;
	self.on_chosen() = nullptr;
	self.base().unknown_b8() = 1;
	self.layout() = 0;
	self.look() = 0;
	return self;
}
CIV3_ADAPTER(list_box_construct, civ3::ui::list_box_construct);

// The destructor's body, entered at the form (+0x64): the box's vtables
// put back and its clear.
void civ3::ui::list_box_destruct(rc::Cpu& c, Form form) {
	const ListBox box = ListBox::from_form(form);
	set_vtables(box);
	civ3::direct<list_box_clear>(c, box);
}
CIV3_ADAPTER(list_box_destruct, civ3::ui::list_box_destruct);
