// The list box's constructor and the body of its destructor (docs/re/
// interface.md, "The list box"; docs/re/engine-controls.md): an MSVC class
// with two virtual bases, a form at +0x64 and a list part at +0x5dc, which
// a complete box makes itself and a box inside another class (the popup's
// choices) leaves to it.
#include "civ3/override.h"
#include "civ3/ui/list_box.h"

CIV3_HAND_WRITTEN(popup_part_construct);
CIV3_HAND_WRITTEN(list_part_construct);

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The vtables of the box's class on it and its virtual bases, through its
// vbtable (+4), and the bases' vtordisps.
void set_vtables(rc::Cpu& c, uint32_t box) {
	const uint32_t vbtable = rd32(c, box + 4);
	wr32(c, box, civ3::globals::list_box_vtable);
	const uint32_t form = box + 4 + rd32(c, vbtable + 4), part = box + 4 + rd32(c, vbtable + 8);
	wr32(c, form, civ3::globals::list_box_form_vtable);
	wr32(c, form + 0x274, civ3::globals::list_box_surface_vtable);
	wr32(c, part, civ3::globals::list_box_part_vtable);
	wr32(c, form - 4, rd32(c, vbtable + 4) - 0x60);
	wr32(c, part - 4, rd32(c, vbtable + 8) - 0x5d8);
}

} // namespace

// The constructor (complete: also the virtual bases): the box's fields
// from its look and settings, its list part's +0xb8 set.
CIV3_THISCALL(list_box_construct, 1) {
	const uint32_t box = c.ecx;
	if (A(0)) {
		wr32(c, box + 4, civ3::globals::list_box_vbtable);
		civ3::call_method(c, civ3_popup_part_construct, box + 0x64);
		civ3::call_method(c, civ3_list_part_construct, box + 0x5dc);
	}
	set_vtables(c, box);
	const civ3::ListBox self(c, box);
	const uint32_t look = civ3::globals::list_box_look, settings = civ3::globals::list_box_settings;
	self.mouse_x() = -1;
	self.mouse_y() = -1;
	self.frame() = 0;
	self.unknown_0c() = 0;
	self.selecting() = 0;
	self.unknown_18() = static_cast<int32_t>(rd32(c, look + 8));
	self.row_color() = rd32(c, look + 0xc);
	self.unknown_20() = static_cast<int32_t>(rd32(c, settings + 4));
	self.unknown_44() = static_cast<int32_t>(rd32(c, settings + 8));
	self.top() = 0;
	self.shown() = 0;
	self.lines() = 0;
	self.unknown_38() = static_cast<int32_t>(rd32(c, look));
	self.unknown_3c() = static_cast<int32_t>(rd32(c, settings));
	self.row_draw() = 0;
	self.unknown_40() = static_cast<int32_t>(rd32(c, look + 4));
	self.unknown_50() = 0;
	self.unknown_54() = 0;
	self.on_select() = 0;
	self.unknown_5c() = 0;
	// The part's +0xb8, which the original reaches from the box, not the vbptr.
	wr32(c, box + rd32(c, rd32(c, box + 4) + 8) + 0xbc, 1);
	self.layout() = 0;
	rc::wr8(c.mem, box + 8, 0);
	return box;
}

// The destructor's body, entered at the form (+0x64): the box's vtables
// put back and its clear.
CIV3_THISCALL(popup_14cc_destruct, 0) {
	const uint32_t box = c.ecx - 0x64;
	set_vtables(c, box);
	civ3::direct<civ3::ui::list_box_clear>(c, civ3::ListBox(c, box));
	return c.eax;
}
