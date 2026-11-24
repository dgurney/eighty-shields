// GameSpy's staging room's object (civ3/include/civ3/ui/gamespy_staging.h).

#include "civ3/crt/host.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/timer.h"
#include "civ3/guest/code.h"
#include "civ3/ui/gamespy_staging.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"


namespace civ3::ui {

namespace {

// A scroll bar's destructor as the room inlines it: its vtables, its reset,
// its buttons (the second's members' and base's, then the first's own
// destructor, or its members' and base's too) and its form.
template <Inline first> void destruct_scroll_bar(rc::Cpu& c, ScrollBar bar) {
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable).addr;
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable).addr;
	civ3::direct<civ3::ui::scroll_bar_reset>(c, civ3::ScrollBar(c, bar.addr));
	destruct_popup_button<Inline::once>(c, 0, bar.last());
	destruct_popup_button<first>(c, 0, bar.first());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, bar.addr));
}

} // namespace

GamespyPicker gamespy_picker_construct(rc::Cpu& c, GamespyPicker self) {
	civ3::direct<civ3::ui::picker_construct>(c, civ3::Picker(c, self.addr));
	self.picker().vtable() = CIV3_VTABLE(gamespy_picker_vtable);
	self.unknown_34bc() = 0;
	return self;
}

void gamespy_picker_destruct(rc::Cpu& c, GamespyPicker self) {
	self.picker().vtable() = CIV3_VTABLE(gamespy_picker_vtable);
	self.unknown_34bc() = 0;
	civ3::direct<civ3::ui::picker_destruct>(c, civ3::Picker(c, self.addr));
}

GamespyStaging gamespy_staging_construct(rc::Cpu& c, GamespyStaging self) {
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, self.addr));
	direct<button_construct>(c, self.button());
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, self.sprite_c48().addr));
	for (const uint32_t sprites : {self.sprites_c74()[0].addr, self.sprites_cf8()[0].addr, self.sprites_d7c()[0].addr})
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(sprites), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>().addr,
		                                            ::civ3::code_of<&::civ3::engine::sprite_destruct>().addr);
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, self.sprite_e00().addr));
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.pickers()[0].addr), GamespyPicker::size, 2,
	                                            ::civ3::code_of<&::civ3::ui::gamespy_picker_construct>().addr, ::civ3::code_of<&::civ3::ui::gamespy_picker_destruct>().addr);
	civ3::direct<civ3::ui::text_field_construct>(c, civ3::TextField(c, self.chat_text().addr));
	civ3::direct<civ3::ui::scroll_bar_construct>(c, civ3::ScrollBar(c, self.scroll_bar().addr));
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.buttons()[0].addr), Button::size, 8,
	                                            ::civ3::code_of<&::civ3::ui::button_construct>().addr, ::civ3::code_of<&::civ3::ui::button_destruct>().addr);
	self.form().window().vtable() = CIV3_VTABLE(gamespy_staging_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_staging_surface_vtable).addr;
	return self;
}

void gamespy_staging_destruct(rc::Cpu& c, GamespyStaging self) {
	self.form().window().vtable() = CIV3_VTABLE(gamespy_staging_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_staging_surface_vtable).addr;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.buttons()[0].addr), Button::size, 8,
	                                           ::civ3::code_of<&::civ3::ui::button_destruct>().addr);
	destruct_scroll_bar<Inline::once>(c, self.scroll_bar());
	// The chat's field, inlined: its vtables, its text, its caret's timer, its
	// scroll bar (inlined too) and its form.
	const TextField field = self.chat_text();
	const Form form(c, field.addr);
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable).addr;
	civ3::direct<civ3::ui::text_field_destroy>(c, civ3::TextField(c, field.addr));
	civ3::direct<civ3::engine::timer_destruct>(c, civ3::EngineTimer(c, field.blink_timer().addr));
	destruct_scroll_bar<Inline::none>(c, field.scroll_bar());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, field.addr));
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.pickers()[0].addr), GamespyPicker::size, 2,
	                                           ::civ3::code_of<&::civ3::ui::gamespy_picker_destruct>().addr);
	self.sprite_e00().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, self.sprite_e00().addr));
	for (const uint32_t sprites : {self.sprites_d7c()[0].addr, self.sprites_cf8()[0].addr, self.sprites_c74()[0].addr})
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(sprites), Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>().addr);
	self.sprite_c48().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, self.sprite_c48().addr));
	destruct_popup_button<Inline::once>(c, 0, self.button());
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, self.addr));
}

uint32_t gamespy_staging_delete(rc::Cpu& c, GamespyStaging self, int32_t flags) {
	direct<gamespy_staging_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t gamespy_staging_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<gamespy_staging_delete>(c, GamespyStaging(c, Form::from_surface(Surface(c, surface)).addr), flags);
}

int32_t gamespy_staging_static_initialize(rc::Cpu& c) {
	direct<gamespy_staging_construct>(c, ::civ3::the_gamespy_staging(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::gamespy_staging_static_destroy>());
}

void gamespy_staging_static_destroy(rc::Cpu& c) {
	direct<gamespy_staging_destruct>(c, ::civ3::the_gamespy_staging(c));
}

} // namespace civ3::ui

CIV3_ADAPTER(gamespy_picker_construct, civ3::ui::gamespy_picker_construct);
CIV3_ADAPTER(gamespy_picker_destruct, civ3::ui::gamespy_picker_destruct);
CIV3_ADAPTER(gamespy_staging_construct, civ3::ui::gamespy_staging_construct);
CIV3_ADAPTER(gamespy_staging_destruct, civ3::ui::gamespy_staging_destruct);
CIV3_ADAPTER(gamespy_staging_delete, civ3::ui::gamespy_staging_delete);
CIV3_ADAPTER(gamespy_staging_delete_from_surface, civ3::ui::gamespy_staging_delete_from_surface);
CIV3_ADAPTER(gamespy_staging_static_initialize, civ3::ui::gamespy_staging_static_initialize);
CIV3_ADAPTER(gamespy_staging_static_destroy, civ3::ui::gamespy_staging_static_destroy);
