// A game popup on the stack (civ3/include/civ3/ui/game_popup.h): the steps
// of its constructor and destructor that every original inlines alike.

#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(popup_construct);
CIV3_RECOMPILED(form_construct);
CIV3_HAND_WRITTEN(popup_reset);
CIV3_RECOMPILED(popup_destruct);
CIV3_RECOMPILED(table_destruct);
CIV3_RECOMPILED(sprite_release);
CIV3_RECOMPILED(arena_destruct);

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
	const Form form = Popup(c, self.addr).form();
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
