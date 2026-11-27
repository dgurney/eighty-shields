// GameSpy's staging room's object (civ3/include/civ3/ui/gamespy_staging.h).

#include "platform/lifetime.h"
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
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::direct<civ3::ui::scroll_bar_reset>(c, bar);
	destruct_popup_button<Inline::once>(c, 0, bar.last());
	destruct_popup_button<first>(c, 0, bar.first());
	civ3::direct<civ3::engine::form_destruct>(c, bar.as<civ3::Form>());
}

} // namespace

GamespyPicker gamespy_picker_construct(rc::Cpu& c, GamespyPicker self) {
	civ3::direct<civ3::ui::picker_construct>(c, self.as<civ3::Picker>());
	self.picker().vtable() = CIV3_VTABLE(gamespy_picker_vtable);
	self.unknown_34bc() = 0;
	return self;
}

void gamespy_picker_destruct(rc::Cpu& c, GamespyPicker self) {
	self.picker().vtable() = CIV3_VTABLE(gamespy_picker_vtable);
	self.unknown_34bc() = 0;
	civ3::direct<civ3::ui::picker_destruct>(c, self.as<civ3::Picker>());
}

GamespyStaging gamespy_staging_construct(rc::Cpu& c, GamespyStaging self) {
	civ3::direct<civ3::engine::form_construct>(c, self.as<civ3::Form>());
	direct<button_construct>(c, self.button());
	civ3::direct<civ3::engine::sprite_construct>(c, self.sprite_c48());
	const auto sprite_groups = std::array{self.sprites_c74()[0].ptr(), self.sprites_cf8()[0].ptr(), self.sprites_d7c()[0].ptr()};
	for (const gaddr<Sprite> sprites : sprite_groups)
		direct<crt::eh_vector_constructor_iterator>(c, sprites, Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_construct>(),
		                                            ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	civ3::direct<civ3::engine::sprite_construct>(c, self.sprite_e00());
	direct<crt::eh_vector_constructor_iterator>(c, self.pickers()[0].ptr(), GamespyPicker::size, 2,
	                                            ::civ3::code_of<&::civ3::ui::gamespy_picker_construct>(), ::civ3::code_of<&::civ3::ui::gamespy_picker_destruct>());
	civ3::direct<civ3::ui::text_field_construct>(c, self.chat_text());
	civ3::direct<civ3::ui::scroll_bar_construct>(c, self.scroll_bar());
	direct<crt::eh_vector_constructor_iterator>(c, self.buttons()[0].ptr(), Button::size, 8,
	                                            ::civ3::code_of<&::civ3::ui::button_construct>(), ::civ3::code_of<&::civ3::ui::button_destruct>());
	self.form().window().vtable() = CIV3_VTABLE(gamespy_staging_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_staging_surface_vtable);
	return self;
}

void gamespy_staging_destruct(rc::Cpu& c, GamespyStaging self) {
	self.form().window().vtable() = CIV3_VTABLE(gamespy_staging_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(gamespy_staging_surface_vtable);
	direct<crt::eh_vector_destructor_iterator>(c, self.buttons()[0].ptr(), Button::size, 8,
	                                           ::civ3::code_of<&::civ3::ui::button_destruct>());
	destruct_scroll_bar<Inline::once>(c, self.scroll_bar());
	// The chat's field, inlined: its vtables, its text, its caret's timer, its
	// scroll bar (inlined too) and its form.
	const TextField field = self.chat_text();
	const Form form = field.as<Form>();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::direct<civ3::ui::text_field_destroy>(c, field);
	civ3::direct<civ3::engine::timer_destruct>(c, field.blink_timer());
	destruct_scroll_bar<Inline::none>(c, field.scroll_bar());
	civ3::direct<civ3::engine::form_destruct>(c, field.as<civ3::Form>());
	direct<crt::eh_vector_destructor_iterator>(c, self.pickers()[0].ptr(), GamespyPicker::size, 2,
	                                           ::civ3::code_of<&::civ3::ui::gamespy_picker_destruct>());
	self.sprite_e00().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, self.sprite_e00());
	const auto sprite_groups = std::array{self.sprites_d7c()[0].ptr(), self.sprites_cf8()[0].ptr(), self.sprites_c74()[0].ptr()};
	for (const gaddr<Sprite> sprites : sprite_groups)
		direct<crt::eh_vector_destructor_iterator>(c, sprites, Sprite::size, 3, ::civ3::code_of<&::civ3::engine::sprite_destruct>());
	self.sprite_c48().vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, self.sprite_c48());
	destruct_popup_button<Inline::once>(c, 0, self.button());
	civ3::direct<civ3::engine::form_destruct>(c, self.as<civ3::Form>());
}

GamespyStaging gamespy_staging_delete(rc::Cpu& c, GamespyStaging self, int32_t flags) {
	direct<gamespy_staging_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

GamespyStaging gamespy_staging_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags) {
	return direct<gamespy_staging_delete>(c, Form::from_surface(surface).as<GamespyStaging>(), flags);
}

int32_t gamespy_staging_static_initialize(rc::Cpu& c) {
	direct<gamespy_staging_construct>(c, ::civ3::the_gamespy_staging(c));
	return platform::lifetime::on_exit(&civ3::ui::gamespy_staging_static_destroy);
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
