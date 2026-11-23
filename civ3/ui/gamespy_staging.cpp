// GameSpy's staging room's object (civ3/include/civ3/ui/gamespy_staging.h).

#include "civ3/ui/gamespy_staging.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(picker_construct);
CIV3_HAND_WRITTEN(picker_destruct);
CIV3_HAND_WRITTEN(text_field_construct);
CIV3_HAND_WRITTEN(text_field_destroy);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(scroll_bar_construct);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(button_destruct);
CIV3_HAND_WRITTEN(atexit);

namespace civ3::ui {

namespace {

// A scroll bar's destructor as the room inlines it: its vtables, its reset,
// its buttons (the second's members' and base's, then the first's own
// destructor, or its members' and base's too) and its form.
template <Inline first> void destruct_scroll_bar(rc::Cpu& c, ScrollBar bar) {
	bar.form().window().vtable() = globals::scroll_bar_vtable;
	bar.form().surface().vtable() = globals::scroll_bar_part_vtable;
	call_method(c, civ3_scroll_bar_reset, bar.addr);
	destruct_popup_button<Inline::once>(c, 0, bar.last());
	destruct_popup_button<first>(c, 0, bar.first());
	call_method(c, civ3_form_destruct, bar.addr);
}

} // namespace

GamespyPicker gamespy_picker_construct(rc::Cpu& c, GamespyPicker self) {
	call_method(c, civ3_picker_construct, self.addr);
	self.picker().vtable() = globals::gamespy_picker_vtable;
	self.unknown_34bc() = 0;
	return self;
}

void gamespy_picker_destruct(rc::Cpu& c, GamespyPicker self) {
	self.picker().vtable() = globals::gamespy_picker_vtable;
	self.unknown_34bc() = 0;
	call_method(c, civ3_picker_destruct, self.addr);
}

GamespyStaging gamespy_staging_construct(rc::Cpu& c, GamespyStaging self) {
	call_method(c, civ3_form_construct, self.addr);
	direct<button_construct>(c, self.button());
	call_method(c, civ3_sprite_construct, self.sprite_c48().addr);
	for (const uint32_t sprites : {self.sprites_c74()[0].addr, self.sprites_cf8()[0].addr, self.sprites_d7c()[0].addr})
		direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(sprites), Sprite::size, 3, entries::sprite_construct,
		                                            entries::sprite_destruct);
	call_method(c, civ3_sprite_construct, self.sprite_e00().addr);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.pickers()[0].addr), GamespyPicker::size, 2,
	                                            entries::gamespy_picker_construct, entries::gamespy_picker_destruct);
	call_method(c, civ3_text_field_construct, self.chat_text().addr);
	call_method(c, civ3_scroll_bar_construct, self.scroll_bar().addr);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.buttons()[0].addr), Button::size, 8,
	                                            entries::button_construct, entries::button_destruct);
	self.form().window().vtable() = globals::gamespy_staging_vtable;
	self.form().surface().vtable() = globals::gamespy_staging_surface_vtable;
	return self;
}

void gamespy_staging_destruct(rc::Cpu& c, GamespyStaging self) {
	self.form().window().vtable() = globals::gamespy_staging_vtable;
	self.form().surface().vtable() = globals::gamespy_staging_surface_vtable;
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.buttons()[0].addr), Button::size, 8,
	                                           entries::button_destruct);
	destruct_scroll_bar<Inline::once>(c, self.scroll_bar());
	// The chat's field, inlined: its vtables, its text, its caret's timer, its
	// scroll bar (inlined too) and its form.
	const TextField field = self.chat_text();
	const Form form(c, field.addr);
	form.window().vtable() = globals::edit_field_vtable;
	form.surface().vtable() = globals::edit_field_surface_vtable;
	call_method(c, civ3_text_field_destroy, field.addr);
	call_method(c, civ3_timer_destruct, field.blink_timer().addr);
	destruct_scroll_bar<Inline::none>(c, ScrollBar(c, field.addr + TextField::scroll_at));
	call_method(c, civ3_form_destruct, field.addr);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.pickers()[0].addr), GamespyPicker::size, 2,
	                                           entries::gamespy_picker_destruct);
	self.sprite_e00().vtable() = globals::sprite_vtable;
	call_method(c, civ3_sprite_release, self.sprite_e00().addr);
	for (const uint32_t sprites : {self.sprites_d7c()[0].addr, self.sprites_cf8()[0].addr, self.sprites_c74()[0].addr})
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(sprites), Sprite::size, 3, entries::sprite_destruct);
	self.sprite_c48().vtable() = globals::sprite_vtable;
	call_method(c, civ3_sprite_release, self.sprite_c48().addr);
	destruct_popup_button<Inline::once>(c, 0, self.button());
	call_method(c, civ3_form_destruct, self.addr);
}

uint32_t gamespy_staging_delete(rc::Cpu& c, GamespyStaging self, int32_t flags) {
	direct<gamespy_staging_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t gamespy_staging_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<gamespy_staging_delete>(c, GamespyStaging(c, surface - Form::surface_at), flags);
}

int32_t gamespy_staging_static_initialize(rc::Cpu& c) {
	direct<gamespy_staging_construct>(c, GamespyStaging(c, globals::gamespy_staging));
	return static_cast<int32_t>(call(c, civ3_atexit, {entries::gamespy_staging_static_destroy}));
}

void gamespy_staging_static_destroy(rc::Cpu& c) {
	direct<gamespy_staging_destruct>(c, GamespyStaging(c, globals::gamespy_staging));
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
