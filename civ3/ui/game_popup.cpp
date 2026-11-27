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

void construct_game_popup(GamePopup self) {
	civ3::ui::popup_construct(self.as<civ3::Popup>());
	engine::form_construct(self.head());
	const Form form = self.as<Popup>().form();
	form.window().vtable() = CIV3_VTABLE(popup_vtable);
	form.surface().vtable() = CIV3_VTABLE(popup_part_vtable);
	self.with_advisor() = 0;
}

void destroy_game_popup(GamePopup self) {
	engine::form_destruct(self.head());
	popup_destruct(self);
}

void destruct_game_popup_start(GamePopup self) {
	engine::form_destruct(self.head());
	destruct_popup_start(self.as<Popup>());
}

void destruct_popup_start(Popup self) {
	const Form form = self.form();
	form.window().vtable() = CIV3_VTABLE(popup_base_vtable);
	form.surface().vtable() = CIV3_VTABLE(popup_part_base_vtable);
	civ3::ui::popup_reset(self);
	civ3::ui::table_destruct(self.table());
}

void destruct_game_popup_13a8(GamePopup self) {
	self.popup().picture_sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(self.popup().picture_sprite());
}

void destruct_game_popup_5a4(GamePopup self) {
	civ3::engine::arena_destruct(self.popup().choices_arena());
	engine::form_destruct(self.popup().form());
}

} // namespace civ3::ui

// The game popup's constructor: the steps above, from its entry esp.
civ3::GamePopup civ3::ui::game_popup_construct(const civ3::GamePopup self) {
	civ3::ui::construct_game_popup(self);
	return self;
}
// The popup's destructor and the game popup's (its head's, then the
// popup's inlined), with their deleting destructors: slot 0 of their
// vtables, and slot 3 of their surfaces', back past the surface's place.
void civ3::ui::popup_destruct(GamePopup self) {
	destruct_popup<popup_destruct_inlines>(self);
}
void civ3::ui::game_popup_destruct(GamePopup popup) {
	destruct_game_popup<popup_destruct_inlines>(popup);
}
namespace civ3::ui {

GamePopup popup_delete(GamePopup self, uint32_t flags) {
	popup_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

GamePopup popup_surface_delete(Surface self, uint32_t flags) {
	const GamePopup popup = Form::from_surface(self).as<GamePopup>();
	popup_destruct(popup);
	if (flags & 1) crt::operator_delete(popup.ptr());
	return popup;
}

GamePopup game_popup_delete(GamePopup self, uint32_t flags) {
	game_popup_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

GamePopup game_popup_surface_delete(Surface self, uint32_t flags) {
	const GamePopup popup = Form::from_surface(self).as<GamePopup>();
	game_popup_destruct(popup);
	if (flags & 1) crt::operator_delete(popup.ptr());
	return popup;
}

} // namespace civ3::ui

// The popup's slot 0x1ac (its vtable's and the picker's popup's): false,
// in al alone.
uint32_t civ3::ui::popup_slot_1ac(uint32_t, uint32_t) { return 0u; }
