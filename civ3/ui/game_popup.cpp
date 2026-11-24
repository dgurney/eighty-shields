#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/native/sprites.h"
// A game popup on the stack (civ3/include/civ3/ui/game_popup.h): the steps
// of its constructor and destructor that every original inlines alike.

#include "civ3/engine/flc.h"
#include "civ3/ui/native/game_popup.h"
#include "civ3/crt/runtime.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/game_popup.h"


namespace civ3::ui {

void construct_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self) {
	civ3::direct_at<civ3::ui::popup_construct>(c, depth, civ3::Popup(c, self.addr));
	direct_at<engine::form_construct>(c, depth, self.head());
	const Form form = Popup(c, self.addr).form();
	form.window().vtable() = CIV3_VTABLE(popup_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(popup_part_vtable).addr;
	self.with_advisor() = 0;
}

void destroy_game_popup(rc::Cpu& c, uint32_t depth, GamePopup self) {
	direct_at<engine::form_destruct>(c, depth, self.head());
	direct_at<popup_destruct>(c, depth, self);
}

void destruct_game_popup_start(rc::Cpu& c, uint32_t depth, GamePopup self) {
	direct_at<engine::form_destruct>(c, depth, self.head());
	destruct_popup_start(c, depth, Popup(c, self.addr));
}

void destruct_popup_start(rc::Cpu& c, uint32_t depth, Popup self) {
	const Form form = self.form();
	form.window().vtable() = CIV3_VTABLE(popup_base_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(popup_part_base_vtable).addr;
	civ3::direct_at<civ3::ui::popup_reset>(c, depth, civ3::Popup(c, self.addr));
	civ3::direct_at<civ3::ui::table_destruct>(c, depth, self.table());
}

void destruct_game_popup_13a8(rc::Cpu& c, uint32_t depth, GamePopup self) {
	self.popup().picture_sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, self.popup().picture_sprite());
}

void destruct_game_popup_5a4(rc::Cpu& c, uint32_t depth, GamePopup self) {
	civ3::direct_at<civ3::engine::arena_destruct>(c, depth, self.popup().choices_arena());
	direct_at<engine::form_destruct>(c, depth, self.popup().form());
}

} // namespace civ3::ui

// The game popup's constructor: the steps above, from its entry esp.
uint32_t civ3::ui::game_popup_construct(rc::Cpu& c, const uint32_t self) {
	civ3::ui::construct_game_popup(c, 0, civ3::GamePopup(c, self));
	return self;
}
CIV3_ADAPTER(game_popup_construct, civ3::ui::game_popup_construct);

// The popup's destructor and the game popup's (its head's, then the
// popup's inlined), with their deleting destructors: slot 0 of their
// vtables, and slot 3 of their surfaces', back past the surface's place.
void civ3::ui::popup_destruct(rc::Cpu& c, GamePopup self) {
	destruct_popup<popup_destruct_inlines>(c, 0, self);
}
CIV3_ADAPTER(popup_destruct, civ3::ui::popup_destruct);
void civ3::ui::game_popup_destruct(rc::Cpu& c, GamePopup popup) {
	destruct_game_popup<popup_destruct_inlines>(c, 0, popup);
}
CIV3_ADAPTER(game_popup_destruct, civ3::ui::game_popup_destruct);

namespace civ3::ui {

uint32_t popup_delete(rc::Cpu& c, GamePopup self, uint32_t flags) {
	direct<popup_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t popup_surface_delete(rc::Cpu& c, Surface self, uint32_t flags) {
	const GamePopup popup(c, Form::from_surface(self).addr);
	direct<popup_destruct>(c, popup);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(popup.addr));
	return popup.addr;
}

uint32_t game_popup_delete(rc::Cpu& c, GamePopup self, uint32_t flags) {
	direct<game_popup_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t game_popup_surface_delete(rc::Cpu& c, Surface self, uint32_t flags) {
	const GamePopup popup(c, Form::from_surface(self).addr);
	direct<game_popup_destruct>(c, popup);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(popup.addr));
	return popup.addr;
}

} // namespace civ3::ui

CIV3_ADAPTER(popup_delete, civ3::ui::popup_delete);
CIV3_ADAPTER(popup_surface_delete, civ3::ui::popup_surface_delete);
CIV3_ADAPTER(game_popup_delete, civ3::ui::game_popup_delete);
CIV3_ADAPTER(game_popup_surface_delete, civ3::ui::game_popup_surface_delete);

// The popup's slot 0x1ac (its vtable's and the picker's popup's): false,
// in al alone.
uint32_t civ3::ui::popup_slot_1ac(rc::Cpu& c, uint32_t, uint32_t) { return previous_result(c) & 0xffffff00u; }
CIV3_ADAPTER(popup_slot_1ac, civ3::ui::popup_slot_1ac);
