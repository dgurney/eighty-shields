// A game popup on the stack (civ3/include/civ3/ui/game_popup.h): the steps
// of its constructor and destructor that every original inlines alike.

#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(popup_construct);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(popup_reset);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(game_popup_destruct);
CIV3_HAND_WRITTEN(table_destruct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(arena_destruct);

namespace civ3::ui {

void construct_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self) {
	method_at(c, depth, civ3_popup_construct, self.addr);
	method_at(c, depth, civ3_form_construct, self.addr + GamePopup::head_at);
	const Form form = Popup(c, self.addr).form();
	form.window().vtable() = globals::popup_vtable;
	form.surface().vtable() = globals::popup_part_vtable;
	self.with_advisor() = 0;
}

void destroy_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self) {
	method_at(c, depth, civ3_form_destruct, self.addr + GamePopup::head_at);
	method_at(c, depth, civ3_popup_destruct, self.addr);
}

void destruct_game_popup_start(rc::Cpu& c, uint32_t depth, GamePopup self) {
	method_at(c, depth, civ3_form_destruct, self.addr + GamePopup::head_at);
	destruct_popup_start(c, depth, Popup(c, self.addr));
}

void destruct_popup_start(rc::Cpu& c, uint32_t depth, Popup self) {
	const Form form = self.form();
	form.window().vtable() = globals::popup_base_vtable;
	form.surface().vtable() = globals::popup_part_base_vtable;
	method_at(c, depth, civ3_popup_reset, self.addr);
	method_at(c, depth, civ3_table_destruct, self.addr + Popup::table_at);
}

void destruct_game_popup_13a8(rc::Cpu& c, uint32_t depth, GamePopup self) {
	rc::wr32(c.mem, self.addr + Popup::unknown_13a8_at, globals::sprite_vtable);
	method_at(c, depth, civ3_sprite_release, self.addr + Popup::unknown_13a8_at);
}

void destruct_game_popup_5a4(rc::Cpu& c, uint32_t depth, GamePopup self) {
	method_at(c, depth, civ3_arena_destruct, self.addr + Popup::unknown_5a4_at);
	method_at(c, depth, civ3_form_destruct, self.addr);
}

} // namespace civ3::ui

// The game popup's constructor: the steps above, from its entry esp.
CIV3_THISCALL(game_popup_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::ui::construct_game_popup(c, 0, civ3::GamePopup(c, self));
	return self;
}

// The popup's destructor and the game popup's (its head's, then the
// popup's inlined), with their deleting destructors: slot 0 of their
// vtables, and slot 3 of their surfaces', back past the surface's place.
CIV3_THISCALL(popup_destruct, 0) {
	civ3::ui::destruct_popup<civ3::ui::popup_destruct_inlines>(c, 0, civ3::GamePopup(c, c.ecx));
	return c.eax;
}
CIV3_THISCALL(game_popup_destruct, 0) {
	civ3::ui::destruct_game_popup<civ3::ui::popup_destruct_inlines>(c, 0, civ3::GamePopup(c, c.ecx));
	return c.eax;
}

namespace {
uint32_t delete_with(rc::Cpu& c, rc::HostFn destruct, uint32_t self, uint32_t flags) {
	civ3::call_method(c, destruct, self);
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}
} // namespace

CIV3_THISCALL(popup_delete, 1) { return delete_with(c, civ3_popup_destruct, c.ecx, A(0)); }
CIV3_THISCALL(popup_surface_delete, 1) {
	return delete_with(c, civ3_popup_destruct, c.ecx - civ3::Form::surface_at, A(0));
}
CIV3_THISCALL(game_popup_delete, 1) { return delete_with(c, civ3_game_popup_destruct, c.ecx, A(0)); }
CIV3_THISCALL(game_popup_surface_delete, 1) {
	return delete_with(c, civ3_game_popup_destruct, c.ecx - civ3::Form::surface_at, A(0));
}

// The popup's slot 0x1ac (its vtable's and the picker's popup's): false,
// in al alone.
CIV3_THISCALL(popup_slot_1ac, 1) { return c.eax & 0xffffff00u; }
